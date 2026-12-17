# `stark-bard` ESP32 Receiver Architecture

Architecture blueprint for the PlatformIO (`esp32dev` / Arduino-ESP32) Wi-Fi receiver implementing the `stark_bard` v1 binary protocol.

---

## 1. Design Goals & Constraints

- **Protocol fidelity**: Exact match to `stark_bard` v1 (`"SBRD"` header, `N * 5` byte payload, IEEE 802.3 CRC-32 + `"ENDS"` tail, 1-byte `ACK 0x06` / `NACK 0x15` reply).
- **ESP32 DRAM budget**: `esp32dev` has ~320 KB usable DRAM, of which Wi-Fi + lwIP + Arduino/FreeRTOS consume ~80–110 KB.
  - Storing notes in a **packed 5-byte representation** (`16,384 × 5 B = 81,920 B ≈ 80 KB`) avoids the 3-byte struct alignment padding penalty (`16,384 × 8 B = 128 KB`).
  - Static allocation (no heap fragmentation from `std::vector` / `malloc` per song).
- **Non-blocking & watchdog-safe**: Neither TCP reception nor song playback blocks with `delay()`. Both run as deterministic state machines (or split cleanly across FreeRTOS tasks) so Wi-Fi stays responsive and the watchdog never trips.
- **Hardware-agnostic HAL**: Protocol parsing and playback timing are decoupled from physical actuators via an `InstrumentDriver` interface, enabling Serial-logged bench testing before hardware is wired.
- **Host-side unit testing**: Pure C++ protocol logic lives in `lib/stark_bard_proto/` with zero Arduino headers, tested natively via `pio test -e native` against all golden test vectors.
- **Fail-safe by default**: Air is forced OFF (`mask = 0x00`) on boot (before Wi-Fi init), on song completion, on preemption/stop, and on any fault.

---

## 2. Directory Layout

```text
stark-bard/
├── platformio.ini                 # [env:esp32dev] + [env:native] for unit tests
├── ARCHITECTURE.md                # This document
├── include/
│   ├── config.h                   # Port, timeouts, MAX_NOTES, static IP, GPIO pin map
│   ├── secrets.example.h          # Template Wi-Fi SSID/password (committed)
│   └── secrets.h                  # Actual credentials (gitignored)
├── lib/
│   └── stark_bard_proto/          # Pure C++17 (no Arduino.h) — host-testable
│       ├── protocol_types.h       # Constants, PackedNote, FrameHeader, ParseError
│       ├── crc32.h / crc32.cpp    # Streaming IEEE 802.3 CRC-32 (lookup table or bitwise)
│       └── frame_parser.h / .cpp  # Incremental byte-stream parser (Header -> Payload -> Tail)
├── src/
│   ├── main.cpp                   # Thin composition root: setup() + loop()
│   ├── net/
│   │   ├── wifi_manager.h / .cpp  # Static IP config, auto-reconnect, link status logging
│   │   └── tcp_receiver.h / .cpp  # WiFiServer on :7878, bounded timeouts, ACK/NACK framing
│   ├── playback/
│   │   ├── song_buffer.h          # Fixed-capacity static buffer (MAX_NOTES * 5 B)
│   │   └── player.h / .cpp        # Non-blocking deadline-accurate playback state machine
│   └── hal/
│       ├── instrument_driver.h    # Abstract HAL: begin(), apply(mask), allOff()
│       ├── serial_mock_driver.h   # Logs decoded notes/air/holes to Serial for bench testing
│       └── gpio_driver.h / .cpp   # Concrete actuator driver (solenoids / servos / PWM air)
└── test/
    └── test_protocol/
        └── test_frame_parser.cpp  # Unity tests for CRC-32 + golden vectors + error cases
```

---

## 3. Component Architecture

```mermaid
flowchart LR
    Sender["Rust Sender (stark_bard)"] -->|TCP :7878| TcpRx["TcpReceiver"]
    TcpRx -->|bytes| Parser["FrameParser + Crc32\n(lib/stark_bard_proto)"]
    Parser -->|writes packed notes| Buf["SongBuffer\n(80 KB static)"]
    TcpRx -->|0x06 ACK / 0x15 NACK| Sender
    TcpRx -->|on valid frame| Player["Player\n(millis/esp_timer FSM)"]
    Buf -->|reads notes| Player
    Player -->|apply(mask) / allOff()| HAL["InstrumentDriver HAL"]
    HAL --> Mock["SerialMockDriver"]
    HAL --> HW["GpioDriver\n(6 holes + air/octave)"]
```

### 3.1 `lib/stark_bard_proto` (Pure C++, Zero Arduino Dependencies)

- **`protocol_types.h`**:
  - Constants: `HEADER_MAGIC = "SBRD"`, `TAIL_MAGIC = "ENDS"`, `PROTO_VERSION = 1`, `HEADER_LEN = 12`, `TAIL_LEN = 8`, `NOTE_BYTE_LEN = 5`, `REPLY_ACK = 0x06`, `REPLY_NACK = 0x15`, `AIR_BIT = 0x80`, `OCTAVE_BIT = 0x40`, `HOLE_MASK = 0x3F`.
  - `Note` (decoded value type: `uint8_t mask`, `uint32_t duration_ms`) + `PackedNote` (`uint8_t raw[5]` with `mask()` and `duration_ms()` via `read_u32_le`).
- **`crc32`**:
  - `Crc32` stateful helper (`reset()`, `update(const uint8_t*, size_t)`, `finalize()`) matching `stark_bard::protocol::crc32_ieee`.
  - A 256-entry `constexpr` lookup table costs 1 KB flash (in `.rodata`) and hashes 80 KB in <2 ms on ESP32.
- **`FrameParser`**:
  - Streaming state machine fed arbitrary chunks from `WiFiClient::read(chunk, sizeof(chunk))`:
    1. `ReadingHeader` (collects 12 B → validates `"SBRD"`, `version == 1`, `note_count <= capacity`, feeds header into `Crc32`).
    2. `ReadingPayload` (writes incoming bytes directly into `SongBuffer` in 5-byte notes while feeding `Crc32`; zero extra copy).
    3. `ReadingTail` (collects 8 B → validates `"ENDS"` and `crc.finalize() == expected_crc`).
    4. `Complete` or `Error(ParseError)`.
  - Keeping the parser decoupled from `WiFiClient` makes chunked/partial reads, truncated frames, bad CRCs, and oversized `note_count` trivially unit-testable on the host.

### 3.2 `src/net` (Wi-Fi & TCP Receiver)

- **`WifiManager`**:
  - Calls `WiFi.mode(WIFI_STA)`, `WiFi.config(LOCAL_IP, GATEWAY, SUBNET, DNS)`, `WiFi.setAutoReconnect(true)`, `WiFi.persistent(false)` (avoids flash wear).
  - Non-blocking `poll()` logs connect/disconnect transitions and IP address.
- **`TcpReceiver`**:
  - Owns `WiFiServer(SERVER_PORT)`.
  - When a client connects:
    - Enforces a **total transfer timeout** (`5000 ms`) and an **inter-byte idle timeout** (e.g., `2000 ms`) so stalled connections fail fast.
    - Reads in `512 B`–`1024 B` stack chunks (`client.read(buf, len)`) and feeds `FrameParser`.
    - Calls `yield()` inside the read loop so the ESP32 FreeRTOS idle task / watchdog stays healthy.
    - On `Complete`: writes `0x06`, calls `client.flush()`, `client.stop()`, and notifies `Player` to start the new song.
    - On `Error` or timeout: writes `0x15`, calls `client.flush()`, `client.stop()`, and leaves the system in a safe idle state.

### 3.3 `src/playback` (Song Buffer & Non-Blocking Player)

- **`SongBuffer`**:
  - Static array `uint8_t data_[MAX_NOTES * 5]` (~80 KB for `MAX_NOTES = 16384`) + `uint32_t count_`.
  - Single-buffer policy (safe for 320 KB DRAM without PSRAM):
    - **Option A (Preempt & Replace — recommended)**: If a new TCP client connects while playing, immediately call `player.stop()` (air OFF) before receiving into `SongBuffer`. If the incoming frame fails validation (`NACK`), the player stays safely stopped.
    - **Option B (Reject While Busy)**: While `player.isPlaying()`, immediately reply `0x15` (`NACK`) to new connections until playback finishes.
    - *(Double-buffering is only advisable if `MAX_NOTES` is reduced to ≤8,192 or the board has PSRAM.)*
- **`Player`**:
  - States: `Idle`, `Playing`.
  - Uses `esp_timer_get_time()` (64-bit microseconds, no 49-day `millis()` rollover) with **cumulative deadline scheduling**:
    - `next_deadline_us_ += static_cast<uint64_t>(note.duration_ms) * 1000ULL;`
    - Prevents cumulative drift across hundreds of notes.
  - Zero-duration notes (`duration_ms == 0`) are skipped cleanly without stalling.
  - When the last note's deadline elapses, calls `driver.allOff()` and transitions to `Idle`.
  - Optional mechanical settling hook: configurable `FINGER_LEAD_US` (default `0`) to move finger holes slightly before energizing air on rest→note transitions.

### 3.4 `src/hal` (Hardware Abstraction Layer)

```cpp
class InstrumentDriver {
public:
    virtual ~InstrumentDriver() = default;
    virtual void begin() = 0;
    virtual void apply(uint8_t mask) = 0;
    virtual void allOff() = 0; // Guaranteed fail-safe: air OFF, holes open
};
```

- **`SerialMockDriver`**: Decodes `AIR_BIT`, `OCTAVE_BIT`, and `HOLE_MASK` (plus note name lookup) and prints state transitions over `Serial` at `115200` baud. Lets you validate end-to-end Wi-Fi transfer + playback timing with just an ESP32 dev board.
- **`GpioDriver`** (concrete implementation tailored to physical wiring):
  - Maps `HOLE_MASK` bits `0..5` to 6 GPIO outputs (or PCA9685 servo channels / shift register).
  - Maps `(mask >> 6)` (`0b00` off, `0b10` low pressure, `0b11` high pressure/overblow) to air valve(s) and/or LEDC PWM blower channel.
  - `begin()` sets all pins to safe OFF state **first** in `setup()`, before Wi-Fi or Serial initialization.

---

## 4. Runtime Flow & Concurrency Model

A single-loop cooperative design on Core 1 (`loop()`) is the simplest and avoids mutexes/race conditions while keeping Wi-Fi/lwIP isolated on Core 0 (Arduino-ESP32's default):

```text
setup():
  1. driver.begin() + driver.allOff()     // Fail-safe immediately on boot
  2. Serial.begin(115200)
  3. wifi.begin()                         // Static IP + auto-reconnect
  4. tcp_receiver.begin()                 // Listen on :7878

loop():
  1. wifi.poll()                          // Log reconnects
  2. tcp_receiver.poll(song_buf, player)  // Accept & receive frames (preempts or rejects if playing)
  3. player.poll(song_buf, driver)        // Advance note if esp_timer_get_time() >= deadline
```

- Typical `loop()` iteration takes <50 µs, giving sub-millisecond note timing accuracy without needing a separate FreeRTOS playback task.
- If sub-100 µs jitter is ever required (e.g., high-speed articulation while serving concurrent network traffic), `Player` can be moved onto a dedicated high-priority FreeRTOS task on Core 1 with minimal changes because `Player` and `TcpReceiver` already have clean boundaries.

---

## 5. Verification Strategy

1. **Host Unit Tests (`pio test -e native`)**:
   - CRC-32 standard check: `"123456789"` → `0xCBF43926`.
   - Golden empty song (20 B, CRC `0x4C21EA5D`).
   - Golden single note `D5` (25 B, `mask=0xBF`, `duration_ms=400`, CRC `0xE34E71F0`).
   - Chunked delivery (1 byte at a time, 7 bytes at a time) to verify streaming parser.
   - Negative cases: bad header magic, unsupported version, `note_count > MAX_NOTES`, bad tail magic, flipped CRC bit.
2. **ESP32 Bench Test (`SerialMockDriver`)**:
   - Flash `esp32dev`, connect to Wi-Fi with static IP, send a song from the Rust `stark_bard` sender, verify `ACK (0x06)` and accurate Serial playback timing.
3. **Hardware Bring-Up (`GpioDriver`)**:
   - Swap `SerialMockDriver` → `GpioDriver` in `src/main.cpp` (or via a build flag `-DUSE_MOCK_DRIVER=0`) and verify fail-safe OFF state on reset/power-up.

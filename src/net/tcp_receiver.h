#pragma once

#include <WiFi.h>
#include <cstdint>

#include "frame_parser.h"
#include "hal/instrument_driver.h"
#include "playback/player.h"
#include "song_buffer.h"

class TcpReceiver {
public:
  explicit TcpReceiver(uint16_t port);

  void begin();

  // Non-blocking poll.
  // - In Live Debug Mode: streams 1-byte masks to driver and enforces the
  //   1500 ms fail-safe watchdog.
  // - In normal mode: accepts a client and receives a song frame into song_buf.
  // Returns true only when a complete, valid song frame was received.
  bool poll(stark_bard::SongBuffer& song_buf, Player& player,
            InstrumentDriver& driver);

  bool isLiveMode() const { return live_active_; }

private:
  void pollLiveMode(InstrumentDriver& driver);

  WiFiServer server_;
  uint16_t port_;
  stark_bard::FrameParser parser_;

  WiFiClient live_client_;
  bool live_active_ = false;
  uint32_t live_last_rx_ms_ = 0;
};

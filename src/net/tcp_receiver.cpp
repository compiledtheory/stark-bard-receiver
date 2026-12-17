#include "tcp_receiver.h"

#include <Arduino.h>

#include "config.h"
#include "protocol_types.h"

TcpReceiver::TcpReceiver(uint16_t port) : server_(port), port_(port) {}

void TcpReceiver::begin() {
  server_.begin();
  server_.setNoDelay(true);
  Serial.printf("[TCP] Listening on port %u\n", port_);
}

void TcpReceiver::pollLiveMode(InstrumentDriver& driver) {
  while (live_client_.available() > 0) {
    const int b = live_client_.read();
    if (b >= 0) {
      live_last_rx_ms_ = millis();
      driver.apply(static_cast<uint8_t>(b));
    }
  }

  const bool disconnected = !live_client_.connected();
  const bool timed_out =
      (millis() - live_last_rx_ms_) >= config::LIVE_WATCHDOG_MS;

  if (disconnected || timed_out) {
    driver.allOff();
    live_client_.stop();
    live_active_ = false;
    Serial.printf("[TCP] Live mode exited: %s -> allOff()\n",
                  disconnected ? "client disconnected" : "watchdog timeout");
  }
}

bool TcpReceiver::poll(stark_bard::SongBuffer& song_buf, Player& player,
                       InstrumentDriver& driver) {
  if (live_active_) {
    pollLiveMode(driver);
    return false;
  }

  WiFiClient client = server_.accept();
  if (!client) {
    return false;
  }

  client.setNoDelay(true);
  Serial.printf("[TCP] Client connected from %s\n",
                client.remoteIP().toString().c_str());

  // Preempt active playback before overwriting song_buf or entering live mode
  player.stop(driver);

  parser_.reset(&song_buf);

  const uint32_t start_ms = millis();
  uint32_t last_rx_ms = start_ms;
  uint8_t chunk[config::TCP_CHUNK_SIZE];
  size_t leftover_offset = 0;
  size_t leftover_len = 0;
  bool timed_out = false;

  while (!parser_.isDone()) {
    const int avail = client.available();
    if (avail > 0) {
      const size_t to_read = (static_cast<size_t>(avail) < sizeof(chunk))
                                 ? static_cast<size_t>(avail)
                                 : sizeof(chunk);
      const int n = client.read(chunk, to_read);
      if (n > 0) {
        last_rx_ms = millis();
        const size_t read_len = static_cast<size_t>(n);
        const size_t consumed = parser_.feed(chunk, read_len);
        if (consumed < read_len) {
          leftover_offset = consumed;
          leftover_len = read_len - consumed;
        }
      }
      continue;
    }

    if (!client.connected()) {
      break;
    }

    const uint32_t now = millis();
    if ((now - start_ms) >= config::TCP_TOTAL_TIMEOUT_MS ||
        (now - last_rx_ms) >= config::TCP_IDLE_TIMEOUT_MS) {
      timed_out = true;
      break;
    }

    yield();
  }

  if (parser_.isLiveMode()) {
    const uint8_t ack = stark_bard::REPLY_ACK;
    client.write(&ack, 1);
    client.flush();

    live_client_ = client;
    live_active_ = true;
    live_last_rx_ms_ = millis();
    Serial.println("[TCP] Entered Live Debug Mode -> ACK");

    // Apply any mask bytes that arrived in the same packet as the header
    for (size_t i = 0; i < leftover_len; ++i) {
      driver.apply(chunk[leftover_offset + i]);
    }
    return false;
  }

  const bool ok = parser_.isComplete();
  const uint8_t reply = ok ? stark_bard::REPLY_ACK : stark_bard::REPLY_NACK;
  client.write(&reply, 1);
  client.flush();
  client.stop();

  if (ok) {
    Serial.printf("[TCP] Frame OK: %lu notes (%lu ms) -> ACK\n",
                  static_cast<unsigned long>(song_buf.count()),
                  static_cast<unsigned long>(millis() - start_ms));
  } else if (timed_out) {
    Serial.println("[TCP] Frame FAILED: Timeout -> NACK");
  } else if (parser_.isError()) {
    Serial.printf("[TCP] Frame FAILED: %s -> NACK\n",
                  stark_bard::parse_error_str(parser_.error()));
  } else {
    Serial.println("[TCP] Frame FAILED: Truncated (client disconnected) -> NACK");
  }

  return ok;
}

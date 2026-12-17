#include <Arduino.h>

#include "config.h"
#include "hal/serial_mock_driver.h"
#include "net/tcp_receiver.h"
#include "net/wifi_manager.h"
#include "playback/player.h"
#include "song_buffer.h"

static SerialMockDriver driver;
static WifiManager wifi;
static TcpReceiver tcp_receiver(config::SERVER_PORT);
static Player player;
static stark_bard::SongBuffer song_buf;

void setup() {
  driver.begin();
  driver.allOff(); // Fail-safe immediately on boot

  Serial.begin(config::SERIAL_BAUD);
  wifi.begin();
  tcp_receiver.begin();
}

void loop() {
  wifi.poll();

  if (tcp_receiver.poll(song_buf, player, driver)) {
    driver.setLogging(false); // Player prints formatted lines with duration
    player.start(song_buf, driver);
  }

  player.poll(song_buf, driver);
  driver.setLogging(!player.isPlaying());
}

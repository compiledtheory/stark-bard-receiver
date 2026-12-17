#include "wifi_manager.h"

#include "config.h"
#include "secrets.h"
#include <Arduino.h>
#include <WiFi.h>

void WifiManager::begin() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  if (!WiFi.config(config::LOCAL_IP, config::GATEWAY, config::SUBNET,
                   config::DNS)) {
    Serial.println("[WiFi] Failed to configure static IP");
  }

  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[WiFi] Connecting to %s...\n", WIFI_SSID);
}

void WifiManager::poll() {
  const bool now_connected = (WiFi.status() == WL_CONNECTED);

  if (now_connected && !connected_) {
    connected_ = true;
    Serial.printf("[WiFi] Connected! IP: %s, RSSI: %d dBm\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else if (!now_connected && connected_) {
    connected_ = false;
    Serial.println("[WiFi] Disconnected (auto-reconnecting...)");
  }
}

bool WifiManager::isConnected() const { return connected_; }
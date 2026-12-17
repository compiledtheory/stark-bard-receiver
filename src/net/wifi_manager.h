#pragma once

class WifiManager {
public:
  void begin();
  void poll();
  bool isConnected() const;

private:
  bool connected_ = false;
};

#pragma once

#include <Arduino.h>
#include <cstdint>

#include "hal/instrument_driver.h"
#include "protocol_types.h"

class SerialMockDriver : public InstrumentDriver {
public:
  void begin() override {
    initialized_ = false;
    last_mask_ = 0x00;
  }

  void setLogging(bool enabled) { logging_ = enabled; }

  void apply(uint8_t mask) override {
    if (initialized_ && mask == last_mask_) {
      return; // Suppress duplicate logs from 500 ms live heartbeats
    }
    initialized_ = true;
    last_mask_ = mask;

    if (!logging_) {
      return;
    }

    const char* air = "OFF";
    if ((mask & stark_bard::AIR_BIT) != 0) {
      air = ((mask & stark_bard::OCTAVE_BIT) != 0) ? "HI " : "LOW";
    }

    // Bit 0 = top hole (H1) ... Bit 5 = bottom hole (H6)
    char holes[12];
    for (int i = 0; i < 6; ++i) {
      holes[i * 2] = (mask & (1u << i)) ? '#' : '.';
      if (i < 5) {
        holes[i * 2 + 1] = ' ';
      }
    }
    holes[11] = '\0';

    Serial.printf("[HAL]  [%s]  air=%s  (0x%02X)\n", holes, air, mask);
  }

  void allOff() override {
    if (!initialized_ || last_mask_ != 0x00) {
      initialized_ = true;
      last_mask_ = 0x00;
      if (logging_) {
        Serial.println("[HAL]  [. . . . . .]  air=OFF  (0x00)");
      }
    }
  }

private:
  bool initialized_ = false;
  bool logging_ = true;
  uint8_t last_mask_ = 0x00;
};

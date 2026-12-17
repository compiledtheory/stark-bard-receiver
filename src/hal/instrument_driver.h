#pragma once

#include <cstdint>

class InstrumentDriver {
public:
  virtual ~InstrumentDriver() = default;
  virtual void begin() = 0;
  virtual void apply(uint8_t mask) = 0;
  virtual void allOff() = 0; // Guaranteed fail-safe: air OFF, holes open
};

#pragma once

#include <cstddef>
#include <cstdint>

namespace stark_bard {

class Crc32 {
public:
  void reset();
  void update(const uint8_t* data, size_t len);
  uint32_t finalize() const;

  static uint32_t compute(const uint8_t* data, size_t len);

private:
  uint32_t crc_ = 0xFFFFFFFFu;
};

} // namespace stark_bard

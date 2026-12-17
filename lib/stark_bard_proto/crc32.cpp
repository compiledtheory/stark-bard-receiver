#include "crc32.h"

namespace stark_bard {

namespace {
constexpr uint32_t CRC32_IEEE_POLY = 0xEDB88320u;
} // namespace

void Crc32::reset() { crc_ = 0xFFFFFFFFu; }

void Crc32::update(const uint8_t* data, size_t len) {
  uint32_t c = crc_;
  for (size_t i = 0; i < len; ++i) {
    c ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      c = (c & 1u) ? ((c >> 1) ^ CRC32_IEEE_POLY) : (c >> 1);
    }
  }
  crc_ = c;
}

uint32_t Crc32::finalize() const { return crc_ ^ 0xFFFFFFFFu; }

uint32_t Crc32::compute(const uint8_t* data, size_t len) {
  Crc32 crc;
  crc.update(data, len);
  return crc.finalize();
}

} // namespace stark_bard

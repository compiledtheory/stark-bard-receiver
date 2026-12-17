#pragma once

#include <cstddef>
#include <cstdint>

#include "protocol_types.h"

namespace stark_bard {

class SongBuffer {
public:
  static constexpr uint32_t MAX_NOTES = 8192;
  static constexpr size_t BYTE_CAPACITY =
      static_cast<size_t>(MAX_NOTES) * NOTE_BYTE_LEN;

  void clear() { count_ = 0; }

  uint32_t capacity() const { return MAX_NOTES; }
  uint32_t count() const { return count_; }
  bool empty() const { return count_ == 0; }

  void set_count(uint32_t count) {
    count_ = (count <= MAX_NOTES) ? count : MAX_NOTES;
  }

  uint8_t* raw_data() { return data_; }
  const uint8_t* raw_data() const { return data_; }

  Note get(uint32_t index) const {
    const size_t offset = static_cast<size_t>(index) * NOTE_BYTE_LEN;
    return Note{data_[offset], read_u32_le(&data_[offset + 1])};
  }

private:
  uint8_t data_[BYTE_CAPACITY]{};
  uint32_t count_ = 0;
};

} // namespace stark_bard

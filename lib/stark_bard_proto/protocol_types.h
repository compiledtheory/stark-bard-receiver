#pragma once

#include <cstddef>
#include <cstdint>

namespace stark_bard {

constexpr char HEADER_MAGIC[4] = {'S', 'B', 'R', 'D'};
constexpr char TAIL_MAGIC[4] = {'E', 'N', 'D', 'S'};

constexpr uint8_t PROTO_VERSION = 1;
constexpr uint8_t FLAG_LIVE_MODE = 0x01;
constexpr size_t HEADER_LEN = 12;
constexpr size_t TAIL_LEN = 8;
constexpr size_t NOTE_BYTE_LEN = 5;

constexpr uint8_t REPLY_ACK = 0x06;
constexpr uint8_t REPLY_NACK = 0x15;

constexpr uint8_t AIR_BIT = 0x80;
constexpr uint8_t OCTAVE_BIT = 0x40;
constexpr uint8_t HOLE_MASK = 0x3F;

inline uint32_t read_u32_le(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

struct Note {
  uint8_t mask;
  uint32_t duration_ms;

  bool air() const { return (mask & AIR_BIT) != 0; }
  bool octave() const { return (mask & OCTAVE_BIT) != 0; }
  uint8_t holes() const { return mask & HOLE_MASK; }
};

struct PackedNote {
  uint8_t raw[NOTE_BYTE_LEN];

  uint8_t mask() const { return raw[0]; }
  uint32_t duration_ms() const { return read_u32_le(&raw[1]); }
  Note unpack() const { return Note{mask(), duration_ms()}; }
};

enum class ParseError : uint8_t {
  None = 0,
  BadHeaderMagic,
  UnsupportedVersion,
  TooManyNotes,
  BadTailMagic,
  CrcMismatch,
  InvalidLiveHeader,
};

inline const char* parse_error_str(ParseError err) {
  switch (err) {
    case ParseError::None:
      return "None";
    case ParseError::BadHeaderMagic:
      return "BadHeaderMagic";
    case ParseError::UnsupportedVersion:
      return "UnsupportedVersion";
    case ParseError::TooManyNotes:
      return "TooManyNotes";
    case ParseError::BadTailMagic:
      return "BadTailMagic";
    case ParseError::CrcMismatch:
      return "CrcMismatch";
    case ParseError::InvalidLiveHeader:
      return "InvalidLiveHeader";
  }
  return "Unknown";
}

} // namespace stark_bard

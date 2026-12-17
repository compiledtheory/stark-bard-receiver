#pragma once

#include <cstddef>
#include <cstdint>

#include "crc32.h"
#include "protocol_types.h"
#include "song_buffer.h"

namespace stark_bard {

class FrameParser {
public:
  enum class State : uint8_t {
    ReadingHeader,
    ReadingPayload,
    ReadingTail,
    Complete,
    LiveMode,
    Error,
  };

  void reset(SongBuffer* buffer);

  // Feeds up to len bytes into the parser. Returns the number of bytes consumed
  // (may be less than len if Complete, LiveMode, or Error is reached mid-chunk).
  size_t feed(const uint8_t* data, size_t len);

  State state() const { return state_; }
  ParseError error() const { return error_; }
  uint8_t flags() const { return flags_; }
  uint32_t expected_notes() const { return expected_notes_; }

  bool isComplete() const { return state_ == State::Complete; }
  bool isLiveMode() const { return state_ == State::LiveMode; }
  bool isError() const { return state_ == State::Error; }
  bool isDone() const { return isComplete() || isLiveMode() || isError(); }

private:
  void fail(ParseError err);
  void finishHeader();
  void finishTail();

  SongBuffer* buffer_ = nullptr;
  Crc32 crc_;
  State state_ = State::ReadingHeader;
  ParseError error_ = ParseError::None;

  uint8_t scratch_[HEADER_LEN]{};
  size_t scratch_pos_ = 0;

  uint8_t flags_ = 0;
  uint32_t expected_notes_ = 0;
  size_t expected_payload_bytes_ = 0;
  size_t payload_bytes_read_ = 0;
};

} // namespace stark_bard

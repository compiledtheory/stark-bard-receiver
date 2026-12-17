#include "frame_parser.h"

#include <cstring>

namespace stark_bard {

static_assert(TAIL_LEN <= HEADER_LEN, "scratch_ must fit tail");

void FrameParser::reset(SongBuffer* buffer) {
  buffer_ = buffer;
  if (buffer_ != nullptr) {
    buffer_->clear();
  }
  crc_.reset();
  state_ = State::ReadingHeader;
  error_ = ParseError::None;
  scratch_pos_ = 0;
  flags_ = 0;
  expected_notes_ = 0;
  expected_payload_bytes_ = 0;
  payload_bytes_read_ = 0;
}

void FrameParser::fail(ParseError err) {
  error_ = err;
  state_ = State::Error;
}

void FrameParser::finishHeader() {
  if (std::memcmp(scratch_, HEADER_MAGIC, 4) != 0) {
    fail(ParseError::BadHeaderMagic);
    return;
  }

  const uint8_t version = scratch_[4];
  if (version != PROTO_VERSION) {
    fail(ParseError::UnsupportedVersion);
    return;
  }

  flags_ = scratch_[5];
  expected_notes_ = read_u32_le(scratch_ + 8);

  if ((flags_ & FLAG_LIVE_MODE) != 0) {
    if (expected_notes_ != 0) {
      fail(ParseError::InvalidLiveHeader);
      return;
    }
    state_ = State::LiveMode;
    return;
  }

  if (buffer_ == nullptr || expected_notes_ > buffer_->capacity()) {
    fail(ParseError::TooManyNotes);
    return;
  }

  crc_.update(scratch_, HEADER_LEN);
  expected_payload_bytes_ =
      static_cast<size_t>(expected_notes_) * NOTE_BYTE_LEN;
  payload_bytes_read_ = 0;
  scratch_pos_ = 0;

  state_ = (expected_payload_bytes_ == 0) ? State::ReadingTail
                                          : State::ReadingPayload;
}

void FrameParser::finishTail() {
  if (std::memcmp(scratch_ + 4, TAIL_MAGIC, 4) != 0) {
    fail(ParseError::BadTailMagic);
    return;
  }

  const uint32_t expected_crc = read_u32_le(scratch_);
  if (expected_crc != crc_.finalize()) {
    fail(ParseError::CrcMismatch);
    return;
  }

  buffer_->set_count(expected_notes_);
  state_ = State::Complete;
}

size_t FrameParser::feed(const uint8_t* data, size_t len) {
  if (data == nullptr || len == 0) {
    return 0;
  }

  size_t offset = 0;

  while (offset < len && !isDone()) {
    const size_t avail = len - offset;

    switch (state_) {
      case State::ReadingHeader: {
        const size_t need = HEADER_LEN - scratch_pos_;
        const size_t take = (avail < need) ? avail : need;
        std::memcpy(scratch_ + scratch_pos_, data + offset, take);
        scratch_pos_ += take;
        offset += take;
        if (scratch_pos_ == HEADER_LEN) {
          finishHeader();
        }
        break;
      }

      case State::ReadingPayload: {
        const size_t need = expected_payload_bytes_ - payload_bytes_read_;
        const size_t take = (avail < need) ? avail : need;
        std::memcpy(buffer_->raw_data() + payload_bytes_read_, data + offset,
                    take);
        crc_.update(data + offset, take);
        payload_bytes_read_ += take;
        offset += take;
        if (payload_bytes_read_ == expected_payload_bytes_) {
          scratch_pos_ = 0;
          state_ = State::ReadingTail;
        }
        break;
      }

      case State::ReadingTail: {
        const size_t need = TAIL_LEN - scratch_pos_;
        const size_t take = (avail < need) ? avail : need;
        std::memcpy(scratch_ + scratch_pos_, data + offset, take);
        scratch_pos_ += take;
        offset += take;
        if (scratch_pos_ == TAIL_LEN) {
          finishTail();
        }
        break;
      }

      case State::Complete:
      case State::LiveMode:
      case State::Error:
        return offset;
    }
  }

  return offset;
}

} // namespace stark_bard

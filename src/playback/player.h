#pragma once

#include <cstdint>

#include "hal/instrument_driver.h"
#include "song_buffer.h"

class Player {
public:
  void start(const stark_bard::SongBuffer& song_buf, InstrumentDriver& driver);
  void poll(const stark_bard::SongBuffer& song_buf, InstrumentDriver& driver);
  void stop(InstrumentDriver& driver);

  bool isPlaying() const { return playing_; }

private:
  void advance(const stark_bard::SongBuffer& song_buf,
               InstrumentDriver& driver);

  bool playing_ = false;
  uint32_t index_ = 0;
  uint64_t start_us_ = 0;
  uint64_t next_deadline_us_ = 0;
};

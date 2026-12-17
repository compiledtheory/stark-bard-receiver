#include "player.h"

#include <Arduino.h>
#include <esp_timer.h>

#include "protocol_types.h"

namespace {

const char* airLabel(uint8_t mask) {
  if ((mask & stark_bard::AIR_BIT) == 0) {
    return "OFF";
  }
  return ((mask & stark_bard::OCTAVE_BIT) != 0) ? "HI " : "LOW";
}

void formatHoles(uint8_t mask, char out[12]) {
  // Bit 0 = top hole (H1) ... Bit 5 = bottom hole (H6)
  for (int i = 0; i < 6; ++i) {
    out[i * 2] = (mask & (1u << i)) ? '#' : '.';
    if (i < 5) {
      out[i * 2 + 1] = ' ';
    }
  }
  out[11] = '\0';
}

} // namespace

void Player::start(const stark_bard::SongBuffer& song_buf,
                   InstrumentDriver& driver) {
  if (song_buf.empty()) {
    driver.allOff();
    playing_ = false;
    Serial.println("[Play] Empty song -> allOff()");
    return;
  }

  playing_ = true;
  index_ = 0;
  start_us_ = static_cast<uint64_t>(esp_timer_get_time());
  next_deadline_us_ = start_us_;

  Serial.printf("[Play] Starting %lu notes (H1..H6: #=closed, .=open)\n",
                static_cast<unsigned long>(song_buf.count()));
  advance(song_buf, driver);
}

void Player::poll(const stark_bard::SongBuffer& song_buf,
                  InstrumentDriver& driver) {
  if (!playing_) {
    return;
  }

  const uint64_t now_us = static_cast<uint64_t>(esp_timer_get_time());
  if (now_us >= next_deadline_us_) {
    advance(song_buf, driver);
  }
}

void Player::stop(InstrumentDriver& driver) {
  if (playing_) {
    playing_ = false;
    driver.allOff();
    Serial.println("[Play] Stopped -> allOff()");
  }
}

void Player::advance(const stark_bard::SongBuffer& song_buf,
                     InstrumentDriver& driver) {
  const uint64_t now_us = static_cast<uint64_t>(esp_timer_get_time());

  while (playing_ && now_us >= next_deadline_us_) {
    if (index_ >= song_buf.count()) {
      playing_ = false;
      driver.allOff();
      const uint64_t elapsed_ms = (now_us - start_us_) / 1000ULL;
      Serial.printf("[Play] Finished %lu notes (%lu ms) -> allOff()\n",
                    static_cast<unsigned long>(song_buf.count()),
                    static_cast<unsigned long>(elapsed_ms));
      return;
    }

    const stark_bard::Note note = song_buf.get(index_);
    ++index_;

    if (note.duration_ms == 0) {
      continue;
    }

    next_deadline_us_ += static_cast<uint64_t>(note.duration_ms) * 1000ULL;
    driver.apply(note.mask);

    char holes[12];
    formatHoles(note.mask, holes);
    Serial.printf("[Play %3lu/%lu]  [%s]  air=%s  dur=%4lu ms  (0x%02X)\n",
                  static_cast<unsigned long>(index_),
                  static_cast<unsigned long>(song_buf.count()), holes,
                  airLabel(note.mask),
                  static_cast<unsigned long>(note.duration_ms), note.mask);
  }
}

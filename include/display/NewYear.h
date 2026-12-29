#pragma once

#include <stdint.h>

#include <ctime>

#include "face/Canvas.h"

namespace igortret::display {

// The night of the thirty-first of December: a tree with a garland, a house, snow. While the old
// year lasts its seconds are counted in the sky; then fireworks go up, and their sparks write the
// new one.
struct NewYear {
  uint32_t seed = 0;
  uint16_t year = 0;         // what the sparks write; 0 when the frame does not know the date
  uint32_t countdownMs = 0;  // how much of the old year is left when the picture appears

  void paint(uint32_t elapsedMs, face::Canvas& canvas) const;
};

// The frame greets by itself: during the last minute of the year and the first five of the next.
constexpr int32_t kNewYearBeforeMs = 60 * 1000;
constexpr int32_t kNewYearAfterMs = 5 * 60 * 1000;

// False: it is another time. `untilMs` is how long the old year still lasts, negative in the new
// one; `year` is the new one.
bool isNewYearNear(const std::tm& wall, uint32_t millisecond, int32_t& untilMs, uint16_t& year);

}  // namespace igortret::display

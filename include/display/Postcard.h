#pragma once
#include "face/Canvas.h"

namespace igortret::display {

// These parameters contain no name, mark, school, or other personal data.
struct Postcard {
  enum class Theme : uint8_t { kVictory, kSupport };
  Theme theme = Theme::kVictory;
  uint32_t seed = 0;
  void paint(uint32_t elapsedMs, face::Canvas& canvas) const;
};

}  // namespace igortret::display

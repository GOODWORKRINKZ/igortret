#pragma once

#include <array>
#include <stdint.h>

#include "face/Canvas.h"
#include "face/Pose.h"
#include "face/Wardrobe.h"

namespace igortret::face {

enum class Gesture : uint8_t { kNone, kNod, kShake, kWink, kJump, kPeek, kWander };
bool gestureByName(const char* name, Gesture& gesture);

// The positions are in half-panels; the times are milliseconds on the frame's own clock.
struct Act {
  Mood mood = Mood::kCount;  // No change of mood.
  Gesture gesture = Gesture::kNone;
  bool hasAt = false;
  Point at{};
  bool hasLook = false;
  Point look{};
  float size = 0.0f;  // No change of size.
  int8_t morph = -1;  // 0 for the mask, 1 for the boy, -1 to keep the current appearance.
  bool hasWear = false;
  uint8_t wear = 0;
  uint32_t overMs = 750;
  uint32_t holdMs = 350;
};

struct Score {
  static constexpr size_t kMax = 12;
  std::array<Act, kMax> acts{};
  size_t count = 0;
};

}  // namespace igortret::face

#pragma once

#include <stdint.h>
#include <string.h>

namespace igortret::face {
// The antialias ramps are a pixel wide. This estimate is accurate to 0.18 percent and avoids
// a software square root in the innermost loops on the original ESP32.
inline float inverseRoot(float x) {
  uint32_t bits;
  memcpy(&bits, &x, sizeof(bits));
  bits = 0x5f375a86U - (bits >> 1);
  float guess;
  memcpy(&guess, &bits, sizeof(guess));
  return guess * (1.5f - 0.5f * x * guess * guess);
}
inline float distanceRoot(float square) { return square * inverseRoot(square + 1e-12f); }
}  // namespace igortret::face

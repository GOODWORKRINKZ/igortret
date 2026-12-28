#pragma once

#include <stddef.h>
#include <stdint.h>

#include "EyesProtocol.h"

namespace igortret::eyes {

// Inclusive pixel coordinates, as returned by Espressif's detector.
struct Box {
  int left;
  int top;
  int right;
  int bottom;
  float score;
};

struct Axes {
  bool invertX = false;
  bool invertY = false;
};

class GazeTarget {
 public:
  static constexpr size_t kMaxBoxes = 5;
  static constexpr uint32_t kForgetMs = 650;
  static constexpr float kMinScore = 0.5f;

  // Empty, valid frame: nobody. Invalid frame: silence, not a claim that the room is empty.
  // Only the last anonymous target position is retained, never a frame, landmark or identity.
  EyesReport observe(const Box* boxes, size_t count, int width, int height, uint32_t nowMs, Axes axes = {});

 private:
  EyesReport previous_{};
  uint32_t lastSeenMs_ = 0;
};

// A complete line, including checksum and LF. kNothing has no wire representation.
size_t encode(const EyesReport& observation, char* out, size_t capacity);

}  // namespace igortret::eyes

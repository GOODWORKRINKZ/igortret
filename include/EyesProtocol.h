#pragma once

#include <stddef.h>

namespace igortret {

// What the camera says over the wire, a line at a time: a letter, numbers, and a sum of all the
// bytes before the star in hexadecimal.
//
//   P -0.42 0.10 0.31*22   a person: where from the left to the right and from the top to the
//                          bottom, -1..1, and how much of the view he takes, 0..1
//   N*4E                   nobody
//   H 1*99                 the camera has started, and the version of its firmware
struct EyesReport {
  enum class Kind { kNothing, kPerson, kNobody, kHello };

  Kind kind = Kind::kNothing;
  float x = 0.0f;
  float y = 0.0f;
  float size = 0.0f;
};

// kNothing for a line that is broken or not understood.
EyesReport readEyesLine(const char* line, size_t length);

// Writes a line with its sum into `out`; returns its length, 0 when there is no room.
size_t writeEyesLine(const char* text, char* out, size_t room);

}  // namespace igortret

#pragma once

#include "face/Canvas.h"
#include "face/Pose.h"

namespace igortret::face {

// Everything one frame is drawn from, whoever the face belongs to.
struct Instant {
  Pose pose = poseOf(Mood::kCalm);
  Mood mood = Mood::kCalm;
  Point gaze = {0.0f, 0.0f};  // where the eyes look, -1..1 each way
  Point turn = {0.0f, 0.0f};  // how far the head has turned, -1..1 each way
  Point at = {0.0f, 0.0f};    // where the middle of the face is on the panel, -1..1 each way
  float size = 1.0f;          // 1 is the usual one, 1.3 is close, 0.6 is far away
  float boy = 0.0f;           // 0 is the mask and 1 is the boy; between them is a changing face.
  uint8_t wear = 0;
  float breath = 0.0f;        // -1..1
  float sway = 0.0f;          // of the hair, in pixels at the tips
  float jaw = 0.0f;           // how far the voice opens the mouth, in pixels
  float roundness = 0.0f;     // of the talking mouth, 0..1
  float dream = -1.0f;        // seconds of sleep; negative is awake
  float presence = 1.0f;      // 0 is an empty mirror, 1 is a face that is all here
  float mist = 1.0f;          // in the depth of the mirror, 0..1
  float seconds = 0.0f;       // of the show, for what moves by itself
};

// Whoever can live in the mirror.
class Painter {
 public:
  virtual ~Painter() = default;
  virtual void paint(const Instant& instant, Canvas& canvas) = 0;
};

}  // namespace igortret::face

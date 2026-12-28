#pragma once

#include <array>
#include <stddef.h>
#include <stdint.h>

namespace igortret::face {

// What a face is made of when it moves. Left and right are those of the viewer; lengths are in
// pixels of the panel.
enum Part : uint8_t {
  kBrowHeightLeft,   // above the usual place
  kBrowHeightRight,
  kBrowFrownLeft,    // the end near the nose is lower by this much
  kBrowFrownRight,
  kUpperLidLeft,     // 0 is open, 1 is closed
  kUpperLidRight,
  kLowerLidLeft,     // 0..1: raised by a smile
  kLowerLidRight,
  kPupil,            // 1 is the usual size
  kLookX,            // where the face looks by itself, -1..1
  kLookY,
  kMouthWidth,       // from the middle to a corner
  kMouthSmile,       // the middle is lower than the corners by this much
  kMouthOpen,        // between the lips
  kMouthShift,       // a smirk: the mouth is moved to the side
  kBlush,            // 0..1
  kEars,             // raised by this much
  kHeadTilt,         // the right side is lower by this much
  kPartCount,
};

using Pose = std::array<float, kPartCount>;

enum class Mood : uint8_t {
  kCalm,
  kHappy,
  kLaughing,
  kListening,
  kThinking,
  kSurprised,
  kSad,
  kGrumpy,
  kWinking,
  kTender,
  kSleepy,
  kAsleep,
  kCount,
};

const Pose& poseOf(Mood mood);

// The word used in requests and in the log; nullptr for a mood that does not exist.
const char* moodName(Mood mood);
// False: there is no such mood.
bool moodByName(const char* name, Mood& mood);

}  // namespace igortret::face

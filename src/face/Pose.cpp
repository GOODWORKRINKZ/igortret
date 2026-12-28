#include "face/Pose.h"

#include <string.h>

namespace igortret::face {

namespace {

constexpr size_t kMoodCount = static_cast<size_t>(Mood::kCount);

struct Change {
  Part part;
  float value;
};

struct MoodEntry {
  const char* name;
  std::array<Change, 14> changes;  // The rest of the face is calm; an empty entry changes nothing.
};

constexpr Pose kCalmPose = {
    0.0f, 0.0f,          // brows
    0.0f, 0.0f,          // frown
    0.08f, 0.08f,        // upper lids
    0.0f, 0.0f,          // lower lids
    1.0f,                // pupil
    0.0f, 0.0f,          // look
    8.0f, 2.4f, 0.0f, 0.0f,  // mouth
    0.35f,               // blush
    0.0f,                // ears
    0.0f,                // head
};

constexpr Change kNone{kPupil, 1.0f};

constexpr MoodEntry kMoods[kMoodCount] = {
    {"calm", {{kNone}}},
    {"happy",
     {{{kBrowHeightLeft, 2.2f}, {kBrowHeightRight, 2.2f}, {kLowerLidLeft, 0.34f}, {kLowerLidRight, 0.34f},
       {kUpperLidLeft, 0.02f}, {kUpperLidRight, 0.02f}, {kMouthWidth, 10.5f}, {kMouthSmile, 5.0f},
       {kMouthOpen, 3.6f}, {kBlush, 0.8f}, {kEars, 0.8f}, {kPupil, 1.1f}, kNone, kNone}}},
    {"laughing",
     {{{kBrowHeightLeft, 3.2f}, {kBrowHeightRight, 3.2f}, {kLowerLidLeft, 0.62f}, {kLowerLidRight, 0.62f},
       {kUpperLidLeft, 0.34f}, {kUpperLidRight, 0.34f}, {kMouthWidth, 11.5f}, {kMouthSmile, 5.4f},
       {kMouthOpen, 8.0f}, {kBlush, 1.0f}, {kEars, 1.4f}, {kPupil, 1.1f}, kNone, kNone}}},
    {"listening",
     {{{kBrowHeightLeft, 2.6f}, {kBrowHeightRight, 1.4f}, {kUpperLidLeft, 0.0f}, {kUpperLidRight, 0.0f},
       {kMouthWidth, 6.0f}, {kMouthSmile, 1.8f}, {kEars, 3.2f}, {kPupil, 1.2f}, {kHeadTilt, 2.6f}, kNone,
       kNone, kNone, kNone, kNone}}},
    {"thinking",
     {{{kBrowHeightLeft, 3.0f}, {kBrowHeightRight, -0.8f}, {kBrowFrownRight, 1.6f}, {kUpperLidLeft, 0.1f},
       {kUpperLidRight, 0.26f}, {kLookX, 0.62f}, {kLookY, -0.8f}, {kMouthWidth, 5.0f}, {kMouthSmile, -0.6f},
       {kMouthShift, 3.4f}, {kPupil, 0.92f}, {kHeadTilt, -1.8f}, kNone, kNone}}},
    {"surprised",
     {{{kBrowHeightLeft, 4.6f}, {kBrowHeightRight, 4.6f}, {kUpperLidLeft, 0.0f}, {kUpperLidRight, 0.0f},
       {kMouthWidth, 4.2f}, {kMouthSmile, 0.0f}, {kMouthOpen, 8.6f}, {kPupil, 0.68f}, {kEars, 2.0f}, kNone,
       kNone, kNone, kNone, kNone}}},
    {"sad",
     {{{kBrowHeightLeft, 0.6f}, {kBrowHeightRight, 0.6f}, {kBrowFrownLeft, -2.6f}, {kBrowFrownRight, -2.6f},
       {kUpperLidLeft, 0.26f}, {kUpperLidRight, 0.26f}, {kMouthWidth, 7.0f}, {kMouthSmile, -3.0f},
       {kLookY, 0.4f}, {kBlush, 0.15f}, {kEars, -1.6f}, {kPupil, 1.12f}, kNone, kNone}}},
    {"grumpy",
     {{{kBrowHeightLeft, -1.6f}, {kBrowHeightRight, -1.6f}, {kBrowFrownLeft, 3.0f}, {kBrowFrownRight, 3.0f},
       {kUpperLidLeft, 0.3f}, {kUpperLidRight, 0.3f}, {kLowerLidLeft, 0.16f}, {kLowerLidRight, 0.16f},
       {kMouthWidth, 7.0f}, {kMouthSmile, -2.2f}, {kBlush, 0.55f}, {kPupil, 0.86f}, kNone, kNone}}},
    {"winking",
     {{{kBrowHeightLeft, 2.4f}, {kBrowHeightRight, -1.4f}, {kUpperLidRight, 1.0f}, {kLowerLidRight, 0.3f},
       {kLowerLidLeft, 0.2f}, {kMouthWidth, 9.4f}, {kMouthSmile, 4.0f}, {kMouthShift, 1.6f}, {kBlush, 0.7f},
       {kHeadTilt, 2.2f}, {kEars, 0.6f}, kNone, kNone, kNone}}},
    {"tender",
     {{{kBrowHeightLeft, 1.8f}, {kBrowHeightRight, 1.8f}, {kBrowFrownLeft, -1.4f}, {kBrowFrownRight, -1.4f},
       {kLowerLidLeft, 0.24f}, {kLowerLidRight, 0.24f}, {kUpperLidLeft, 0.12f}, {kUpperLidRight, 0.12f},
       {kMouthWidth, 9.0f}, {kMouthSmile, 4.2f}, {kBlush, 1.0f}, {kPupil, 1.34f}, {kHeadTilt, 1.6f}, kNone}}},
    {"sleepy",
     {{{kBrowHeightLeft, 0.8f}, {kBrowHeightRight, 0.8f}, {kUpperLidLeft, 0.6f}, {kUpperLidRight, 0.6f},
       {kMouthWidth, 6.0f}, {kMouthSmile, 0.8f}, {kLookY, 0.3f}, {kEars, -1.0f}, {kHeadTilt, 1.2f}, kNone,
       kNone, kNone, kNone, kNone}}},
    {"asleep",
     {{{kBrowHeightLeft, 0.2f}, {kBrowHeightRight, 0.2f}, {kUpperLidLeft, 1.0f}, {kUpperLidRight, 1.0f},
       {kMouthWidth, 5.0f}, {kMouthSmile, 1.4f}, {kEars, -1.6f}, {kHeadTilt, 2.6f}, {kBlush, 0.5f}, kNone,
       kNone, kNone, kNone, kNone}}},
};

std::array<Pose, kMoodCount> makePoses() {
  std::array<Pose, kMoodCount> poses;
  for (size_t mood = 0; mood < kMoodCount; ++mood) {
    poses[mood] = kCalmPose;
    for (const Change& change : kMoods[mood].changes) {
      if (change.value != kNone.value || change.part != kNone.part) {
        poses[mood][change.part] = change.value;
      }
    }
  }
  return poses;
}

}  // namespace

const Pose& poseOf(Mood mood) {
  static const std::array<Pose, kMoodCount> kPoses = makePoses();
  const size_t index = static_cast<size_t>(mood);
  return kPoses[index < kMoodCount ? index : 0];
}

const char* moodName(Mood mood) {
  const size_t index = static_cast<size_t>(mood);
  return index < kMoodCount ? kMoods[index].name : nullptr;
}

bool moodByName(const char* name, Mood& mood) {
  for (size_t index = 0; index < kMoodCount; ++index) {
    if (name != nullptr && strcmp(name, kMoods[index].name) == 0) {
      mood = static_cast<Mood>(index);
      return true;
    }
  }
  return false;
}

}  // namespace igortret::face

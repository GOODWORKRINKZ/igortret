#include "face/Face.h"

#include <math.h>
#include <string.h>

#include <algorithm>

namespace igortret::face {
namespace {

constexpr float kPi = 3.14159265f;
constexpr uint32_t kHomeMs = 700;

float fraction(uint32_t passed, uint32_t duration) {
  return passed >= duration ? 1.0f : static_cast<float>(passed) / static_cast<float>(duration);
}

float between(float a, float b, float t) { return a + (b - a) * t; }
float onPanel(float x) { return std::clamp(x, -1.0f, 1.0f); }

}  // namespace

bool gestureByName(const char* name, Gesture& gesture) {
  constexpr const char* names[] = {"nod", "shake", "wink", "jump", "peek", "wander"};
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
    if (name && strcmp(name, names[i]) == 0) {
      gesture = static_cast<Gesture>(i + 1);
      return true;
    }
  }
  return false;
}

void Face::setPortrait(bool boy) {
  boy_ = fromBoy_ = toBoy_ = boy ? 1.0f : 0.0f;
}

void Face::advanceMorph(uint32_t nowMs) {
  if (boy_ == toBoy_) return;
  const float t = fraction(nowMs - morphSinceMs_, morphOverMs_);
  boy_ = t >= 1 ? toBoy_ : between(fromBoy_, toBoy_, t * t * (3 - 2 * t));
}

void Face::dress(const Act& cue, uint32_t startMs) {
  if (cue.hasWear) wear_ = cue.wear;
  if (cue.morph >= 0) {
    advanceMorph(startMs);
    fromBoy_ = boy_;
    toBoy_ = static_cast<float>(cue.morph);
    morphSinceMs_ = startMs;
    morphOverMs_ = cue.overMs;
  }
}

bool Face::needsMorphBuffer() const {
  if (boy_ != toBoy_) return true;
  for (size_t i = actIndex_; i < score_.count; ++i) {
    if (score_.acts[i].morph >= 0) return true;
  }
  return false;
}

void Face::beginCue(const Act& cue, uint32_t startMs) {
  dress(cue, startMs);
  fromAt_ = at_;
  fromSize_ = size_;
  if (cue.hasAt) {
    toAt_ = cue.at;
    pinned_ = true;
  }
  if (cue.size > 0.0f) toSize_ = cue.size;
  cueSinceMs_ = startMs;
  cueOverMs_ = cue.overMs;
  moving_ = true;
  gesture_ = cue.gesture;
  if (cue.hasLook) {
    directedLook_ = true;
    lookSinceMs_ = startMs;
    look_ = cue.look;
  }
  if (cue.mood != Mood::kCount) feel(cue.mood, 0, startMs);
}

void Face::home(uint32_t startMs) {
  score_.count = 0;
  directedLook_ = false;
  nextGlanceMs_ = startMs;
  returning_ = true;
  Act cue;
  cue.mood = Mood::kCalm;
  cue.hasAt = true;
  cue.size = 1.0f;
  cue.overMs = kHomeMs;
  beginCue(cue, startMs);
}

void Face::advance(uint32_t nowMs) {
  // The clock, not the number of drawn frames, decides where the play is after a slow frame.
  while (score_.count) {
    const Act& cue = score_.acts[actIndex_];
    const uint32_t duration = cue.overMs + cue.holdMs;
    if (nowMs - cueSinceMs_ < duration) break;
    const uint32_t nextMs = cueSinceMs_ + duration;
    at_ = toAt_;
    size_ = toSize_;
    if (++actIndex_ == score_.count) home(nextMs);
    else beginCue(score_.acts[actIndex_], nextMs);
  }
  advanceMorph(nowMs);
  if (!moving_) return;
  float t = fraction(nowMs - cueSinceMs_, cueOverMs_);
  if (t >= 1.0f) {
    at_ = toAt_;
    size_ = toSize_;
    moving_ = false;
    gesture_ = Gesture::kNone;
    if (returning_) {
      pinned_ = false;
      returning_ = false;
    }
    return;
  }
  t = t * t * (3.0f - 2.0f * t);
  at_ = {between(fromAt_.x, toAt_.x, t), between(fromAt_.y, toAt_.y, t)};
  size_ = between(fromSize_, toSize_, t);
}

void Face::play(const Score& score, uint32_t nowMs) {
  advance(nowMs);
  if (score.count == 0) {
    home(nowMs);
    return;
  }
  score_ = score;
  actIndex_ = 0;
  directedLook_ = false;
  returning_ = false;
  toAt_ = at_;
  toSize_ = size_;
  beginCue(score_.acts[0], nowMs);
  wake(nowMs);
}

void Face::cancelScore(uint32_t nowMs) {
  if (playing()) play(Score{}, nowMs);
}

void Face::direct(const Act& cue, uint32_t moodForMs, uint32_t nowMs) {
  advance(nowMs);
  if (playing()) {
    score_.count = 0;
    returning_ = false;
    moving_ = false;
    gesture_ = Gesture::kNone;
    directedLook_ = false;
    toAt_ = at_;
    toSize_ = size_;
  }
  if (cue.hasAt || cue.size > 0.0f || cue.gesture != Gesture::kNone) {
    beginCue(cue, nowMs);
  } else {
    dress(cue, nowMs);
    if (cue.hasLook) {
      directedLook_ = true;
      look_ = cue.look;
      lookSinceMs_ = nowMs;
    }
  }
  if (cue.mood != Mood::kCount) feel(cue.mood, moodForMs, nowMs);
  wake(nowMs);
}

void Face::stage(Instant& instant, uint32_t nowMs) const {
  instant.at = at_;
  instant.size = size_;
  instant.boy = boy_;
  instant.wear = wear_;
  if (!pinned_ && !playing() && mood_ != Mood::kAsleep) {
    instant.at.x += 0.042f * sinf(seconds_ * 0.72f);
    instant.at.y += 0.025f * sinf(seconds_ * 0.96f);
  }
  if (gesture_ == Gesture::kNone) return;
  const float t = fraction(nowMs - cueSinceMs_, cueOverMs_);
  const float arch = sinf(t * kPi);
  const float wave = arch * sinf(4.0f * kPi * t);
  switch (gesture_) {
    case Gesture::kNod:
      instant.turn.y = onPanel(instant.turn.y + 0.85f * wave);
      instant.at.y += 0.09f * wave;
      break;
    case Gesture::kShake:
      instant.turn.x = onPanel(instant.turn.x + 0.9f * wave);
      instant.at.x += 0.08f * wave;
      break;
    case Gesture::kWink:
      instant.pose[kUpperLidLeft] = std::max(instant.pose[kUpperLidLeft], std::min(1.0f, 1.45f * arch));
      break;
    case Gesture::kJump:
      instant.at.y -= 0.38f * arch;
      break;
    case Gesture::kPeek:
      instant.at.x += (at_.x > 0.0f ? -0.55f : 0.55f) * arch;
      instant.pose[kHeadTilt] += 2.7f * arch;
      break;
    case Gesture::kWander:
      instant.at.x += 0.56f * arch * sinf(2.0f * kPi * t);
      instant.at.y -= 0.32f * arch * arch;
      break;
    default:
      break;
  }
  instant.at = {onPanel(instant.at.x), onPanel(instant.at.y)};
}

}  // namespace igortret::face

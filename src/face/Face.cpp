#include "face/Face.h"

#include <math.h>

#include <algorithm>

namespace igortret::face {

namespace {

constexpr uint32_t kLongestStepMs = 100;  // After a pause the face goes on, it does not jump.
constexpr float kSubstepSeconds = 0.008f;

constexpr uint32_t kShutMs = 70;
constexpr uint32_t kShutForMs = 40;
constexpr uint32_t kOpenMs = 110;
constexpr uint32_t kBlinkMs = kShutMs + kShutForMs + kOpenMs;

// The eyes jump to a new place and glide after a person who walks.
constexpr float kJumpFrom = 0.22f;
constexpr float kJumpSeconds = 0.035f;
constexpr float kGlideSeconds = 0.11f;
// When the head has turned as well, the eyes need not go that far.
constexpr float kLeftToEyes = 0.86f;

constexpr float kComesInSeconds = 2.0f;
constexpr float kLeavesInSeconds = 2.6f;
constexpr float kMistGathersInSeconds = 1.2f;
constexpr float kMistMeltsInSeconds = 8.0f;

constexpr float kPi = 3.14159265f;

float clampUnit(float value) {
  return std::min(1.0f, std::max(0.0f, value));
}

float clampSide(float value) {
  return std::min(1.0f, std::max(-1.0f, value));
}

float follow(float from, float to, float seconds, float timeConstant) {
  return from + (to - from) * (1.0f - expf(-seconds / timeConstant));
}

float approach(float from, float to, float step) {
  return from < to ? std::min(to, from + step) : std::max(to, from - step);
}

struct Feel {
  float stiffness;
  float damping;
};

// Lids are quick and stop dead, the rest of the face sways a little past its place.
Feel feelOf(size_t part) {
  switch (part) {
    case kUpperLidLeft:
    case kUpperLidRight:
    case kLowerLidLeft:
    case kLowerLidRight:
      return Feel{900.0f, 60.0f};
    case kBlush:
    case kPupil:
      return Feel{40.0f, 12.0f};
    case kHeadTilt:
    case kLookX:
    case kLookY:
      return Feel{90.0f, 14.0f};
    default:
      return Feel{260.0f, 19.0f};
  }
}

}  // namespace

void Face::Spring::pull(float to, float stiffness, float damping, float seconds) {
  speed += ((to - at) * stiffness - speed * damping) * seconds;
  at += speed * seconds;
}

Face::Face(uint32_t seed) : seed_(seed == 0 ? 1 : seed) {
  const Pose& calm = poseOf(Mood::kCalm);
  for (size_t part = 0; part < kPartCount; ++part) {
    parts_[part].at = calm[part];
  }
}

uint32_t Face::random(uint32_t from, uint32_t to) {
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return from + seed_ % (to - from + 1);
}

float Face::randomUnit() {
  return static_cast<float>(random(0, 2000)) / 1000.0f - 1.0f;
}

void Face::feel(Mood mood, uint32_t forMs, uint32_t nowMs) {
  mood_ = mood;
  moodSinceMs_ = nowMs;
  moodForMs_ = forMs;
  wake(nowMs);
}

void Face::see(Point person, uint32_t nowMs) {
  person_ = Point{clampSide(person.x), clampSide(person.y)};
  seenMs_ = nowMs;
  everSeen_ = true;
  openEyes(nowMs);
  if (!sentAway_) {
    reasonMs_ = nowMs;
  }
}

void Face::openEyes(uint32_t nowMs) {
  eyesMs_ = nowMs;
  everHadEyes_ = true;
}

void Face::speak(float loudness, uint32_t nowMs) {
  loudness_ = clampUnit(loudness);
  heardMs_ = nowMs;
  speaking_ = true;
  wake(nowMs);
}

void Face::wake(uint32_t nowMs) {
  reasonMs_ = nowMs;
  sentAway_ = false;
}

void Face::leave(uint32_t nowMs) {
  cancelScore(nowMs);
  sentAway_ = true;
  reasonMs_ = nowMs;
}

bool Face::hasEyes(uint32_t nowMs) const {
  return everHadEyes_ && nowMs - eyesMs_ < kBlindMs;
}

bool Face::seesSomebody(uint32_t nowMs) const {
  return everSeen_ && nowMs - seenMs_ < kLostMs;
}

bool Face::shouldBeHere(uint32_t nowMs) const {
  if (sentAway_) {
    return false;
  }
  return playing() || stays_ || aloneMs(nowMs) < (hasEyes(nowMs) ? kGoneAfterMs : kGoneBlindAfterMs);
}

void Face::chooseGaze(uint32_t nowMs) {
  if (directedLook_) {
    if (score_.count != 0 || nowMs - lookSinceMs_ < kLostMs) {
      target_ = look_;
      return;
    }
    directedLook_ = false;
    nextGlanceMs_ = nowMs;
  }
  if (mood_ == Mood::kAsleep) {
    target_ = Point{0.0f, 0.3f};
    return;
  }
  if (seesSomebody(nowMs)) {
    target_ = person_;
    nextGlanceMs_ = nowMs + random(600, 1400);
    return;
  }
  if (static_cast<int32_t>(nowMs - nextGlanceMs_) < 0) {
    return;
  }
  // Nobody is here: now and then a look aside, more often straight ahead.
  const bool ahead = random(0, 9) < 5;
  target_ = ahead ? Point{0.08f * randomUnit(), 0.08f * randomUnit()}
                  : Point{0.85f * randomUnit(), 0.45f * randomUnit()};
  nextGlanceMs_ = nowMs + (ahead ? random(1600, 4200) : random(700, 1900));
}

void Face::blink(uint32_t nowMs) {
  if (static_cast<int32_t>(nowMs - blinkMs_ - kBlinkMs) < 0) {
    return;
  }
  blinkTwice_ = !blinkTwice_ && random(0, 99) < 16;
  blinkMs_ = nowMs + (blinkTwice_ ? 60 : random(1900, 5600));
}

// 0 is open, 1 is shut.
float Face::shutLids(uint32_t nowMs) const {
  const int32_t passed = static_cast<int32_t>(nowMs - blinkMs_);
  if (passed < 0 || passed >= static_cast<int32_t>(kBlinkMs)) {
    return 0.0f;
  }
  if (passed < static_cast<int32_t>(kShutMs)) {
    return static_cast<float>(passed) / kShutMs;
  }
  if (passed < static_cast<int32_t>(kShutMs + kShutForMs)) {
    return 1.0f;
  }
  return 1.0f - static_cast<float>(passed - static_cast<int32_t>(kShutMs + kShutForMs)) / kOpenMs;
}

void Face::move(float seconds, uint32_t nowMs) {
  const Pose& pose = poseOf(mood_);
  for (size_t part = 0; part < kPartCount; ++part) {
    const Feel feel = feelOf(part);
    parts_[part].pull(pose[part], feel.stiffness, feel.damping, seconds);
  }

  const float away = std::max(fabsf(target_.x - gaze_.x), fabsf(target_.y - gaze_.y));
  const float pace = away > kJumpFrom ? kJumpSeconds : kGlideSeconds;
  gaze_.x = follow(gaze_.x, target_.x, seconds, pace);
  gaze_.y = follow(gaze_.y, target_.y, seconds, pace);
  turnX_.pull(target_.x, 46.0f, 11.0f, seconds);
  turnY_.pull(target_.y, 46.0f, 11.0f, seconds);
  // Hair stays behind the head and then catches up with it.
  sway_.pull(-turnX_.speed * 0.54f, 120.0f, 7.0f, seconds);

  if (speaking_ && nowMs - heardMs_ >= kSilentMs) {
    speaking_ = false;
  }
  const float opens = speaking_ && loudness_ >= 0.04f ? 1.2f + 8.6f * loudness_ : 0.0f;
  jaw_ = follow(jaw_, opens, seconds, 0.032f);
  const float vowel = speaking_ ? 0.5f + 0.5f * sinf(seconds_ * 9.1f + 1.7f * sinf(seconds_ * 3.3f)) : 0.0f;
  roundness_ = follow(roundness_, vowel, seconds, 0.07f);

  const bool here = shouldBeHere(nowMs);
  presence_ = approach(presence_, here && mist_ > 0.5f ? 1.0f : 0.0f, seconds / (here ? kComesInSeconds : kLeavesInSeconds));
  const bool misty = here || aloneMs(nowMs) < kGoneAfterMs + kDarkAfterMs;
  mist_ = approach(mist_, misty ? 1.0f : 0.0f, seconds / (misty ? kMistGathersInSeconds : kMistMeltsInSeconds));

  dreamSeconds_ = mood_ == Mood::kAsleep ? std::max(0.0f, dreamSeconds_) + seconds : -1.0f;
  seconds_ += seconds;
}

Instant Face::live(uint32_t nowMs) {
  if (!started_) {
    started_ = true;
    lastMs_ = nowMs;
    reasonMs_ = nowMs;
    blinkMs_ = nowMs + random(2600, 4200);
    nextGlanceMs_ = nowMs + random(2600, 4200);
  }
  const uint32_t step = std::min(kLongestStepMs, nowMs - lastMs_);
  lastMs_ = nowMs;
  advance(nowMs);
  if (moodForMs_ != 0 && nowMs - moodSinceMs_ >= moodForMs_) {
    mood_ = Mood::kCalm;
    moodForMs_ = 0;
  }
  chooseGaze(nowMs);
  blink(nowMs);
  for (float left = static_cast<float>(step) / 1000.0f; left > 0.0f; left -= kSubstepSeconds) {
    move(std::min(left, kSubstepSeconds), nowMs);
  }

  const float period = mood_ == Mood::kAsleep ? 5.2f : 3.9f;
  Instant instant;
  instant.mood = mood_;
  for (size_t part = 0; part < kPartCount; ++part) {
    instant.pose[part] = parts_[part].at;
  }
  // The eyes open when the rest of the face is already here.
  const float dazed = 1.0f - clampUnit((presence_ - 0.72f) / 0.24f);
  const float shut = std::max(shutLids(nowMs), dazed);
  for (const Part lid : {kUpperLidLeft, kUpperLidRight}) {
    instant.pose[lid] = std::min(1.0f, std::max(instant.pose[lid], shut));
  }
  instant.gaze = Point{gaze_.x * kLeftToEyes, gaze_.y * kLeftToEyes};
  instant.turn = Point{turnX_.at, turnY_.at};
  instant.breath = sinf(fmodf(seconds_, period) / period * 2.0f * kPi);
  instant.sway = sway_.at + 0.35f * instant.breath;
  instant.jaw = jaw_;
  instant.roundness = roundness_;
  instant.dream = dreamSeconds_;
  instant.presence = presence_;
  instant.mist = mist_;
  instant.seconds = seconds_;
  stage(instant, nowMs);
  return instant;
}

}  // namespace igortret::face

#pragma once

#include <stdint.h>

#include "face/Act.h"
#include "face/Instant.h"
#include "face/Pose.h"

namespace igortret::face {

// The face lives by itself: it blinks, breathes, looks around, follows whoever is in front of it,
// leaves when nobody is there and comes back when somebody does. From outside it is told where the
// person is, what to feel and how loud the voice is. Who it looks like is up to a Painter.
class Face {
 public:
  // Nobody has been seen for this long, and the face stops looking where he was.
  static constexpr uint32_t kLostMs = 1800;
  // With eyes the face goes away when it is alone, and later the mirror is only a mirror.
  static constexpr uint32_t kGoneAfterMs = 40UL * 1000UL;
  // Without eyes it waits longer: whoever stands there silently is not known about.
  static constexpr uint32_t kGoneBlindAfterMs = 10UL * 60UL * 1000UL;
  static constexpr uint32_t kDarkAfterMs = 3UL * 60UL * 1000UL;  // after it has gone
  // The voice is over when its loudness has not come for this long.
  static constexpr uint32_t kSilentMs = 260;

  explicit Face(uint32_t seed = 1);

  // A mood lasts for `forMs`, then the face is calm again; 0 is until the next one.
  void feel(Mood mood, uint32_t forMs, uint32_t nowMs);
  // Where the person is, as seen from the mirror: -1..1 from left to right and from top to bottom.
  void see(Point person, uint32_t nowMs);
  // The camera has reported, whether it sees anybody or not.
  void openEyes(uint32_t nowMs);
  // How loud the voice sounds now, 0..1.
  void speak(float loudness, uint32_t nowMs);
  // Somebody has spoken to the mirror or sent a request: there is a reason to be here.
  void wake(uint32_t nowMs);
  // Never leaves by itself.
  void stay(bool always) { stays_ = always; }
  // Leaves at once and comes back when it is woken up.
  void leave(uint32_t nowMs);

  // A direct cue lasts until changed. A score is played once and returns to the middle.
  void direct(const Act& cue, uint32_t moodForMs, uint32_t nowMs);
  void play(const Score& score, uint32_t nowMs);
  void cancelScore(uint32_t nowMs);
  void setPortrait(bool boy);
  bool targetBoy() const { return toBoy_ == 1.0f; }
  uint8_t wearing() const { return wear_; }
  bool needsMorphBuffer() const;
  void advanceHidden(uint32_t nowMs) { advance(nowMs); }
  void appear(uint32_t nowMs) { wake(nowMs); presence_ = mist_ = 1.0f; }
  bool playing() const { return score_.count != 0 || returning_; }

  Mood mood() const { return mood_; }
  bool stays() const { return stays_; }
  bool hasEyes(uint32_t nowMs) const;
  bool seesSomebody(uint32_t nowMs) const;
  bool isSpeaking() const { return speaking_; }
  // The mirror is empty and dark: there is nothing to draw.
  bool isGone() const { return presence_ <= 0.0f && mist_ <= 0.0f; }

  // Goes on to `nowMs` and tells what the face is like at this moment.
  Instant live(uint32_t nowMs);

 private:
  // The camera is taken for gone when it is silent for this long.
  static constexpr uint32_t kBlindMs = 10UL * 1000UL;

  struct Spring {
    float at = 0.0f;
    float speed = 0.0f;
    void pull(float to, float stiffness, float damping, float seconds);
  };

  uint32_t random(uint32_t from, uint32_t to);
  float randomUnit();  // -1..1

  uint32_t aloneMs(uint32_t nowMs) const { return nowMs - reasonMs_; }
  bool shouldBeHere(uint32_t nowMs) const;
  void chooseGaze(uint32_t nowMs);
  void blink(uint32_t nowMs);
  float shutLids(uint32_t nowMs) const;
  void move(float seconds, uint32_t nowMs);

  void beginCue(const Act& cue, uint32_t startMs);
  void home(uint32_t startMs);
  void dress(const Act& cue, uint32_t startMs);
  void advanceMorph(uint32_t nowMs);
  void advance(uint32_t nowMs);
  void stage(Instant& instant, uint32_t nowMs) const;

  float boy_ = 0, fromBoy_ = 0, toBoy_ = 0;
  uint32_t morphSinceMs_ = 0, morphOverMs_ = 750;
  uint8_t wear_ = 0;
  Score score_;
  size_t actIndex_ = 0;
  bool returning_ = false;
  bool pinned_ = false;
  bool moving_ = false;
  uint32_t cueSinceMs_ = 0;
  uint32_t cueOverMs_ = 750;
  Point at_{}, fromAt_{}, toAt_{};
  float size_ = 1.0f, fromSize_ = 1.0f, toSize_ = 1.0f;
  Gesture gesture_ = Gesture::kNone;
  bool directedLook_ = false;
  Point look_{};
  uint32_t lookSinceMs_ = 0;

  uint32_t seed_;
  uint32_t lastMs_ = 0;
  bool started_ = false;
  float seconds_ = 0.0f;

  Mood mood_ = Mood::kCalm;
  uint32_t moodSinceMs_ = 0;
  uint32_t moodForMs_ = 0;

  Point person_ = {0.0f, 0.0f};
  uint32_t seenMs_ = 0;
  bool everSeen_ = false;
  uint32_t eyesMs_ = 0;
  bool everHadEyes_ = false;

  uint32_t reasonMs_ = 0;  // the last reason to be here
  bool sentAway_ = false;
  bool stays_ = false;
  float presence_ = 0.0f;
  float mist_ = 0.0f;

  Point target_ = {0.0f, 0.0f};
  uint32_t nextGlanceMs_ = 0;

  uint32_t blinkMs_ = 0;  // when the lids begin to close
  bool blinkTwice_ = false;

  float loudness_ = 0.0f;
  uint32_t heardMs_ = 0;
  bool speaking_ = false;

  std::array<Spring, kPartCount> parts_;
  Point gaze_ = {0.0f, 0.0f};
  Spring turnX_;
  Spring turnY_;
  Spring sway_;
  float jaw_ = 0.0f;
  float roundness_ = 0.0f;
  float dreamSeconds_ = -1.0f;
};

}  // namespace igortret::face

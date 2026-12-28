#include <math.h>
#include <unity.h>

#include "face/Face.h"

using namespace igortret::face;

namespace {

constexpr uint32_t kFrameMs = 20;

// Shows the face from one moment to another and gives the last frame.
Instant show(Face& face, uint32_t& now, uint32_t forMs) {
  Instant instant;
  for (uint32_t passed = 0; passed < forMs; passed += kFrameMs) {
    now += kFrameMs;
    instant = face.live(now);
  }
  return instant;
}

void test_moods_are_called_by_name() {
  for (int index = 0; index < static_cast<int>(Mood::kCount); ++index) {
    Mood found = Mood::kCount;
    TEST_ASSERT_TRUE(moodByName(moodName(static_cast<Mood>(index)), found));
    TEST_ASSERT_EQUAL_INT(index, static_cast<int>(found));
  }
  Mood found = Mood::kCount;
  TEST_ASSERT_FALSE(moodByName("furious", found));
  TEST_ASSERT_FALSE(moodByName(nullptr, found));
  TEST_ASSERT_NULL(moodName(Mood::kCount));
}

void test_it_comes_out_of_the_mist_with_closed_eyes() {
  Face face;
  uint32_t now = 1000;
  Instant instant = show(face, now, 400);
  TEST_ASSERT_TRUE(instant.mist > 0.2f);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, instant.presence);
  instant = show(face, now, 1400);
  TEST_ASSERT_TRUE(instant.presence > 0.2f && instant.presence < 0.72f);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, instant.pose[kUpperLidLeft]);
  instant = show(face, now, 1700);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, instant.presence);
  TEST_ASSERT_TRUE(instant.pose[kUpperLidLeft] < 0.3f);
}

void test_with_eyes_it_leaves_when_nobody_is_there() {
  Face face;
  uint32_t now = 0;
  face.see({0.0f, 0.0f}, now);
  show(face, now, 5000);
  Instant instant;
  for (uint32_t passed = 0; passed < Face::kGoneAfterMs + 3000; passed += 1000) {
    face.openEyes(now);
    instant = show(face, now, 1000);
  }
  TEST_ASSERT_EQUAL_FLOAT(0.0f, instant.presence);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, instant.mist);
  TEST_ASSERT_FALSE(face.isGone());
  for (uint32_t passed = 0; passed < Face::kDarkAfterMs + 9000; passed += 1000) {
    face.openEyes(now);
    show(face, now, 1000);
  }
  TEST_ASSERT_TRUE(face.isGone());

  face.see({0.3f, 0.0f}, now);
  instant = show(face, now, 4500);
  TEST_ASSERT_FALSE(face.isGone());
}

void test_without_eyes_it_waits_longer() {
  Face face;
  uint32_t now = 0;
  Instant instant = show(face, now, Face::kGoneBlindAfterMs - 1000);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, instant.presence);
  instant = show(face, now, 5000);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, instant.presence);
}

void test_it_stays_when_it_is_told_to() {
  Face face;
  face.stay(true);
  uint32_t now = 0;
  const Instant instant = show(face, now, Face::kGoneBlindAfterMs + 60000);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, instant.presence);
}

void test_sent_away_it_comes_only_when_it_is_called() {
  Face face;
  uint32_t now = 0;
  show(face, now, 5000);
  face.leave(now);
  Instant instant;
  for (int i = 0; i < 40; ++i) {
    face.see({0.0f, 0.0f}, now);  // Somebody walks about, but he has sent it away.
    instant = show(face, now, 100);
  }
  TEST_ASSERT_EQUAL_FLOAT(0.0f, instant.presence);
  face.wake(now);
  instant = show(face, now, 4000);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, instant.presence);
}

void test_eyes_go_first_and_the_head_follows() {
  Face face;
  uint32_t now = 0;
  show(face, now, 5000);
  Instant instant;
  for (int i = 0; i < 6; ++i) {
    face.see({-0.9f, 0.0f}, now);
    instant = show(face, now, 20);
  }
  TEST_ASSERT_TRUE(instant.gaze.x < -0.6f);
  TEST_ASSERT_TRUE(instant.turn.x > instant.gaze.x);
  for (int i = 0; i < 60; ++i) {
    face.see({-0.9f, 0.0f}, now);
    instant = show(face, now, 20);
  }
  TEST_ASSERT_FLOAT_WITHIN(0.08f, -0.9f, instant.turn.x);
}

void test_it_does_not_look_for_ever_where_somebody_was() {
  Face face;
  uint32_t now = 0;
  face.see({1.0f, 0.0f}, now);
  show(face, now, 1500);
  float least = 1.0f;
  for (int i = 0; i < 40; ++i) {
    least = fminf(least, show(face, now, 500).gaze.x);
  }
  TEST_ASSERT_TRUE(least < 0.3f);
  TEST_ASSERT_FALSE(face.seesSomebody(now));
}

void test_the_mouth_goes_with_the_voice() {
  Face face;
  uint32_t now = 0;
  show(face, now, 5000);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, face.live(now).jaw);
  face.speak(0.8f, now);
  TEST_ASSERT_TRUE(show(face, now, 120).jaw > 4.0f);
  TEST_ASSERT_TRUE(face.isSpeaking());
  face.speak(0.0f, now);
  TEST_ASSERT_TRUE(show(face, now, 160).jaw < 0.5f);
  face.speak(0.8f, now);
  show(face, now, Face::kSilentMs + 300);
  TEST_ASSERT_FALSE(face.isSpeaking());
  TEST_ASSERT_TRUE(face.live(now).jaw < 0.2f);
}

void test_a_mood_passes_in_its_time() {
  Face face;
  uint32_t now = 0;
  show(face, now, 1000);
  face.feel(Mood::kLaughing, 2000, now);
  TEST_ASSERT_TRUE(show(face, now, 1000).pose[kMouthOpen] > 6.0f);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Mood::kLaughing), static_cast<int>(face.mood()));
  show(face, now, 2500);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Mood::kCalm), static_cast<int>(face.mood()));

  face.feel(Mood::kGrumpy, 0, now);
  show(face, now, 60000);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Mood::kGrumpy), static_cast<int>(face.mood()));
}

void test_it_blinks_and_the_lids_never_go_too_far() {
  Face face;
  uint32_t now = 0;
  show(face, now, 4000);
  int blinks = 0;
  bool shut = false;
  for (int i = 0; i < 3000; ++i) {
    const Instant instant = show(face, now, 20);
    const float lid = instant.pose[kUpperLidLeft];
    TEST_ASSERT_TRUE(lid >= -0.2f && lid <= 1.0f);
    blinks += lid > 0.95f && !shut ? 1 : 0;
    shut = lid > 0.95f;
  }
  TEST_ASSERT_TRUE(blinks >= 10 && blinks <= 40);
}

void test_the_clock_of_the_chip_may_wrap_around() {
  Face face;
  uint32_t now = 0xFFFFFFFFUL - 6000UL;
  show(face, now, 5000);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, face.live(now).presence);
  face.feel(Mood::kHappy, 3000, now);
  Instant instant;
  for (int i = 0; i < 100; ++i) {
    face.see({0.5f, 0.0f}, now);
    instant = show(face, now, 40);
  }
  TEST_ASSERT_EQUAL_FLOAT(1.0f, instant.presence);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Mood::kCalm), static_cast<int>(face.mood()));
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 0.5f, instant.turn.x);
}

void test_a_cue_moves_in_panel_space_and_stays_where_it_was_put() {
  Face face;
  Act cue;
  cue.hasAt = true;
  cue.at = {-0.8f, 0.48f};
  cue.size = 0.6f;
  cue.overMs = 1000;
  uint32_t now = 0;
  face.live(now);
  face.direct(cue, 0, now);
  Instant instant = show(face, now, 500);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -0.4f, instant.at.x);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.8f, instant.size);
  instant = show(face, now, 5000);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.8f, instant.at.x);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.48f, instant.at.y);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.6f, instant.size);
  TEST_ASSERT_FALSE(face.playing());
}

void test_the_clock_drives_the_score_and_returns_the_face_home_even_after_a_pause() {
  Face face;
  Score score;
  score.count = 2;
  Act& first = score.acts[0];
  first.mood = Mood::kHappy;
  first.hasAt = true;
  first.at = {0.7f, -0.6f};
  first.size = 0.5f;
  first.overMs = 600;
  first.holdMs = 800;
  Act& next = score.acts[1];
  next.mood = Mood::kWinking;
  next.hasAt = true;
  next.at = {-0.7f, 0.6f};
  next.overMs = 600;
  next.holdMs = 300;
  const uint32_t start = UINT32_MAX - 800;
  face.live(start);
  face.play(score, start);
  TEST_ASSERT_TRUE(face.playing());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.7f, face.live(start + 1000).at.x);
  const Instant middle = face.live(start + 1700);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, middle.at.x);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, middle.size);
  TEST_ASSERT_TRUE(middle.mood == Mood::kWinking);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.7f, face.live(start + 2200).at.x);
  const Instant home = face.live(start + 4100);
  TEST_ASSERT_TRUE(home.mood == Mood::kCalm);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, home.at.x);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, home.size);
  TEST_ASSERT_FALSE(face.playing());
}

void test_a_performed_look_is_not_a_camera_and_speech_does_not_interrupt_it() {
  Face face;
  uint32_t now = 1000;
  face.live(now);
  Score score;
  score.count = 1;
  score.acts[0].hasLook = true;
  score.acts[0].look = {0.85f, -0.7f};
  score.acts[0].holdMs = 6500;
  face.play(score, now);
  show(face, now, 3200);
  TEST_ASSERT_FALSE(face.hasEyes(now));
  face.see({-0.7f, 0.5f}, now);
  face.speak(0.9f, now);
  const Instant instant = show(face, now, 100);
  TEST_ASSERT_TRUE(instant.turn.x > 0.7f && instant.turn.y < -0.5f);
  TEST_ASSERT_TRUE(face.playing() && instant.jaw > 4.0f);
}

void test_each_gesture_changes_the_pose_and_leaves_no_offset_afterwards() {
  for (Gesture gesture : {Gesture::kNod, Gesture::kShake, Gesture::kWink, Gesture::kJump, Gesture::kPeek, Gesture::kWander}) {
    Face face(23);
    uint32_t now = 0;
    show(face, now, 6000);
    Act cue;
    cue.hasAt = true;
    cue.hasLook = true;
    cue.gesture = gesture;
    cue.overMs = 1200;
    face.direct(cue, 0, now);
    float extent = 0.0f;
    for (int i = 0; i < 59; ++i) {
      const Instant instant = show(face, now, 20);
      switch (gesture) {
        case Gesture::kNod: extent = fmaxf(extent, fabsf(instant.turn.y)); break;
        case Gesture::kShake: extent = fmaxf(extent, fabsf(instant.turn.x)); break;
        case Gesture::kWink: extent = fmaxf(extent, instant.pose[kUpperLidLeft] - instant.pose[kUpperLidRight]); break;
        case Gesture::kJump: extent = fmaxf(extent, -instant.at.y); break;
        case Gesture::kPeek:
        case Gesture::kWander: extent = fmaxf(extent, fabsf(instant.at.x)); break;
        default: break;
      }
    }
    TEST_ASSERT_TRUE(extent > 0.3f);
    const Instant end = show(face, now, 100);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, end.at.x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, end.at.y);
  }
}

void test_an_empty_score_cancels_and_a_direct_cue_can_interrupt_the_return() {
  Face face;
  uint32_t now = 0;
  face.live(now);
  Score score;
  score.count = 2;
  score.acts[0].hasAt = true;
  score.acts[0].at = {0.8f, 0.2f};
  score.acts[1].mood = Mood::kGrumpy;
  face.play(score, now);
  show(face, now, 750);
  face.play(Score{}, now);
  show(face, now, 200);
  Act cue;
  cue.hasAt = true;
  cue.at = {-0.75f, -0.25f};
  face.direct(cue, 0, now);
  TEST_ASSERT_FALSE(face.playing());
  const Instant instant = show(face, now, 4200);
  TEST_ASSERT_TRUE(instant.mood == Mood::kCalm);
  TEST_ASSERT_EQUAL_FLOAT(-0.75f, instant.at.x);
}

void test_a_morph_can_reverse_halfway_and_wearing_something_never_changes_the_boot_portrait() {
  Face face;
  const uint32_t start = 0xFFFFFF00U;
  face.live(start);
  Act first;
  first.morph = 1;
  first.overMs = 1000;
  first.hasWear = true;
  first.wear = kHat | kGlasses;
  face.direct(first, 0, start);
  TEST_ASSERT_TRUE(face.needsMorphBuffer());
  const Instant middle = face.live(start + 500);
  TEST_ASSERT_EQUAL_FLOAT(0.5f, middle.boy);
  TEST_ASSERT_EQUAL_UINT8(kHat | kGlasses, middle.wear);
  Act other;
  other.morph = 0;
  other.overMs = 1000;
  face.direct(other, 0, start + 500);
  TEST_ASSERT_EQUAL_FLOAT(0.5f, face.live(start + 500).boy);
  TEST_ASSERT_EQUAL_FLOAT(0.25f, face.live(start + 1000).boy);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, face.live(start + 1500).boy);
  TEST_ASSERT_FALSE(face.needsMorphBuffer());
  TEST_ASSERT_EQUAL_UINT8(kHat | kGlasses, face.wearing());
  other = Act{};
  other.hasWear = true;
  face.direct(other, 0, start + 2000);
  TEST_ASSERT_EQUAL_UINT8(0, face.live(start + 2000).wear);
}

void test_the_score_keeps_the_last_outfit_after_the_face_has_come_home() {
  Face face;
  Score score;
  score.count = 2;
  score.acts[1].morph = 1;
  score.acts[1].hasWear = true;
  score.acts[1].wear = kCrown | kBowtie;
  face.live(100);
  face.play(score, 100);
  TEST_ASSERT_TRUE(face.needsMorphBuffer());
  TEST_ASSERT_EQUAL_FLOAT(0.0f, face.live(500).boy);
  const Instant home = face.live(5500);
  TEST_ASSERT_FALSE(face.playing());
  TEST_ASSERT_EQUAL_FLOAT(1.0f, home.boy);
  TEST_ASSERT_EQUAL_UINT8(kCrown | kBowtie, home.wear);
  TEST_ASSERT_FALSE(face.needsMorphBuffer());
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_moods_are_called_by_name);
  RUN_TEST(test_it_comes_out_of_the_mist_with_closed_eyes);
  RUN_TEST(test_with_eyes_it_leaves_when_nobody_is_there);
  RUN_TEST(test_without_eyes_it_waits_longer);
  RUN_TEST(test_it_stays_when_it_is_told_to);
  RUN_TEST(test_sent_away_it_comes_only_when_it_is_called);
  RUN_TEST(test_eyes_go_first_and_the_head_follows);
  RUN_TEST(test_it_does_not_look_for_ever_where_somebody_was);
  RUN_TEST(test_the_mouth_goes_with_the_voice);
  RUN_TEST(test_a_mood_passes_in_its_time);
  RUN_TEST(test_it_blinks_and_the_lids_never_go_too_far);
  RUN_TEST(test_the_clock_of_the_chip_may_wrap_around);
  RUN_TEST(test_a_cue_moves_in_panel_space_and_stays_where_it_was_put);
  RUN_TEST(test_the_clock_drives_the_score_and_returns_the_face_home_even_after_a_pause);
  RUN_TEST(test_a_performed_look_is_not_a_camera_and_speech_does_not_interrupt_it);
  RUN_TEST(test_each_gesture_changes_the_pose_and_leaves_no_offset_afterwards);
  RUN_TEST(test_an_empty_score_cancels_and_a_direct_cue_can_interrupt_the_return);
  RUN_TEST(test_a_morph_can_reverse_halfway_and_wearing_something_never_changes_the_boot_portrait);
  RUN_TEST(test_the_score_keeps_the_last_outfit_after_the_face_has_come_home);
  return UNITY_END();
}

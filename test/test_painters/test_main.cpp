#include <unity.h>

#include "face/BoyPainter.h"
#include "face/MaskPainter.h"
#include "face/Portrait.h"

using namespace igortret::face;

namespace {

MaskPainter mask;
BoyPainter boy;
Canvas canvas;

struct Iris {
  int pixels = 0;
  float x = 0.0f;
};

// The eyes of both faces are blue, and nothing else on them is.
Iris findIrises(Painter& painter, const Instant& instant) {
  painter.paint(instant, canvas);
  Iris iris;
  for (int y = 0; y < Canvas::kSize; ++y) {
    for (int x = 0; x < Canvas::kSize; ++x) {
      const Color color = canvas.at(x, y);
      if (color.b > 110 && color.b > color.r * 2 && color.b > color.g + 40) {
        ++iris.pixels;
        iris.x += static_cast<float>(x);
      }
    }
  }
  iris.x = iris.pixels == 0 ? 0.0f : iris.x / static_cast<float>(iris.pixels);
  return iris;
}

uint32_t lightOf(const Canvas& picture) {
  uint32_t light = 0;
  for (int y = 0; y < Canvas::kSize; ++y) {
    for (int x = 0; x < Canvas::kSize; ++x) {
      const Color color = picture.at(x, y);
      light += color.r + color.g + color.b;
    }
  }
  return light;
}

void test_an_empty_mirror_is_dark() {
  Instant nobody;
  nobody.presence = 0.0f;
  nobody.mist = 0.0f;
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    painter->paint(nobody, canvas);
    TEST_ASSERT_EQUAL_UINT32(0, lightOf(canvas));
  }
}

void test_mist_is_faint_and_keeps_away_from_the_frame() {
  Instant misty;
  misty.presence = 0.0f;
  misty.seconds = 12.0f;
  mask.paint(misty, canvas);
  const uint32_t light = lightOf(canvas);
  TEST_ASSERT_TRUE(light > 2000);
  TEST_ASSERT_TRUE(light < 3UL * 255UL * 64UL * 64UL / 12UL);
  for (int i = 0; i < Canvas::kSize; ++i) {
    TEST_ASSERT_EQUAL_UINT8(0, canvas.at(0, i).b);
    TEST_ASSERT_EQUAL_UINT8(0, canvas.at(Canvas::kSize - 1, i).b);
  }
}

void test_the_mask_leaves_the_dark_around_it() {
  Instant instant;
  instant.mist = 0.0f;
  mask.paint(instant, canvas);
  TEST_ASSERT_TRUE(canvas.at(32, 20).g > 120);
  for (const int corner : {0, 5}) {
    TEST_ASSERT_EQUAL_UINT8(0, canvas.at(corner, corner).g);
    TEST_ASSERT_EQUAL_UINT8(0, canvas.at(Canvas::kSize - 1 - corner, Canvas::kSize - 1 - corner).g);
  }
}

void test_the_eyes_look_where_they_are_told() {
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    Instant instant;
    const Iris ahead = findIrises(*painter, instant);
    TEST_ASSERT_TRUE(ahead.pixels > 10);
    instant.gaze = {-0.9f, 0.0f};
    const Iris left = findIrises(*painter, instant);
    instant.gaze = {0.9f, 0.0f};
    const Iris right = findIrises(*painter, instant);
    TEST_ASSERT_TRUE(left.x < ahead.x - 0.8f);
    TEST_ASSERT_TRUE(right.x > ahead.x + 0.8f);
  }
}

void test_the_mask_turns_as_a_whole() {
  Instant instant;
  instant.mist = 0.0f;
  float middles[3];
  for (int i = 0; i < 3; ++i) {
    instant.turn = {static_cast<float>(i - 1), 0.0f};
    mask.paint(instant, canvas);
    // The tip of the nose is the brightest thing in its row.
    int brightest = 0;
    for (int x = 1; x < Canvas::kSize; ++x) {
      if (canvas.at(x, 37).g > canvas.at(brightest, 37).g) {
        brightest = x;
      }
    }
    middles[i] = static_cast<float>(brightest);
  }
  TEST_ASSERT_TRUE(middles[0] < middles[1] - 2.0f);
  TEST_ASSERT_TRUE(middles[2] > middles[1] + 2.0f);
}

void test_shut_eyes_are_not_seen() {
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    Instant instant;
    instant.pose = poseOf(Mood::kAsleep);
    TEST_ASSERT_EQUAL_INT(0, findIrises(*painter, instant).pixels);
  }
}

void test_an_open_mouth_is_dark_inside() {
  Instant instant;
  constexpr int kLowerLip = 45;
  mask.paint(instant, canvas);
  TEST_ASSERT_TRUE(canvas.at(31, kLowerLip).g > 120);
  instant.jaw = 9.0f;
  mask.paint(instant, canvas);
  TEST_ASSERT_TRUE(canvas.at(31, kLowerLip).g > 60);  // teeth
  for (int row = kLowerLip + 1; row < kLowerLip + 4; ++row) {
    TEST_ASSERT_TRUE(canvas.at(31, row).g < 30);
  }
}

void test_every_mood_of_everybody_can_be_drawn() {
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    for (int mood = 0; mood < static_cast<int>(Mood::kCount); ++mood) {
      for (const float side : {-1.0f, 0.0f, 1.0f}) {
        Instant instant;
        instant.mood = static_cast<Mood>(mood);
        instant.pose = poseOf(instant.mood);
        instant.turn = {side, side};
        instant.jaw = 12.0f;
        instant.roundness = 1.0f;
        instant.dream = 1.0f;
        painter->paint(instant, canvas);
        TEST_ASSERT_TRUE(lightOf(canvas) > 50000);
      }
    }
  }
}

void test_placing_either_face_moves_the_eyes_by_the_requested_number_of_pixels() {
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    Instant instant;
    const Iris centered = findIrises(*painter, instant);
    instant.at = {0.25f, -0.125f};
    const Iris aside = findIrises(*painter, instant);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, centered.x + 8.0f, aside.x);
  }
}

void test_both_faces_change_size_without_a_second_framebuffer() {
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    Instant instant;
    instant.mist = 0.0f;
    painter->paint(instant, canvas);
    const uint32_t full = lightOf(canvas);
    instant.size = 0.5f;
    painter->paint(instant, canvas);
    TEST_ASSERT_TRUE(lightOf(canvas) > full / 5 && lightOf(canvas) < full / 3);
    instant.size = 1.6f;
    painter->paint(instant, canvas);
    TEST_ASSERT_TRUE(lightOf(canvas) > full);
  }
}

void test_a_morph_moves_a_single_eye_through_the_middle_rather_than_dissolving_two_eyes() {
  struct Marker : Painter {
    explicit Marker(bool boy) : boy(boy) {}
    bool boy;
    void paint(const Instant& f, Canvas& out) override {
      out.fill({0, 0, 0});
      const auto eye = portraitRig(f, boy).rows[3];
      out.ellipse({eye.x - eye.halfEyes, eye.y}, {1.6f, 1.6f}, {255, 255, 255});
    }
  } a(false), b(true);
  PortraitMorph morph;
  Instant f;
  f.boy = 0.5f;
  morph.paint(120, f, a, b, canvas);
  // The source marks are near (23,29) and (20,35). Neither is white at the midway pose.
  TEST_ASSERT_TRUE(canvas.at(22, 32).r > 175);
  TEST_ASSERT_TRUE(canvas.at(23, 29).r < 50 && canvas.at(20, 35).r < 50);
  f.at = {0.25f, -0.125f};
  morph.paint(200, f, a, b, canvas);
  TEST_ASSERT_TRUE(canvas.at(30, 28).r > 175);
}

void test_every_accessory_is_visible_moves_with_the_face_and_vanishes_when_empty() {
  for (auto item : {kHat, kGlasses, kCrown, kBowtie}) {
    Instant f;
    f.size = 0.75f;
    f.wear = item;
    for (float boy : {0.0f, 0.5f, 1.0f}) {
      f.boy = boy;
      f.at = {};
      canvas.fill({0, 0, 0});
      drawWardrobe(f, canvas);
      TEST_ASSERT_TRUE(lightOf(canvas) > 2500);
      Canvas centered = canvas;
      f.at = {0.125f, -0.125f};
      canvas.fill({0, 0, 0});
      drawWardrobe(f, canvas);
      for (int y = 6; y < 59; ++y) {
        for (int x = 2; x < 56; ++x) {
          TEST_ASSERT_INT_WITHIN(2, centered.at(x, y).g, canvas.at(x + 4, y - 4).g);
        }
      }
    }
    f.presence = 0;
    canvas.fill({0, 0, 0});
    drawWardrobe(f, canvas);
    TEST_ASSERT_EQUAL_UINT32(0, lightOf(canvas));
  }
}

void test_the_hat_is_pulled_down_over_the_top_of_either_head_and_leaves_the_eyes_alone() {
  struct Placement {
    float turnX, turnY, size, atX, atY;
  };
  const Placement placements[] = {{0, 0, 1, 0, 0},     {-1, 0, 1, 0, 0},    {1, 0, 1, 0, 0},
                                  {0, -0.9f, 1, 0, 0}, {0, 0.9f, 1, 0, 0},  {0.4f, 0.2f, 0.7f, -0.3f, 0.2f}};
  const auto lit = [](Color c, int least) { return c.r + c.g + c.b > least; };
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    for (const Placement& placement : placements) {
      Instant f;
      f.mist = 0.0f;
      f.boy = painter == &boy ? 1.0f : 0.0f;
      f.turn = {placement.turnX, placement.turnY};
      f.size = placement.size;
      f.at = {placement.atX, placement.atY};
      painter->paint(f, canvas);
      const Canvas bare = canvas;
      f.wear = kHat;
      canvas.fill({0, 0, 0});
      drawWardrobe(f, canvas);
      const Canvas hatAlone = canvas;
      painter->paint(f, canvas);
      drawWardrobe(f, canvas);
      const HatFit fit = hatFit(f);
      int showing = 0;
      int changedBelow = 0;
      for (int y = 0; y < Canvas::kSize; ++y) {
        for (int x = 0; x < Canvas::kSize; ++x) {
          if (y <= fit.brim.y - 2.0f && lit(canvas.at(x, y), 70) && !lit(hatAlone.at(x, y), 20)) ++showing;
          const Color now = canvas.at(x, y);
          const Color before = bare.at(x, y);
          if (y >= fit.brim.y + 3.5f * fit.size + 1.5f && (now.r != before.r || now.g != before.g || now.b != before.b))
            ++changedBelow;
        }
      }
      TEST_ASSERT_TRUE_MESSAGE(showing <= 3, "the head shows above the brim");
      TEST_ASSERT_EQUAL_INT_MESSAGE(0, changedBelow, "the hat reaches the eyes");
      TEST_ASSERT_TRUE(fit.top.y < fit.brim.y - 8.0f * fit.size);
    }
  }
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_an_empty_mirror_is_dark);
  RUN_TEST(test_mist_is_faint_and_keeps_away_from_the_frame);
  RUN_TEST(test_the_mask_leaves_the_dark_around_it);
  RUN_TEST(test_the_eyes_look_where_they_are_told);
  RUN_TEST(test_the_mask_turns_as_a_whole);
  RUN_TEST(test_shut_eyes_are_not_seen);
  RUN_TEST(test_an_open_mouth_is_dark_inside);
  RUN_TEST(test_every_mood_of_everybody_can_be_drawn);
  RUN_TEST(test_placing_either_face_moves_the_eyes_by_the_requested_number_of_pixels);
  RUN_TEST(test_both_faces_change_size_without_a_second_framebuffer);
  RUN_TEST(test_a_morph_moves_a_single_eye_through_the_middle_rather_than_dissolving_two_eyes);
  RUN_TEST(test_every_accessory_is_visible_moves_with_the_face_and_vanishes_when_empty);
  RUN_TEST(test_the_hat_is_pulled_down_over_the_top_of_either_head_and_leaves_the_eyes_alone);
  return UNITY_END();
}

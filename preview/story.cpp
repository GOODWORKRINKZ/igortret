// Plays a short story with the face and writes it as raw frames, 64 x 64 x RGB one after another.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "face/BoyPainter.h"
#include "face/Face.h"
#include "face/MaskPainter.h"

using namespace igortret::face;

namespace {

constexpr uint32_t kFrameMs = 33;

struct Scene {
  uint32_t fromMs;
  uint32_t toMs;
  Mood mood;
};

// Loudness of something like a phrase: syllables and pauses between words.
float syllables(uint32_t ms) {
  const float t = static_cast<float>(ms) / 1000.0f;
  const float word = sinf(t * 2.1f) > -0.75f ? 1.0f : 0.0f;
  return word * fabsf(sinf(t * 12.4f)) * (0.55f + 0.45f * sinf(t * 5.3f));
}

constexpr Scene kStory[] = {
    {8200, 10200, Mood::kHappy},      {10200, 13800, Mood::kListening}, {13800, 16200, Mood::kThinking},
    {16200, 21000, Mood::kCalm},      {21000, 23000, Mood::kLaughing},  {23000, 24800, Mood::kWinking},
    {24800, 26600, Mood::kSurprised}, {26600, 28600, Mood::kTender},    {28600, 30600, Mood::kGrumpy},
    {30600, 32400, Mood::kSad},       {32400, 35600, Mood::kAsleep},    {35600, 37200, Mood::kHappy},
};

}  // namespace

int main(int argc, char** argv) {
  static Canvas canvas;
  static MaskPainter mask;
  static BoyPainter boy;
  const bool wantsBoy = argc > 1 && strcmp(argv[1], "boy") == 0;
  Painter& painter = wantsBoy ? static_cast<Painter&>(boy) : static_cast<Painter&>(mask);
  Face face(7);
  const Scene* playing = nullptr;
  for (uint32_t now = 0; now < 41000; now += kFrameMs) {
    for (const Scene& scene : kStory) {
      if (now >= scene.fromMs && now < scene.toMs && playing != &scene) {
        playing = &scene;
        face.feel(scene.mood, scene.toMs - scene.fromMs, now);
      }
    }
    // Somebody comes in from the left, walks to the right and stops in the middle.
    if (now >= 3400 && now < 8000) {
      const float way = static_cast<float>(now - 3400) / 4600.0f;
      const float x = way < 0.45f ? -1.0f + way / 0.45f * 1.95f : 0.95f - (way - 0.45f) / 0.55f * 0.95f;
      face.see({x, 0.12f * sinf(way * 12.0f)}, now);
    } else if (now >= 8000 && now < 32000) {
      face.see({0.12f * sinf(static_cast<float>(now) / 900.0f), 0.05f}, now);
    }
    if (now >= 16400 && now < 20800) {
      face.speak(syllables(now), now);
    }
    if (now >= 37200) {
      face.leave(now);
    }
    painter.paint(face.live(now), canvas);
    for (int y = 0; y < Canvas::kSize; ++y) {
      for (int x = 0; x < Canvas::kSize; ++x) {
        const Color color = canvas.at(x, y);
        fputc(color.r, stdout);
        fputc(color.g, stdout);
        fputc(color.b, stdout);
      }
    }
  }
  return 0;
}

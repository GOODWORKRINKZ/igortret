// Writes every mood as a raw picture, 64 x 64 x RGB one after another: first the mask, then the boy.
#include <stdio.h>

#include "face/BoyPainter.h"
#include "face/MaskPainter.h"

using namespace igortret::face;

namespace {

Canvas canvas;

void write(Painter& painter, const Instant& instant) {
  painter.paint(instant, canvas);
  for (int y = 0; y < Canvas::kSize; ++y) {
    for (int x = 0; x < Canvas::kSize; ++x) {
      const Color color = canvas.at(x, y);
      fputc(color.r, stdout);
      fputc(color.g, stdout);
      fputc(color.b, stdout);
    }
  }
}

}  // namespace

int main() {
  static MaskPainter mask;
  static BoyPainter boy;
  for (Painter* painter : {static_cast<Painter*>(&mask), static_cast<Painter*>(&boy)}) {
    for (int mood = 0; mood < static_cast<int>(Mood::kCount); ++mood) {
      Instant instant;
      instant.mood = static_cast<Mood>(mood);
      instant.pose = poseOf(instant.mood);
      instant.dream = instant.mood == Mood::kAsleep ? 2.0f : -1.0f;
      write(*painter, instant);
    }
    for (const float side : {-1.0f, 1.0f}) {
      Instant instant;
      instant.turn = {side, 0.0f};
      instant.gaze = {side * 0.86f, 0.0f};
      write(*painter, instant);
    }
    for (const float presence : {0.45f, 0.75f}) {
      Instant instant;
      instant.presence = presence;
      write(*painter, instant);
    }
  }
  return 0;
}

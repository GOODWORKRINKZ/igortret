#pragma once

#include "face/Instant.h"
#include "face/Wardrobe.h"

namespace igortret::face {

// Horizontal landmark lines through the silhouette, brow, eyes, nose, lips and chin.
struct Landmark {
  float y, x, halfEyes, halfFace;
};
struct Rig {
  static constexpr int kRows = 8;
  Landmark rows[kRows];
  float roll;
};
Rig portraitRig(const Instant& frame, bool boy);
// A point of the unscaled neutral portrait as the head turns, leans and breathes. `depth` is in
// the same units as the rig: in front of the neck for the mask, the layer of the drawing for the boy.
Point portraitPoint(const Instant& frame, bool boy, Point neutral, float depth);

// Where a hat goes on the panel, measured on the silhouettes of both heads: the brim sits low on
// the forehead and the crown is a little wider than the head there and covers all of it above.
struct HatFit {
  Point brim;      // middle of the brim line
  Point top;       // middle of the top of the crown
  float base;      // half-width of the crown at the brim
  float crest;     // half-width of the crown at its top
  float brimHalf;  // half-width of the brim
  float roll;
  float size;
};
HatFit hatFit(const Instant& frame);
Rig blendedRig(const Rig& a, const Rig& b, float t);
void drawWardrobe(const Instant& frame, Canvas& canvas);

// Only needed while a change of portrait is scheduled. The endpoints share the live canvas as
// scratch, and each snapshot occupies eight KiB. No picture or decoder is downloaded at runtime.
class PortraitMorph {
 public:
  void paint(uint32_t nowMs, const Instant& frame, Painter& mask, Painter& boy, Canvas& output);
 private:
  struct Texture {
    uint16_t rgb[Canvas::kSize * Canvas::kSize];
    void capture(const Canvas& source);
    Color sample(float x, float y) const;
  };
  Texture mask_, boy_;
  Rig maskRig_{}, boyRig_{};
  bool ready_ = false;
  uint32_t sampledMs_ = 0;
};

}  // namespace igortret::face

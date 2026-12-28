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

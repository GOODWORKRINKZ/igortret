#include "face/BoyPainter.h"

#include "face/Distance.h"
#include "face/Wardrobe.h"

#include <math.h>

#include <algorithm>

#pragma GCC optimize("O3")

namespace igortret::face {

namespace {

constexpr Color kBackground{0, 0, 0};
constexpr Color kSkin{198, 128, 90};
constexpr Color kSkinShade{138, 74, 46};
constexpr Color kSkinLight{226, 160, 120};
constexpr Color kBlushColor{226, 76, 62};
constexpr Color kFreckle{134, 62, 28};
constexpr Color kHairShade{120, 40, 6};
constexpr Color kHair{206, 84, 14};
constexpr Color kHairLight{238, 116, 26};
constexpr Color kBrow{122, 40, 4};
constexpr Color kWhite{236, 238, 232};
constexpr Color kIris{36, 150, 214};
constexpr Color kIrisEdge{10, 62, 118};
constexpr Color kPupilColor{2, 6, 12};
constexpr Color kLash{38, 16, 8};
constexpr Color kLip{178, 34, 32};
constexpr Color kMouthInside{62, 8, 14};
constexpr Color kTongue{214, 74, 84};
constexpr Color kTeeth{240, 240, 232};
constexpr Color kDream{120, 170, 255};

constexpr Point kFaceCenter{31.5f, 36.5f};
constexpr float kFaceHalfWidth = 26.0f;

constexpr Point kEyeRadii{8.2f, 9.4f};
constexpr float kEyeX = 11.6f;
constexpr float kEyeY = -1.6f;
constexpr Point kGazeReach{3.7f, 3.5f};
constexpr Point kHeadReach{3.4f, 2.4f};  // of the nearest part when the head turns
constexpr float kBelow = 150.0f;         // where he hides when he is not here
constexpr float kIrisRadius = 5.0f;
constexpr float kPupilRadius = 2.6f;

// A part of the face that is nearer moves further when the head turns.
constexpr float kDepthHair = 0.62f;
constexpr float kDepthEars = 0.25f;
constexpr float kDepthHead = 0.5f;
constexpr float kDepthCheeks = 0.85f;
constexpr float kDepthEyes = 1.0f;
constexpr float kDepthMouth = 1.1f;
constexpr float kDepthNose = 1.45f;

struct Strand {
  Point root;
  Point bend;
  Point tip;
  float width;
  const Color& color;
};

constexpr Strand kBackStrands[] = {
    {{-15.0f, -20.0f}, {-25.0f, -16.0f}, {-26.0f, -4.0f}, 9.0f, kHairShade},
    {{15.0f, -20.0f}, {25.0f, -16.0f}, {26.0f, -4.0f}, 9.0f, kHairShade},
    {{-7.0f, -23.0f}, {-13.0f, -30.0f}, {-10.0f, -34.0f}, 6.0f, kHairShade},
    {{8.0f, -23.0f}, {15.0f, -28.0f}, {20.0f, -29.0f}, 6.0f, kHairShade},
    {{-1.0f, -24.0f}, {-3.0f, -31.0f}, {5.0f, -35.0f}, 7.0f, kHair},
    {{4.0f, -24.0f}, {6.0f, -30.0f}, {13.0f, -32.5f}, 5.5f, kHairLight},
};

constexpr Strand kFringe[] = {
    {{-10.0f, -25.0f}, {-20.0f, -23.0f}, {-24.5f, -13.0f}, 9.0f, kHair},
    {{10.0f, -25.0f}, {20.0f, -23.0f}, {24.5f, -13.0f}, 9.0f, kHair},
    {{6.0f, -26.0f}, {14.0f, -25.0f}, {17.0f, -19.5f}, 8.0f, kHair},
    {{-5.0f, -26.0f}, {-13.0f, -25.0f}, {-17.0f, -19.0f}, 8.0f, kHairLight},
    {{0.0f, -26.5f}, {-6.0f, -25.0f}, {-7.5f, -19.5f}, 8.0f, kHair},
    {{4.0f, -26.5f}, {7.0f, -25.0f}, {9.5f, -20.0f}, 7.5f, kHairLight},
    {{1.0f, -27.0f}, {0.0f, -25.0f}, {1.5f, -20.5f}, 7.0f, kHair},
};

struct Side {
  float sign;  // -1 is the left of the viewer
  Part browHeight;
  Part browFrown;
  Part upperLid;
  Part lowerLid;
};

constexpr Side kSides[] = {
    {-1.0f, kBrowHeightLeft, kBrowFrownLeft, kUpperLidLeft, kLowerLidLeft},
    {1.0f, kBrowHeightRight, kBrowFrownRight, kUpperLidRight, kLowerLidRight},
};

float between(float from, float to, float share) {
  return from + (to - from) * share;
}

// Finds a place on the panel for a point of the face: the head turns and leans.
class Layout {
 public:
  Layout(Point head, float tilt, Point at, float size)
      : head_(head), lean_(tilt / kFaceHalfWidth), size_(size),
        center_{31.5f + 32.0f * at.x, 31.5f + 32.0f * at.y} {}

  float scale(float length) const { return size_ * length; }
  Point scale(Point radii) const { return {scale(radii.x), scale(radii.y)}; }
  Point onPanel(Point p) const {
    return {center_.x + scale(p.x - 31.5f), center_.y + scale(p.y - 31.5f)};
  }

  Point place(float x, float y, float depth) const {
    return onPanel({kFaceCenter.x + x - y * lean_ + head_.x * depth,
                    kFaceCenter.y + y + x * lean_ + head_.y * depth});
  }

 private:
  Point head_;
  float lean_;
  float size_;
  Point center_;
};

void paintStrand(const Strand& strand, const Layout& layout, float sway, Canvas& canvas) {
  constexpr int kPoints = 6;
  Point points[kPoints];
  for (int i = 0; i < kPoints; ++i) {
    const float t = static_cast<float>(i) / (kPoints - 1);
    const float a = (1.0f - t) * (1.0f - t);
    const float b = 2.0f * t * (1.0f - t);
    const float c = t * t;
    points[i] = layout.place(strand.root.x * a + strand.bend.x * b + strand.tip.x * c + sway * c,
                             strand.root.y * a + strand.bend.y * b + strand.tip.y * c, kDepthHair);
  }
  canvas.stroke(points, kPoints, layout.scale(strand.width), layout.scale(1.2f), strand.color);
}

void paintHead(const Instant& instant, const Layout& layout, Canvas& canvas) {
  canvas.ellipse(layout.place(0.0f, -9.0f, kDepthHair), layout.scale({26.8f, 18.5f}), kHairShade);
  // Under a hat the tufts on top lie flat; the sides still hang out below the brim.
  const int strands = (instant.wear & kHat) ? 2 : static_cast<int>(sizeof(kBackStrands) / sizeof(kBackStrands[0]));
  for (int i = 0; i < strands; ++i) {
    paintStrand(kBackStrands[i], layout, instant.sway, canvas);
  }
  const float raised = instant.pose[kEars];
  for (const Side& side : kSides) {
    canvas.ellipse(layout.place(side.sign * 25.8f, 2.0f - raised, kDepthEars), layout.scale({4.8f, 6.6f + raised * 0.2f}), kSkinShade);
    canvas.ellipse(layout.place(side.sign * 26.2f, 2.4f - raised, kDepthEars), layout.scale({2.4f, 3.8f}), kSkin);
  }
  // The light falls from above: the edge and the chin stay in the shade.
  canvas.ellipse(layout.place(0.0f, -3.0f, kDepthHead), layout.scale({24.8f, 21.0f}), kSkinShade);
  canvas.ellipse(layout.place(0.0f, 4.5f, kDepthHead), layout.scale({22.6f, 21.8f}), kSkinShade);
  canvas.ellipse(layout.place(0.0f, -3.4f, kDepthHead), layout.scale({23.4f, 20.4f}), kSkin);
  canvas.ellipse(layout.place(0.0f, 3.4f, kDepthHead), layout.scale({21.0f, 20.8f}), kSkin);
}

void paintCheeks(const Instant& instant, const Layout& layout, Canvas& canvas) {
  constexpr Point kFreckles[] = {{13.6f, 8.6f}, {17.0f, 10.0f}, {14.8f, 12.0f}};
  for (const Side& side : kSides) {
    canvas.ellipse(layout.place(side.sign * 16.4f, 10.4f, kDepthCheeks), layout.scale({5.4f, 3.7f}), kBlushColor,
                   0.75f * instant.pose[kBlush]);
    for (const Point& freckle : kFreckles) {
      canvas.ellipse(layout.place(side.sign * freckle.x, freckle.y, kDepthCheeks), layout.scale({0.75f, 0.75f}), kFreckle, 0.8f);
    }
  }
  canvas.ellipse(layout.place(0.0f, 9.4f, kDepthNose), layout.scale({3.0f, 1.5f}), kSkinShade);
  canvas.ellipse(layout.place(0.0f, 7.8f, kDepthNose), layout.scale({2.9f, 2.2f}), kSkinLight);
}

void paintEye(const Instant& instant, const Side& side, const Layout& layout, Canvas& canvas) {
  const Pose& pose = instant.pose;
  const Point center = layout.place(side.sign * kEyeX, kEyeY, kDepthEyes);
  const float lookX = std::min(1.0f, std::max(-1.0f, instant.gaze.x + pose[kLookX]));
  const float lookY = std::min(1.0f, std::max(-1.0f, instant.gaze.y + pose[kLookY]));
  const Point iris{center.x + layout.scale(lookX * kGazeReach.x), center.y + layout.scale(lookY * kGazeReach.y)};
  const float local = 1.0f / layout.scale(1.0f);
  const auto edge = [&layout](float d) { return coverAt(layout.scale(d)); };
  const float pupil = kPupilRadius * pose[kPupil];
  const float upper = pose[side.upperLid];
  const float lower = pose[side.lowerLid];

  for (int y = static_cast<int>(center.y - layout.scale(kEyeRadii.y)) - 1; y <= static_cast<int>(center.y + layout.scale(kEyeRadii.y)) + 2; ++y) {
    for (int x = static_cast<int>(center.x - layout.scale(kEyeRadii.x)) - 1; x <= static_cast<int>(center.x + layout.scale(kEyeRadii.x)) + 2; ++x) {
      const Point from{(static_cast<float>(x) - center.x) * local, (static_cast<float>(y) - center.y) * local};
      const float inside = edge(ellipseDistance(from, kEyeRadii));
      if (inside <= 0.0f) {
        continue;
      }
      const float dx = (static_cast<float>(x) - iris.x) * local;
      const float dy = (static_cast<float>(y) - iris.y) * local;
      const float far = distanceRoot(dx * dx + dy * dy);
      Color color = kWhite;
      color = mix(color, kIrisEdge, edge(far - kIrisRadius));
      color = mix(color, kIris, edge(far - kIrisRadius + 1.3f));
      color = mix(color, kPupilColor, edge(far - pupil));
      const float sparkX = dx + 1.9f;
      const float sparkY = dy + 2.1f;
      color = mix(color, kWhite, edge(distanceRoot(sparkX * sparkX + sparkY * sparkY) - 1.35f));

      // Lids come from the upper and from the lower edge of the eye and meet a little below its
      // middle; the height of the eye at this column sets how far each of them has to go.
      const float across = std::min(1.0f, fabsf(from.x) / kEyeRadii.x);
      const float half = kEyeRadii.y * distanceRoot(1.0f - across * across);
      const float upperEdge = between(-half, half * 0.42f, upper);
      const float openedTo = between(half, -half * 0.3f, lower);
      const float shutting = std::max(0.0f, (upper - 0.7f) / 0.3f);
      const float lowerEdge = between(openedTo, upperEdge, shutting);
      const float seen = std::min(from.y - upperEdge, lowerEdge - from.y);
      color = mix(color, kSkin, edge(seen));
      color = mix(color, kSkinShade, edge(from.y - upperEdge) * 0.6f);
      const float lash = std::min(fabsf(from.y - upperEdge) - 0.9f, lower > 0.05f ? fabsf(from.y - lowerEdge) - 0.4f : 9.0f);
      color = mix(color, kLash, edge(lash));
      canvas.blend(x, y, color, inside);
    }
  }
}

void paintBrow(const Instant& instant, const Side& side, const Layout& layout, Canvas& canvas) {
  const float raised = instant.pose[side.browHeight];
  const float frown = instant.pose[side.browFrown];
  const float y = kEyeY - kEyeRadii.y - 2.0f - raised;
  const Point points[] = {
      layout.place(side.sign * 5.4f, y + 0.6f + frown, kDepthEyes),
      layout.place(side.sign * 9.6f, y - 1.3f + frown * 0.45f, kDepthEyes),
      layout.place(side.sign * 14.2f, y - 1.2f - frown * 0.1f, kDepthEyes),
      layout.place(side.sign * 18.4f, y + 1.4f - frown * 0.35f, kDepthEyes),
  };
  canvas.stroke(points, 4, layout.scale(3.6f), layout.scale(2.2f), kBrow);
}

void paintMouth(const Instant& instant, const Layout& layout, Canvas& canvas) {
  const Pose& pose = instant.pose;
  const float open = std::min(13.0f, std::max(0.0f, pose[kMouthOpen] + instant.jaw));
  const float width = std::max(2.5f, pose[kMouthWidth] * (1.0f - 0.45f * instant.roundness));
  const float smile = pose[kMouthSmile] * (1.0f - 0.5f * instant.roundness);
  const Point center = layout.place(pose[kMouthShift], 15.6f, kDepthMouth);
  const float lean = pose[kHeadTilt] / kFaceHalfWidth;
  const float opened = std::min(1.0f, open / 2.0f);
  const float local = 1.0f / layout.scale(1.0f);
  const auto edge = [&layout](float d) { return coverAt(layout.scale(d)); };

  for (int y = static_cast<int>(center.y - layout.scale(12.0f)); y <= static_cast<int>(center.y + layout.scale(15.0f)); ++y) {
    for (int x = static_cast<int>(center.x - layout.scale(width)) - 2; x <= static_cast<int>(center.x + layout.scale(width)) + 3; ++x) {
      const float dx = (static_cast<float>(x) - center.x) * local;
      const float dy = (static_cast<float>(y) - center.y) * local - dx * lean;
      const float u = std::min(1.0f, std::max(-1.0f, dx / width));
      const float arch = 1.0f - u * u;
      const float beyond = std::max(0.0f, fabsf(dx) - width);
      const float line = smile * (arch - 0.5f);
      const float upperLip = line - open * 0.22f * arch;
      const float lowerLip = line + open * 0.78f * distanceRoot(arch);
      const float slope = 2.0f * smile * u / width;
      const float steep = distanceRoot(1.0f + slope * slope);

      if (open > 0.4f && beyond <= 0.0f) {
        const float inside = std::min(dy - upperLip, lowerLip - dy);
        const float cover = edge(-inside);
        if (cover > 0.0f) {
          Color color = kMouthInside;
          const float tongueX = dx / (width * 0.62f);
          const float tongueY = (dy - lowerLip + open * 0.04f) / (open * 0.42f + 0.1f);
          color = mix(color, kTongue, edge((distanceRoot(tongueX * tongueX + tongueY * tongueY) - 1.0f) * open * 0.4f) * opened);
          const float teeth = std::min(2.5f, open * 0.34f);
          const bool gap = fabsf(dx) < 0.5f;
          if (open > 2.4f && fabsf(u) < 0.8f && !gap) {
            color = mix(color, kTeeth, edge(dy - upperLip - teeth));
          }
          canvas.blend(x, y, color, cover);
        }
      }
      const float upperLine = distanceRoot(beyond * beyond + (dy - upperLip) * (dy - upperLip) / (steep * steep)) - 1.1f;
      const float lowerLine = distanceRoot(beyond * beyond + (dy - lowerLip) * (dy - lowerLip) / (steep * steep)) - 1.1f;
      canvas.blend(x, y, kLip, edge(std::min(upperLine, lowerLine)));
    }
  }
}

// Letters float up from the head one after another, growing and melting away.
void paintDream(float seconds, const Layout& layout, Canvas& canvas) {
  constexpr int kLetters = 2;
  constexpr float kPeriod = 4.0f;
  for (int i = 0; i < kLetters; ++i) {
    const float phase = fmodf(seconds + static_cast<float>(i) * kPeriod / kLetters, kPeriod) / kPeriod;
    const float size = 3.4f + 3.6f * phase;
    const float x = 51.0f + 7.5f * phase + 1.4f * sinf(phase * 8.0f);
    const float y = 16.0f - 12.0f * phase;
    const float seen = std::min(1.0f, phase * 5.0f) * std::min(1.0f, (1.0f - phase) * 2.6f);
    const Point letter[] = {layout.onPanel({x - size / 2, y - size / 2}), layout.onPanel({x + size / 2, y - size / 2}),
                            layout.onPanel({x - size / 2, y + size / 2}), layout.onPanel({x + size / 2, y + size / 2})};
    canvas.stroke(letter, 4, layout.scale(1.2f), layout.scale(1.2f), kDream, seen);
  }
}

}  // namespace

void BoyPainter::paint(const Instant& instant, Canvas& canvas) {
  const Point head{instant.turn.x * kHeadReach.x,
                   instant.turn.y * kHeadReach.y + instant.breath * 0.5f + (1.0f - instant.presence) * kBelow};
  const Layout layout(head, instant.pose[kHeadTilt], instant.at, instant.size);
  canvas.fill(kBackground);
  paintHead(instant, layout, canvas);
  paintCheeks(instant, layout, canvas);
  for (const Side& side : kSides) {
    paintEye(instant, side, layout, canvas);
  }
  paintMouth(instant, layout, canvas);
  for (const Side& side : kSides) {
    paintBrow(instant, side, layout, canvas);
  }
  for (const Strand& strand : kFringe) {
    paintStrand(strand, layout, instant.sway, canvas);
  }
  if (instant.dream >= 0.0f) {
    paintDream(instant.dream, layout, canvas);
  }
}

}  // namespace igortret::face

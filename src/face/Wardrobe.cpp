#include "face/Portrait.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#pragma GCC optimize("O3")

namespace igortret::face {
namespace {

// Millimetres are not involved: one unit is a pixel of the unscaled portrait. Each accessory is
// anchored at a landmark, not at a fixed pixel on the panel.
struct Mount {
  Point center;
  float scale, roll, alpha;
  Canvas& canvas;

  Point place(Point p) const {
    return {center.x + scale * (p.x - roll * p.y), center.y + scale * (p.y + roll * p.x)};
  }
  void line(Point from, Point to, float width, Color ink, float opacity = 1) const {
    const Point points[] = {place(from), place(to)};
    canvas.stroke(points, 2, scale * width, scale * width, ink, opacity * alpha);
  }
  void dot(Point p, float rx, float ry, Color ink, float opacity = 1) const {
    canvas.ellipse(place(p), {rx * scale, ry * scale}, ink, opacity * alpha);
  }
  // A convex patch with a one-pixel antialiased edge. Points may run in either direction.
  template <size_t N> void patch(const Point (&p)[N], Color ink) const {
    Point v[N], normal[N];
    float lowX = 1000, highX = -1000, lowY = 1000, highY = -1000, area = 0;
    for (size_t i = 0; i < N; ++i) {
      v[i] = place(p[i]);
      lowX = std::min(lowX, v[i].x); highX = std::max(highX, v[i].x);
      lowY = std::min(lowY, v[i].y); highY = std::max(highY, v[i].y);
    }
    for (size_t i = 0; i < N; ++i) {
      const Point a = v[i], b = v[(i + 1) % N];
      const float dx = b.x - a.x, dy = b.y - a.y;
      const float inverse = 1.0f / std::max(0.001f, sqrtf(dx * dx + dy * dy));
      normal[i] = {-dy * inverse, dx * inverse};
      area += a.x * b.y - a.y * b.x;
    }
    const float side = area < 0 ? -1.0f : 1.0f;
    for (int y = std::max(0, static_cast<int>(floorf(lowY - 1))); y <= std::min(63, static_cast<int>(ceilf(highY + 1))); ++y) {
      for (int x = std::max(0, static_cast<int>(floorf(lowX - 1))); x <= std::min(63, static_cast<int>(ceilf(highX + 1))); ++x) {
        float edge = 1.0f;
        for (size_t i = 0; i < N && edge > -0.5f; ++i)
          edge = std::min(edge, side * ((x - v[i].x) * normal[i].x + (y - v[i].y) * normal[i].y));
        canvas.blend(x, y, ink, alpha * std::clamp(edge + 0.5f, 0.0f, 1.0f));
      }
    }
  }
};

void hat(Mount m) {
  m.roll -= 0.10f;
  const Point crown[] = {{-15, 0}, {-11.5f, -10.5f}, {-8, -13}, {7, -13.5f}, {10, -11}, {14, -1}};
  const Point top[] = {{-10, -10.8f}, {-7.5f, -12.2f}, {7, -12.7f}, {3, -10.7f}, {-4, -9.7f}};
  const Point band[] = {{-12, -4.2f}, {11.2f, -4.8f}, {12.5f, -1}, {-13, -0.3f}};
  m.patch(crown, {26, 99, 116});
  m.patch(top, {70, 157, 159});
  m.patch(band, {229, 133, 70});
  const Point brim[] = {{-25, -1.2f}, {22, -2.1f}, {25, -0.9f}, {21.5f, 0.9f}, {10, 2.8f}, {-16, 3}, {-23, 1.3f}};
  m.patch(brim, {34, 106, 123});
  m.line({-22, -0.3f}, {12, -1.2f}, 1.1f, {82, 173, 170});
  m.dot({6.9f, -3}, 1.5f, 1.3f, {255, 213, 122});
}

void crown(const Mount& m) {
  constexpr Color gold{241, 166, 47};
  const Point band[] = {{-13.5f, -5}, {13.5f, -5}, {12.1f, 1.2f}, {-12.1f, 1.2f}};
  const Point left[] = {{-13.2f, -4}, {-15.2f, -12}, {-6.0f, -5.0f}};
  const Point middle[] = {{-7.4f, -4.2f}, {0, -14}, {7.4f, -4.2f}};
  const Point right[] = {{6.0f, -5}, {15.2f, -12}, {13.2f, -4}};
  m.patch(left, gold); m.patch(middle, gold); m.patch(right, gold);
  m.patch(band, {207, 123, 32});
  m.line({-11.6f, -0.4f}, {11.6f, -0.4f}, 1.5f, {255, 213, 90});
  const Point jewel[] = {{0, -8}, {2.6f, -4.6f}, {0, -2.3f}, {-2.6f, -4.6f}};
  m.patch(jewel, {73, 222, 199});
  m.dot({-8, -3.2f}, 1, 1, {233, 86, 103});
  m.dot({8, -3.2f}, 1, 1, {233, 86, 103});
}

void glasses(const Mount& m, float halfEyes) {
  const float rx = halfEyes * 0.82f;
  const float ry = rx * 0.79f;
  const float stroke = std::max(1.05f, 0.17f * rx);
  constexpr Color rim{238, 183, 83};
  m.line({-halfEyes + rx, -0.3f}, {halfEyes - rx, -0.3f}, stroke, rim);
  for (const float sign : {-1.0f, 1.0f}) {
    const float cx = halfEyes * sign;
    m.line({cx + sign * rx, -1.1f}, {cx + sign * (rx + 3.4f), -3.1f}, stroke, {199, 130, 62});
    const Point lens = m.place({cx, 0});
    const Point radii{rx * m.scale, ry * m.scale};
    const float reach = std::max(radii.x, radii.y) + 3.0f;
    for (int y = std::max(0, static_cast<int>(lens.y - reach)); y <= std::min(63, static_cast<int>(lens.y + reach + 1)); ++y) {
      for (int x = std::max(0, static_cast<int>(lens.x - reach)); x <= std::min(63, static_cast<int>(lens.x + reach + 1)); ++x) {
        const float d = ellipseDistance({x - lens.x, y - lens.y}, radii);
        if (d < 0) m.canvas.blend(x, y, {48, 148, 169}, 0.13f * m.alpha);
        m.canvas.blend(x, y, {64, 51, 45}, coverAt(fabsf(d) - m.scale * (stroke * 0.5f + 0.65f)) * m.alpha);
        m.canvas.blend(x, y, rim, coverAt(fabsf(d) - m.scale * stroke * 0.5f) * m.alpha);
      }
    }
    m.line({cx - 0.50f * rx, -0.22f * ry}, {cx - 0.22f * rx, -0.55f * ry}, 1.0f, {165, 238, 229}, 0.8f);
  }
}

void bowtie(const Mount& m) {
  const Point left[] = {{-9, -4.4f}, {-1, -1.2f}, {-1, 1.2f}, {-8.5f, 4}};
  const Point right[] = {{9, -4.4f}, {8.5f, 4}, {1, 1.2f}, {1, -1.2f}};
  m.patch(left, {115, 62, 166}); m.patch(right, {155, 82, 193});
  m.line({-7, -1.8f}, {-2, 0}, 1.1f, {202, 128, 222});
  m.line({2, 0}, {7, -2.2f}, 1.1f, {222, 150, 232});
  m.dot({0, 0}, 2.3f, 2.7f, {106, 46, 131});
  m.dot({-0.6f, -0.7f}, 1.1f, 1.3f, {219, 145, 218});
}
}  // namespace

const char* accessoryName(Accessory item) {
  switch (item) {
    case kHat: return "hat";
    case kCrown: return "crown";
    case kGlasses: return "glasses";
    case kBowtie: return "bowtie";
    default: return nullptr;
  }
}
bool accessoryByName(const char* name, Accessory& item) {
  for (auto candidate : {kHat, kCrown, kGlasses, kBowtie}) {
    if (name && strcmp(name, accessoryName(candidate)) == 0) { item = candidate; return true; }
  }
  return false;
}

void drawWardrobe(const Instant& f, Canvas& out) {
  if (!f.wear || f.presence <= 0.30f) return;
  const Rig rig = blendedRig(portraitRig(f, false), portraitRig(f, true), f.boy);
  const float alpha = std::clamp((f.presence - 0.30f) / 0.65f, 0.0f, 1.0f);
  const auto mount = [&](int row, float dy, float depth, float ratio) {
    const auto& p = rig.rows[row];
    const float slide = f.boy * (1.0f - f.presence) * 150.0f * depth;
    return Mount{{31.5f + 32 * f.at.x + f.size * (p.x - 31.5f),
                  31.5f + 32 * f.at.y + f.size * (p.y - 31.5f + dy + slide)},
                 f.size * ratio, rig.roll, alpha, out};
  };
  const Mount head = mount(2, 0, 0.62f, 0.87f + 0.18f * f.boy);
  if (f.wear & kHat) hat(head);
  if (f.wear & kCrown) crown(head);
  if (f.wear & kGlasses) glasses(mount(3, 0, 1.0f, 1), rig.rows[3].halfEyes);
  if (f.wear & kBowtie) bowtie(mount(6, -1.5f, 0.5f, 0.82f + 0.16f * f.boy));
}

}  // namespace igortret::face

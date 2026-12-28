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

void hat(const Instant& f, Canvas& out, float alpha) {
  const HatFit fit = hatFit(f);
  const float norm = 1.0f / sqrtf(1.0f + fit.roll * fit.roll);
  const Point across{norm, fit.roll * norm};
  const Point down{-fit.roll * norm, norm};
  // (u, s): u from -1 to 1 across the crown, s from 0 at the brim to 1 at the top.
  const auto onCrown = [&](float u, float s) {
    const float half = u * (fit.base + (fit.crest - fit.base) * s);
    return Point{fit.brim.x + (fit.top.x - fit.brim.x) * s + across.x * half,
                 fit.brim.y + (fit.top.y - fit.brim.y) * s + across.y * half};
  };
  const Mount plain{{0, 0}, 1, 0, alpha, out};
  const Point crown[] = {onCrown(-1, 0), onCrown(-1, 0.8f), onCrown(-0.88f, 0.97f), onCrown(-0.6f, 1.03f),
                         onCrown(0, 1.06f), onCrown(0.6f, 1.03f), onCrown(0.88f, 0.97f), onCrown(1, 0.8f),
                         onCrown(1, 0)};
  plain.patch(crown, {24, 94, 112});
  const Point sheen[] = {onCrown(-0.84f, 0.3f), onCrown(-0.84f, 0.78f), onCrown(-0.7f, 0.93f),
                         onCrown(-0.52f, 0.93f), onCrown(-0.52f, 0.3f)};
  plain.patch(sheen, {48, 136, 148});
  const float height = sqrtf((fit.top.x - fit.brim.x) * (fit.top.x - fit.brim.x) + (fit.top.y - fit.brim.y) * (fit.top.y - fit.brim.y));
  const float band = std::min(0.3f, 2.6f * fit.size / std::max(1.0f, height));
  const Point ribbon[] = {onCrown(-1, 0), onCrown(-1, band), onCrown(1, band), onCrown(1, 0)};
  plain.patch(ribbon, {228, 128, 60});
  // The brim is seen nearly edge on: a shallow arc, its ends a little higher than the front.
  constexpr int kPoints = 9;
  Point brim[kPoints];
  Point edge[kPoints];
  for (int i = 0; i < kPoints; ++i) {
    const float u = -1.0f + 2.0f * i / (kPoints - 1);
    const float x = u * fit.brimHalf;
    const float sag = fit.size * (0.9f * (1.0f - u * u) - 0.3f);
    brim[i] = {fit.brim.x + across.x * x + down.x * sag, fit.brim.y + across.y * x + down.y * sag};
    edge[i] = {brim[i].x - down.x * 0.75f * fit.size, brim[i].y - down.y * 0.75f * fit.size};
  }
  out.stroke(brim, kPoints, 2.6f * fit.size, 2.6f * fit.size, {17, 68, 86}, alpha);
  out.stroke(edge + 1, 4, 0.9f * fit.size, 0.9f * fit.size, {70, 156, 164}, 0.85f * alpha);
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
  if (f.wear & kHat) hat(f, out, alpha);
  if (f.wear & kCrown) crown(head);
  if (f.wear & kGlasses) glasses(mount(3, 0, 1.0f, 1), rig.rows[3].halfEyes);
  if (f.wear & kBowtie) bowtie(mount(6, -1.5f, 0.5f, 0.82f + 0.16f * f.boy));
}

}  // namespace igortret::face

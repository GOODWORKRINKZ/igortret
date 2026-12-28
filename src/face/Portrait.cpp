#include "face/Portrait.h"

#include <math.h>

#include <algorithm>

#pragma GCC optimize("O3")

namespace igortret::face {
namespace {

float lerp(float a, float b, float part) { return a + (b - a) * part; }
Landmark between(const Landmark& a, const Landmark& b, float t) {
  return {lerp(a.y, b.y, t), lerp(a.x, b.x, t), lerp(a.halfEyes, b.halfEyes, t), lerp(a.halfFace, b.halfFace, t)};
}

Color unpack(uint16_t c) {
  const int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
  return {static_cast<uint8_t>((r << 3) | (r >> 2)), static_cast<uint8_t>((g << 2) | (g >> 4)),
          static_cast<uint8_t>((b << 3) | (b >> 2))};
}
Color mix256(Color a, Color b, int t) {
  const int u = 256 - t;
  return {static_cast<uint8_t>((a.r * u + b.r * t + 128) >> 8), static_cast<uint8_t>((a.g * u + b.g * t + 128) >> 8),
          static_cast<uint8_t>((a.b * u + b.b * t + 128) >> 8)};
}

}  // namespace

Rig portraitRig(const Instant& f, bool boy) {
  // Coordinates belong to an unscaled 64-pixel portrait. The eye and lip rows correspond to the
  // actual painters. Depth is relative to the neck for the mask, and to the head for the boy.
  constexpr float maskY[] = {-22, 5.5f, 17.3f, 28.52f, 36.17f, 43.96f, 57.05f, 87};
  constexpr float maskSpan[] = {8, 8, 8.8f, 8.31f, 7.0f, 5.2f, 5.4f, 5.4f};
  constexpr float maskEdge[] = {17, 16, 18.5f, 19.8f, 19.1f, 17.1f, 10, 10};
  constexpr float maskDepth[] = {-0.28f, -0.28f, 0.096f, 0.080f, 0.428f, 0.127f, -0.229f, -0.229f};
  constexpr float boyY[] = {-22, 2, 17.5f, 34.9f, 44.3f, 52.1f, 62.4f, 87};
  constexpr float boySpan[] = {9, 9, 11.5f, 11.6f, 9, 8, 7.5f, 7.5f};
  constexpr float boyEdge[] = {19, 18, 25, 26.2f, 23.4f, 21, 13, 13};
  constexpr float boyDepth[] = {0.62f, 0.62f, 0.62f, 1, 1.45f, 1.1f, 0.5f, 0.5f};
  Rig rig;
  rig.roll = f.pose[kHeadTilt] / 26.0f;
  const float yaw = f.turn.x * 0.52f, pitch = f.turn.y * 0.26f;
  const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
  for (int i = 0; i < Rig::kRows; ++i) {
    if (boy) {
      rig.rows[i] = {boyY[i] + boyDepth[i] * (2.4f * f.turn.y + f.breath * 0.5f),
                     31.5f + boyDepth[i] * 3.4f * f.turn.x - (boyY[i] - 36.5f) * rig.roll,
                     i == 5 ? std::clamp(f.pose[kMouthWidth], 4.0f, 13.0f) : boySpan[i], boyEdge[i]};
    } else {
      const float y = (maskY[i] - 31.5f) * cp + 25.96f * maskDepth[i] * sp + 0.26f * f.breath;
      const float x = 25.96f * maskDepth[i] * sy;
      rig.rows[i] = {31.5f + y + x * rig.roll, 31.5f + x - y * rig.roll, maskSpan[i] * cy, maskEdge[i] * cy};
    }
  }
  return rig;
}

Point portraitPoint(const Instant& f, bool boy, Point p, float depth) {
  const float roll = f.pose[kHeadTilt] / 26.0f;
  if (boy) {
    const float x = p.x - 31.5f, y = p.y - 36.5f;
    return {31.5f + x - y * roll + depth * 3.4f * f.turn.x,
            36.5f + y + x * roll + depth * (2.4f * f.turn.y + 0.5f * f.breath)};
  }
  const float yaw = f.turn.x * 0.52f, pitch = f.turn.y * 0.26f;
  const float x = (p.x - 31.5f) * cosf(yaw) + 25.96f * depth * sinf(yaw);
  const float y = (p.y - 31.5f) * cosf(pitch) + 25.96f * depth * sinf(pitch) + 0.26f * f.breath;
  return {31.5f + x - y * roll, 31.5f + y + x * roll};
}

HatFit hatFit(const Instant& f) {
  // The outline of the mask moves as if it were 0.31 behind the neck, its forehead 0.096 in front.
  const float narrow = cosf(f.turn.x * 0.52f);
  Point maskBrim = portraitPoint(f, false, {31.5f, 18.0f}, -0.31f);
  maskBrim.y = portraitPoint(f, false, {31.5f, 18.0f}, 0.096f).y;
  const Point maskTop = portraitPoint(f, false, {31.5f, 4.0f}, -0.31f);
  // The boy's hair is one layer; whatever stuck up out of it lies under the crown.
  Point boyBrim = portraitPoint(f, true, {31.5f, 14.5f}, 0.62f);
  Point boyTop = portraitPoint(f, true, {31.5f, 2.0f}, 0.62f);
  const float slide = (1.0f - f.presence) * 150.0f * 0.62f;
  boyBrim.y += slide;
  boyTop.y += slide;
  const float t = f.boy;
  const auto onPanel = [&f](Point p) {
    return Point{31.5f + 32.0f * f.at.x + f.size * (p.x - 31.5f), 31.5f + 32.0f * f.at.y + f.size * (p.y - 31.5f)};
  };
  HatFit fit;
  fit.brim = onPanel({lerp(maskBrim.x, boyBrim.x, t), lerp(maskBrim.y, boyBrim.y, t)});
  fit.top = onPanel({lerp(maskTop.x, boyTop.x, t), lerp(maskTop.y, boyTop.y, t)});
  fit.base = f.size * lerp(19.0f * narrow, 22.0f, t);
  fit.crest = f.size * lerp(14.5f * narrow, 17.0f, t);
  fit.brimHalf = f.size * lerp(25.5f * narrow, 28.0f, t);
  fit.roll = f.pose[kHeadTilt] / 26.0f;
  fit.size = f.size;
  return fit;
}

Rig blendedRig(const Rig& a, const Rig& b, float t) {
  Rig result;
  result.roll = lerp(a.roll, b.roll, t);
  for (int i = 0; i < Rig::kRows; ++i) result.rows[i] = between(a.rows[i], b.rows[i], t);
  return result;
}

void PortraitMorph::Texture::capture(const Canvas& source) {
  for (int y = 0; y < Canvas::kSize; ++y) {
    for (int x = 0; x < Canvas::kSize; ++x) {
      const Color c = source.at(x, y);
      rgb[y * Canvas::kSize + x] = static_cast<uint16_t>(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3));
    }
  }
}

Color PortraitMorph::Texture::sample(float x, float y) const {
  if (x < 0 || y < 0 || x > 63 || y > 63) return {0, 0, 0};
  const int ix = static_cast<int>(x), iy = static_cast<int>(y);
  const int tx = static_cast<int>((x - ix) * 256), ty = static_cast<int>((y - iy) * 256);
  const uint16_t* upper = rgb + iy * 64 + ix;
  const uint16_t* lower = iy < 63 ? upper + 64 : upper;
  const int right = ix < 63 ? 1 : 0;
  return mix256(mix256(unpack(upper[0]), unpack(upper[right]), tx),
                mix256(unpack(lower[0]), unpack(lower[right]), tx), ty);
}

void PortraitMorph::paint(uint32_t nowMs, const Instant& frame, Painter& maskPainter, Painter& boyPainter, Canvas& out) {
  if (!ready_ || nowMs - sampledMs_ >= 280) {
    // Coordinates are applied after the warp; the features in the snapshots still blink and speak.
    Instant local = frame;
    local.at = {};
    local.size = 1.0f;
    maskPainter.paint(local, out);
    mask_.capture(out);
    boyPainter.paint(local, out);
    boy_.capture(out);
    maskRig_ = portraitRig(local, false);
    boyRig_ = portraitRig(local, true);
    sampledMs_ = nowMs;
    ready_ = true;
  }
  const Rig dest = blendedRig(portraitRig(frame, false), portraitRig(frame, true), frame.boy);
  const float inverse = 1.0f / frame.size;
  const float leftX = 31.5f - (31.5f + 32 * frame.at.x) * inverse;
  const float topY = 31.5f - (31.5f + 32 * frame.at.y) * inverse;
  const int colorShare = static_cast<int>(frame.boy * 256.0f + 0.5f);
  for (int y = 0, band = 0; y < Canvas::kSize; ++y) {
    const float localY = topY + y * inverse;
    while (band + 2 < Rig::kRows && localY > dest.rows[band + 1].y) ++band;
    const float t = (localY - dest.rows[band].y) / (dest.rows[band + 1].y - dest.rows[band].y);
    const Landmark here = between(dest.rows[band], dest.rows[band + 1], t);
    const Landmark a = between(maskRig_.rows[band], maskRig_.rows[band + 1], t);
    const Landmark b = between(boyRig_.rows[band], boyRig_.rows[band + 1], t);
    const float ax = a.halfEyes / here.halfEyes, bx = b.halfEyes / here.halfEyes;
    const float ae = (a.halfFace - a.halfEyes) / (here.halfFace - here.halfEyes);
    const float be = (b.halfFace - b.halfEyes) / (here.halfFace - here.halfEyes);
    for (int x = 0; x < Canvas::kSize; ++x) {
      const float dx = leftX + x * inverse - here.x;
      const float inner = std::clamp(dx, -here.halfEyes, here.halfEyes);
      const float edge = dx - inner;
      out.set(x, y, mix256(mask_.sample(a.x + inner * ax + edge * ae, a.y),
                           boy_.sample(b.x + inner * bx + edge * be, b.y), colorShare));
    }
  }
}

}  // namespace igortret::face

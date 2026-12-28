#include "face/Canvas.h"

#include "face/Distance.h"

#include <math.h>

#include <algorithm>

#pragma GCC optimize("O3")

namespace igortret::face {

namespace {

uint8_t mixChannel(uint8_t a, uint8_t b, float share) {
  return static_cast<uint8_t>(a + (static_cast<float>(b) - a) * share + 0.5f);
}

float clampUnit(float value) {
  return std::min(1.0f, std::max(0.0f, value));
}

int firstPixel(float from) {
  return std::max(0, static_cast<int>(floorf(from)));
}

int lastPixel(float to) {
  return std::min(Canvas::kSize - 1, static_cast<int>(ceilf(to)));
}

}  // namespace

Color mix(Color a, Color b, float share) {
  const float part = clampUnit(share);
  return Color{mixChannel(a.r, b.r, part), mixChannel(a.g, b.g, part), mixChannel(a.b, b.b, part)};
}

float coverAt(float distance) {
  return clampUnit(0.5f - distance);
}

float ellipseDistance(Point point, Point radii) {
  const float nx = point.x / radii.x;
  const float ny = point.y / radii.y;
  const float inside = nx * nx + ny * ny;
  const float gx = nx / radii.x;
  const float gy = ny / radii.y;
  const float square = gx * gx + gy * gy;
  if (square < 1e-8f) {
    return -std::min(radii.x, radii.y);
  }
  return (inside - 1.0f) * 0.5f * inverseRoot(square);
}

void Canvas::fill(Color color) {
  std::fill(pixels_, pixels_ + kSize * kSize, color);
}

void Canvas::dim(float share) {
  for (Color& pixel : pixels_) {
    pixel = mix(Color{0, 0, 0}, pixel, share);
  }
}

void Canvas::blend(int x, int y, Color color, float cover) {
  if (x < 0 || y < 0 || x >= kSize || y >= kSize || cover <= 0.0f) {
    return;
  }
  Color& pixel = pixels_[y * kSize + x];
  pixel = cover >= 1.0f ? color : mix(pixel, color, cover);
}

Color Canvas::at(int x, int y) const {
  return pixels_[y * kSize + x];
}

void Canvas::ellipse(Point center, Point radii, Color color, float cover) {
  if (radii.x <= 0.0f || radii.y <= 0.0f) {
    return;
  }
  for (int y = firstPixel(center.y - radii.y - 1.0f); y <= lastPixel(center.y + radii.y + 1.0f); ++y) {
    for (int x = firstPixel(center.x - radii.x - 1.0f); x <= lastPixel(center.x + radii.x + 1.0f); ++x) {
      const Point from{static_cast<float>(x) - center.x, static_cast<float>(y) - center.y};
      blend(x, y, color, coverAt(ellipseDistance(from, radii)) * cover);
    }
  }
}

void Canvas::stroke(const Point* points, int count, float widthFrom, float widthTo, Color color,
                    float cover) {
  if (count < 2) {
    return;
  }
  Point low = points[0];
  Point high = points[0];
  for (int i = 1; i < count; ++i) {
    low = Point{std::min(low.x, points[i].x), std::min(low.y, points[i].y)};
    high = Point{std::max(high.x, points[i].x), std::max(high.y, points[i].y)};
  }
  const float reach = std::max(widthFrom, widthTo) / 2.0f + 1.0f;
  struct Piece { Point start, way; float invLength, half, halfDelta; };
  const auto segment = [&](int i) {
    const Point way{points[i + 1].x - points[i].x, points[i + 1].y - points[i].y};
    const float length = way.x * way.x + way.y * way.y;
    const float change = (widthTo - widthFrom) * 0.5f / static_cast<float>(count - 1);
    return Piece{points[i], way, length < 1e-6f ? 0.0f : 1.0f / length, widthFrom * 0.5f + change * i, change};
  };
  // The brows, brim and hair have at most five segments. Do not recompute their direction and
  // reciprocal length for every pixel. Longer future strokes still have the same semantics.
  constexpr int kCached = 8;
  Piece cache[kCached];
  for (int i = 0; i < std::min(kCached, count - 1); ++i) cache[i] = segment(i);
  for (int y = firstPixel(low.y - reach); y <= lastPixel(high.y + reach); ++y) {
    for (int x = firstPixel(low.x - reach); x <= lastPixel(high.x + reach); ++x) {
      float nearest = reach;
      for (int i = 0; i + 1 < count; ++i) {
        const Piece part = i < kCached ? cache[i] : segment(i);
        const float fx = x - part.start.x, fy = y - part.start.y;
        const float along = clampUnit((fx * part.way.x + fy * part.way.y) * part.invLength);
        const float dx = fx - part.way.x * along, dy = fy - part.way.y * along;
        nearest = std::min(nearest, distanceRoot(dx * dx + dy * dy) - (part.half + part.halfDelta * along));
      }
      blend(x, y, color, coverAt(nearest) * cover);
    }
  }
}

}  // namespace igortret::face

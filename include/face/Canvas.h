#pragma once

#include <stdint.h>

namespace igortret::face {

struct Color {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

struct Point {
  float x;
  float y;
};

// `share` of `b` in `a`: 0 is `a`, 1 is `b`.
Color mix(Color a, Color b, float share);

// The picture of the whole panel. Shapes have smooth edges and take fractions of a pixel: on a
// panel this coarse a movement by whole pixels is seen as jerking.
//
// A pixel is a word although three bytes would do. On the chip the picture lies in the instruction
// RAM, which has 29 KB to spare and takes only whole words, and memory for bytes is short there.
class Canvas {
 public:
  static constexpr int kSize = 64;

  void fill(Color color);
  // Multiplies everything by `share`.
  void dim(float share);
  // Puts `cover` (0..1) of the colour over the pixel. Outside of the panel nothing happens.
  void blend(int x, int y, Color color, float cover);
  void set(int x, int y, Color color) { put(y * kSize + x, color); }
  Color at(int x, int y) const { return get(y * kSize + x); }

  void ellipse(Point center, Point radii, Color color, float cover = 1.0f);
  // A line through `points` with round ends; its width goes evenly from one end to the other.
  void stroke(const Point* points, int count, float widthFrom, float widthTo, Color color,
              float cover = 1.0f);

 private:
  static constexpr int kPixels = kSize * kSize;

  void put(int index, Color color) {
    pixels_[index] = static_cast<uint32_t>(color.r) | static_cast<uint32_t>(color.g) << 8U |
                     static_cast<uint32_t>(color.b) << 16U;
  }
  Color get(int index) const {
    const uint32_t word = pixels_[index];
    return {static_cast<uint8_t>(word), static_cast<uint8_t>(word >> 8U), static_cast<uint8_t>(word >> 16U)};
  }

#ifdef ESP_PLATFORM
  // Volatile, or the compiler reads one byte where one colour is wanted, and the chip stops.
  static volatile uint32_t* wordMemory();  // see CanvasMemory.cpp
  volatile uint32_t* const pixels_ = wordMemory();

 public:
  Canvas() = default;
  Canvas(const Canvas&) = delete;
#else
  uint32_t pixels_[kPixels] = {};
#endif
};

// How much of a pixel lies inside of a shape, by the distance from its middle to the edge.
float coverAt(float distance);

// Roughly the distance from a point to the edge of an ellipse around zero, negative inside.
float ellipseDistance(Point point, Point radii);

}  // namespace igortret::face

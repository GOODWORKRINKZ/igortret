#pragma once

#include <stdint.h>
#include <cstddef>
#include "face/Canvas.h"

namespace igortret::display {

// A fixed caption at the foot of an illustrated card (up to ten characters).
void paintCaption(const char16_t* heading, face::Color color, face::Canvas& canvas);

// One line of the smallest letters in the middle, `top` pixels from above; `cover` is 0..1.
void paintSmallLine(const char16_t* words, int top, face::Color color, float cover, face::Canvas& canvas);

// The largest letters, for whoever wants to draw them in a way of his own: bit 0 is on the left.
constexpr int kLargeColumns = 10;
constexpr int kLargeRows = 20;
uint16_t largeGlyphRow(char16_t code, int row);

// A short UTF-8 message, wrapped at words and painted in the largest readable font that fits.
// A word longer than a line is broken at a syllable, with a dash.
class TextCard {
 public:
  static constexpr size_t kLimit = 120;
  static constexpr uint32_t kPageMs = 3000;
  static constexpr int kSizes = 3;

  // How many letters and lines go on the screen with each size of the letters, the largest first.
  struct Grid {
    uint8_t columns;
    uint8_t rows;
  };
  static Grid grid(int size);

  bool read(const char* bytes, size_t length);
  void paint(unsigned page, face::Color color, face::Canvas& canvas) const;
  unsigned pageCount() const;

 private:
  struct Line {
    uint8_t start;
    uint8_t length : 7;
    uint8_t dash : 1;  // the word goes on in the next line
  };
  // How many times a word longer than a line had to be broken.
  unsigned wrap(unsigned columns);
  uint16_t chars_[kLimit] = {};
  Line lines_[kLimit + 1] = {};
  unsigned length_ = 0;
  unsigned lineCount_ = 0;
  unsigned font_ = 0;
};

}  // namespace igortret::display

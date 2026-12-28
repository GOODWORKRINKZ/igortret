#pragma once

#include <stdint.h>
#include <cstddef>
#include "face/Canvas.h"

namespace igortret::display {

// A fixed caption at the foot of an illustrated card (up to ten characters).
void paintCaption(const char16_t* heading, face::Color color, face::Canvas& canvas);

// A short UTF-8 message, wrapped at words and painted in the largest readable font that fits.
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
  struct Line { uint8_t start; uint8_t length; };
  // False when a word was longer than a line and had to be broken.
  bool wrap(unsigned columns);
  uint16_t chars_[kLimit] = {};
  Line lines_[kLimit + 1] = {};
  unsigned length_ = 0;
  unsigned lineCount_ = 0;
  unsigned font_ = 0;
};

}  // namespace igortret::display

#pragma once

#include <stdint.h>

namespace igortret::display {

// Where to break a word that is longer than a line.
struct WordBreak {
  unsigned keep = 0;  // letters that stay on this line; 0: no good place, let the word begin on the next one
  bool dash = false;  // a dash has to be written after them
  bool torn = false;  // the word is broken inside; «Дед-Мороз» after its own dash is not
};

// `room` is how many places are left on the line, the dash takes one of them. A word that has the whole
// line to itself (`must`) is broken somewhere even if there is no syllable to break it at.
WordBreak breakWord(const uint16_t* word, unsigned length, unsigned room, bool must);

}  // namespace igortret::display

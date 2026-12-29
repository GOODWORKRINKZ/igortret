#include "display/TextCard.h"

#include <algorithm>
#include "display/GlyphTables.h"
#include "display/WordBreak.h"

namespace igortret::display {
namespace {
struct Font { int width; int height; const uint16_t* pixels; };
constexpr Font kFonts[] = {{10, 20, font::kLarge}, {8, 13, font::kMedium}, {6, 10, font::kSmall}};
constexpr int kSide = face::Canvas::kSize;
constexpr size_t kCodes = sizeof(font::kCodes) / sizeof(font::kCodes[0]);
constexpr uint16_t kMissing = '?';

// Read one Unicode scalar. Characters outside the font take one place, not one per byte.
bool nextChar(const char* bytes, size_t length, size_t& pos, uint32_t& value) {
  const auto first = static_cast<uint8_t>(bytes[pos++]);
  if (first < 0x80) {
    value = first;
    return true;
  }
  if (first < 0xc2 || first > 0xf4) return false;
  const unsigned more = first < 0xe0 ? 1 : (first < 0xf0 ? 2 : 3);
  if (length - pos < more) return false;
  value = first & (0x7fU >> (more + 1));
  for (unsigned i = 0; i < more; ++i) {
    const auto next = static_cast<uint8_t>(bytes[pos++]);
    if ((next & 0xc0U) != 0x80U) return false;
    value = (value << 6) | (next & 0x3fU);
  }
  const uint32_t minimum = more == 1 ? 0x80U : (more == 2 ? 0x800U : 0x10000U);
  return value >= minimum && value <= 0x10ffffU && !(value >= 0xd800U && value <= 0xdfffU);
}

unsigned glyph(uint16_t code) {
  const auto* found = std::lower_bound(font::kCodes, font::kCodes + kCodes, code);
  return found != font::kCodes + kCodes && *found == code ? static_cast<unsigned>(found - font::kCodes)
                                                         : static_cast<unsigned>(kMissing - 0x20);
}
}  // namespace

void paintCaption(const char16_t* heading, face::Color color, face::Canvas& canvas) {
  int length = 0;
  while (heading[length] && length < 10) ++length;
  const Font& font = kFonts[length <= 8 ? 1 : 2];
  int left = (kSide - length * font.width) / 2;
  const int top = 49 + (15 - font.height) / 2;
  for (int i = 0; i < length; ++i, left += font.width) {
    const auto* bits = font.pixels + glyph(heading[i]) * font.height;
    for (int y = 0; y < font.height; ++y) {
      for (int x = 0; x < font.width; ++x) {
        if (bits[y] & (1U << x)) canvas.set(left + x, top + y, color);
      }
    }
  }
}

void paintSmallLine(const char16_t* words, int top, face::Color color, float cover, face::Canvas& canvas) {
  const Font& font = kFonts[2];
  int length = 0;
  while (words[length]) ++length;
  int left = (kSide - length * font.width) / 2;
  for (int i = 0; i < length; ++i, left += font.width) {
    const auto* bits = font.pixels + glyph(words[i]) * font.height;
    for (int y = 0; y < font.height; ++y) {
      for (int x = 0; x < font.width; ++x) {
        if (bits[y] & (1U << x)) canvas.blend(left + x, top + y, color, cover);
      }
    }
  }
}

uint16_t largeGlyphRow(char16_t code, int row) {
  static_assert(kFonts[0].width == kLargeColumns && kFonts[0].height == kLargeRows, "the largest letters");
  return kFonts[0].pixels[glyph(code) * kLargeRows + row];
}

bool TextCard::read(const char* bytes, size_t length) {
  length_ = 0;
  bool hasInk = false;
  size_t pos = 0;
  while (pos < length) {
    uint32_t ch = 0;
    if (!nextChar(bytes, length, pos, ch) || length_ == kLimit) return false;
    if (ch == '\r') {
      if (pos < length && bytes[pos] == '\n') ++pos;
      ch = '\n';
    }
    if (ch == '\t' || ch == 0xa0) ch = ' ';
    if ((ch < 0x20 && ch != '\n') || (ch >= 0x7f && ch <= 0x9f)) return false;
    if (ch == 0x2212) ch = '-';
    hasInk |= ch != ' ' && ch != '\n';
    chars_[length_++] = ch > 0xffff ? kMissing : static_cast<uint16_t>(ch);
  }
  if (!hasInk) return false;
  // The largest letters with which the text is on one screen and its words are broken least of all;
  // if it is on one screen with none of them, the smallest, page after page.
  unsigned chosen = kSizes - 1;
  unsigned fewest = kLimit + 1;
  for (unsigned i = 0; i < kSizes; ++i) {
    font_ = i;
    const unsigned broken = wrap(kSide / kFonts[i].width);
    if (pageCount() == 1 && broken < fewest) {
      chosen = i;
      fewest = broken;
    }
  }
  font_ = chosen;
  wrap(kSide / kFonts[font_].width);
  return true;
}

TextCard::Grid TextCard::grid(int size) {
  const Font& font = kFonts[size < 0 || size >= kSizes ? 0 : size];
  return Grid{static_cast<uint8_t>(kSide / font.width), static_cast<uint8_t>(kSide / font.height)};
}

unsigned TextCard::wrap(unsigned columns) {
  lineCount_ = 0;
  unsigned broken = 0;
  unsigned pos = 0;
  while (pos < length_) {
    while (pos < length_ && chars_[pos] == ' ') ++pos;
    if (pos == length_) break;
    const unsigned start = pos;
    unsigned end = start;
    WordBreak tail;
    while (true) {
      unsigned word = end;
      while (word < length_ && chars_[word] == ' ') ++word;
      unsigned next = word;
      while (next < length_ && chars_[next] != ' ' && chars_[next] != '\n') ++next;
      if (next == word) break;
      if (next - start <= columns) {
        end = next;
        continue;
      }
      // A word that fits a line of its own waits for it. A longer one may as well begin here.
      if (next - word > columns && word - start < columns) {
        tail = breakWord(chars_ + word, next - word, columns - (word - start), word == start);
      }
      if (tail.keep > 0) end = word + tail.keep;
      broken += tail.torn ? 1 : 0;
      break;
    }
    lines_[lineCount_++] =
        Line{static_cast<uint8_t>(start), static_cast<uint8_t>(end - start), static_cast<uint8_t>(tail.dash)};
    pos = end;
    while (pos < length_ && chars_[pos] == ' ') ++pos;
    if (pos < length_ && chars_[pos] == '\n') ++pos;
  }
  return broken;
}

unsigned TextCard::pageCount() const {
  const unsigned rows = kSide / kFonts[font_].height;
  return (lineCount_ + rows - 1) / rows;
}

void TextCard::paint(unsigned page, face::Color color, face::Canvas& canvas) const {
  canvas.fill({0, 0, 0});
  if (page >= pageCount()) return;
  const auto& font = kFonts[font_];
  const unsigned perPage = kSide / font.height;
  const unsigned first = page * perPage;
  const unsigned rows = std::min(perPage, lineCount_ - first);
  int top = (kSide - static_cast<int>(rows) * font.height) / 2;
  for (unsigned row = first; row < first + rows; ++row, top += font.height) {
    const auto& line = lines_[row];
    const unsigned places = line.length + line.dash;
    int left = (kSide - static_cast<int>(places) * font.width) / 2;
    for (unsigned i = 0; i < places; ++i, left += font.width) {
      const auto* bits = font.pixels + glyph(i < line.length ? chars_[line.start + i] : '-') * font.height;
      for (int y = 0; y < font.height; ++y) {
        for (int x = 0; x < font.width; ++x) {
          if (bits[y] & (1U << x)) canvas.set(left + x, top + y, color);
        }
      }
    }
  }
}
}  // namespace igortret::display

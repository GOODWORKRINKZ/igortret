#include "PanelCheck.h"

#include <math.h>

namespace igortret::panelcheck {

namespace {

constexpr int kHalf = face::Canvas::kSize / 2;

constexpr Way kAllWays[kWays] = {
    {{10000, false, 2}, 1.0f},  // As the library does it.
    {{10000, true, 2}, 1.0f},
    {{5000, false, 2}, 1.0f},
    {{5000, true, 2}, 1.0f},
    {{10000, false, 4}, 1.0f},
    {{2500, false, 2}, 1.0f},
    {{10000, false, 2}, 0.35f},  // Is it the current rather than the ribbon?
};

// Three columns by five rows, the upper row in the highest bits.
constexpr uint16_t kDigits[] = {
    0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111, 0b101101111001001,
    0b111100111001111, 0b111100111101111, 0b111001001001001, 0b111101111101111, 0b111101111001111,
};
constexpr int kDigitColumns = 3;
constexpr int kDigitRows = 5;
constexpr int kDigitScale = 4;
constexpr int kDigitLeft = 3;
constexpr int kDigitTop = 6;

constexpr int kStripsLeft = 20;
constexpr int kStripWidth = 11;
constexpr int kStrips = 4;

bool isInDigit(int digit, int column, int row) {
  if (column < 0 || row < 0) {
    return false;
  }
  const int dotColumn = column / kDigitScale;
  const int dotRow = row / kDigitScale;
  if (dotColumn >= kDigitColumns || dotRow >= kDigitRows) {
    return false;
  }
  const int bit = kDigitColumns * kDigitRows - 1 - (dotRow * kDigitColumns + dotColumn);
  return ((kDigits[digit] >> bit) & 1U) != 0;
}

face::Color stripColor(int strip, uint8_t value) {
  switch (strip) {
    case 0:
      return face::Color{value, 0, 0};
    case 1:
      return face::Color{0, value, 0};
    case 2:
      return face::Color{0, 0, value};
    default:
      return face::Color{value, value, value};
  }
}

}  // namespace

int wayAt(uint32_t sinceStartMs) {
  return static_cast<int>(sinceStartMs / kWayMs % kWays) + 1;
}

const Way& way(int number) {
  return kAllWays[number < 1 || number > kWays ? 0 : number - 1];
}

void paint(int number, face::Canvas& canvas) {
  const float light = way(number).light;
  canvas.fill(face::Color{0, 0, 0});
  for (int row = 0; row < face::Canvas::kSize; ++row) {
    const int panelRow = row % kHalf;
    const float fall = static_cast<float>(kHalf - panelRow) / static_cast<float>(kHalf);
    const auto value = static_cast<uint8_t>(lroundf(255.0f * fall * light));
    for (int column = 0; column < face::Canvas::kSize; ++column) {
      if (column >= kStripsLeft) {
        const int strip = (column - kStripsLeft) / kStripWidth;
        canvas.set(column, row, stripColor(strip < kStrips ? strip : kStrips - 1, value));
      } else if (isInDigit(number % 10, column - kDigitLeft, panelRow - kDigitTop)) {
        const auto white = static_cast<uint8_t>(lroundf(200.0f * light));
        canvas.set(column, row, face::Color{white, white, white});
      }
    }
  }
}

}  // namespace igortret::panelcheck

// Raw RGB, three congratulations and three encouraging cards, for inspecting the artwork.
#include <cstdio>
#include "display/Postcard.h"

int main() {
  using igortret::display::Postcard;
  igortret::face::Canvas screen;
  for (unsigned n = 0; n < 6; ++n) {
    const auto theme = n < 3 ? Postcard::Theme::kVictory : Postcard::Theme::kSupport;
    Postcard{theme, n}.paint(900, screen);
    for (int y = 0; y < 64; ++y) {
      for (int x = 0; x < 64; ++x) {
        const auto pixel = screen.at(x, y);
        std::putchar(pixel.r);
        std::putchar(pixel.g);
        std::putchar(pixel.b);
      }
    }
  }
}

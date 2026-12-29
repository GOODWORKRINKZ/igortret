// Raw RGB frames of the night of the thirty-first of December:
//   newyear <seconds of the old year> <seconds in all> <frames a second> [seed] [year]
#include <cstdio>
#include <cstdlib>

#include "display/NewYear.h"

int main(int argc, char** argv) {
  const auto number = [&](int i, int otherwise) { return argc > i ? std::atoi(argv[i]) : otherwise; };
  const int fps = number(3, 20);
  igortret::display::NewYear night;
  night.countdownMs = static_cast<uint32_t>(number(1, 5)) * 1000U;
  night.seed = static_cast<uint32_t>(number(4, 7));
  night.year = static_cast<uint16_t>(number(5, 2027));
  igortret::face::Canvas screen;
  for (int frame = 0; frame < number(2, 25) * fps; ++frame) {
    night.paint(static_cast<uint32_t>(frame * 1000 / fps), screen);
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

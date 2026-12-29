#include "display/Postcard.h"
#include "display/NewYear.h"
#include "display/TextCard.h"

namespace igortret::display {
namespace {
using face::Color;
using face::Canvas;

// Pixel art in 25 x 22 cells: ink, gold, white, cheeks, three theme accents and leaves.
using Badge = const char* [22];
constexpr Badge kCup = {
  "",
  ".....*WWWWWWWW******",
  ".....***************",
  "......+W*******+++o",
  "..+++++W*******+++o++++",
  "..+...+W*******+++o...+",
  "..+...+W*@*****@++o...+",
  "..+...+W*@*****@++o...+",
  "..+...+HH**@*@*+HHo...+",
  "..+oooo+****@++++oooooo",
  "...o+++++++++++++o+++++",
  ".......oo+++++++oo",
  ".........ooooooo",
  "...........**o",
  "...........**o",
  "...........**o",
  ".........+++++++",
  ".......BBBBBBBBBBB",
  "......ABBB*****BBBA",
  "......ABBB*****BBBA",
  "......AAAAAAAAAAAAA",
  "",
};

constexpr Badge kStar = {
  "............*",
  "...........o*+",
  "...........***",
  "..........oW**+",
  ".........o*W***+",
  ".........oW****+",
  "........o*W*****+",
  ".o+***WWWW******+++++++o",
  "..o+*****************+o",
  "...o++***@*****@****+o",
  "....o++**@*****@**++o",
  "....oo+HH**@*@**HH+oo",
  ".....oo+****@***++oo",
  "......o+********++o",
  "......o+*********+o",
  "......o+*+++++++*+o",
  "......+++++ooo+++++",
  ".....o+++ooooooo+++o",
  ".....o+oooo...oooo+o",
  ".....ooo.........ooo",
  ".....o.............o",
  "",
};

constexpr Badge kRocket = {
  "............B",
  "...........BBB",
  "..........BBWBB",
  ".........BBWBBBB",
  "........BBWBBBBBB",
  "........BWBAAABBB",
  ".......BBAACCCAABB",
  "......WBBACCCCCABBC",
  "......WWACWWCCCCACC",
  "......WWACWWCCCCACC",
  "......WWACCCCCWCACC",
  ".....AW*WACCCCCAWCCA",
  "....AAW*WAACCCAAWCCAA",
  "....AACCCCCAAACCCCCAA",
  "...AAAABBBBBBBBBBBAAAA",
  "..AAAAABBBBBBBBBBBAAAAA",
  "..AAAAAA.oo***oo.AAAAAA",
  "..AAAA...oo***oo...AAAA",
  "..AAA.....oo*oo.....AAA",
  "..A........o*o........A",
  "...........ooo",
  "............o",
};

constexpr Badge kHeart = {
  "",
  "",
  ".....BBBBB.....BBBBB",
  "....BBBBBBB...BBBBBBB",
  "...BBBBBBBBB.BBBBBBBBB",
  "..BBBWWWBBBBBBBBBBBBBBB",
  "..BBWBBBBBBBBBBBBBBBBBB",
  "..BBWBBBBBBBBBBBBBBBBBB",
  "..BBBBBBBBBBBBBBBBBBBBB",
  "..BBBBBBB@BBBBB@BBBBBBB",
  "..HBBBBBB@BBBBB@BBBBBBH",
  "..ABBBBHHBB@B@BBHHBBBBA",
  "...HBBBBBBBB@BBBBBBBBH",
  "...AHBBBBBBBBBBBBBBBHA",
  "....AHBBBBBBBBBBBBBHA",
  ".....AHHBBBBBBBBBHHA",
  "......AAHBBBBBBBHAA",
  "........AHBBBBBHA",
  ".........AHBBBHA",
  "..........AHBHA",
  "...........AHA",
  "............A",
};

constexpr Badge kSprout = {
  "",
  ".................TTTTTT",
  "..TTTTTT........TTTTTT",
  "...TTTTTT.....TTTTWWTT",
  "...TT***TTT...TTWWTTT",
  "....TTTT*TT..TTWTTTTT",
  "....TTTTT*TTTTTWTTTT",
  "......TTTT*TTTWTTT",
  ".......TTTTTTTTTT",
  "............T",
  "....CWWWWWWWWWCCCCCCC",
  "....CCCCCCCCCCCCCCCCC",
  "....CCCCCCCCCCCCCCCCC",
  ".....ABBBBBBBBBBBAAA",
  ".....ABBB@BBBBB@BAAA",
  ".....ABBB@BBBBB@BAAA",
  ".....ABHHBB@B@BBHHAA",
  "......BBBBBB@BBBBAA",
  "......ABBBBBBBBBBAA",
  ".......BBBBBBBBBBA",
  ".......AAAAAAAAAAA",
  "",
};

constexpr Badge kSun = {
  "...........++",
  "......++...++...++",
  "......++........++",
  "..........*****",
  "...+....+*******+",
  "..+++..+*********+..++",
  "...+..+***********+.++",
  "......*************",
  ".....+***@*****@***+",
  "..++.+***@*****@***+",
  "..++.+*HH**@*@**HH*+.++",
  ".....+******@******+.++",
  ".....++***********++",
  "....+.++*********+CCC",
  "...++CCC+*******+CCCCC",
  "....CCCCC+*****+CCCCCCC",
  "..WWWCCCCC+++++WWWCCCWWW",
  ".WWWWWCCCWWW++WWWWWWWWWWW",
  ".WWWWWWWWWWWW.WWWWWWWWWWW",
  ".WWWWWWWWWWWW+WWWWWCWWWWW",
  "..WWWCCCWWWWW+.WWW...WWW",
  ".........WWW",
};

constexpr const Badge* kBadges[] = {&kCup, &kStar, &kRocket, &kHeart, &kSprout, &kSun};
constexpr const char16_t* kCheers[] = {u"УРА!", u"СУПЕР!", u"БРАВО!", u"КЛАСС!", u"МОЛОДЕЦ!", u"ЗВЕЗДА!"};
constexpr const char16_t* kComfort[] = {u"Я РЯДОМ", u"ВМЕСТЕ!", u"ЕЩЁ ШАГ", u"ВЕРЮ!", u"ОБНИМАЮ", u"ТЫ МОЖЕШЬ"};

struct Accents { Color dark, main, pale; };
constexpr Accents kAccents[] = {
    {{131, 47, 194}, {218, 104, 255}, {255, 182, 240}},
    {{139, 36, 100}, {255, 85, 121}, {255, 181, 157}},
    {{21, 67, 165}, {77, 166, 255}, {118, 234, 255}},
    {{10, 101, 115}, {54, 226, 179}, {166, 255, 227}},
    {{174, 54, 75}, {255, 134, 97}, {255, 214, 163}},
};
constexpr Color kWhite{255, 248, 224};
constexpr Color kGold{255, 228, 97};

uint32_t next(uint32_t& state) {
  state = state * 1664525U + 1013904223U;
  return state >> 12;
}

Color ink(char pixel, const Accents& colors) {
  switch (pixel) {
    case '@': return {24, 17, 56};
    case 'o': return {213, 83, 26};
    case '+': return {255, 158, 37};
    case '*': return kGold;
    case 'W': return kWhite;
    case 'H': return {236, 58, 94};
    case 'A': return colors.dark;
    case 'B': return colors.main;
    case 'C': return colors.pale;
    default: return {93, 233, 121};
  }
}

void sparkle(int x, int y, int size, Color color, Canvas& canvas) {
  for (int d = -size; d <= size; ++d) {
    canvas.blend(x + d, y, color, 1.0f);
    canvas.blend(x, y + d, color, 1.0f);
  }
}
}  // namespace

void Postcard::paint(uint32_t elapsedMs, Canvas& canvas) const {
  if (theme == Theme::kNewYear) {
    NewYear{seed, year, countdownMs}.paint(elapsedMs, canvas);
    return;
  }
  const bool win = theme == Theme::kVictory;
  uint32_t state = seed ^ 0x6e624eb7U;
  const auto& colors = kAccents[next(state) % 5];
  const auto& badge = *kBadges[seed % 3U + (win ? 0U : 3U)];
  const char16_t* heading = (win ? kCheers : kComfort)[next(state) % 6];
  canvas.fill({6, 6, 23});
  // Sparse confetti falls on the party cards, soft stars drift up on the quiet ones.
  for (int i = 0; i < (win ? 39 : 23); ++i) {
    const int x = next(state) % 64;
    const uint32_t speed = next(state) % 40 + (win ? 50U : 180U);
    const int t = elapsedMs / speed;
    const int y = (int(next(state) % 49) + (win ? t : -(t % 49)) + 49) % 49;
    const int size = (next(state) + elapsedMs / 380U) % 11U;
    const Color inkColor = i % 3 == 0 ? colors.main : i % 3 == 1 ? kGold : colors.pale;
    sparkle(x, y, size == 0 ? 2 : size < 3 ? 1 : 0, inkColor, canvas);
    if (win && i % 4 == 1) canvas.blend(x + 1, y + 1, inkColor, 1.0f);
  }
  // An eight-step bob: the silhouette stays clear of the caption.
  constexpr int bob[] = {0, 1, 2, 1, 0, -1, -2, -1};
  const int top = 3 + bob[(elapsedMs / (win ? 115U : 225U)) % 8U];
  for (int y = 0; y < 22; ++y) {
    for (int x = 0; badge[y][x]; ++x) {
      if (badge[y][x] == '.') continue;
      const Color color = ink(badge[y][x], colors);
      for (int j = 0; j < 2; ++j) {
        canvas.set(7 + 2*x, top + 2*y + j, color);
        canvas.set(8 + 2*x, top + 2*y + j, color);
      }
    }
  }
  paintCaption(heading, win ? kGold : colors.pale, canvas);
}
}  // namespace igortret::display

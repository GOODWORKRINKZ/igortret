#include "display/NewYear.h"

#include <math.h>

#include <algorithm>

#include "display/Moroz.h"
#include "display/TextCard.h"

#pragma GCC optimize("O3")

namespace igortret::display {

namespace {

using face::Canvas;
using face::Color;
using face::mix;

constexpr int kSide = Canvas::kSize;
constexpr float kTurn = 6.2831853f;

constexpr Color kGarland[] = {{255, 52, 52}, {255, 190, 40}, {60, 150, 255}, {70, 255, 110}, {255, 90, 220}};
constexpr int kGarlandColors = sizeof(kGarland) / sizeof(kGarland[0]);
constexpr Color kGold{255, 214, 96};
constexpr Color kSnow{198, 214, 255};

// The same thing number `n` of the same picture gets the same number every time.
float chance(uint32_t seed, uint32_t n) {
  uint32_t x = seed * 747796405U + n * 2654435769U + 0x9e3779b9U;
  x = (x ^ (x >> 16)) * 0x45d9f3bU;
  x = (x ^ (x >> 16)) * 0x45d9f3bU;
  return static_cast<float>((x ^ (x >> 16)) & 0xffffU) / 65536.0f;
}

float fraction(float value) { return value - floorf(value); }
float clamp(float value) { return std::min(1.0f, std::max(0.0f, value)); }

// A light between pixels belongs to all four of them.
void spark(float x, float y, Color color, float cover, Canvas& canvas) {
  const float left = floorf(x), top = floorf(y);
  const float fx = x - left, fy = y - top;
  const int column = static_cast<int>(left), row = static_cast<int>(top);
  canvas.blend(column, row, color, cover * (1.0f - fx) * (1.0f - fy));
  canvas.blend(column + 1, row, color, cover * fx * (1.0f - fy));
  canvas.blend(column, row + 1, color, cover * (1.0f - fx) * fy);
  canvas.blend(column + 1, row + 1, color, cover * fx * fy);
}

uint8_t brighter(uint8_t under, float light) {
  return static_cast<uint8_t>(std::min(255.0f, static_cast<float>(under) + light));
}

// Fire adds to the light that is there already instead of covering it.
void ember(float x, float y, Color color, float power, Canvas& canvas) {
  const float left = floorf(x), top = floorf(y);
  const float fx = x - left, fy = y - top;
  for (int corner = 0; corner < 4; ++corner) {
    const int column = static_cast<int>(left) + (corner & 1), row = static_cast<int>(top) + (corner >> 1);
    if (column < 0 || row < 0 || column >= kSide || row >= kSide) continue;
    const float share = power * ((corner & 1) != 0 ? fx : 1.0f - fx) * ((corner >> 1) != 0 ? fy : 1.0f - fy);
    const Color under = canvas.at(column, row);
    canvas.set(column, row, {brighter(under.r, color.r * share), brighter(under.g, color.g * share),
                             brighter(under.b, color.b * share)});
  }
}

void sky(uint32_t seed, float seconds, Canvas& canvas) {
  for (int y = 0; y < kSide; ++y) {
    const Color color = mix({4, 5, 30}, {34, 26, 86}, static_cast<float>(y) / 46.0f);
    for (int x = 0; x < kSide; ++x) canvas.set(x, y, color);
  }
  for (uint32_t i = 0; i < 18; ++i) {
    const float twinkle = 0.45f + 0.4f * sinf(seconds * (0.8f + chance(seed, 300 + i)) + 9.0f * chance(seed, 340 + i));
    canvas.blend(static_cast<int>(chance(seed, 380 + i) * 64.0f), static_cast<int>(chance(seed, 420 + i) * 36.0f),
                 {196, 208, 255}, twinkle);
  }
}

float groundAt(int x) {
  return 53.0f + 1.8f * sinf(static_cast<float>(x) * 0.085f + 0.4f) + 0.7f * sinf(static_cast<float>(x) * 0.27f);
}

void land(Canvas& canvas) {
  for (int x = 0; x < kSide; ++x) {
    const float hill = 45.0f + 3.4f * sinf(static_cast<float>(x) * 0.075f + 2.3f);
    const float ground = groundAt(x);
    for (int y = static_cast<int>(hill); y < kSide; ++y) {
      canvas.blend(x, y, {44, 52, 116}, clamp(static_cast<float>(y) + 1.0f - hill));
      const float depth = static_cast<float>(y) - ground;
      canvas.blend(x, y, mix({186, 204, 255}, {74, 94, 170}, depth / 9.0f), clamp(depth + 1.0f));
    }
  }
}

void house(float seconds, Canvas& canvas) {
  // Smoke first: the roof covers where it comes from.
  for (int i = 0; i < 4; ++i) {
    const float age = fraction(seconds / 4.2f + static_cast<float>(i) * 0.25f);
    const float x = 54.0f + 2.6f * age * sinf(seconds * 0.7f + static_cast<float>(i)) + 3.0f * age;
    canvas.ellipse({x, 36.0f - 13.0f * age}, {1.0f + 1.9f * age, 0.9f + 1.5f * age}, {128, 132, 172}, 0.42f * (1.0f - age));
  }
  for (int y = 36; y < 42; ++y) {
    canvas.set(53, y, {112, 58, 48});
    canvas.set(54, y, {84, 42, 40});
  }
  canvas.set(53, 35, kSnow);
  canvas.set(54, 35, kSnow);
  for (int y = 44; y < 54; ++y) {
    for (int x = 42; x < 57; ++x) canvas.set(x, y, y % 3 == 0 ? Color{82, 44, 34} : Color{112, 62, 44});
  }
  for (int y = 37; y < 45; ++y) {
    const float half = static_cast<float>(y - 36) * 1.22f + 0.2f;
    for (int x = 38; x < 62; ++x) {
      const float inside = half - fabsf(static_cast<float>(x) - 49.0f) + 0.5f;
      canvas.blend(x, y, y < 43 ? kSnow : Color{140, 156, 214}, clamp(inside));
    }
  }
  const float fire = 0.88f + 0.12f * sinf(seconds * 5.3f) * sinf(seconds * 3.1f);
  for (int window = 0; window < 2; ++window) {
    const int left = 44 + window * 6;
    for (int y = 47; y < 51; ++y) {
      for (int x = left; x < left + 4; ++x) canvas.set(x, y, mix({70, 34, 20}, {255, 178, 62}, fire));
    }
    canvas.blend(left - 1, 48, {255, 178, 62}, 0.25f);
    canvas.blend(left + 4, 48, {255, 178, 62}, 0.25f);
  }
}

struct Tier { float top, bottom, half; };
constexpr Tier kTiers[] = {{38.0f, 54.0f, 12.0f}, {31.0f, 45.0f, 9.0f}, {24.0f, 36.0f, 6.0f}};
constexpr float kTreeX = 18.0f;

void tree(float seconds, Canvas& canvas) {
  for (int y = 53; y < 58; ++y) {
    for (int x = 17; x < 20; ++x) canvas.set(x, y, x == 19 ? Color{66, 38, 26} : Color{98, 58, 36});
  }
  for (const Tier& tier : kTiers) {
    for (int y = static_cast<int>(tier.top); y < static_cast<int>(tier.bottom); ++y) {
      const float share = (static_cast<float>(y) + 0.5f - tier.top) / (tier.bottom - tier.top);
      const float half = tier.half * share;
      for (int x = static_cast<int>(kTreeX - half - 1.0f); x <= static_cast<int>(kTreeX + half + 1.0f); ++x) {
        const float side = static_cast<float>(x) - kTreeX;
        // Lit by the moon from the left, with a snowy hem that is not quite even.
        Color color = mix({6, 60, 34}, {30, 138, 66}, 0.25f + 0.6f * share - 0.03f * side);
        const float hem = tier.bottom - 1.6f - 0.9f * sinf(static_cast<float>(x) * 1.25f + tier.half);
        if (static_cast<float>(y) >= hem) color = kSnow;
        canvas.blend(x, y, color, clamp(half - fabsf(side) + 0.5f));
      }
    }
  }
  const int step = static_cast<int>(seconds * 2.2f);
  int number = 0;
  for (const Tier& tier : kTiers) {
    const int lights = tier.half > 10.0f ? 5 : tier.half > 7.0f ? 4 : 3;
    for (int i = 0; i < lights; ++i, ++number) {
      const float along = -1.0f + 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(lights);
      const float x = kTreeX + along * tier.half * 0.72f;
      const float y = tier.bottom - 5.0f + 1.7f * (1.0f - along * along);
      const Color color = kGarland[(number + step) % kGarlandColors];
      const float shine = 0.62f + 0.38f * sinf(seconds * 3.4f + static_cast<float>(number) * 1.9f);
      const int column = static_cast<int>(x + 0.5f), row = static_cast<int>(y + 0.5f);
      canvas.blend(column, row, color, 1.0f);
      canvas.blend(column - 1, row, color, 0.5f * shine);
      canvas.blend(column + 1, row, color, 0.5f * shine);
      canvas.blend(column, row - 1, color, 0.5f * shine);
      canvas.blend(column, row + 1, color, 0.5f * shine);
    }
  }
  const float pulse = 0.55f + 0.45f * sinf(seconds * 2.6f);
  for (int d = -3; d <= 3; ++d) {
    const float ray = d == 0 ? 1.0f : (abs(d) == 1 ? 1.0f : abs(d) == 2 ? 0.75f : 0.5f * pulse);
    canvas.blend(18 + d, 23, kGold, ray);
    canvas.blend(18, 23 + d, kGold, ray);
  }
  for (int d = -1; d <= 1; d += 2) {
    canvas.blend(18 + d, 22, kGold, 0.7f);
    canvas.blend(18 + d, 24, kGold, 0.7f);
  }
}

void snowfall(uint32_t seed, float seconds, Canvas& canvas) {
  for (uint32_t i = 0; i < 46; ++i) {
    const uint32_t layer = i % 3;  // far, middle, near
    const float speed = 4.5f + 3.8f * static_cast<float>(layer);
    const float y = fraction(chance(seed, i) + seconds * speed / 68.0f) * 68.0f - 2.0f;
    const float x = fraction(chance(seed, 60 + i) + seconds * 0.006f * static_cast<float>(layer + 1)) * 66.0f - 1.0f +
                    1.5f * sinf(seconds * 0.9f + kTurn * chance(seed, 120 + i));
    const Color color = layer == 0 ? Color{98, 112, 170} : layer == 1 ? Color{170, 186, 236} : Color{246, 250, 255};
    spark(x, y, color, 0.55f + 0.2f * static_cast<float>(layer), canvas);
  }
}

// One rocket goes up and bursts.
constexpr float kRiseS = 0.75f;
constexpr float kBurstS = 1.7f;

void rocket(uint32_t seed, uint32_t number, float age, bool aside, Canvas& canvas) {
  const uint32_t base = 1000 + number * 97;
  // The year is written in the middle: the rockets keep to the sides then.
  const float place = chance(seed, base);
  const float x = aside ? (number % 2 ? 57.0f + 5.0f * place : 1.0f + 5.0f * place) : 8.0f + 48.0f * place;
  const float y = (aside ? 18.0f : 8.0f) + 11.0f * chance(seed, base + 1);
  const Color color = kGarland[(number * 2 + static_cast<uint32_t>(chance(seed, base + 2) * 5.0f)) % kGarlandColors];
  if (age < kRiseS) {
    const float left = 1.0f - age / kRiseS;
    const float height = y + (50.0f - y) * left * left;
    for (int i = 0; i < 4; ++i) ember(x, height + static_cast<float>(i) * 1.3f, kGold, 1.2f - 0.3f * static_cast<float>(i), canvas);
    return;
  }
  const float burning = age - kRiseS;
  const float glow = clamp(1.0f - burning / kBurstS);
  if (burning < 0.12f) canvas.ellipse({x, y}, {4.0f, 4.0f}, {255, 246, 220}, 0.8f);
  constexpr int kSparks = 26;
  const float turned = kTurn * chance(seed, base + 3);
  for (int tail = 0; tail < 3; ++tail) {
    const float then = burning - 0.075f * static_cast<float>(tail);
    if (then <= 0.0f) break;
    const float flown = (1.0f - expf(-2.6f * then)) / 2.6f;
    for (int i = 0; i < kSparks; ++i) {
      const float angle = turned + kTurn * static_cast<float>(i) / kSparks;
      const float speed = (i % 2 ? 38.0f : 24.0f) * (0.85f + 0.3f * chance(seed, base + 10 + static_cast<uint32_t>(i)));
      const Color shade = mix(color, {255, 250, 230}, i % 2 ? 0.05f : 0.35f);
      ember(x + cosf(angle) * speed * flown, y + sinf(angle) * speed * flown + 5.0f * then * then, shade,
            1.5f * std::min(1.0f, 1.8f * glow) * (1.0f - 0.35f * static_cast<float>(tail)), canvas);
    }
  }
}

// The sparks fly out of one point, stand still as digits and then rain down.
constexpr float kGatherS = 0.8f;
constexpr float kStandS = 5.2f;
constexpr float kRainS = 1.5f;

void writeYear(uint32_t seed, uint16_t year, float age, Canvas& canvas) {
  constexpr int kLeft = 12, kTop = 1;
  const float gathered = 1.0f - clamp(age / kGatherS);
  const float flown = 1.0f - gathered * gathered * gathered;
  const float falling = std::max(0.0f, age - kStandS);
  const float light = clamp(1.0f - falling / kRainS);
  int divisor = 1000;
  uint32_t number = 0;
  for (int digit = 0; digit < 4; ++digit, divisor /= 10) {
    const char16_t code = static_cast<char16_t>(u'0' + year / divisor % 10);
    const Color color = kGarland[(digit + static_cast<int>(age * 0.9f)) % kGarlandColors];
    for (int row = 0; row < kLargeRows; ++row) {
      const uint16_t bits = largeGlyphRow(code, row);
      for (int column = 0; column < kLargeColumns; ++column) {
        if (!(bits & (1U << column))) continue;
        ++number;
        const float toX = static_cast<float>(kLeft + digit * kLargeColumns + column);
        const float toY = static_cast<float>(kTop + row);
        const float weight = 9.0f + 14.0f * chance(seed, 2000 + number);
        const float x = 32.0f + (toX - 32.0f) * flown;
        const float y = 12.0f + (toY - 12.0f) * flown + weight * falling * falling;
        const float shimmer = 0.5f + 0.5f * sinf(age * 7.0f + kTurn * chance(seed, 2400 + number));
        ember(x, y, mix(color, {255, 250, 226}, 0.2f + 0.5f * shimmer), 1.1f * light, canvas);
      }
    }
  }
}

void countDown(uint32_t leftMs, Canvas& canvas) {
  const uint32_t second = (leftMs + 999U) / 1000U;
  const float since = 1.0f - static_cast<float>(leftMs - (second - 1U) * 1000U) / 1000.0f;  // of this second
  const bool last = second <= 10;
  const int size = last ? 2 : 1;
  const int digits = second >= 10 ? 2 : 1;
  const Color hot = mix({255, 236, 150}, {255, 64, 40}, since);
  const Color cool = mix({214, 226, 255}, {108, 138, 236}, since);
  const int left = 32 - digits * kLargeColumns * size / 2;
  const int top = last ? -5 : 1;
  for (int digit = 0; digit < digits; ++digit) {
    const uint32_t value = digits == 2 && digit == 0 ? second / 10U : second % 10U;
    for (int row = 0; row < kLargeRows; ++row) {
      const uint16_t bits = largeGlyphRow(static_cast<char16_t>(u'0' + value), row);
      for (int column = 0; column < kLargeColumns; ++column) {
        if (!(bits & (1U << column))) continue;
        for (int j = 0; j < size; ++j) {
          for (int i = 0; i < size; ++i) {
            canvas.blend(left + (digit * kLargeColumns + column) * size + i, top + row * size + j, last ? hot : cool, 1.0f);
          }
        }
      }
    }
  }
}

// How the new year goes on and on: the year, the wish, a salute, and again.
constexpr float kRoundS = 16.0f;
constexpr float kWishFromS = 7.2f;
constexpr float kWishToS = 11.6f;
constexpr float kRocketEveryS = 0.7f;

void celebrate(const NewYear& night, float seconds, Canvas& canvas) {
  const float round = seconds - floorf(seconds / kRoundS) * kRoundS;
  const bool writes = night.year != 0 && round < kStandS + kRainS;
  const bool wishes = round >= kWishFromS && round < kWishToS;
  const int newest = static_cast<int>(seconds / kRocketEveryS);
  for (int number = std::max(0, newest - 3); number <= newest; ++number) {
    const float age = seconds - static_cast<float>(number) * kRocketEveryS;
    // Where a rocket goes is decided when it starts, otherwise it would jump in its flight.
    const float started = static_cast<float>(number) * kRocketEveryS;
    const float then = started - floorf(started / kRoundS) * kRoundS;
    const bool aside = (night.year != 0 && (then < kStandS + kRainS || then > kRoundS - 2.0f)) ||
                       (then + 2.0f >= kWishFromS && then < kWishToS);
    if (age < kRiseS + kBurstS) rocket(night.seed, static_cast<uint32_t>(number), age, aside, canvas);
  }
  if (writes) writeYear(night.seed, night.year, round, canvas);
  if (wishes) {
    const float light = std::min(clamp((round - kWishFromS) / 0.5f), clamp((kWishToS - round) / 0.5f));
    paintSmallLine(u"С НОВЫМ", 2, kGold, light, canvas);
    paintSmallLine(u"ГОДОМ!", 12, kGold, light, canvas);
  }
}

}  // namespace

void NewYear::paint(uint32_t elapsedMs, Canvas& canvas) const {
  const float seconds = static_cast<float>(elapsedMs) / 1000.0f;
  sky(seed, seconds, canvas);
  const bool old = elapsedMs < countdownMs;
  if (!old) celebrate(*this, static_cast<float>(elapsedMs - countdownMs) / 1000.0f, canvas);
  land(canvas);
  house(seconds, canvas);
  const float since = seconds - static_cast<float>(countdownMs) / 1000.0f;
  if (isMorozBehindTree(since)) paintMoroz(since, canvas);
  tree(seconds, canvas);
  if (!isMorozBehindTree(since)) paintMoroz(since, canvas);
  snowfall(seed, seconds, canvas);
  if (old) countDown(countdownMs - elapsedMs, canvas);
}

bool isNewYearNear(const std::tm& wall, uint32_t millisecond, int32_t& untilMs, uint16_t& year) {
  const int32_t ofDay = ((wall.tm_hour * 60 + wall.tm_min) * 60 + wall.tm_sec) * 1000 + static_cast<int32_t>(millisecond);
  constexpr int32_t kDay = 24 * 60 * 60 * 1000;
  if (wall.tm_mon == 11 && wall.tm_mday == 31 && ofDay >= kDay - kNewYearBeforeMs) {
    untilMs = kDay - ofDay;
    year = static_cast<uint16_t>(wall.tm_year + 1901);
    return true;
  }
  if (wall.tm_mon == 0 && wall.tm_mday == 1 && ofDay < kNewYearAfterMs) {
    untilMs = -ofDay;
    year = static_cast<uint16_t>(wall.tm_year + 1900);
    return true;
  }
  return false;
}

}  // namespace igortret::display

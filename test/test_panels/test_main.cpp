#include <unity.h>

#include <stdio.h>

#include <vector>

#include "PanelCheck.h"
#include "PanelLink.h"
#include "PanelMap.h"
#include "PowerBudget.h"

using igortret::PanelLink;
using igortret::PanelMap;
using igortret::PowerBudget;

namespace {

constexpr int kSide = PanelMap::kSide;

void test_every_pixel_has_its_own_light_however_the_panels_hang() {
  for (int way = 0; way < 32; ++way) {
    PanelMap map;
    map.quarterTurns = static_cast<uint8_t>(way & 3);
    map.firstIsLower = (way & 4) != 0;
    map.upperIsTurned = (way & 8) != 0;
    map.lowerIsTurned = (way & 16) != 0;
    std::vector<bool> taken(static_cast<size_t>(2 * kSide * PanelMap::kRows), false);
    for (int row = 0; row < kSide; ++row) {
      for (int column = 0; column < kSide; ++column) {
        const PanelMap::Place place = map.onChain(column, row);
        TEST_ASSERT_TRUE(place.column >= 0 && place.column < 2 * kSide);
        TEST_ASSERT_TRUE(place.row >= 0 && place.row < PanelMap::kRows);
        const size_t light = static_cast<size_t>(place.row * 2 * kSide + place.column);
        TEST_ASSERT_FALSE(taken[light]);
        taken[light] = true;
      }
    }
  }
}

void test_a_walk_over_a_panel_meets_the_same_lights() {
  for (int way = 0; way < 32; ++way) {
    PanelMap map;
    map.quarterTurns = static_cast<uint8_t>(way & 3);
    map.firstIsLower = (way & 4) != 0;
    map.upperIsTurned = (way & 8) != 0;
    map.lowerIsTurned = (way & 16) != 0;
    for (int panel = 0; panel < 2; ++panel) {
      const PanelMap::Walk walk = map.walk(panel);
      for (int row = 0; row < PanelMap::kRows; ++row) {
        for (int step = 0; step < kSide; ++step) {
          const PanelMap::Place place =
              map.onChain(walk.first.column + step * walk.alongRow.column + row * walk.toNextRow.column,
                          walk.first.row + step * walk.alongRow.row + row * walk.toNextRow.row);
          TEST_ASSERT_EQUAL_INT(panel * kSide + step, place.column);
          TEST_ASSERT_EQUAL_INT(row, place.row);
        }
      }
    }
  }
}

void expectPlace(const PanelMap& map, int column, int row, int chainColumn, int chainRow) {
  const PanelMap::Place place = map.onChain(column, row);
  TEST_ASSERT_EQUAL_INT(chainColumn, place.column);
  TEST_ASSERT_EQUAL_INT(chainRow, place.row);
}

// Seen on the first photograph of the mirror: with a map of another kind the chin was above and
// upright, and the forehead below and upside down.
void test_by_default_the_picture_is_upright_on_the_mirror_as_it_stands() {
  const PanelMap map;
  expectPlace(map, 0, 0, 127, 31);
  expectPlace(map, 63, 31, 64, 0);
  expectPlace(map, 0, 32, 63, 31);
  expectPlace(map, 63, 63, 0, 0);
}

void test_a_panel_may_hang_upside_down_or_be_the_other_one() {
  PanelMap map;
  map.quarterTurns = 0;
  map.lowerIsTurned = true;
  expectPlace(map, 0, 0, 0, 0);
  expectPlace(map, 0, 32, 127, 31);
  map.firstIsLower = true;
  expectPlace(map, 0, 0, 64, 0);
  expectPlace(map, 0, 32, 63, 31);
}

void test_the_picture_stands_upright_when_the_mirror_is_turned() {
  PanelMap map;
  map.quarterTurns = 1;  // The upper edge of the panels is on the right now.
  expectPlace(map, 63, 0, 0, 0);
  expectPlace(map, 63, 63, 63, 0);
  map.quarterTurns = 2;
  expectPlace(map, 63, 63, 0, 0);
  map.quarterTurns = 3;
  expectPlace(map, 0, 63, 0, 0);
}

void test_the_clock_of_the_panels_is_divided_from_the_one_of_the_chip() {
  PanelLink link;
  TEST_ASSERT_EQUAL_UINT32(4, link.clockDivider());
  link.clockKhz = PanelLink::kFastestKhz;
  TEST_ASSERT_EQUAL_UINT32(2, link.clockDivider());
  link.clockKhz = 2500;
  TEST_ASSERT_EQUAL_UINT32(16, link.clockDivider());
  link.clockKhz = PanelLink::kSlowestKhz;
  TEST_ASSERT_EQUAL_UINT32(40, link.clockDivider());
}

void test_the_check_goes_through_all_the_ways_and_begins_again() {
  namespace check = igortret::panelcheck;
  for (int number = 1; number <= check::kWays; ++number) {
    const uint32_t start = static_cast<uint32_t>(number - 1) * check::kWayMs;
    TEST_ASSERT_EQUAL_INT(number, check::wayAt(start));
    TEST_ASSERT_EQUAL_INT(number, check::wayAt(start + check::kWayMs - 1));
  }
  TEST_ASSERT_EQUAL_INT(1, check::wayAt(check::kWays * check::kWayMs));
}

void test_the_check_shows_pure_colours_and_the_same_on_both_panels() {
  static igortret::face::Canvas canvas;
  igortret::panelcheck::paint(1, canvas);
  int lit = 0;
  for (int row = 0; row < PanelMap::kRows; ++row) {
    for (int column = 0; column < kSide; ++column) {
      const igortret::face::Color upper = canvas.at(column, row);
      const igortret::face::Color lower = canvas.at(column, row + PanelMap::kRows);
      TEST_ASSERT_TRUE(upper.r == lower.r && upper.g == lower.g && upper.b == lower.b);
      lit += upper.r + upper.g + upper.b > 0 ? 1 : 0;
    }
  }
  TEST_ASSERT_GREATER_THAN(PanelMap::kRows * 44, lit);
  const igortret::face::Color red = canvas.at(20, 0);
  TEST_ASSERT_TRUE(red.r == 255 && red.g == 0 && red.b == 0);
  const igortret::face::Color white = canvas.at(63, 0);
  TEST_ASSERT_TRUE(white.r == 255 && white.g == 255 && white.b == 255);
}

void test_a_dark_picture_keeps_its_brightness() {
  PowerBudget budget(8000, 3000);
  constexpr uint32_t kPixels = 4096;
  const uint32_t quarter = kPixels * 3 * 255 / 4;
  TEST_ASSERT_EQUAL_UINT8(255, budget.allow(quarter, kPixels, 255));
  TEST_ASSERT_EQUAL_UINT32(2000, budget.milliamps());
}

void test_a_bright_one_is_dimmed_as_much_as_it_takes() {
  PowerBudget budget(8000, 3000);
  constexpr uint32_t kPixels = 4096;
  const uint32_t white = kPixels * 3 * 255;
  TEST_ASSERT_EQUAL_UINT8(95, budget.allow(white, kPixels, 255));
  TEST_ASSERT_EQUAL_UINT32(2980, budget.milliamps());
  TEST_ASSERT_EQUAL_UINT8(95, budget.allow(white, kPixels, 128));
  TEST_ASSERT_EQUAL_UINT8(60, budget.allow(white, kPixels, 60));
  TEST_ASSERT_EQUAL_UINT8(255, budget.allow(0, 0, 255));
}

void test_a_fraction_of_a_milliamp_above_the_limit_is_not_rounded_away() {
  constexpr uint16_t pixels = 4096;
  PowerBudget budget(8000, 2200);
  // 2245 white pixels on a black canvas at brightness 128 ask for about 2200.98 mA.
  TEST_ASSERT_EQUAL_UINT8(127, budget.allow(2245U * 3U * 255U, pixels, 128));
}

void test_an_exactly_affordable_frame_is_not_dimmed() {
  PowerBudget budget(8000, 2200);
  constexpr uint32_t boundary = 861696;  // RGB channel sum at exactly 2200 mA at brightness 255.
  TEST_ASSERT_EQUAL_UINT8(255, budget.allow(boundary - 1, 4096, 255));
  TEST_ASSERT_EQUAL_UINT8(255, budget.allow(boundary, 4096, 255));
  TEST_ASSERT_EQUAL_UINT32(2200, budget.milliamps());
  TEST_ASSERT_EQUAL_UINT8(254, budget.allow(boundary + 1, 4096, 255));
}

void test_the_report_uses_the_brightness_sent_to_the_panels() {
  PowerBudget budget(8000, 2200);
  const uint32_t allWhite = 3U * 255U * 4096U;
  TEST_ASSERT_EQUAL_UINT8(70, budget.allow(allWhite, 4096, 255));
  TEST_ASSERT_EQUAL_UINT32(2196, budget.milliamps());
  TEST_ASSERT_EQUAL_UINT8(61, budget.allow(0, 4096, 61));
  TEST_ASSERT_EQUAL_UINT32(0, budget.milliamps());
}

void test_a_zero_budget_does_not_pass_a_dim_but_nonblack_frame() {
  PowerBudget budget(8000, 0);
  TEST_ASSERT_EQUAL_UINT8(0, budget.allow(1, 4096, 255));
  TEST_ASSERT_EQUAL_UINT32(0, budget.milliamps());
  TEST_ASSERT_EQUAL_UINT8(255, budget.allow(0, 4096, 255));
  TEST_ASSERT_EQUAL_UINT8(0, budget.allow(128, 4096, 0));
  PowerBudget noLoad(0, 0);
  TEST_ASSERT_EQUAL_UINT8(255, noLoad.allow(765, 1, 255));
  TEST_ASSERT_EQUAL_UINT32(0, noLoad.milliamps());
}

void test_every_panel_fill_and_brightness_get_the_brightest_affordable_level() {
  constexpr uint16_t pixels = 4096;
  constexpr uint32_t fullCurrent = 8000;
  constexpr uint32_t limit = 2200;
  PowerBudget budget(fullCurrent, limit);
  // Oracle in physical terms: each lit pixel is fully white. Check both the inequality and
  // the *next* level, rather than duplicating allow()'s calculation of a brightness.
  for (uint32_t lit = 0; lit <= pixels; ++lit) {
    for (unsigned requested = 0; requested <= 255; ++requested) {
      const unsigned got = budget.allow(765U * lit, pixels, static_cast<uint8_t>(requested));
      const uint64_t load = uint64_t(fullCurrent) * lit * got;
      const uint64_t oneLevel = uint64_t(fullCurrent) * lit;
      constexpr uint64_t denom = uint64_t(pixels) * 255;
      if (got > requested || load > limit * denom || (got < requested && load + oneLevel <= limit * denom) ||
          budget.milliamps() != load / denom) {
        char message[96];
        snprintf(message, sizeof(message), "white pixels=%lu, requested=%u, applied=%u",
                 static_cast<unsigned long>(lit), requested, got);
        TEST_FAIL_MESSAGE(message);
      }
    }
  }
}

void test_the_largest_supported_canvas_and_ratings_keep_their_precision() {
  constexpr uint16_t pixels = UINT16_MAX;
  const uint32_t allWhite = 3U * 255U * pixels;
  PowerBudget uncut(UINT16_MAX, UINT16_MAX);
  TEST_ASSERT_EQUAL_UINT8(255, uncut.allow(allWhite, pixels, 255));
  TEST_ASSERT_EQUAL_UINT32(65535, uncut.milliamps());
  PowerBudget capped(UINT16_MAX, 32767);
  TEST_ASSERT_EQUAL_UINT8(127, capped.allow(allWhite, pixels, 255));
  TEST_ASSERT_EQUAL_UINT32(32639, capped.milliamps());
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_every_pixel_has_its_own_light_however_the_panels_hang);
  RUN_TEST(test_a_walk_over_a_panel_meets_the_same_lights);
  RUN_TEST(test_by_default_the_picture_is_upright_on_the_mirror_as_it_stands);
  RUN_TEST(test_a_panel_may_hang_upside_down_or_be_the_other_one);
  RUN_TEST(test_the_picture_stands_upright_when_the_mirror_is_turned);
  RUN_TEST(test_the_clock_of_the_panels_is_divided_from_the_one_of_the_chip);
  RUN_TEST(test_the_check_goes_through_all_the_ways_and_begins_again);
  RUN_TEST(test_the_check_shows_pure_colours_and_the_same_on_both_panels);
  RUN_TEST(test_a_dark_picture_keeps_its_brightness);
  RUN_TEST(test_a_bright_one_is_dimmed_as_much_as_it_takes);
  RUN_TEST(test_a_fraction_of_a_milliamp_above_the_limit_is_not_rounded_away);
  RUN_TEST(test_an_exactly_affordable_frame_is_not_dimmed);
  RUN_TEST(test_the_report_uses_the_brightness_sent_to_the_panels);
  RUN_TEST(test_a_zero_budget_does_not_pass_a_dim_but_nonblack_frame);
  RUN_TEST(test_every_panel_fill_and_brightness_get_the_brightest_affordable_level);
  RUN_TEST(test_the_largest_supported_canvas_and_ratings_keep_their_precision);
  return UNITY_END();
}

#include <unity.h>

#include <string.h>

#include <string>
#include <utility>
#include <vector>

#include "display/DisplayRequest.h"
#include "display/NewYear.h"
#include "display/TextCard.h"
#include "display/WordBreak.h"

using igortret::display::DisplayRequest;
using igortret::display::TextCard;
using igortret::face::Canvas;
using igortret::face::Color;

namespace {

bool read(const char* text, DisplayRequest& request) {
  std::string body = text;
  std::string problem;
  const bool understood = igortret::display::readDisplayRequest(body, request, problem);
  TEST_ASSERT_EQUAL_INT(understood ? 1 : 0, problem.empty() ? 1 : 0);
  return understood;
}

int litPixels(const Canvas& canvas) {
  int lit = 0;
  for (int y = 0; y < Canvas::kSize; ++y) {
    for (int x = 0; x < Canvas::kSize; ++x) {
      const Color color = canvas.at(x, y);
      lit += color.r + color.g + color.b > 0 ? 1 : 0;
    }
  }
  return lit;
}

std::string toUtf8(const std::u16string& text) {
  std::string bytes;
  for (const char16_t code : text) {
    if (code < 0x80) {
      bytes += static_cast<char>(code);
    } else if (code < 0x800) {
      bytes += static_cast<char>(0xc0 | (code >> 6));
      bytes += static_cast<char>(0x80 | (code & 0x3f));
    } else {
      bytes += static_cast<char>(0xe0 | (code >> 12));
      bytes += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
      bytes += static_cast<char>(0x80 | (code & 0x3f));
    }
  }
  return bytes;
}

// The first and the last lit column and row.
struct Bounds {
  int left = Canvas::kSize;
  int right = -1;
  int top = Canvas::kSize;
  int bottom = -1;
};

Bounds boundsOf(const Canvas& canvas) {
  Bounds bounds;
  for (int y = 0; y < Canvas::kSize; ++y) {
    for (int x = 0; x < Canvas::kSize; ++x) {
      const Color color = canvas.at(x, y);
      if (color.r + color.g + color.b > 0) {
        bounds.left = x < bounds.left ? x : bounds.left;
        bounds.right = x > bounds.right ? x : bounds.right;
        bounds.top = y < bounds.top ? y : bounds.top;
        bounds.bottom = y > bounds.bottom ? y : bounds.bottom;
      }
    }
  }
  return bounds;
}

void test_words_are_shown_for_a_while_in_a_warm_light() {
  DisplayRequest request;
  TEST_ASSERT_TRUE(read(R"({"text": "Привет, Шифу!"})", request));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DisplayRequest::Kind::kText), static_cast<int>(request.kind));
  TEST_ASSERT_EQUAL_UINT32(0, request.forMs);  // until the next request
  TEST_ASSERT_EQUAL_UINT8(255, request.color.r);
  TEST_ASSERT_EQUAL_UINT32(1, request.card.pageCount());
}

void test_colour_and_time_may_be_given() {
  DisplayRequest request;
  TEST_ASSERT_TRUE(read(R"({"text": "Ужин", "color": "#67dbFF", "seconds": 2.5})", request));
  TEST_ASSERT_EQUAL_UINT8(0x67, request.color.r);
  TEST_ASSERT_EQUAL_UINT8(0xDB, request.color.g);
  TEST_ASSERT_EQUAL_UINT8(0xFF, request.color.b);
  TEST_ASSERT_EQUAL_UINT32(2500, request.forMs);
  TEST_ASSERT_TRUE(read(R"({"dark": true, "seconds": 0})", request));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DisplayRequest::Kind::kDark), static_cast<int>(request.kind));
  TEST_ASSERT_EQUAL_UINT32(0, request.forMs);
  TEST_ASSERT_TRUE(read(R"({"clear": true})", request));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DisplayRequest::Kind::kDark), static_cast<int>(request.kind));
  TEST_ASSERT_EQUAL_UINT32(0, request.forMs);
  TEST_ASSERT_TRUE(read(R"({"face": true})", request));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(DisplayRequest::Kind::kFace), static_cast<int>(request.kind));
}

void test_a_long_text_turns_pages() {
  DisplayRequest request;
  TEST_ASSERT_TRUE(read(R"({"text": "Купить хлеб, молоко, чай с чабрецом, мёд, сыр, яблоки и печенье к чаю для всех, кто придёт вечером в гости"})", request));
  TEST_ASSERT_TRUE(request.card.pageCount() > 1);
  TEST_ASSERT_EQUAL_UINT32(0, request.forMs);
}

void test_a_field_it_does_not_know_is_named() {
  DisplayRequest request;
  std::string problem;
  std::string body = R"({"text": "a", "colour": "#ffffff"})";
  TEST_ASSERT_FALSE(igortret::display::readDisplayRequest(body, request, problem));
  TEST_ASSERT_EQUAL_STRING("no such field: colour", problem.c_str());
  body = R"({"picture": {"width": 1, "height": 1, "rgb": "AAAA", "x\"y": 1}})";
  TEST_ASSERT_FALSE(igortret::display::readDisplayRequest(body, request, problem));
  TEST_ASSERT_EQUAL_STRING("no such field in picture: x?y", problem.c_str());
}

void test_what_makes_no_sense_is_refused() {
  DisplayRequest request;
  for (const char* body : {"", "[]", "{}", R"({"text": "a", "dark": true})", R"({"text": 5})", R"({"text": "   "})",
                           R"({"text": "a", "color": "red"})", R"({"text": "a", "color": "#12345g"})",
                           R"({"text": "a", "seconds": -1})", R"({"text": "a", "seconds": 90000})",
                           R"({"picture": {"width": 2, "height": 2, "rgb": "AAAA"}})",
                           R"({"picture": {"width": 33, "height": 1, "rgb": "AAAA"}})",
                           R"({"picture": {"width": 1, "height": 1, "rgb": "A*AA"}})"}) {
    TEST_ASSERT_FALSE_MESSAGE(read(body, request), body);
  }
  std::string tooLong = R"({"text": ")";
  tooLong += std::string(121, 'a');
  tooLong += "\"}";
  TEST_ASSERT_FALSE(read(tooLong.c_str(), request));
  TEST_ASSERT_FALSE(read("{\"text\": \"\xD0\"}", request));  // half of a Russian letter
}

void test_base64_is_read_and_written_back() {
  std::vector<uint8_t> bytes;
  TEST_ASSERT_TRUE(igortret::display::decodeBase64("TWFu", 4, bytes));
  TEST_ASSERT_EQUAL_STRING("Man", std::string(bytes.begin(), bytes.end()).c_str());
  TEST_ASSERT_TRUE(igortret::display::decodeBase64("TWE=", 4, bytes));
  TEST_ASSERT_EQUAL_STRING("Ma", std::string(bytes.begin(), bytes.end()).c_str());
  TEST_ASSERT_TRUE(igortret::display::decodeBase64("TQ", 2, bytes));
  TEST_ASSERT_EQUAL_STRING("M", std::string(bytes.begin(), bytes.end()).c_str());
  TEST_ASSERT_FALSE(igortret::display::decodeBase64("T", 1, bytes));
  const uint8_t data[] = {0, 1, 2, 250, 251, 252, 253};
  const std::string text = igortret::display::encodeBase64(data, sizeof(data));
  TEST_ASSERT_TRUE(igortret::display::decodeBase64(text.c_str(), text.size(), bytes));
  TEST_ASSERT_EQUAL_UINT32(sizeof(data), bytes.size());
  TEST_ASSERT_EQUAL_MEMORY(data, bytes.data(), sizeof(data));
}

void test_a_small_picture_is_made_as_big_as_the_screen_allows() {
  DisplayRequest request;
  // Two by one: red and blue.
  TEST_ASSERT_TRUE(read(R"({"picture": {"width": 2, "height": 1, "rgb": "/wAAAAD/"}})", request));
  static Canvas canvas;
  igortret::display::paintPicture(request, canvas);
  const Bounds bounds = boundsOf(canvas);
  TEST_ASSERT_EQUAL_INT(0, bounds.left);
  TEST_ASSERT_EQUAL_INT(63, bounds.right);
  TEST_ASSERT_EQUAL_INT(16, bounds.top);
  TEST_ASSERT_EQUAL_INT(47, bounds.bottom);
  TEST_ASSERT_EQUAL_UINT8(255, canvas.at(10, 20).r);
  TEST_ASSERT_EQUAL_UINT8(255, canvas.at(50, 20).b);
  TEST_ASSERT_EQUAL_UINT8(0, canvas.at(50, 20).r);
}

void test_a_big_picture_comes_as_a_file() {
  using igortret::display::describeUpload;
  DisplayRequest request;
  std::string problem;
  std::vector<uint8_t> pixels(64 * 64 * 3, 7);
  TEST_ASSERT_TRUE(describeUpload(pixels.size(), "64", "64", "30", request, problem));
  TEST_ASSERT_EQUAL_UINT32(30000, request.forMs);
  TEST_ASSERT_EQUAL_UINT8(64, request.width);
  TEST_ASSERT_TRUE(request.rgb.empty());
  static Canvas canvas;
  igortret::display::paintPicture(request, canvas, pixels.data());
  TEST_ASSERT_EQUAL_UINT8(7, canvas.at(63, 63).g);
  TEST_ASSERT_TRUE(describeUpload(20 * 20 * 3, nullptr, nullptr, nullptr, request, problem));
  TEST_ASSERT_EQUAL_UINT8(20, request.height);
  TEST_ASSERT_EQUAL_UINT32(0, request.forMs);
  TEST_ASSERT_TRUE(describeUpload(32 * 64 * 3, "32", "64", "1.2", request, problem));
  TEST_ASSERT_EQUAL_UINT32(1200, request.forMs);
  TEST_ASSERT_FALSE(describeUpload(64 * 63 * 3, "64", "64", "10", request, problem));
  TEST_ASSERT_FALSE(describeUpload(65 * 65 * 3, "65", "65", "10", request, problem));
  TEST_ASSERT_FALSE(describeUpload(100, nullptr, nullptr, nullptr, request, problem));
}

void test_malformed_queries_cannot_leave_a_picture_up_forever() {
  using igortret::display::describeUpload;
  DisplayRequest request;
  std::string problem;
  for (const auto* bad : {"", "-1", "1dog", "NaN", "infinity", "1..2", "86401", "0.0001"}) {
    TEST_ASSERT_FALSE_MESSAGE(describeUpload(3, "1", "1", bad, request, problem), bad);
  }
  for (const auto* bad : {"", "-1", "1.0", "1dog", "0", "99999999999999"}) {
    TEST_ASSERT_FALSE_MESSAGE(describeUpload(3, bad, "1", "0", request, problem), bad);
  }
  TEST_ASSERT_FALSE(describeUpload(3, "1", nullptr, nullptr, request, problem));
  TEST_ASSERT_TRUE(describeUpload(3, "1", "1", "0", request, problem));
  TEST_ASSERT_TRUE(describeUpload(3, "1", "1", "86400", request, problem));
}

void test_commands_are_unambiguous_and_typed() {
  DisplayRequest request;
  for (const auto* body : {R"({"face":false,"text":"no"})", R"({"text":"no","color":null})",
                           R"({"text":"no","seconds":null})", R"({"text":"no","seconds":"15"})",
                           R"({"text":"xy\u0000z"})", R"({"text":"hi","clear":false})",
                           R"({"text":"no","picture":null})", R"({"face":true,"seconds":20})",
                           R"({"clear":true,"color":"#fffaaa"})", R"({"face":1})",
                           R"({"picture":{"width":1.2,"height":1,"rgb":"AAAA"}})"}) {
    TEST_ASSERT_FALSE_MESSAGE(read(body, request), body);
  }
}

void test_scene_contains_only_art_direction() {
  DisplayRequest request;
  TEST_ASSERT_TRUE(read(R"({"scene":{"theme":"victory","seed":0}})", request));
  TEST_ASSERT_EQUAL_STRING("scene", igortret::display::kindName(request.kind));
  TEST_ASSERT_EQUAL_UINT32(15000, request.forMs);
  TEST_ASSERT_TRUE(read(R"({"scene":{"theme":"support","seed":4294967295},"seconds":12})", request));
  TEST_ASSERT_EQUAL_UINT32(12000, request.forMs);
  TEST_ASSERT_EQUAL_UINT32(0xffffffff, request.scene.seed);
  for (const auto* body : {R"({"scene":{"theme":"victory"}})", R"({"scene":{"theme":"missing","seed":3}})",
                           R"({"scene":{"theme":"victory","seed":-1}})", R"({"scene":{"theme":"support","seed":1.2}})",
                           R"({"scene":{"theme":"support","seed":1,"name":"demo"}})",
                           R"({"scene":{"theme":"victory","seed":1},"text":"demo"})"}) {
    TEST_ASSERT_FALSE_MESSAGE(read(body, request), body);
  }
}

void test_both_families_of_postcards_animate_deterministically() {
  using igortret::display::Postcard;
  static Canvas a;
  static Canvas b;
  for (auto theme : {Postcard::Theme::kVictory, Postcard::Theme::kSupport}) {
    for (unsigned n = 0; n < 6; ++n) {
      Postcard scene{theme, n};
      scene.paint(1000, a);
      scene.paint(1000, b);
      TEST_ASSERT_EQUAL_MEMORY(&a, &b, sizeof(a));
      scene.paint(1900, b);
      TEST_ASSERT_NOT_EQUAL(0, memcmp(&a, &b, sizeof(a)));
      ++scene.seed;
      scene.paint(1000, b);
      TEST_ASSERT_NOT_EQUAL(0, memcmp(&a, &b, sizeof(a)));
    }
  }
}

void test_the_night_of_the_new_year_may_be_asked_for() {
  using igortret::display::Postcard;
  DisplayRequest request;
  TEST_ASSERT_TRUE(read(R"({"scene":{"theme":"newyear","seed":7}})", request));
  TEST_ASSERT_TRUE(request.scene.theme == Postcard::Theme::kNewYear);
  TEST_ASSERT_EQUAL_UINT32(0, request.scene.countdownMs);
  TEST_ASSERT_EQUAL_UINT32(60000, request.forMs);
  TEST_ASSERT_TRUE(read(R"({"scene":{"theme":"newyear","seed":7,"countdown":10}})", request));
  TEST_ASSERT_EQUAL_UINT32(10000, request.scene.countdownMs);
  TEST_ASSERT_EQUAL_UINT32(70000, request.forMs);
  TEST_ASSERT_TRUE(read(R"({"scene":{"theme":"newyear","seed":7,"countdown":99},"seconds":20})", request));
  TEST_ASSERT_EQUAL_UINT32(20000, request.forMs);
  for (const auto* body : {R"({"scene":{"theme":"victory","seed":7,"countdown":10}})",
                           R"({"scene":{"theme":"newyear","seed":7,"countdown":100}})",
                           R"({"scene":{"theme":"newyear","seed":7,"countdown":-1}})",
                           R"({"scene":{"theme":"newyear","seed":7,"countdown":1.5}})",
                           R"({"scene":{"theme":"newyear","countdown":5}})"}) {
    TEST_ASSERT_FALSE_MESSAGE(read(body, request), body);
  }
}

std::tm wallAt(int year, int month, int day, int hour, int minute, int second) {
  std::tm wall = {};
  wall.tm_year = year - 1900;
  wall.tm_mon = month - 1;
  wall.tm_mday = day;
  wall.tm_hour = hour;
  wall.tm_min = minute;
  wall.tm_sec = second;
  return wall;
}

void test_the_frame_knows_when_to_greet() {
  using igortret::display::isNewYearNear;
  int32_t until = 0;
  uint16_t year = 0;
  TEST_ASSERT_FALSE(isNewYearNear(wallAt(2026, 12, 31, 23, 58, 59), 999, until, year));
  TEST_ASSERT_TRUE(isNewYearNear(wallAt(2026, 12, 31, 23, 59, 0), 0, until, year));
  TEST_ASSERT_EQUAL_INT32(60000, until);
  TEST_ASSERT_EQUAL_UINT16(2027, year);
  TEST_ASSERT_TRUE(isNewYearNear(wallAt(2026, 12, 31, 23, 59, 59), 250, until, year));
  TEST_ASSERT_EQUAL_INT32(750, until);
  TEST_ASSERT_TRUE(isNewYearNear(wallAt(2027, 1, 1, 0, 0, 0), 0, until, year));
  TEST_ASSERT_EQUAL_INT32(0, until);
  TEST_ASSERT_EQUAL_UINT16(2027, year);
  TEST_ASSERT_TRUE(isNewYearNear(wallAt(2027, 1, 1, 0, 4, 59), 999, until, year));
  TEST_ASSERT_EQUAL_INT32(-299999, until);
  TEST_ASSERT_FALSE(isNewYearNear(wallAt(2027, 1, 1, 0, 5, 0), 0, until, year));
  for (const auto& wall : {wallAt(2026, 12, 30, 23, 59, 30), wallAt(2026, 12, 31, 11, 59, 30), wallAt(2027, 1, 2, 0, 1, 0),
                           wallAt(2027, 2, 1, 0, 1, 0), wallAt(2026, 11, 30, 23, 59, 30), wallAt(2027, 1, 1, 12, 1, 0)}) {
    TEST_ASSERT_FALSE(isNewYearNear(wall, 0, until, year));
  }
}

// The sum of light in a part of the picture.
int lightIn(const Canvas& canvas, int left, int top, int right, int bottom) {
  int light = 0;
  for (int y = top; y < bottom; ++y) {
    for (int x = left; x < right; ++x) {
      const Color color = canvas.at(x, y);
      light += color.r + color.g + color.b;
    }
  }
  return light;
}

void test_the_old_year_is_counted_and_the_new_one_is_written_in_the_sky() {
  static Canvas a;
  static Canvas b;
  igortret::display::NewYear night;
  night.seed = 7;
  night.countdownMs = 12000;
  night.year = 2027;
  igortret::display::NewYear unknown = night;
  unknown.year = 0;

  // Nobody knows the new year before it comes: the picture is the same until then.
  night.paint(500, a);
  unknown.paint(500, b);
  TEST_ASSERT_EQUAL_MEMORY(&a, &b, sizeof(a));
  // The last ten seconds are twice as large.
  const int twelve = lightIn(a, 12, 0, 52, 27);
  night.paint(2500, b);
  TEST_ASSERT_TRUE(lightIn(b, 12, 0, 52, 27) > twelve + 60000);

  // Two seconds later the sparks stand as digits; without a date there is only the sky there.
  night.paint(14000, a);
  unknown.paint(14000, b);
  TEST_ASSERT_TRUE(lightIn(a, 12, 1, 52, 20) > lightIn(b, 12, 1, 52, 20) + 40000);
  night.paint(14000, b);
  TEST_ASSERT_EQUAL_MEMORY(&a, &b, sizeof(a));
  // The land is not touched by what happens above it.
  TEST_ASSERT_TRUE(lightIn(a, 0, 58, 64, 64) > 64 * 6 * 250);
}

// How many pixels of a part of the picture are as red as a coat of Grandfather Frost.
int redIn(const Canvas& canvas, int left, int top, int right, int bottom) {
  int red = 0;
  for (int y = top; y < bottom; ++y) {
    for (int x = left; x < right; ++x) {
      const Color color = canvas.at(x, y);
      red += color.r > 110 && color.g < 80 && color.b < 80;
    }
  }
  return red;
}

void test_grandfather_frost_comes_out_at_midnight_and_goes_on_dancing() {
  static Canvas canvas;
  static Canvas before;
  igortret::display::NewYear night;
  night.seed = 7;
  night.year = 2027;
  night.countdownMs = 60000;
  // Between the tree and the house: nobody is there until the last ten seconds, except for a glance.
  for (const uint32_t ms : {1000U, 20000U, 35000U, 49000U}) {
    night.paint(ms, canvas);
    TEST_ASSERT_EQUAL_INT(0, redIn(canvas, 31, 28, 42, 60));
  }
  for (const uint32_t ms : {27500U, 52000U, 59000U}) {
    night.paint(ms, canvas);
    TEST_ASSERT_TRUE(redIn(canvas, 31, 28, 42, 60) > 3);
  }
  // Then he is in front of everything, whole, and moves all the time until the picture is taken away.
  for (uint32_t ms = 61000; ms < 360000; ms += 1130) {
    night.paint(ms, before);
    night.paint(ms + 125, canvas);
    TEST_ASSERT_TRUE(redIn(canvas, 24, 30, 46, 62) > 60);
    int moved = 0;
    for (int y = 36; y < 62; ++y) {
      for (int x = 20; x < 50; ++x) moved += canvas.at(x, y).r != before.at(x, y).r;
    }
    TEST_ASSERT_TRUE(moved > 40);
  }
}

void test_any_moment_of_the_night_can_be_painted() {
  static Canvas canvas;
  for (const uint32_t seed : {0U, 7U, 0xffffffffU}) {
    igortret::display::NewYear night;
    night.seed = seed;
    night.year = 2027;
    night.countdownMs = 99000;
    for (uint32_t ms = 0; ms < 160000; ms += 730) night.paint(ms, canvas);
    night.paint(24U * 3600U * 1000U, canvas);
    TEST_ASSERT_TRUE(litPixels(canvas) > 3500);
  }
}

void test_a_short_word_is_big_and_in_the_middle() {
  TextCard card;
  const char* word = "Привет";
  TEST_ASSERT_TRUE(card.read(word, strlen(word)));
  static Canvas canvas;
  card.paint(0, Color{255, 255, 255}, canvas);
  const Bounds bounds = boundsOf(canvas);
  TEST_ASSERT_TRUE(bounds.right - bounds.left > 50);  // six letters of ten pixels
  TEST_ASSERT_TRUE(bounds.bottom - bounds.top >= 10);
  TEST_ASSERT_TRUE(bounds.left >= 1 && bounds.right <= 62);
  TEST_ASSERT_TRUE(bounds.top > 15 && bounds.bottom < 48);
}

void test_a_word_is_made_smaller_rather_than_broken() {
  TextCard card;
  const char* text = "Привет, Шифу!";  // seven letters with the comma: six go in a line of the largest
  TEST_ASSERT_TRUE(card.read(text, strlen(text)));
  static Canvas canvas;
  card.paint(0, Color{255, 255, 255}, canvas);
  const Bounds bounds = boundsOf(canvas);
  TEST_ASSERT_TRUE(bounds.bottom - bounds.top < 2 * 13);
  // A word longer than any line has to be broken, but it is still on one screen.
  const char* longWord = "Достопримечательность";
  TEST_ASSERT_TRUE(card.read(longWord, strlen(longWord)));
  TEST_ASSERT_EQUAL_UINT32(1, card.pageCount());
}

void test_lines_are_broken_between_words_and_nothing_leaves_the_screen() {
  TextCard card;
  const char* text = "Завтра снег и мороз, надень шапку";
  TEST_ASSERT_TRUE(card.read(text, strlen(text)));
  TEST_ASSERT_EQUAL_UINT32(1, card.pageCount());
  static Canvas canvas;
  card.paint(0, Color{255, 255, 255}, canvas);
  TEST_ASSERT_TRUE(litPixels(canvas) > 200);
  card.paint(5, Color{255, 255, 255}, canvas);
  TEST_ASSERT_EQUAL_INT(0, litPixels(canvas));
}

// The word in lines of `room` places, as the screen would have it.
std::u16string brokenAt(unsigned room, std::u16string word) {
  std::u16string lines;
  while (word.size() > room) {
    std::vector<uint16_t> codes(word.begin(), word.end());
    const auto at = igortret::display::breakWord(codes.data(), codes.size(), room, true);
    TEST_ASSERT_TRUE(at.keep > 0 && at.keep + at.dash <= room);
    lines += word.substr(0, at.keep) + (at.dash ? u"-" : u"") + u"/";
    word = word.substr(at.keep);
  }
  return lines + word;
}

void test_a_long_word_is_broken_at_a_syllable() {
  const struct {
    unsigned room;
    const char16_t* word;
    const char16_t* lines;
  } kWords[] = {
      {10, u"наступающим!", u"наступаю-/щим!"}, {8, u"Поздравляем", u"Поздрав-/ляем"},
      {10, u"понедельник", u"понедель-/ник"},   {10, u"температура", u"температу-/ра"},
      {4, u"например", u"на-/при-/мер"},        {10, u"подъезжайте!", u"подъезжай-/те!"},
      {10, u"сельдерюшечка", u"сельдерю-/шечка"}, {6, u"подлодка", u"под-/лодка"},
      {8, u"«Мастерская»", u"«Мастер-/ская»"},  {8, u"воробьиный", u"воробьи-/ный"},
      {10, u"celebration", u"celebra-/tion"},
      {8, u"Дед-Мороз", u"Дед-/Мороз"},         {10, u"Санкт-Петербург", u"Санкт-/Петербург"},
      {6, u"8-800-555", u"8-800-/555"},         {6, u"ррррррррр", u"ррррр-/рррр"},
  };
  std::u16string wrong;
  for (const auto& sample : kWords) {
    const std::u16string lines = brokenAt(sample.room, sample.word);
    if (lines != sample.lines) wrong += lines + u" ";
  }
  TEST_ASSERT_TRUE_MESSAGE(wrong.empty(), toUtf8(wrong).c_str());
}

void test_a_short_rest_of_a_line_is_no_place_for_a_long_word() {
  const uint16_t word[] = {u'с', u'т', u'р', u'а', u'н', u'а'};
  const auto at = igortret::display::breakWord(word, 6, 3, false);  // «ст-рана» is not Russian
  TEST_ASSERT_EQUAL_UINT32(0, at.keep);
}

void test_a_greeting_is_broken_as_a_person_would_break_it() {
  // The same picture as with the lines written by hand.
  const struct {
    const char* text;
    const char* lines;
  } kCards[] = {
      {"С наступающим!", "С насту-\nпающим!"},
      {"Дед-Мороз", "Дед-\nМороз"},
      {"Завтра снегопад", "Завтра\nснегопад"},
      {"Поздравляю с Новым годом!", "Поздравляю\nс Новым\nгодом!"},
  };
  static Canvas broken;
  static Canvas written;
  for (const auto& sample : kCards) {
    TextCard card;
    TEST_ASSERT_TRUE(card.read(sample.text, strlen(sample.text)));
    card.paint(0, Color{255, 255, 255}, broken);
    TEST_ASSERT_TRUE(card.read(sample.lines, strlen(sample.lines)));
    card.paint(0, Color{255, 255, 255}, written);
    TEST_ASSERT_TRUE(litPixels(written) > 50);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&written, &broken, sizeof(Canvas), sample.text);
  }
}

void test_letters_the_font_lacks_are_question_marks() {
  TextCard card;
  const char* text = "\xF0\x9F\x98\x80";  // a smile, which the font has not got
  TEST_ASSERT_TRUE(card.read(text, strlen(text)));
  static Canvas canvas;
  card.paint(0, Color{255, 255, 255}, canvas);
  TEST_ASSERT_TRUE(litPixels(canvas) > 10);
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_words_are_shown_for_a_while_in_a_warm_light);
  RUN_TEST(test_colour_and_time_may_be_given);
  RUN_TEST(test_a_long_text_turns_pages);
  RUN_TEST(test_a_field_it_does_not_know_is_named);
  RUN_TEST(test_what_makes_no_sense_is_refused);
  RUN_TEST(test_base64_is_read_and_written_back);
  RUN_TEST(test_a_small_picture_is_made_as_big_as_the_screen_allows);
  RUN_TEST(test_a_big_picture_comes_as_a_file);
  RUN_TEST(test_malformed_queries_cannot_leave_a_picture_up_forever);
  RUN_TEST(test_commands_are_unambiguous_and_typed);
  RUN_TEST(test_scene_contains_only_art_direction);
  RUN_TEST(test_both_families_of_postcards_animate_deterministically);
  RUN_TEST(test_the_night_of_the_new_year_may_be_asked_for);
  RUN_TEST(test_the_frame_knows_when_to_greet);
  RUN_TEST(test_the_old_year_is_counted_and_the_new_one_is_written_in_the_sky);
  RUN_TEST(test_grandfather_frost_comes_out_at_midnight_and_goes_on_dancing);
  RUN_TEST(test_any_moment_of_the_night_can_be_painted);
  RUN_TEST(test_a_short_word_is_big_and_in_the_middle);
  RUN_TEST(test_a_word_is_made_smaller_rather_than_broken);
  RUN_TEST(test_lines_are_broken_between_words_and_nothing_leaves_the_screen);
  RUN_TEST(test_a_long_word_is_broken_at_a_syllable);
  RUN_TEST(test_a_short_rest_of_a_line_is_no_place_for_a_long_word);
  RUN_TEST(test_a_greeting_is_broken_as_a_person_would_break_it);
  RUN_TEST(test_letters_the_font_lacks_are_question_marks);
  return UNITY_END();
}

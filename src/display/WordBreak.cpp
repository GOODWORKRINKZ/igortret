#include "display/WordBreak.h"

#include <algorithm>

namespace igortret::display {
namespace {
enum class Sound : uint8_t { kNone, kVowel, kConsonant, kMute };

uint16_t lower(uint16_t code) {
  if ((code >= u'A' && code <= u'Z') || (code >= u'А' && code <= u'Я')) return code + 0x20;
  return code == u'Ё' ? u'ё' : code;
}

bool among(uint16_t code, const char16_t* letters) {
  while (*letters && *letters != code) ++letters;
  return *letters != 0;
}

Sound sound(uint16_t code) {
  code = lower(code);
  if (among(code, u"аеёиоуыэюяaeiouy")) return Sound::kVowel;
  if (among(code, u"йьъ")) return Sound::kMute;
  const bool letter = (code >= u'а' && code <= u'я') || (code >= u'a' && code <= u'z');
  return letter ? Sound::kConsonant : Sound::kNone;
}

bool isLetter(uint16_t code) { return sound(code) != Sound::kNone; }

// Two consonants a syllable begins with: «на-пример», «вы-ключи», but «под-лодка».
bool together(uint16_t first, uint16_t second) {
  first = lower(first);
  second = lower(second);
  return (second == u'р' && among(first, u"бпгкдтхф")) || (second == u'л' && among(first, u"бпгкхф"));
}

// The word seen from the place `at`: how many sounds of a kind stand around it.
struct Place {
  const uint16_t* word;
  unsigned length;
  unsigned at;

  Sound before(unsigned back) const { return back <= at ? sound(word[at - back]) : Sound::kNone; }
  Sound after(unsigned ahead) const { return at + ahead < length ? sound(word[at + ahead]) : Sound::kNone; }

  bool isLegal() const {
    // Two letters and a vowel on either side, and «й», «ь», «ъ» stay with the letter before them.
    if (after(0) == Sound::kMute) return false;
    bool vowelBefore = false;
    bool vowelAfter = false;
    unsigned lettersBefore = 0;
    unsigned lettersAfter = 0;
    for (unsigned i = at; i > 0 && isLetter(word[i - 1]); --i, ++lettersBefore) {
      vowelBefore |= sound(word[i - 1]) == Sound::kVowel;
    }
    for (unsigned i = at; i < length && isLetter(word[i]); ++i, ++lettersAfter) {
      vowelAfter |= sound(word[i]) == Sound::kVowel;
    }
    return vowelBefore && vowelAfter && lettersBefore > 1 && lettersAfter > 1;
  }

  // Syllables after P. Khristov: a break comes after a mute letter, between two vowels, before the last
  // consonant of two and in the middle of a longer row of them.
  bool isSyllable() const {
    if (!isLegal()) return false;
    if (before(1) == Sound::kMute) return true;
    if (before(1) == Sound::kVowel) {
      if (after(0) == Sound::kVowel) return word[at] > 0xff;  // «по-эт», but not «celebrati-on»
      if (after(1) == Sound::kVowel) return true;
      return after(1) == Sound::kConsonant && after(2) == Sound::kVowel && together(word[at], word[at + 1]);
    }
    if (before(1) != Sound::kConsonant || after(0) != Sound::kConsonant) return false;
    if (before(2) == Sound::kVowel) {
      if (after(1) == Sound::kVowel) return !together(word[at - 1], word[at]);
      return after(1) == Sound::kConsonant && after(2) == Sound::kVowel;
    }
    return before(2) == Sound::kConsonant && before(3) == Sound::kVowel && after(1) == Sound::kConsonant &&
           after(2) == Sound::kVowel;
  }
};
}  // namespace

WordBreak breakWord(const uint16_t* word, unsigned length, unsigned room, bool must) {
  for (unsigned at = std::min(room, length - 1); at > 1; --at) {
    if (among(word[at - 1], u"-\u2013\u2014") && isLetter(word[at - 2]) && isLetter(word[at])) return {at, false, false};
  }
  for (unsigned at = std::min(room - 1, length - 1); at > 1; --at) {
    if (Place{word, length, at}.isSyllable()) return {at, true, true};
  }
  if (!must) return {};
  const unsigned at = std::min(room - 1, length - 1);
  if (at > 1 && isLetter(word[at - 1]) && isLetter(word[at])) return {at, true, true};
  return {std::min(room, length), false, true};
}

}  // namespace igortret::display

#include "EyesProtocol.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace igortret {

namespace {

constexpr size_t kLongestLine = 48;

uint8_t sumOf(const char* text, size_t length) {
  uint8_t sum = 0;
  for (size_t i = 0; i < length; ++i) {
    sum = static_cast<uint8_t>(sum + static_cast<uint8_t>(text[i]));
  }
  return sum;
}

bool readNumbers(const char* text, float* numbers, int count) {
  const char* at = text;
  for (int i = 0; i < count; ++i) {
    char* end = nullptr;
    numbers[i] = strtof(at, &end);
    if (end == at) {
      return false;
    }
    at = end;
  }
  while (*at == ' ') {
    ++at;
  }
  return *at == '\0';
}

bool isSide(float value) {
  return value >= -1.0f && value <= 1.0f;
}

}  // namespace

EyesReport readEyesLine(const char* line, size_t length) {
  EyesReport report;
  while (length > 0 && (line[length - 1] == '\r' || line[length - 1] == '\n')) {
    --length;
  }
  if (length < 4 || length >= kLongestLine || line[length - 3] != '*') {
    return report;
  }
  char text[kLongestLine];
  memcpy(text, line, length);
  text[length] = '\0';
  char* end = nullptr;
  const unsigned long declared = strtoul(text + length - 2, &end, 16);
  if (*end != '\0' || declared != sumOf(text, length - 3)) {
    return report;
  }
  text[length - 3] = '\0';

  float numbers[3];
  switch (text[0]) {
    case 'P':
      if (readNumbers(text + 1, numbers, 3) && isSide(numbers[0]) && isSide(numbers[1]) && numbers[2] >= 0.0f &&
          numbers[2] <= 1.0f) {
        report.kind = EyesReport::Kind::kPerson;
        report.x = numbers[0];
        report.y = numbers[1];
        report.size = numbers[2];
      }
      break;
    case 'N':
      if (text[1] == '\0') {
        report.kind = EyesReport::Kind::kNobody;
      }
      break;
    case 'H':
      report.kind = EyesReport::Kind::kHello;
      break;
    default:
      break;
  }
  return report;
}

size_t writeEyesLine(const char* text, char* out, size_t room) {
  const size_t length = strlen(text);
  if (length + 5 > room) {
    return 0;
  }
  const int written = snprintf(out, room, "%s*%02X\n", text, sumOf(text, length));
  return written > 0 ? static_cast<size_t>(written) : 0;
}

}  // namespace igortret

// A set of pictures instead of the camera. The computer sends them over USB, the detectors of the
// eyes answer, and the settings can be compared on the chip itself: tools/replay.py.
#include <Arduino.h>
#include <human_face_detect_mnp01.hpp>
#include <human_face_detect_msr01.hpp>

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 240;
constexpr size_t kBytes = kWidth * kHeight * sizeof(uint16_t);
constexpr uint32_t kBaud = 2000000;
constexpr uint32_t kGiveUpMs = 1500;
constexpr char kMark[] = "FRAM";  // then the number of the picture, one byte, and RGB565, high byte first
constexpr float kScales[] = {0.20f, 0.30f, 0.40f, 0.50f, 0.60f, 0.75f, 1.00f};
constexpr size_t kCount = sizeof(kScales) / sizeof(kScales[0]);

uint8_t* picture = nullptr;
HumanFaceDetectMSR01* coarse[kCount] = {};

bool take(uint8_t* to, size_t count) {
  size_t got = 0;
  uint32_t heardMs = millis();
  while (got < count) {
    const size_t some = Serial.available() > 0 ? Serial.read(to + got, count - got) : 0;
    if (some > 0) {
      got += some;
      heardMs = millis();
    } else if (millis() - heardMs > kGiveUpMs) {
      return false;
    }
  }
  return true;
}

// R number scale ms ms proposed best, then score,left,top,right,bottom of every face.
void answer(uint8_t number) {
  static HumanFaceDetectMNP01 refine(0.10f, 0.30f, 5);  // A low bar: the computer applies its own.
  auto* pixels = reinterpret_cast<uint16_t*>(picture);
  const std::vector<int> shape{kHeight, kWidth, 3};
  for (size_t k = 0; k < kCount; ++k) {
    const uint32_t fromMs = millis();
    auto& proposed = coarse[k]->infer(pixels, shape);
    const uint32_t middleMs = millis();
    float best = 0.0f;
    for (const auto& one : proposed) best = std::max(best, one.score);
    const unsigned count = proposed.size();
    auto& faces = refine.infer(pixels, shape, proposed);
    Serial.printf("R %u %.2f %u %u %u %.2f", number, static_cast<double>(kScales[k]), static_cast<unsigned>(middleMs - fromMs),
                  static_cast<unsigned>(millis() - middleMs), count, static_cast<double>(best));
    for (const auto& face : faces) {
      Serial.printf(" %.2f,%d,%d,%d,%d", static_cast<double>(face.score), face.box[0], face.box[1], face.box[2], face.box[3]);
    }
    Serial.println();
  }
  Serial.printf("D %u\n", number);
}

}  // namespace

void setup() {
  Serial.setRxBufferSize(32768);
  Serial.begin(kBaud);
  picture = static_cast<uint8_t*>(ps_malloc(kBytes));
  for (size_t k = 0; picture && k < kCount; ++k) coarse[k] = new HumanFaceDetectMSR01(0.10f, 0.50f, 10, kScales[k]);
  Serial.println(picture ? "REPLAY READY" : "REPLAY NO PSRAM");
}

void loop() {
  static char window[4] = {};
  if (!picture || Serial.available() <= 0) return;
  memmove(window, window + 1, 3);
  window[3] = static_cast<char>(Serial.read());
  if (memcmp(window, kMark, sizeof(window)) != 0) return;
  memset(window, 0, sizeof(window));
  uint8_t number = 0;
  if (take(&number, 1) && take(picture, kBytes)) {
    answer(number);
  } else {
    Serial.println("ERR short");
  }
}

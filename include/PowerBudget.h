#pragma once

#include <stdint.h>

namespace igortret {

// Keeps the picture within what the supply gives: a bright one is dimmed as a whole.
class PowerBudget {
 public:
  PowerBudget(uint32_t fullWhiteMilliamps, uint32_t maxMilliamps)
      : fullWhite_(fullWhiteMilliamps), max_(maxMilliamps) {}

  // `light` is the sum of all the channels of all the pixels. Returns the brightness to shine with.
  uint8_t allow(uint32_t light, uint32_t pixels, uint8_t brightness) {
    const uint64_t white = 3ULL * 255ULL * 255ULL * pixels;
    const uint32_t wanted = white == 0 ? 0 : static_cast<uint32_t>(static_cast<uint64_t>(fullWhite_) * light * brightness / white);
    if (wanted <= max_) {
      milliamps_ = wanted;
      return brightness;
    }
    milliamps_ = max_;
    return static_cast<uint8_t>(static_cast<uint64_t>(brightness) * max_ / wanted);
  }

  // For the last picture, by estimate.
  uint32_t milliamps() const { return milliamps_; }

 private:
  uint32_t fullWhite_;
  uint32_t max_;
  uint32_t milliamps_ = 0;
};

}  // namespace igortret

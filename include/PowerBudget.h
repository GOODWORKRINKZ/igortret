#pragma once

#include <stdint.h>

namespace igortret {

// Caps the LED current predicted from the channel sum, not a current measured at the connector.
class PowerBudget {
 public:
  PowerBudget(uint16_t fullWhiteMilliamps, uint16_t maxMilliamps)
      : fullWhite_(fullWhiteMilliamps), max_(maxMilliamps) {}

  // `light` is the sum of RGB channels after tone correction. The pixel count matches
  // FrameBuffer::size(). With 16-bit current ratings, every product below fits in 64 bits.
  uint8_t allow(uint32_t light, uint16_t pixels, uint8_t brightness) {
    const uint64_t denominator = 3ULL * 255 * 255 * pixels;
    const uint64_t perLevel = static_cast<uint64_t>(fullWhite_) * light;
    if (denominator == 0 || perLevel == 0) {
      milliamps_ = 0;
      return brightness;
    }

    // Compare before rounding to mA. On a clipped frame, floor division picks the highest
    // whole brightness level whose modeled current is still within the budget.
    const uint64_t ceiling = static_cast<uint64_t>(max_) * denominator;
    uint64_t load = perLevel * brightness;
    if (load > ceiling) {
      brightness = static_cast<uint8_t>(ceiling / perLevel);
      load = perLevel * brightness;
    }
    milliamps_ = static_cast<uint32_t>(load / denominator);
    return brightness;
  }

  // Estimated whole milliamps for the last applied level, rounded down for display only.
  uint32_t milliamps() const { return milliamps_; }

 private:
  uint16_t fullWhite_;
  uint16_t max_;
  uint32_t milliamps_ = 0;
};

}  // namespace igortret

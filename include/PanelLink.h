#pragma once

#include <stdint.h>

namespace igortret {

// How the picture is clocked into the panels. The one at the far end of the ribbon may mishear, and
// then single lights flash in wrong colours: a slower clock or the other edge of it may cure that.
struct PanelLink {
  uint16_t clockKhz = 10000;
  bool otherEdge = true;  // No repeated first column on the lower panel of this unit.
  uint8_t blanking = 2;  // clocks of darkness on both sides of a change of the row
  uint8_t drive = 3;     // how hard the pins push: a sharp edge rings on a loose ribbon

  static constexpr uint16_t kSlowestKhz = 1000;
  static constexpr uint16_t kFastestKhz = 20000;
  static constexpr uint8_t kMostBlanking = 4;
  static constexpr uint8_t kHardestDrive = 3;

  // The chip divides 40 MHz by a whole number, at least by two.
  uint32_t clockDivider() const {
    constexpr uint32_t kSourceKhz = 40000;
    return (kSourceKhz + clockKhz / 2U) / clockKhz;
  }
};

}  // namespace igortret

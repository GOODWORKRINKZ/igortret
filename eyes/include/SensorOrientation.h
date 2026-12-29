#pragma once

#include <stdint.h>

namespace igortret::eyes {

// SCCB product IDs. The firmware also checks these against the pinned esp32-camera SDK.
constexpr uint16_t kOV3660 = 0x3660;
constexpr uint16_t kOV2640 = 0x26;
constexpr uint16_t kGC2145 = 0x2145;
constexpr uint16_t kGC0308 = 0x9b;

enum class Mount { kFreenoveReference, kIgortretOV3660 };
enum class OrientationResult { kReady, kWrongSensor, kDriverError };

// These are sensor register writes: the detector must see upright pixels. They do not invert
// the direction reported over the wire. Sensor is the driver's sensor_t on the S3.
template <typename Sensor>
OrientationResult orientForDetection(Sensor& sensor, Mount mount) {
  const auto pid = sensor.id.PID;
  const bool installed = mount == Mount::kIgortretOV3660;
  if (installed && pid != kOV3660) return OrientationResult::kWrongSensor;

  // The installed module produced upright, readable text with flip on and mirror off.
  // The generic carrier keeps Freenove's reference settings, including for its own OV3660.
  const bool mirror = !installed && pid != kGC2145 && pid != kGC0308;
  const bool flip = installed || pid == kOV2640;
  if (!sensor.set_hmirror || !sensor.set_vflip || sensor.set_hmirror(&sensor, mirror) != 0 ||
      sensor.set_vflip(&sensor, flip) != 0) return OrientationResult::kDriverError;
  return OrientationResult::kReady;
}

}  // namespace igortret::eyes

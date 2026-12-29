#include <Arduino.h>
#include <esp_camera.h>
#include <human_face_detect_mnp01.hpp>
#include <human_face_detect_msr01.hpp>

#include <algorithm>

#include "Observation.h"
#include "SensorOrientation.h"

#if !defined(EYES_FREENOVE_N16R8) || !CONFIG_IDF_TARGET_ESP32S3 || !defined(BOARD_HAS_PSRAM)
#error "Select the documented Freenove ESP32-S3 N16R8 profile. Do not guess camera pins."
#endif
static_assert((EYES_INVERT_X == 0 || EYES_INVERT_X == 1) && (EYES_INVERT_Y == 0 || EYES_INVERT_Y == 1),
              "Axis inversion takes 0 or 1.");

namespace {
using igortret::EyesReport;
using igortret::eyes::Box;
using igortret::eyes::GazeTarget;
using Kind = EyesReport::Kind;
using igortret::eyes::Mount;
using igortret::eyes::OrientationResult;
static_assert(igortret::eyes::kOV3660 == OV3660_PID && igortret::eyes::kOV2640 == OV2640_PID &&
              igortret::eyes::kGC2145 == GC2145_PID && igortret::eyes::kGC0308 == GC0308_PID,
              "Check the camera product IDs against the SDK before building.");
#if defined(EYES_IGORTRET_OV3660)
constexpr Mount kMount = Mount::kIgortretOV3660;
static_assert(EYES_INVERT_X == 1, "This picture is not mirrored: without the turn the face looks away from the viewer.");
#else
constexpr Mount kMount = Mount::kFreenoveReference;
#endif

// Freenove FNK0085, N16R8 reference only. Not the display board. GPIO21 is unused on this header.
constexpr int kReportTx = 21;
constexpr uint32_t kReportBaud = 115200;
constexpr uint32_t kMinFrameMs = 125;
// The first stage shrinks the picture and finds faces of 16 of its own pixels and more. At 0.2 that is
// 80 pixels of 320, somebody with his nose at the display; at 0.4 a person two metres away is found.
// How it was chosen: README, "Насколько далеко видят глаза".
constexpr float kCoarseScale = 0.40f;
constexpr igortret::eyes::Axes kAxes{EYES_INVERT_X != 0, EYES_INVERT_Y != 0};
GazeTarget target;
bool cameraReady = false;
bool announced = false;
bool readFault = false;
uint32_t lastStartMs = 0;

camera_config_t freenoveCamera() {
  camera_config_t pins{};
  pins.pin_pwdn = -1;
  pins.pin_reset = -1;
  pins.pin_xclk = 15;
  pins.pin_sccb_sda = 4;
  pins.pin_sccb_scl = 5;
  pins.pin_d0 = 11;
  pins.pin_d1 = 9;
  pins.pin_d2 = 8;
  pins.pin_d3 = 10;
  pins.pin_d4 = 12;
  pins.pin_d5 = 18;
  pins.pin_d6 = 17;
  pins.pin_d7 = 16;
  pins.pin_vsync = 6;
  pins.pin_href = 7;
  pins.pin_pclk = 13;
  pins.xclk_freq_hz = 20000000;
  pins.ledc_timer = LEDC_TIMER_0;
  pins.ledc_channel = LEDC_CHANNEL_0;
  pins.pixel_format = PIXFORMAT_RGB565;
  pins.frame_size = FRAMESIZE_QVGA;
  // The next picture is taken while this one is being looked at; the detector always gets the latest.
  pins.fb_count = 2;
  pins.fb_location = CAMERA_FB_IN_PSRAM;
  pins.grab_mode = CAMERA_GRAB_LATEST;
  return pins;
}

void sendObservation(const EyesReport& report) {
  char line[48];
  const size_t count = igortret::eyes::encode(report, line, sizeof(line));
  if (count) Serial1.write(reinterpret_cast<const uint8_t*>(line), count);
#if EYES_REPORT_OVER_USB
  if (count) Serial.write(reinterpret_cast<const uint8_t*>(line), count);
#endif
}

#if EYES_REPORT_OVER_USB
// Numbers for tuning, instead of a picture: how light it is, how sure both stages are, how long it takes.
struct Tuning {
  uint32_t frames = 0, captureMs = 0, coarseMs = 0, refineMs = 0, proposed = 0, faces = 0, luma = 0;
  float coarseBest = 0.0f, refineBest = 0.0f;

  void tell() {
    if (frames < 8) return;
    Serial.printf("# light %u/255, coarse best %.2f (%u found), refined best %.2f (%u found), ms: frame %u, coarse %u, refine %u\n",
                  static_cast<unsigned>(luma / frames), static_cast<double>(coarseBest), static_cast<unsigned>(proposed),
                  static_cast<double>(refineBest), static_cast<unsigned>(faces), static_cast<unsigned>(captureMs / frames),
                  static_cast<unsigned>(coarseMs / frames), static_cast<unsigned>(refineMs / frames));
    *this = {};
  }
};
Tuning tuning;

uint32_t lightOf(const camera_fb_t& fb) {
  uint32_t sum = 0, count = 0;
  for (size_t at = 0; at + 1 < fb.len; at += 2 * 37) {  // Every 37th pixel; the high byte comes first.
    const uint16_t pixel = static_cast<uint16_t>(fb.buf[at] << 8 | fb.buf[at + 1]);
    sum += ((pixel >> 11) * 8 * 77 + ((pixel >> 5) & 0x3F) * 4 * 150 + (pixel & 0x1F) * 8 * 29) >> 8;
    ++count;
  }
  return count ? sum / count : 0;
}
#endif

EyesReport readFace() {
  // Keep the detector models between frames. Construct after PSRAM and the camera are ready.
  static HumanFaceDetectMSR01 coarse(0.10f, 0.50f, 10, kCoarseScale);
  static HumanFaceDetectMNP01 refine(GazeTarget::kMinScore, 0.30f, GazeTarget::kMaxBoxes);
#if EYES_REPORT_OVER_USB
  const uint32_t startedMs = millis();
#endif
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) return {};
  EyesReport observation;
  if (fb->buf && fb->format == PIXFORMAT_RGB565 && fb->width == 320 && fb->height == 240 &&
      fb->len == fb->width * fb->height * sizeof(uint16_t)) {
    auto* pixels = reinterpret_cast<uint16_t*>(fb->buf);
    const std::vector<int> shape{static_cast<int>(fb->height), static_cast<int>(fb->width), 3};
#if EYES_REPORT_OVER_USB
    tuning.captureMs += millis() - startedMs;
    tuning.luma += lightOf(*fb);
    const uint32_t coarseFromMs = millis();
#endif
    auto& proposed = coarse.infer(pixels, shape);
#if EYES_REPORT_OVER_USB
    tuning.coarseMs += millis() - coarseFromMs;
    for (const auto& one : proposed) tuning.coarseBest = std::max(tuning.coarseBest, one.score);
    tuning.proposed += proposed.size();
    const uint32_t refineFromMs = millis();
#endif
    auto& faces = refine.infer(pixels, shape, proposed);
#if EYES_REPORT_OVER_USB
    tuning.refineMs += millis() - refineFromMs;
    for (const auto& one : faces) tuning.refineBest = std::max(tuning.refineBest, one.score);
    tuning.faces += faces.size();
    ++tuning.frames;
    tuning.tell();
#endif
    Box boxes[GazeTarget::kMaxBoxes];
    size_t count = 0;
    for (const auto& face : faces) {
      if (count == GazeTarget::kMaxBoxes) break;
      if (face.box.size() != 4) continue;
      boxes[count++] = {face.box[0], face.box[1], face.box[2], face.box[3], face.score};
    }
    observation = target.observe(boxes, count, static_cast<int>(fb->width), static_cast<int>(fb->height), millis(), kAxes);
  }
  esp_camera_fb_return(fb);
  return observation;
}
}  // namespace

void setup() {
  Serial.begin(115200);  // USB-UART: health only, and with EYES_REPORT_OVER_USB the lines for the display. Never pictures.
  Serial1.begin(kReportBaud, SERIAL_8N1, -1, kReportTx);
  if (!psramFound()) {
    Serial.println("Eyes offline: camera PSRAM not found. Check the board profile.");
    return;
  }
  auto config = freenoveCamera();
  const esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Eyes offline: camera init returned 0x%x. Check the module and pins.\n", static_cast<unsigned>(err));
    return;
  }
  sensor_t* sensor = esp_camera_sensor_get();
  if (!sensor) {
    Serial.println("Eyes offline: missing sensor.");
    esp_camera_deinit();
    return;
  }
  const auto pid = sensor->id.PID;
  const auto orientation = igortret::eyes::orientForDetection(*sensor, kMount);
  if (orientation != OrientationResult::kReady) {
    if (orientation == OrientationResult::kWrongSensor) {
      Serial.printf("Eyes offline: expected OV3660, got PID 0x%04x. Check the camera profile.\n", static_cast<unsigned>(pid));
    } else {
      Serial.println("Eyes offline: sensor orientation unavailable.");
    }
    esp_camera_deinit();
    return;
  }
  Serial.printf("Eyes: sensor 0x%04x ready. Local detection only.\n", static_cast<unsigned>(pid));
  cameraReady = true;
}

void loop() {
  if (!cameraReady) {
    delay(250);
    return;
  }
  const uint32_t now = millis();
  if (now - lastStartMs < kMinFrameMs) {
    delay(2);
    return;
  }
  lastStartMs = now;
  const EyesReport report = readFace();
  if (report.kind == Kind::kNothing) {
    if (!readFault) Serial.println("Eyes: frame unavailable; no report to the display.");
    readFault = true;
  } else {
    if (!announced || readFault) {
      sendObservation({Kind::kHello});
      Serial.println("Eyes: valid frames; UART link active.");
      announced = true;
    }
    readFault = false;
    sendObservation(report);
  }
  delay(1);
}

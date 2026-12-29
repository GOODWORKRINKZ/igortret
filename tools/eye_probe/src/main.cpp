// Наблюдатель: камера ESP32-S3 по команде из порта отдаёт снимок JPEG.
// Порт: UART0 через CH343, 921600 бод. Команды — строкой:
//   info            — сенсор, PSRAM, размер кадра
//   snap            — "JPEG <байт> <ширина> <высота>\n", байты, "\nEND\n"
//   size <имя>      — QQVGA, QVGA, VGA, SVGA, XGA, HD, SXGA, UXGA
//   quality <4..63> — качество JPEG (меньше — лучше)
//   exposure auto | exposure <0..1200>   — автоэкспозиция или ручная
//   gain auto | gain <0..30>             — автоусиление или ручное
//   brightness <-2..2>, flip <0|1>, mirror <0|1>
//   defaults        — забыть настройки
// Настройки живут в NVS: открытие порта у CH343 бывает со сбросом платы, и без этого они слетали.
#include <Arduino.h>
#include <Preferences.h>

#include "esp_camera.h"

// Раскладка Freenove ESP32-S3 WROOM CAM / ESP32-S3-EYE.
static constexpr int kXclk = 15;
static constexpr int kSiod = 4;
static constexpr int kSioc = 5;
static constexpr int kD7 = 16;
static constexpr int kD6 = 17;
static constexpr int kD5 = 18;
static constexpr int kD4 = 12;
static constexpr int kD3 = 10;
static constexpr int kD2 = 8;
static constexpr int kD1 = 9;
static constexpr int kD0 = 11;
static constexpr int kVsync = 6;
static constexpr int kHref = 7;
static constexpr int kPclk = 13;

static bool cameraReady = false;
static String line;
static Preferences settings;

// OV3660 отдаёт кадр отражённым сверху вниз — так же его выправляет пример Espressif (CameraWebServer).
static void applySettings(sensor_t *sensor) {
  sensor->set_framesize(sensor, static_cast<framesize_t>(settings.getInt("size", FRAMESIZE_XGA)));
  sensor->set_quality(sensor, settings.getInt("quality", 12));
  sensor->set_vflip(sensor, settings.getInt("flip", sensor->id.PID == OV3660_PID ? 1 : 0));
  sensor->set_hmirror(sensor, settings.getInt("mirror", 0));
  sensor->set_brightness(sensor, settings.getInt("brightness", 0));
  const int exposure = settings.getInt("exposure", -1);
  sensor->set_exposure_ctrl(sensor, exposure < 0 ? 1 : 0);
  if (exposure >= 0) {
    sensor->set_aec_value(sensor, exposure);
  }
  const int gain = settings.getInt("gain", -1);
  sensor->set_gain_ctrl(sensor, gain < 0 ? 1 : 0);
  if (gain >= 0) {
    sensor->set_agc_gain(sensor, gain);
  }
}

static bool startCamera() {
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = kD0;
  config.pin_d1 = kD1;
  config.pin_d2 = kD2;
  config.pin_d3 = kD3;
  config.pin_d4 = kD4;
  config.pin_d5 = kD5;
  config.pin_d6 = kD6;
  config.pin_d7 = kD7;
  config.pin_xclk = kXclk;
  config.pin_pclk = kPclk;
  config.pin_vsync = kVsync;
  config.pin_href = kHref;
  config.pin_sccb_sda = kSiod;
  config.pin_sccb_scl = kSioc;
  config.pin_pwdn = -1;
  config.pin_reset = -1;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  // Буфер JPEG драйвер выделяет по размеру кадра при запуске: для VGA это ~60 КБ, а шумная тёмная сцена или
  // яркий экран рамки дают больше — кадр терялся. Запускаем под UXGA (PSRAM 8 МБ), работаем в VGA.
  config.frame_size = FRAMESIZE_UXGA;
  config.jpeg_quality = 12;
  config.fb_count = 2;
  config.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_LATEST;
  const esp_err_t result = esp_camera_init(&config);
  if (result != ESP_OK) {
    Serial.printf("ERR camera init 0x%x\n", static_cast<unsigned>(result));
    return false;
  }
  applySettings(esp_camera_sensor_get());
  return true;
}

static void printInfo() {
  sensor_t *sensor = cameraReady ? esp_camera_sensor_get() : nullptr;
  Serial.printf("INFO camera=%s pid=0x%04x psram=%u free_psram=%u",
                cameraReady ? "ok" : "none",
                sensor ? sensor->id.PID : 0,
                static_cast<unsigned>(ESP.getPsramSize()),
                static_cast<unsigned>(ESP.getFreePsram()));
  if (sensor) {
    Serial.printf(" framesize=%d quality=%d", sensor->status.framesize, sensor->status.quality);
  }
  Serial.print("\n");
}

static framesize_t sizeNamed(const String &name) {
  if (name == "QQVGA") return FRAMESIZE_QQVGA;
  if (name == "QVGA") return FRAMESIZE_QVGA;
  if (name == "VGA") return FRAMESIZE_VGA;
  if (name == "SVGA") return FRAMESIZE_SVGA;
  if (name == "XGA") return FRAMESIZE_XGA;
  if (name == "HD") return FRAMESIZE_HD;
  if (name == "SXGA") return FRAMESIZE_SXGA;
  if (name == "UXGA") return FRAMESIZE_UXGA;
  return FRAMESIZE_INVALID;
}

static void snap() {
  // Кадр из буфера мог сняться до команды: первый отпускаем, отдаём свежий.
  camera_fb_t *frame = esp_camera_fb_get();
  if (frame) {
    esp_camera_fb_return(frame);
  }
  frame = esp_camera_fb_get();
  if (!frame) {
    Serial.print("ERR no frame\n");
    return;
  }
  Serial.printf("JPEG %u %u %u\n", static_cast<unsigned>(frame->len), static_cast<unsigned>(frame->width),
                static_cast<unsigned>(frame->height));
  Serial.write(frame->buf, frame->len);
  Serial.print("\nEND\n");
  Serial.flush();
  esp_camera_fb_return(frame);
}

static void handle(String command) {
  command.trim();
  if (command.isEmpty()) {
    return;
  }
  const int space = command.indexOf(' ');
  const String verb = space < 0 ? command : command.substring(0, space);
  String value = space < 0 ? String() : command.substring(space + 1);
  value.trim();
  if (verb == "info") {
    printInfo();
    return;
  }
  if (!cameraReady) {
    Serial.print("ERR camera not ready\n");
    return;
  }
  sensor_t *sensor = esp_camera_sensor_get();
  if (verb == "snap") {
    snap();
    return;
  }
  if (verb == "size") {
    const framesize_t size = sizeNamed(value);
    if (size == FRAMESIZE_INVALID) {
      Serial.print("ERR size\n");
      return;
    }
    settings.putInt("size", size);
  } else if (verb == "quality") {
    settings.putInt("quality", constrain(value.toInt(), 4, 63));
  } else if (verb == "exposure") {
    settings.putInt("exposure", value == "auto" ? -1 : constrain(value.toInt(), 0, 1200));
  } else if (verb == "gain") {
    settings.putInt("gain", value == "auto" ? -1 : constrain(value.toInt(), 0, 30));
  } else if (verb == "brightness") {
    settings.putInt("brightness", constrain(value.toInt(), -2, 2));
  } else if (verb == "flip") {
    settings.putInt("flip", value.toInt() ? 1 : 0);
  } else if (verb == "mirror") {
    settings.putInt("mirror", value.toInt() ? 1 : 0);
  } else if (verb == "defaults") {
    settings.clear();
  } else {
    Serial.print("ERR unknown\n");
    return;
  }
  applySettings(sensor);
  Serial.print("OK\n");
}

void setup() {
  Serial.setRxBufferSize(1024);
  Serial.begin(921600);
  delay(200);
  settings.begin("eye", false);
  cameraReady = startCamera();
  printInfo();
  Serial.print("READY\n");
}

void loop() {
  while (Serial.available()) {
    const char next = static_cast<char>(Serial.read());
    if (next == '\n') {
      handle(line);
      line = "";
    } else if (next != '\r' && line.length() < 64) {
      line += next;
    }
  }
  delay(2);
}

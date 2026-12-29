#include <esp_wifi.h>

// The radio takes packets into the heap, up to 32 of them: 52 KB. The panels leave some 55 KB of
// memory for bytes, and a stream of pictures that got stuck in the air for a moment and then came
// all at once would take nearly all of it. The firmware is built without exceptions: whoever asks
// for memory then restarts the frame. So the radio gets a share of its own. What does not fit into
// it is lost, as it may be on any radio.
//
// Arduino offers no setting for this; the linker puts the function below in its way, see
// --wrap=esp_wifi_init in platformio.ini.
namespace {

// A frame of 64 × 64 is nine packets and is sent in one go; six more wait in the queue of the
// stream while the loop answers a browser. With twelve the answers of the browser itself were lost
// at such a moment, and every tenth page stood still for a second and a half: TCP waits that long
// before it tries again.
constexpr int kPacketsInMemory = 18;

}  // namespace

extern "C" {

esp_err_t __real_esp_wifi_init(const wifi_init_config_t* config);

esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* config) {
  wifi_init_config_t modest = *config;
  modest.dynamic_rx_buf_num = kPacketsInMemory;
  return __real_esp_wifi_init(&modest);
}

}  // extern "C"

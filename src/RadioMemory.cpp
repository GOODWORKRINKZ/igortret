#include <esp_wifi.h>

// The radio takes packets into the heap, up to 32 of them: 52 KB. The panels leave some 42 KB of
// memory for bytes, and a stream of pictures that got stuck in the air for a moment and then came
// all at once has been seen to bring it down to 3 KB. The firmware is built without exceptions:
// whoever asks for memory then restarts the frame. So the radio gets a share of its own. What does
// not fit into it is lost, as it may be on any radio, and TCP sends it again.
//
// Arduino offers no setting for this; the linker puts the function below in its way, see
// --wrap=esp_wifi_init in platformio.ini.
namespace {

// A frame of 64 × 64 is nine packets and is sent in one go.
constexpr int kPacketsInMemory = 12;

}  // namespace

extern "C" {

esp_err_t __real_esp_wifi_init(const wifi_init_config_t* config);

esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* config) {
  wifi_init_config_t modest = *config;
  modest.dynamic_rx_buf_num = kPacketsInMemory;
  return __real_esp_wifi_init(&modest);
}

}  // extern "C"

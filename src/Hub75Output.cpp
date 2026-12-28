#include "Hub75Output.h"

#include <Arduino.h>
#include <WebServer.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <driver/gpio.h>
#include <soc/gpio_sig_map.h>
#include <soc/i2s_struct.h>

#include "IgortretBoard.h"
#include "PowerBudget.h"
#include "output/LightOutput.h"

// The library writes a picture a light at a time, and takes 25 ms for that. Here it is written as
// a whole, straight into the buffer that is not on the panels now. The library keeps it private;
// an explicit instantiation is allowed to name a private member, and that is how it gets here.
frameStruct& hiddenBuffer(MatrixPanel_I2S_DMA& panels);

template <frameStruct* MatrixPanel_I2S_DMA::*kBuffer>
struct BufferKey {
  friend frameStruct& hiddenBuffer(MatrixPanel_I2S_DMA& panels) { return *(panels.*kBuffer); }
};
template struct BufferKey<&MatrixPanel_I2S_DMA::fb>;

namespace igortret {

namespace {

namespace board = config;

constexpr int kPixelsInChain = board::kPanelColumns * board::kPanelsInChain;
constexpr int kScanRows = board::kPanelRows / 2;  // The rows of both halves of a panel go in pairs.
constexpr int kPlanesInHalf = 4;
constexpr uint32_t kColorsOfTwo = 0x003F003FU;  // where the colours of two lights are in a word

MatrixPanel_I2S_DMA* panels = nullptr;
PanelLink panelLink;
PowerBudget budget(config::kFullWhiteMilliamps, config::kMaxMilliamps);
int brightnessOnPanels = -1;
uint32_t showTook = 0;
uint32_t upcoming = 0;
uint32_t presented = 0;
// The engine has one long-lived frame. Its render loop, HTTP and output are synchronous.
const lamp::FrameBuffer* latest = nullptr;

// Where the lights of a panel are in the frame of the engine, which goes down the columns.
struct Route {
  int first;
  int alongRow;
  int toNextRow;
};

constexpr int indexOf(PanelMap::Place place) {
  return place.column * PanelMap::kSide + place.row;
}

Route routeOf(const PanelMap& map, int panel) {
  const PanelMap::Walk walk = map.walk(panel);
  return Route{indexOf(walk.first), indexOf(walk.alongRow), indexOf(walk.toNextRow)};
}

Route routes[board::kPanelsInChain];

// The library knows two speeds of the clock and takes the edge once, at the start. Here both are
// set in the chip itself, and the panels may be tried in different ways without a restart.
void applyLink() {
  if (panels == nullptr) {
    return;
  }
  constexpr bool kFirstDevice = ESP32_I2S_DEVICE == I2S_NUM_0;
  i2s_dev_t& device = kFirstDevice ? I2S0 : I2S1;
  device.clkm_conf.clkm_div_num = panelLink.clockDivider();
  gpio_matrix_out(board::kClock, kFirstDevice ? I2S0O_WS_OUT_IDX : I2S1O_WS_OUT_IDX, !panelLink.otherEdge, false);
  for (const int8_t pin : {board::kR1, board::kG1, board::kB1, board::kR2, board::kG2, board::kB2, board::kA,
                           board::kB, board::kC, board::kD, board::kLatch, board::kOutputEnable, board::kClock}) {
    gpio_set_drive_capability(static_cast<gpio_num_t>(pin), static_cast<gpio_drive_cap_t>(panelLink.drive));
  }
  panels->setLatBlanking(panelLink.blanking);
  brightnessOnPanels = -1;  // The dark clocks are laid out together with the brightness.
}

// Bit k of a four-bit number goes to byte k, one byte for each plane of brightness.
constexpr uint32_t kSpread[16] = {
    0x00000000, 0x00000001, 0x00000100, 0x00000101, 0x00010000, 0x00010001, 0x00010100, 0x00010101,
    0x01000000, 0x01000001, 0x01000100, 0x01000101, 0x01010000, 0x01010001, 0x01010100, 0x01010101,
};

// Six colours of a pair of lights, laid out by planes.
struct Planes {
  uint32_t dim = 0;
  uint32_t bright = 0;

  void add(uint8_t value, int shift) {
    dim |= kSpread[value & 15U] << shift;
    bright |= kSpread[value >> 4U] << shift;
  }
};

// The eye sees dark shades apart much better than bright ones.
uint8_t toned(uint8_t value) {
  return static_cast<uint8_t>(lumConvTab[value] >> 8U);
}

uint32_t addLight(const lamp::Rgb& color, int shift, Planes& planes) {
  const uint8_t r = toned(color.r);
  const uint8_t g = toned(color.g);
  const uint8_t b = toned(color.b);
  planes.add(r, shift);
  planes.add(g, shift + 1);
  planes.add(b, shift + 2);
  return static_cast<uint32_t>(r) + g + b;
}

// Returns the sum of all the light.
uint32_t IRAM_ATTR writePicture(const lamp::Rgb* pixels, frameStruct& buffer) {
  uint32_t light = 0;
  for (int row = 0; row < kScanRows; ++row) {
    uint32_t* const words = reinterpret_cast<uint32_t*>(buffer.rowBits[static_cast<size_t>(row)]->data);
    for (int panel = 0; panel < board::kPanelsInChain; ++panel) {
      const Route& route = routes[panel];
      int upper = route.first + row * route.toNextRow;
      int lower = upper + kScanRows * route.toNextRow;
      uint32_t* word = words + panel * board::kPanelColumns / 2;
      for (int pair = 0; pair < board::kPanelColumns / 2; ++pair, ++word) {
        Planes left;
        light += addLight(pixels[upper], 0, left) + addLight(pixels[lower], 3, left);
        Planes right;
        light += addLight(pixels[upper + route.alongRow], 0, right) + addLight(pixels[lower + route.alongRow], 3, right);
        upper += 2 * route.alongRow;
        lower += 2 * route.alongRow;
        // The chip sends the upper half of a word first.
        uint32_t* plane = word;
        for (int bit = 0; bit < kPlanesInHalf * 8; bit += 8, plane += kPixelsInChain / 2) {
          *plane = (*plane & ~kColorsOfTwo) | ((left.dim >> bit) & 0x3FU) << 16U | ((right.dim >> bit) & 0x3FU);
        }
        for (int bit = 0; bit < kPlanesInHalf * 8; bit += 8, plane += kPixelsInChain / 2) {
          *plane = (*plane & ~kColorsOfTwo) | ((left.bright >> bit) & 0x3FU) << 16U | ((right.bright >> bit) & 0x3FU);
        }
      }
    }
  }
  return light;
}

}  // namespace

void stageRevision(uint32_t revision) {
  upcoming = revision;
}

uint32_t presentedRevision() {
  return presented;
}

// Do not retain a second, contiguous 12 KiB preview while compiling Lux or receiving another file.
void sendLogicalFrame(WebServer& server) {
  if (!latest) {
    server.send(503, "application/json", "{\"error\":\"no frame\"}");
    return;
  }
  constexpr int side = lamp::config::kLogicalWidth;
  constexpr int rows = 4;
  static_assert(side == lamp::config::kLogicalHeight && side % rows == 0, "expected a square panel");
  static_assert(sizeof(lamp::Rgb) == 3, "RGB888");
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(side * side * 3);
  server.send(200, "application/octet-stream", "");
  lamp::Rgb block[side * rows];
  for (int y = 0; y < side; y += rows) {
    for (int i = 0; i < side * rows; ++i) {
      block[i] = latest->getPixel(y + i / side, i % side);
    }
    server.sendContent(reinterpret_cast<const char*>(block), sizeof(block));
  }
}

void setPanelMap(const PanelMap& map) {
  for (int panel = 0; panel < board::kPanelsInChain; ++panel) {
    routes[panel] = routeOf(map, panel);
  }
}

void setPanelLink(const PanelLink& link) {
  panelLink = link;
  applyLink();
}

uint32_t estimatedMilliamps() {
  return budget.milliamps();
}

uint32_t showMicros() {
  return showTook;
}

}  // namespace igortret

namespace lamp::output {

using namespace igortret;

void begin() {
  const HUB75_I2S_CFG::i2s_pins pins = {board::kR1, board::kG1,    board::kB1,           board::kR2, board::kG2,
                                        board::kB2, board::kA,     board::kB,            board::kC,  board::kD,
                                        board::kE,  board::kLatch, board::kOutputEnable, board::kClock};
  HUB75_I2S_CFG settings(board::kPanelColumns, board::kPanelRows, board::kPanelsInChain, pins, HUB75_I2S_CFG::FM6126A);
  settings.double_buff = true;
  panels = new MatrixPanel_I2S_DMA(settings);
  if (!panels->begin()) {
    Serial.println("panels: not enough memory for the picture");
    delete panels;
    panels = nullptr;
    return;
  }
  panels->setBrightness8(0);
  panels->clearScreen();
  setPanelMap(PanelMap{});
  applyLink();
}

void show(const FrameBuffer& frame, uint8_t brightness) {
  if (panels == nullptr) {
    return;
  }
  const uint32_t startedUs = micros();
  const uint32_t light = writePicture(frame.pixels().data(), hiddenBuffer(*panels));
  const uint8_t allowed = budget.allow(light, frame.size(), brightness);
  if (allowed != brightnessOnPanels) {
    brightnessOnPanels = allowed;
    panels->setBrightness8(allowed);
  }
  panels->flipDMABuffer();
  latest = &frame;
  presented = allowed > 0 ? upcoming : 0;
  upcoming = 0;
  showTook = micros() - startedUs;
}

}  // namespace lamp::output

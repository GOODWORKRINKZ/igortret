#pragma once

#include <stdint.h>

#include "boards/PanelLayout.h"

// The frame: two HUB75 panels of 64 × 32, one above the other, and a plain ESP32.
//
// The engine counts X down the canvas and Y along it, see boards/CylinderC3.h.
namespace lamp::config {

static constexpr uint8_t kPanelWidth = 64;
static constexpr uint8_t kPanelHeight = 64;
static constexpr PanelLayout kPanels[] = {{0, false, false, false}};
static constexpr bool kCanvasIsRound = false;
static constexpr bool kHasAmbientSensor = false;

// A thermometer is not a part of the frame, but there is room for one.
static constexpr uint8_t kI2cSdaPin = 13;
static constexpr uint8_t kI2cSclPin = 14;

static constexpr uint32_t kImageChipId = 0;  // ESP32

// This starting brightness can be changed on the settings page.
static constexpr uint8_t kDefaultBrightness = 128;
static constexpr uint8_t kMaxBrightness = 255;

static constexpr char kProductName[] = "igortret";
static constexpr char kAccessPointPrefix[] = "IGORTRET";
static constexpr char kHostName[] = "igortret";  // http://igortret.local

}  // namespace lamp::config

namespace igortret::config {

// Which half of the picture each panel shows is worked out in Hub75Output.cpp.
static constexpr int kPanelColumns = 64;
static constexpr int kPanelRows = 32;
static constexpr int kPanelsInChain = 2;

// How the panels are soldered to the board.
static constexpr int8_t kR1 = 25;
static constexpr int8_t kG1 = 26;
static constexpr int8_t kB1 = 27;
static constexpr int8_t kR2 = 21;
static constexpr int8_t kG2 = 22;
static constexpr int8_t kB2 = 23;
static constexpr int8_t kA = 12;
static constexpr int8_t kB = 16;
static constexpr int8_t kC = 17;
static constexpr int8_t kD = 18;
static constexpr int8_t kE = -1;
static constexpr int8_t kLatch = 32;
static constexpr int8_t kOutputEnable = 33;
static constexpr int8_t kClock = 15;

// The camera sits on a wire and knows nothing about the network.
static constexpr int8_t kEyesRxPin = 4;
static constexpr int8_t kEyesTxPin = 19;
static constexpr uint32_t kEyesBaud = 115200;

// Estimated LED current only, not an overcurrent or thermal protection circuit.
// The panels and controllers require regulated 5 V, never the raw voltage of a PD trigger.
static constexpr uint16_t kFullWhiteMilliamps = 8000;
static constexpr uint16_t kMaxMilliamps = 2200;

// The loudness of the voice comes here, see README.
static constexpr uint16_t kVoicePort = 4050;

}  // namespace igortret::config

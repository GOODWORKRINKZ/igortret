#include "MirrorSettings.h"

#include <Preferences.h>

namespace igortret {

namespace {

constexpr char kNamespace[] = "igortret";
constexpr char kWho[] = "boy";
constexpr char kStays[] = "stays";
constexpr char kBackAfter[] = "back";
constexpr char kPanels[] = "hang";
constexpr char kClock[] = "clock";
constexpr char kOtherEdge[] = "edge";
constexpr char kBlanking[] = "blank";
constexpr char kDrive[] = "drive";

constexpr uint8_t kFirstIsLower = 0x10;
constexpr uint8_t kUpperIsTurned = 0x20;
constexpr uint8_t kLowerIsTurned = 0x40;

uint8_t packed(const PanelMap& map) {
  return static_cast<uint8_t>((map.quarterTurns & 3U) | (map.firstIsLower ? kFirstIsLower : 0U) |
                              (map.upperIsTurned ? kUpperIsTurned : 0U) | (map.lowerIsTurned ? kLowerIsTurned : 0U));
}

PanelMap unpacked(uint8_t bits) {
  PanelMap map;
  map.quarterTurns = bits & 3U;
  map.firstIsLower = (bits & kFirstIsLower) != 0;
  map.upperIsTurned = (bits & kUpperIsTurned) != 0;
  map.lowerIsTurned = (bits & kLowerIsTurned) != 0;
  return map;
}

}  // namespace

void loadMirrorSettings(MirrorSettings& settings) {
  Preferences preferences;
  if (!preferences.begin(kNamespace, true)) {
    return;  // Nothing has been saved yet.
  }
  settings.who = preferences.getBool(kWho, settings.who == Who::kBoy) ? Who::kBoy : Who::kMask;
  settings.stays = preferences.getBool(kStays, settings.stays);
  settings.backAfterSeconds = preferences.getUShort(kBackAfter, settings.backAfterSeconds);
  settings.panels = unpacked(preferences.getUChar(kPanels, packed(settings.panels)));
  settings.link.clockKhz = preferences.getUShort(kClock, settings.link.clockKhz);
  settings.link.otherEdge = preferences.getBool(kOtherEdge, settings.link.otherEdge);
  settings.link.blanking = preferences.getUChar(kBlanking, settings.link.blanking);
  settings.link.drive = preferences.getUChar(kDrive, settings.link.drive);
  preferences.end();
}

void saveMirrorSettings(const MirrorSettings& settings) {
  Preferences preferences;
  if (!preferences.begin(kNamespace, false)) {
    Serial.println("mirror: settings are not saved");
    return;
  }
  preferences.putBool(kWho, settings.who == Who::kBoy);
  preferences.putBool(kStays, settings.stays);
  preferences.putUShort(kBackAfter, settings.backAfterSeconds);
  preferences.putUChar(kPanels, packed(settings.panels));
  preferences.putUShort(kClock, settings.link.clockKhz);
  preferences.putBool(kOtherEdge, settings.link.otherEdge);
  preferences.putUChar(kBlanking, settings.link.blanking);
  preferences.putUChar(kDrive, settings.link.drive);
  preferences.end();
}

}  // namespace igortret

#pragma once

#include "PanelLink.h"
#include "PanelMap.h"

namespace igortret {

enum class Who : uint8_t { kMask, kBoy };

struct MirrorSettings {
  Who who = Who::kMask;
  bool stays = false;             // the face does not leave when nobody is there
  uint16_t backAfterSeconds = 180;  // the face comes back after another picture; 0 is never
  PanelMap panels;
  PanelLink link;
};

// Kept in the flash memory of the chip.
void loadMirrorSettings(MirrorSettings& settings);
void saveMirrorSettings(const MirrorSettings& settings);

}  // namespace igortret

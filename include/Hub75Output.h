#pragma once

#include <stdint.h>

#include "PanelLink.h"
#include "PanelMap.h"

class WebServer;

namespace igortret {

// Stamp the next frame only. Zero means no display command (stream, Lux, diagnostics).
void stageRevision(uint32_t revision);
uint32_t presentedRevision();
void sendLogicalFrame(WebServer& server);

void setPanelMap(const PanelMap& map);
void setPanelLink(const PanelLink& link);

// What the last picture takes from the supply, by estimate.
uint32_t estimatedMilliamps();
// How long it took to hand the last picture over to the panels.
uint32_t showMicros();

}  // namespace igortret

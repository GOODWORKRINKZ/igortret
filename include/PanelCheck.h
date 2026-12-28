#pragma once

#include <stdint.h>

#include "PanelLink.h"
#include "face/Canvas.h"

namespace igortret {

// A picture for a look at the panels themselves. Each of the two shows pure red, green, blue and
// white from bright to dark, where a misheard light is seen at once, and a number: every few
// seconds the panels are fed in another way, and the one without wrong lights is the one to keep.
namespace panelcheck {

struct Way {
  PanelLink link;
  float light;  // 1 is the full one
};

constexpr int kWays = 7;
constexpr uint32_t kWayMs = 5000;

// Ways are numbered from one, as they are shown; zero is for the way the panels are set to.
int wayAt(uint32_t sinceStartMs);
const Way& way(int number);

void paint(int number, face::Canvas& canvas);

}  // namespace panelcheck

}  // namespace igortret

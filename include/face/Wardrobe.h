#pragma once

#include <stdint.h>

namespace igortret::face {

enum Accessory : uint8_t { kHat = 1, kGlasses = 2, kCrown = 4, kBowtie = 8 };
const char* accessoryName(Accessory item);
bool accessoryByName(const char* name, Accessory& item);

}  // namespace igortret::face

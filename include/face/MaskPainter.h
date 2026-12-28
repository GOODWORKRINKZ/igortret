#pragma once

#include <stdint.h>

#include "face/Instant.h"
#include "face/MaskShape.h"

namespace igortret::face {

// A pale mask in the depth of a dark mirror. It is a surface, not a picture: every frame it is put
// together out of tables (MaskShape.h), turned to whoever is in front of it and lit.
class MaskPainter final : public Painter {
 public:
  void paint(const Instant& instant, Canvas& canvas) override;

 private:
  static constexpr int kCells = shape::kMaskRows * shape::kMaskColumns;

  // One place of the mask, as the tables know it.
  struct Spot {
    float slopeU;
    float slopeV;
    float light;
    float cover;
  };

  // Between four cells of a table: the upper left one and the way to the other three.
  struct Place {
    int cell;
    float right;
    float down;

    template <typename Value>
    float between(const Value* table) const {
      const Value* at = table + cell;
      const float upper = at[0] + (at[1] - at[0]) * right;
      const float lower = at[shape::kMaskColumns] + (at[shape::kMaskColumns + 1] - at[shape::kMaskColumns]) * right;
      return upper + (lower - upper) * down;
    }
  };

  static bool find(float u, float v, Place& place);
  void assemble(const Pose& pose, float opened, float roundness);
  bool look(float u, float v, Spot& spot) const;
  float heightAt(float u, float v) const;

  int16_t height_[kCells];
  uint8_t light_[kCells];
};

}  // namespace igortret::face

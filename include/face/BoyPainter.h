#pragma once

#include "face/Instant.h"

namespace igortret::face {

// Igoryok himself: a ginger boy who fills the whole panel.
class BoyPainter final : public Painter {
 public:
  void paint(const Instant& instant, Canvas& canvas) override;
};

}  // namespace igortret::face

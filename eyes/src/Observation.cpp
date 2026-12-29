#include "Observation.h"

#include <algorithm>
#include <array>
#include <cstdio>

namespace igortret::eyes {
namespace {

using Kind = EyesReport::Kind;
struct Candidate {
  EyesReport aim;
  int area;
  float score;
};

float separation(const EyesReport& a, const EyesReport& b) {
  const float dx = a.x - b.x;
  const float dy = a.y - b.y;
  return dx * dx + dy * dy;
}

bool clip(const Box& box, int width, int height, Candidate& out) {
  if (!(box.score >= GazeTarget::kMinScore && box.score <= 1.0f)) return false;
  const int left = std::max(0, box.left);
  const int right = std::min(width - 1, box.right);
  const int top = std::max(0, box.top);
  const int bottom = std::min(height - 1, box.bottom);
  if (left >= right || top >= bottom) return false;
  const int area = (right - left + 1) * (bottom - top + 1);
  out = {{Kind::kPerson, static_cast<float>(left + right) / (width - 1) - 1.0f,
          static_cast<float>(top + bottom) / (height - 1) - 1.0f,
          static_cast<float>(area) / static_cast<float>(width * height)}, area, box.score};
  return true;
}

}  // namespace

EyesReport GazeTarget::observe(const Box* boxes, size_t count, int width, int height, uint32_t nowMs, Axes axes) {
  if (width < 2 || height < 2 || width > 4096 || height > 4096 || count > kMaxBoxes || (count && !boxes)) return {};
  const bool recent = previous_.kind == Kind::kPerson && nowMs - lastSeenMs_ < kForgetMs;
  if (!recent) previous_ = {};
  std::array<Candidate, kMaxBoxes> visible;
  size_t found = 0;
  size_t largest = 0;
  for (size_t i = 0; i < count; ++i) {
    Candidate candidate;
    if (!clip(boxes[i], width, height, candidate)) continue;
    if (axes.invertX) candidate.aim.x = -candidate.aim.x;
    if (axes.invertY) candidate.aim.y = -candidate.aim.y;
    visible[found] = candidate;
    if (candidate.area > visible[largest].area ||
        (candidate.area == visible[largest].area && candidate.score > visible[largest].score)) largest = found;
    ++found;
  }
  if (!found) return {Kind::kNobody};

  // Prefer the large face. When two are nearly the same size, keep looking in the same direction
  // instead of jumping between them on every frame. This is spatial continuity, not recognition.
  size_t chosen = largest;
  bool near = false;
  if (recent) {
    float best = 0.45f * 0.45f;
    for (size_t i = 0; i < found; ++i) {
      if (static_cast<float>(visible[i].area) < 0.65f * visible[largest].area) continue;
      const float distance = separation(visible[i].aim, previous_);
      if (distance < best) {
        chosen = i;
        best = distance;
        near = true;
      }
    }
  }
  EyesReport aim = visible[chosen].aim;
  if (near) {
    aim.x = 0.60f * aim.x + 0.40f * previous_.x;
    aim.y = 0.60f * aim.y + 0.40f * previous_.y;
  }
  previous_ = aim;
  lastSeenMs_ = nowMs;
  return aim;
}

size_t encode(const EyesReport& observation, char* out, size_t capacity) {
  if (!out || capacity == 0) return 0;
  switch (observation.kind) {
    case Kind::kHello: return writeEyesLine("H 1", out, capacity);
    case Kind::kNobody: return writeEyesLine("N", out, capacity);
    case Kind::kPerson: {
      if (!(observation.x >= -1.0f && observation.x <= 1.0f && observation.y >= -1.0f && observation.y <= 1.0f &&
            observation.size >= 0.0f && observation.size <= 1.0f)) return 0;
      char payload[40];
      const int n = std::snprintf(payload, sizeof(payload), "P %.3f %.3f %.3f", static_cast<double>(observation.x),
                                  static_cast<double>(observation.y), static_cast<double>(observation.size));
      if (n <= 0 || static_cast<size_t>(n) >= sizeof(payload)) return 0;
      return writeEyesLine(payload, out, capacity);
    }
    default: return 0;
  }
}

}  // namespace igortret::eyes

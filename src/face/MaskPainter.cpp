#include "face/MaskPainter.h"
#include "face/Distance.h"

#include <math.h>
#include <string.h>

#include <algorithm>

// The chip reads its flash slowly, and this is the busiest loop of the frame: it lives in the memory.
#if defined(ESP32)
#include <esp_attr.h>
#else
#define IRAM_ATTR
#endif

// Every light of the mask goes through a hundred steps of arithmetic, and there are four thousand of them.
#pragma GCC optimize("O3")

namespace igortret::face {

namespace {

using shape::kMaskColumns;
using shape::kMaskRows;

constexpr float kHeightUnit = 1.0f / 32768.0f;
constexpr float kLightUnit = 1.0f / 190.0f;
constexpr float kColumnsPerUnit = kMaskColumns / (2.0f * shape::kMaskHalfWidth);
constexpr float kRowsPerUnit = kMaskRows / (2.0f * shape::kMaskHalfHeight);

// How far from the middle of the panel to its edge, in units of the mask: it takes 86 percent.
constexpr float kReach = 1.06f / 0.86f;
constexpr float kPixel = 2.0f * kReach / Canvas::kSize;

constexpr float kFarthestYaw = 0.52f;    // radians
constexpr float kFarthestPitch = 0.26f;
constexpr float kPivot = 0.45f;          // how deep behind the face the neck is

// Where the light comes from: above, from the left, from the viewer. Its length is 1.
constexpr float kKeyX = -0.4507f;
constexpr float kKeyY = -0.6210f;
constexpr float kKeyZ = 0.6410f;

constexpr float kEyeX = 0.32f;
constexpr float kEyeY = -0.115f;
constexpr float kEyeHalfWidth = 0.158f;
constexpr float kEyeHalfHeight = 0.100f;
constexpr float kIris = 0.080f;
constexpr float kPupilRadius = 0.036f;
constexpr float kLidDark = 0.024f;

constexpr float kMouthY = 0.480f;
constexpr float kMouthHalf = 0.20f;

struct Light {
  float r;
  float g;
  float b;
};

constexpr Light operator*(Light light, float share) {
  return Light{light.r * share, light.g * share, light.b * share};
}

constexpr Light operator+(Light a, Light b) {
  return Light{a.r + b.r, a.g + b.g, a.b + b.b};
}

Light blend(Light a, Light b, float share) {
  return Light{a.r + (b.r - a.r) * share, a.g + (b.g - a.g) * share, a.b + (b.b - a.b) * share};
}

float clampUnit(float value) {
  return std::min(1.0f, std::max(0.0f, value));
}

float smoothStep(float from, float to, float value) {
  const float t = clampUnit((value - from) / (to - from));
  return t * t * (3.0f - 2.0f * t);
}

// How much of a pixel lies on the inner side of an edge.
float inside(float distance) {
  return clampUnit(distance / kPixel + 0.5f);
}

uint8_t channel(float value) {
  return static_cast<uint8_t>(clampUnit(value) * 255.0f + 0.5f);
}

// The colour of the mask goes with the mood, only a little.
Light tintOf(Mood mood) {
  switch (mood) {
    case Mood::kHappy:
    case Mood::kLaughing:
    case Mood::kWinking:
      return Light{0.94f, 1.04f, 1.12f};
    case Mood::kTender:
      return Light{1.02f, 0.86f, 0.98f};
    case Mood::kGrumpy:
      return Light{1.04f, 0.78f, 0.74f};
    case Mood::kSad:
      return Light{0.62f, 0.80f, 1.10f};
    case Mood::kSleepy:
    case Mood::kAsleep:
      return Light{0.50f, 0.62f, 0.90f};
    default:
      return Light{0.80f, 0.94f, 1.08f};
  }
}

// Even noise out of a small table of random numbers: smooth, and the same every time.
class Noise {
 public:
  static constexpr int kSide = 32;

  Noise() {
    uint32_t seed = 2463534242U;
    for (uint8_t& cell : cells_) {
      seed ^= seed << 13;
      seed ^= seed >> 17;
      seed ^= seed << 5;
      cell = static_cast<uint8_t>(seed >> 24);
    }
  }

  float at(float x, float y) const {
    const float floorX = floorf(x);
    const float floorY = floorf(y);
    const float fx = x - floorX;
    const float fy = y - floorY;
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);
    const int column = static_cast<int>(floorX);
    const int row = static_cast<int>(floorY);
    const float top = cell(column, row) + (cell(column + 1, row) - cell(column, row)) * sx;
    const float low = cell(column, row + 1) + (cell(column + 1, row + 1) - cell(column, row + 1)) * sx;
    return (top + (low - top) * sy) / 255.0f;
  }

 private:
  float cell(int column, int row) const {
    return cells_[(row & (kSide - 1)) * kSide + (column & (kSide - 1))];
  }

  uint8_t cells_[kSide * kSide];
};

const Noise& noise() {
  static const Noise kNoise;
  return kNoise;
}

// Two layers of mist drift one through another; near the frame there is none of it.
float mistAt(float x, float y, float seconds) {
  const float edge = 1.0f - smoothStep(0.40f, 1.0f, x * x / 0.62f + y * y);
  if (edge <= 0.0f) {
    return 0.0f;
  }
  const float slow = noise().at(x * 2.6f + seconds * 0.16f, y * 2.6f + seconds * 0.10f + 11.0f);
  const float quick = noise().at(x * 5.2f - seconds * 0.12f + 7.0f, y * 5.2f + seconds * 0.24f);
  return clampUnit((slow * 0.65f + quick * 0.45f - 0.44f) * 1.9f) * edge;
}

// The mist changes slowly from place to place: it is worked out for every fourth light and laid
// smoothly between them, sixteen times less work.
constexpr int kMistStep = 4;
constexpr int kMistNodes = Canvas::kSize / kMistStep + 1;

struct MistRow {
  float nodes[kMistNodes];

  float at(int x) const {
    const int cell = x / kMistStep;
    const float share = (static_cast<float>(x % kMistStep) + 0.5f) / kMistStep;
    return nodes[cell] + (nodes[cell + 1] - nodes[cell]) * share;
  }
};

// What the light makes of the mask: bright places come close to white and never reach it.
float exposed(float tone) {
  static const auto kCurve = [] {
    struct Curve {
      float values[65];
    } curve;
    for (int i = 0; i <= 64; ++i) {
      curve.values[i] = 0.92f * (1.0f - expf(-1.5f * static_cast<float>(i) / 64.0f * 1.6f));
    }
    return curve;
  }();
  const float place = std::min(63.999f, std::max(0.0f, tone / 1.6f * 64.0f));
  const int index = static_cast<int>(place);
  const float part = place - static_cast<float>(index);
  return kCurve.values[index] + (kCurve.values[index + 1] - kCurve.values[index]) * part;
}

struct Mouth {
  float smile;
  float opened;
  float half;

  // Where the lips meet.
  float line(float u) const {
    const float across = std::min(1.35f, fabsf(u) / (half * 1.1f));
    return kMouthY - smile * 0.050f * (across * across - 0.35f);
  }
};

void paintMouth(const Mouth& mouth, float u, float v, Light& color) {
  if (mouth.opened < 0.03f || fabsf(u) >= mouth.half || fabsf(v - kMouthY - 0.08f) > 0.26f) {
    return;
  }
  const float across = u / mouth.half;
  const float arch = sqrtf(1.0f - across * across);
  const float line = mouth.line(u);
  const float top = line - 0.014f * mouth.opened * arch;
  const float bottom = line + 0.195f * mouth.opened * arch;
  const float hole = inside(std::min(v - top, bottom - v)) * clampUnit(mouth.opened * 5.0f);
  if (hole <= 0.0f) {
    return;
  }
  Light deep{0.010f, 0.020f, 0.045f};
  if (mouth.opened > 0.25f && fabsf(across) < 0.75f) {
    deep = blend(deep, Light{0.44f, 0.52f, 0.60f}, inside(0.050f * mouth.opened + 0.010f - (v - top)));
  }
  color = blend(color, deep, hole);
}

struct Eye {
  float side;
  float lid;
  float squint;
  float irisX;
  float irisY;
  float pupil;
};

// The lids are arched: (1 - across²) to the power of 0.55, out of a table.
float lidArch(float square) {
  static const auto kArch = [] {
    struct Arch {
      float values[34];
    } arch;
    for (int i = 0; i < 33; ++i) arch.values[i] = powf(1.0f - static_cast<float>(i) / 32.0f, 0.55f);
    arch.values[33] = 0.0f;
    return arch;
  }();
  const float place = std::min(32.0f, square * 32.0f);
  const int index = static_cast<int>(place);
  return kArch.values[index] + (kArch.values[index + 1] - kArch.values[index]) * (place - static_cast<float>(index));
}

void paintEye(const Eye& eye, float u, float v, float tone, Light& color) {
  const float across = (u - eye.side * kEyeX) / kEyeHalfWidth;
  if (fabsf(across) >= 1.0f || fabsf(v - kEyeY) > 0.16f) {
    return;
  }
  const float arch = lidArch(across * across);
  const float upper = kEyeY - kEyeHalfHeight * arch * (1.0f - 1.55f * eye.lid);
  const float lower = kEyeY + kEyeHalfHeight * arch * (0.86f - 0.55f * eye.squint);
  const float open = inside(std::min(v - upper, lower - v));
  if (open > 0.0f) {
    const float dx = u - eye.irisX;
    const float dy = v - eye.irisY;
    const float square = dx * dx + dy * dy;
    const float far = square * inverseRoot(square + 1e-9f);
    Light ball = Light{0.92f, 0.98f, 1.02f} * (0.66f + 0.30f * tone);
    ball = blend(ball, Light{0.02f, 0.13f, 0.26f}, inside(kIris - far));
    ball = blend(ball, Light{0.10f, 0.55f, 0.88f}, inside(kIris * 0.72f - far));
    ball = blend(ball, Light{0.0f, 0.0f, 0.0f}, inside(eye.pupil - far));
    const float sparkX = dx + 0.030f;
    const float sparkY = dy + 0.032f;
    ball = blend(ball, Light{1.0f, 1.0f, 1.0f}, inside(0.022f - (sparkX * sparkX + sparkY * sparkY) * inverseRoot(sparkX * sparkX + sparkY * sparkY + 1e-9f)));
    ball = ball * (1.0f - 0.55f * clampUnit((upper + 0.035f - v) / 0.035f));  // the shade of the lid
    color = blend(color, ball, open);
  }
  const float lash = clampUnit(1.0f - fabsf(v - upper) / kLidDark);
  color = color * (1.0f - 0.80f * lash);
}

}  // namespace

// The calm mask and what the feelings change in it.
void MaskPainter::assemble(const Pose& pose, float opened, float roundness) {
  const float smile = pose[kMouthSmile] / 5.0f;
  const float frown = (pose[kBrowFrownLeft] + pose[kBrowFrownRight]) / 5.4f;
  const float wide = clampUnit(opened);
  const float round = wide * roundness;
  const float plain = wide - round;
  float shares[shape::kChangeCount] = {};
  shares[shape::kFrown] = std::max(0.0f, frown);
  shares[shape::kSorrow] = std::max(0.0f, -frown);
  shares[shape::kSmile] = std::max(0.0f, smile);
  shares[shape::kPout] = std::max(0.0f, -smile);
  shares[shape::kAjar] = plain < 0.5f ? plain * 2.0f : 2.0f - plain * 2.0f;
  shares[shape::kOpen] = plain < 0.5f ? 0.0f : plain * 2.0f - 1.0f;
  shares[shape::kRound] = round;

  int32_t heights[shape::kChangeCount];
  int32_t lights[shape::kChangeCount];
  for (int i = 0; i < shape::kChangeCount; ++i) {
    heights[i] = static_cast<int32_t>(shares[i] * shape::kChanges[i].heightStep * 256.0f);
    lights[i] = static_cast<int32_t>(shares[i] * shape::kChanges[i].lightStep * 256.0f);
  }
  // Brows move one by one; between them one share turns into the other.
  int32_t browHeights[kMaskColumns];
  int32_t browLights[kMaskColumns];
  for (int column = 0; column < kMaskColumns; ++column) {
    const float side = smoothStep(0.44f, 0.56f, (static_cast<float>(column) + 0.5f) / kMaskColumns);
    const float share = (pose[kBrowHeightLeft] + (pose[kBrowHeightRight] - pose[kBrowHeightLeft]) * side) / 3.0f;
    browHeights[column] = static_cast<int32_t>(share * shape::kChanges[shape::kBrows].heightStep * 256.0f);
    browLights[column] = static_cast<int32_t>(share * shape::kChanges[shape::kBrows].lightStep * 256.0f);
  }

  int cell = 0;
  for (int row = 0; row < kMaskRows; ++row) {
    int32_t rowHeights[kMaskColumns] = {};
    int32_t rowLights[kMaskColumns] = {};
    for (int i = 0; i < shape::kChangeCount; ++i) {
      const shape::Change& change = shape::kChanges[i];
      if (row < change.firstRow || row >= change.endRow || (i != shape::kBrows && heights[i] == 0)) {
        continue;
      }
      const int8_t* height = change.height + (row - change.firstRow) * kMaskColumns;
      const int8_t* light = change.light + (row - change.firstRow) * kMaskColumns;
      for (int column = 0; column < kMaskColumns; ++column) {
        rowHeights[column] += (i == shape::kBrows ? browHeights[column] : heights[i]) * height[column];
        rowLights[column] += (i == shape::kBrows ? browLights[column] : lights[i]) * light[column];
      }
    }
    for (int column = 0; column < kMaskColumns; ++column, ++cell) {
      height_[cell] = static_cast<int16_t>(shape::kCalmHeight[cell] + (rowHeights[column] >> 8));
      light_[cell] = static_cast<uint8_t>(
          std::min<int32_t>(255, std::max<int32_t>(0, shape::kCalmLight[cell] + (rowLights[column] >> 8))));
    }
  }
}

// Which cells of the tables a place lies between.
bool MaskPainter::find(float u, float v, Place& place) {
  const float column = (u + shape::kMaskHalfWidth) * kColumnsPerUnit - 0.5f;
  const float row = (v + shape::kMaskHalfHeight) * kRowsPerUnit - 0.5f;
  if (column < 1.0f || row < 1.0f || column >= kMaskColumns - 2 || row >= kMaskRows - 2) {
    return false;
  }
  const int left = static_cast<int>(column);
  const int top = static_cast<int>(row);
  place = Place{top * kMaskColumns + left, column - static_cast<float>(left), row - static_cast<float>(top)};
  return true;
}

float MaskPainter::heightAt(float u, float v) const {
  Place place;
  return find(u, v, place) ? place.between(height_) * kHeightUnit : 0.0f;
}

bool MaskPainter::look(float u, float v, Spot& spot) const {
  Place place;
  if (!find(u, v, place)) {
    return false;
  }
  // The slope between two cells apart: smoother than between neighbours, and the light on the
  // mask shows every step.
  spot.slopeU = (place.between(height_ + 1) - place.between(height_ - 1)) * kHeightUnit * kColumnsPerUnit * 0.5f;
  spot.slopeV = (place.between(height_ + kMaskColumns) - place.between(height_ - kMaskColumns)) * kHeightUnit *
                kRowsPerUnit * 0.5f;
  spot.light = place.between(light_) * kLightUnit;
  spot.cover = place.between(shape::kCover) / 255.0f;
  return true;
}

void IRAM_ATTR MaskPainter::paint(const Instant& instant, Canvas& canvas) {
  const Pose& pose = instant.pose;
  const float opened = clampUnit((pose[kMouthOpen] + instant.jaw) / 10.0f);
  const float narrow = clampUnit((8.4f - pose[kMouthWidth]) / 4.2f);
  const float roundness = std::max(instant.roundness * 0.8f, narrow);
  assemble(pose, opened, roundness);

  const float yaw = instant.turn.x * kFarthestYaw;
  const float pitch = instant.turn.y * kFarthestPitch;
  const float sinYaw = sinf(yaw);
  const float cosYaw = cosf(yaw);
  const float sinPitch = sinf(pitch);
  const float cosPitch = cosf(pitch);
  const float lean = pose[kHeadTilt] / 26.0f;
  const bool turned = fabsf(yaw) + fabsf(pitch) > 0.01f;

  const Mouth mouth{pose[kMouthSmile] / 5.0f, opened, kMouthHalf * (pose[kMouthWidth] / 9.0f) * (1.0f - 0.35f * instant.roundness)};
  const float lookX = std::min(1.0f, std::max(-1.0f, instant.gaze.x + pose[kLookX]));
  const float lookY = std::min(1.0f, std::max(-1.0f, instant.gaze.y + pose[kLookY]));
  Eye eyes[2];
  for (int i = 0; i < 2; ++i) {
    const float side = i == 0 ? -1.0f : 1.0f;
    eyes[i] = Eye{side,
                  pose[i == 0 ? kUpperLidLeft : kUpperLidRight],
                  pose[i == 0 ? kLowerLidLeft : kLowerLidRight],
                  side * kEyeX + 0.066f * lookX,
                  kEyeY + 0.030f * lookY,
                  kPupilRadius * pose[kPupil]};
  }
  const Light tint = tintOf(instant.mood);
  const bool whole = instant.presence >= 1.0f;
  const float seconds = instant.seconds;

  const float zoom = 1.0f / std::max(0.2f, instant.size);
  const float mistiness = (0.55f + 0.9f * (1.0f - instant.presence)) * instant.mist;
  const bool misty = instant.mist > 0.0f;
  const float backYaw = 1.0f / cosYaw;
  const float backPitch = 1.0f / cosPitch;
  MistRow upperMist;
  MistRow lowerMist;
  MistRow lineMist;
  int lowerNodes = -1;
  const auto layNodes = [seconds](int nodeRow, MistRow& row) {
    const float y = static_cast<float>(nodeRow * kMistStep) / (Canvas::kSize / 2) - 1.0f;
    for (int i = 0; i < kMistNodes; ++i) {
      row.nodes[i] = mistAt(static_cast<float>(i * kMistStep) / (Canvas::kSize / 2) - 1.0f, y, seconds);
    }
  };

  for (int y = 0; y < Canvas::kSize; ++y) {
    const float panelY = (static_cast<float>(y) + 0.5f) / (Canvas::kSize / 2) - 1.0f;
    if (misty) {
      const int nodeRow = y / kMistStep;
      if (lowerNodes != nodeRow + 1) {
        if (lowerNodes == nodeRow) {
          upperMist = lowerMist;
        } else {
          layNodes(nodeRow, upperMist);
        }
        layNodes(nodeRow + 1, lowerMist);
        lowerNodes = nodeRow + 1;
      }
      const float share = (static_cast<float>(y % kMistStep) + 0.5f) / kMistStep;
      for (int i = 0; i < kMistNodes; ++i) {
        lineMist.nodes[i] = upperMist.nodes[i] + (lowerMist.nodes[i] - upperMist.nodes[i]) * share;
      }
    }
    const float hereY = (panelY - instant.at.y) * zoom;
    // Where the last light of this line was on the mask: the next one is close to it, and needs
    // fewer steps to find its place.
    bool followed = false;
    float lastX = 0.0f;
    float lastU = 0.0f;
    float lastV = 0.0f;
    for (int x = 0; x < Canvas::kSize; ++x) {
      const float panelX = (static_cast<float>(x) + 0.5f) / (Canvas::kSize / 2) - 1.0f;
      const float mist = misty ? lineMist.at(x) * mistiness : 0.0f;
      Light color{0.07f * mist, 0.13f * mist, 0.26f * mist};

      const float hereX = (panelX - instant.at.x) * zoom;
      const float sx = hereX * kReach + hereY * kReach * lean;
      const float sy = hereY * kReach - hereX * kReach * lean - 0.010f * instant.breath;
      if (instant.presence > 0.0f && sx * sx / 0.86f + sy * sy / 1.30f < 1.0f) {
        float u = sx;
        float v = sy;
        if (turned) {
          int steps = 5;
          if (followed) {
            u = lastU + (sx - lastX) * backYaw;
            v = lastV;
            steps = 3;
          }
          for (int step = 0; step < steps; ++step) {
            const float height = heightAt(u, v) - kPivot;
            u = 0.4f * u + 0.6f * (sx - height * sinYaw) * backYaw;
            v = 0.4f * v + 0.6f * (sy - height * sinPitch) * backPitch;
          }
          lastX = sx;
          lastU = u;
          lastV = v;
        }
        Spot spot;
        const bool found = look(u, v, spot);
        // Only from inside of the face: along its edge every light looks for itself, that is what
        // makes the edge soft.
        followed = turned && found && spot.cover > 0.9f;
        if (found && spot.cover > 0.004f) {
          float cover = spot.cover;
          if (!whole) {
            const float grain = noise().at(panelX * 5.5f + 3.0f, panelY * 5.5f + 5.0f);
            cover *= smoothStep(0.0f, 0.35f, instant.presence * 1.4f - grain * 0.95f - 0.02f);
          }
          const float length = inverseRoot(1.0f + spot.slopeU * spot.slopeU + spot.slopeV * spot.slopeV);
          const float nx = -spot.slopeU * length;
          const float ny = -spot.slopeV * length;
          const float faceX = nx * cosYaw + length * sinYaw;
          const float towards = length * cosYaw - nx * sinYaw;
          const float faceY = ny * cosPitch + towards * sinPitch;
          const float faceZ = towards * cosPitch - ny * sinPitch;
          const float lit = std::max(0.0f, faceX * kKeyX + faceY * kKeyY + faceZ * kKeyZ);
          const float tone = exposed((0.05f + lit * lit * inverseRoot(lit + 1e-9f)) * spot.light);
          const float edge = std::max(0.0f, faceX * 0.80f + faceY * 0.25f + faceZ * 0.10f);
          Light skin = tint * tone + Light{0.03f, 0.12f, 0.26f} * (edge * edge);
          paintMouth(mouth, u, v, skin);
          for (const Eye& eye : eyes) {
            paintEye(eye, u, v, tone, skin);
          }
          color = blend(color, skin, cover);
        }
      }
      canvas.set(x, y, Color{channel(color.r), channel(color.g), channel(color.b)});
    }
  }
}

}  // namespace igortret::face

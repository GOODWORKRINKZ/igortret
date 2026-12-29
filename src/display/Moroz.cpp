#include "display/Moroz.h"

#include <math.h>

#include <algorithm>

#pragma GCC optimize("O3")

namespace igortret::display {

namespace {

using face::Canvas;
using face::Color;
using face::mix;
using face::Point;

constexpr Color kCoat{206, 18, 28};
constexpr Color kCoatShade{122, 6, 26};
constexpr Color kSleeve{250, 58, 50};
constexpr Color kFur{246, 248, 255};
constexpr Color kFurShade{178, 192, 236};
constexpr Color kSash{255, 204, 70};
constexpr Color kSkin{255, 180, 134};
constexpr Color kNose{255, 104, 92};
constexpr Color kEye{26, 16, 44};
constexpr Color kMitten{70, 140, 255};
constexpr Color kTrousers{92, 84, 214};
constexpr Color kBoot{84, 34, 34};
constexpr Color kShadow{70, 90, 168};

// Lengths in pixels of the panel.
constexpr float kThigh = 4.3f, kShin = 4.3f, kTorso = 6.8f, kArm = 3.8f, kForearm = 3.6f;
constexpr float kHip = 1.7f, kShoulder = 3.3f, kSole = 1.5f;

// Directions are hours of a clock: 12 is up, 3 is to the right of the viewer, 6 is down. The first one leads to the
// elbow or to the knee, the second one from there to the hand or to the foot.
struct Limb { float first, second; };
struct Pose { float body; Limb arm[2], leg[2]; float up; };  // [0] is on the right for the viewer

constexpr Limb kFolded[2] = {{3.9f, 8.3f}, {8.1f, 3.7f}};
constexpr Limb kSpread[2] = {{2.9f, 2.3f}, {9.1f, 9.7f}};
constexpr Limb kRaised[2] = {{1.7f, 0.5f}, {10.3f, 11.5f}};
constexpr Limb kHigh[2] = {{0.9f, 1.1f}, {11.1f, 10.9f}};
constexpr Limb kDown[2] = {{5.0f, 5.6f}, {7.0f, 6.4f}};
constexpr Limb kBent[2] = {{3.5f, 7.1f}, {8.5f, 4.9f}};
constexpr Limb kUnder[2] = {{4.3f, 7.1f}, {7.7f, 4.9f}};
constexpr Limb kKick[2] = {{3.2f, 2.9f}, {8.8f, 9.1f}};
constexpr Limb kStraight[2] = {{5.6f, 6.0f}, {6.4f, 6.0f}};
constexpr Limb kSoft[2] = {{5.0f, 6.6f}, {7.0f, 5.4f}};
constexpr Limb kHeel[2] = {{4.4f, 4.4f}, {7.6f, 7.6f}};

#define BOTH(limb) {limb[0], limb[1]}
constexpr Pose kStanding{12.0f, BOTH(kDown), BOTH(kStraight), 0.0f};
constexpr Pose kCrouch{12.0f, BOTH(kDown), BOTH(kBent), 0.0f};
constexpr Pose kFlight{12.0f, BOTH(kRaised), {kHeel[0], kUnder[1]}, 0.0f};

// Four poses of a figure make two beats of 120 a minute.
constexpr float kPoseS = 0.25f;
constexpr int kInFigure = 4;
constexpr Pose kFigures[][kInFigure] = {
    // Hurrah: hops with his hands up.
    {{12.0f, BOTH(kHigh), BOTH(kSoft), 0.0f}, {12.2f, BOTH(kRaised), BOTH(kStraight), 2.2f},
     {12.0f, BOTH(kHigh), BOTH(kSoft), 0.0f}, {11.8f, BOTH(kRaised), BOTH(kStraight), 2.2f}},
    // Squatting: a leg flies out, back under him, then the other one.
    {{12.0f, BOTH(kFolded), BOTH(kBent), 0.0f}, {12.2f, BOTH(kSpread), {kKick[0], kUnder[1]}, 0.6f},
     {12.0f, BOTH(kFolded), BOTH(kBent), 0.0f}, {11.8f, BOTH(kSpread), {kUnder[0], kKick[1]}, 0.6f}},
    // Standing: a heel to one side, the hands to the other.
    {{12.0f, BOTH(kFolded), BOTH(kSoft), 0.0f}, {11.6f, {kSpread[0], kRaised[1]}, {kHeel[0], kStraight[1]}, 0.5f},
     {12.0f, BOTH(kFolded), BOTH(kSoft), 0.0f}, {12.4f, {kRaised[0], kSpread[1]}, {kStraight[0], kHeel[1]}, 0.5f}},
};
#undef BOTH
constexpr int kHurrah = 0, kSquat = 1, kHeels = 2;
constexpr int kDance[] = {kSquat, kSquat, kSquat, kSquat, kHeels, kHeels, kHeels, kHeels, kSquat, kSquat, kSquat, kSquat, kHurrah, kHurrah};
constexpr int kDances = sizeof(kDance) / sizeof(kDance[0]);

// The places: behind the tree, beside it and in front of the house. The lower, the nearer to the viewer.
constexpr Point kHidden{18.0f, 55.5f}, kPeeping{26.5f, 55.5f}, kStage{34.0f, 61.5f};
constexpr float kPeepsS = 10.0f;            // before midnight he comes to look at the last seconds
constexpr float kGlanceS = 34.0f;           // and once earlier, for a moment
constexpr float kJumpS = 0.55f;
constexpr float kLandS = 0.75f;             // on his feet again, straightens up
constexpr float kCheerS = 2.75f;            // and then dances

constexpr float kPi = 3.1415927f;

Point off(Point from, float hour, float length) {
  const float turn = hour * kPi / 6.0f;
  return {from.x + sinf(turn) * length, from.y - cosf(turn) * length};
}

float clamp(float value) { return std::min(1.0f, std::max(0.0f, value)); }
float soft(float share) { return share * share * (3.0f - 2.0f * share); }
float between(float a, float b, float share) { return a + (b - a) * share; }
Point between(Point a, Point b, float share) { return {between(a.x, b.x, share), between(a.y, b.y, share)}; }
Limb between(const Limb& a, const Limb& b, float share) {
  return {between(a.first, b.first, share), between(a.second, b.second, share)};
}
Pose between(const Pose& a, const Pose& b, float share) {
  Pose pose = {between(a.body, b.body, share), {}, {}, between(a.up, b.up, share)};
  for (int side = 0; side < 2; ++side) {
    pose.arm[side] = between(a.arm[side], b.arm[side], share);
    pose.leg[side] = between(a.leg[side], b.leg[side], share);
  }
  return pose;
}

// A coat with a fur hem, a fur edge in the middle and a sash.
void coat(Point neck, Point hem, Canvas& canvas) {
  const float top = neck.y - 0.6f, tall = hem.y - top;
  for (int y = static_cast<int>(floorf(top)); y <= static_cast<int>(hem.y); ++y) {
    const float middle = static_cast<float>(y) + 0.5f;
    const float share = clamp((middle - top) / tall);
    const float x = between(neck.x, hem.x, share), half = between(3.4f, 5.4f, share);
    const float inside = std::min(clamp(middle + 0.5f - top), clamp(hem.y - middle + 0.5f));
    for (int column = static_cast<int>(x - half - 1.0f); column <= static_cast<int>(x + half + 2.0f); ++column) {
      const float side = static_cast<float>(column) - x;
      Color color = mix(kCoat, kCoatShade, 0.5f + 0.5f * side / half);
      color = mix(kFur, color, clamp(fabsf(side) - 0.2f));
      if (fabsf(share - 0.52f) * tall < 0.75f) color = kSash;
      if (hem.y - middle < 1.9f) color = mix(kFur, kFurShade, 0.5f + 0.5f * side / half);
      canvas.blend(column, y, color, clamp(half - fabsf(side) + 0.5f) * inside);
    }
  }
}

// `sway` is how far the top of the hat and the end of the beard stay behind.
void head(Point at, float sway, Canvas& canvas) {
  const Point beard[] = {{at.x, at.y + 1.6f}, {at.x + 0.3f * sway, at.y + 5.4f}};
  canvas.stroke(beard, 2, 6.2f, 2.2f, kFur);
  canvas.ellipse({at.x, at.y - 0.3f}, {3.1f, 2.9f}, kSkin);
  const Point moustache[] = {{at.x - 2.1f, at.y + 1.9f}, {at.x, at.y + 1.3f}, {at.x + 2.1f, at.y + 1.9f}};
  canvas.stroke(moustache, 3, 1.5f, 1.5f, kFur);
  canvas.ellipse({at.x, at.y + 0.6f}, {0.9f, 0.8f}, kNose);
  canvas.ellipse({at.x - 1.45f, at.y - 0.7f}, {0.62f, 0.75f}, kEye);
  canvas.ellipse({at.x + 1.45f, at.y - 0.7f}, {0.62f, 0.75f}, kEye);
  const Point dome[] = {{at.x, at.y - 3.6f}, {at.x + 0.7f * sway, at.y - 6.0f}};
  canvas.stroke(dome, 2, 5.4f, 3.0f, kSleeve);
  const Point band[] = {{at.x - 2.9f, at.y - 2.7f}, {at.x + 2.9f, at.y - 2.7f}};
  canvas.stroke(band, 2, 2.1f, 2.1f, kFur);
  canvas.ellipse({at.x + 0.9f * sway, at.y - 7.6f}, {1.2f, 1.1f}, kFur);
}

// The lower foot is at `ground`, or `pose.up` above it.
void figure(const Pose& pose, Point ground, Canvas& canvas) {
  Point knee[2], foot[2];
  float low = 0.0f;
  for (int side = 0; side < 2; ++side) {
    knee[side] = off({ground.x + (side ? -kHip : kHip), 0.0f}, pose.leg[side].first, kThigh);
    foot[side] = off(knee[side], pose.leg[side].second, kShin);
    low = std::max(low, foot[side].y);
  }
  const float floor = ground.y - pose.up;
  const Point hip{ground.x, floor - kSole - low};
  for (int side = 0; side < 2; ++side) {
    const float out = side ? -1.0f : 1.0f;
    const Point leg[] = {{hip.x + out * kHip, hip.y}, {knee[side].x, knee[side].y + hip.y}, {foot[side].x, foot[side].y + hip.y}};
    canvas.stroke(leg, 3, 3.4f, 2.6f, kTrousers);
    const Point boot[] = {{leg[2].x - 0.3f * out, leg[2].y}, {leg[2].x + 1.4f * out, leg[2].y + 0.1f}};
    canvas.stroke(boot, 2, 3.0f, 2.6f, kBoot);
  }
  const Point neck = off(hip, pose.body, kTorso);
  coat(neck, off(hip, pose.body + 6.0f, std::min(5.4f, floor - hip.y - 3.0f)), canvas);
  head(off(neck, pose.body, 2.6f), (12.0f - pose.body) * 2.0f, canvas);
  for (int side = 0; side < 2; ++side) {
    const Limb& arm = pose.arm[side];
    const Point shoulder{neck.x + (side ? -kShoulder : kShoulder), neck.y + 1.2f};
    const Point elbow = off(shoulder, arm.first, kArm);
    const Point sleeve[] = {shoulder, elbow, off(elbow, arm.second, kForearm)};
    canvas.stroke(sleeve, 3, 2.9f, 2.7f, kSleeve);
    canvas.ellipse(off(elbow, arm.second, kForearm - 0.2f), {1.6f, 1.6f}, kFur);
    canvas.ellipse(off(elbow, arm.second, kForearm + 1.5f), {1.5f, 1.5f}, kMitten);
  }
}

Pose danced(float seconds, bool hurrah) {
  const float place = seconds / kPoseS;
  const int number = static_cast<int>(place);
  const auto at = [&](int pose) -> const Pose& {
    return kFigures[hurrah ? kHurrah : kDance[pose / kInFigure % kDances]][pose % kInFigure];
  };
  return between(at(number), at(number + 1), soft(place - static_cast<float>(number)));
}

// Behind the tree: how far he has come out, 0..1.
float peeps(float since) {
  if (since >= -kPeepsS) return soft(clamp((since + kPeepsS) / 0.8f));
  const float glance = since + kGlanceS;
  return 0.8f * soft(clamp(std::min(glance / 0.7f, (3.2f - glance) / 0.4f)));
}

}  // namespace

bool isMorozBehindTree(float since) { return since < kJumpS / 2.0f; }

void paintMoroz(float since, Canvas& canvas) {
  Pose pose = kStanding;
  Point ground = kPeeping;
  if (since < 0.0f) {
    const float out = peeps(since);
    if (out <= 0.0f) return;
    // He leans out and waves, and at the last moment crouches to jump.
    ground = between(kHidden, kPeeping, out);
    pose.body = 12.0f + 0.35f * out + 0.12f * sinf(since * 2.0f * kPi);
    pose.arm[0] = between(kRaised[0], kHigh[0], 0.5f + 0.5f * sinf(since * 3.0f * kPi));
    pose = between(pose, kCrouch, soft(clamp((since + 0.4f) / 0.3f)));
  } else if (since < kJumpS) {
    const float share = since / kJumpS;
    ground = between(kPeeping, kStage, share);
    pose = between(kCrouch, kFlight, soft(clamp(share * 3.0f)));
    pose.up = 36.0f * share * (1.0f - share);
  } else if (since < kLandS) {
    ground = kStage;
    pose = between(kFlight, kCrouch, soft((since - kJumpS) / (kLandS - kJumpS)));
  } else {
    const float seconds = since - kCheerS;
    // Along the snow to and fro, and never far from the middle.
    ground = {kStage.x + (seconds > 0.0f ? 2.6f * sinf(seconds * kPi / 7.0f) : 0.0f), kStage.y};
    pose = seconds > 0.0f ? danced(seconds, false) : danced(since - kLandS, true);
    if (since < kLandS + kPoseS) pose = between(kCrouch, pose, (since - kLandS) / kPoseS);
  }
  const float near = 1.0f - 0.05f * pose.up;
  canvas.ellipse({ground.x, ground.y - 0.5f}, {8.0f * near, 1.8f * near}, kShadow, 0.7f * near);
  figure(pose, ground, canvas);
}

}  // namespace igortret::display

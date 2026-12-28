#pragma once

#include <stdint.h>

#include <string>

#include "MirrorSettings.h"
#include "face/Canvas.h"
#include "face/Act.h"

namespace igortret {

// What somebody asks of the face: POST /api/face, or the same line over the USB cable. Every
// field may be missing; those that are there are all carried out.
struct FaceRequest {
  bool hasShow = false;
  bool show = false;  // on the screen instead of the picture, or give the screen back

  static constexpr size_t kMaxBody = 3072;
  bool hasCue = false;
  face::Act cue;
  uint32_t moodForMs = 0;  // 0 is until the next mood
  bool hasScore = false;
  face::Score score;

  bool hasLoudness = false;
  float loudness = 0.0f;

  bool leave = false;  // dissolves until somebody calls

  bool hasCheck = false;
  bool check = false;        // the picture for a look at the panels, see PanelCheck.h
  int checkWay = kEveryWay;  // or only one way to feed them: a number, 0 is as they are set
  static constexpr int kEveryWay = -1;

  bool hasWho = false;
  bool needsMorph() const {
    if (cue.morph >= 0) return true;
    for (size_t i = 0; i < score.count; ++i) if (score.acts[i].morph >= 0) return true;
    return false;
  }
  bool hasSettings = false;  // `settings` differ from what was given to the reader
  MirrorSettings settings;
};

// Reads the request over the settings of the moment. False: `problem` says what is wrong, and
// nothing of the request is to be done.
bool readFaceRequest(const std::string& body, const MirrorSettings& now, FaceRequest& request, std::string& problem);

struct FaceStatus {
  bool onScreen = false;
  bool here = false;      // the face is in the mirror, not only the mist
  bool eyes = false;      // the camera is there
  bool sees = false;      // and sees somebody
  bool speaking = false;
  bool playing = false;
  face::Point at{};
  float size = 1.0f;
  float mix = 0.0f;
  bool targetBoy = false;
  uint8_t wear = 0;
  bool checking = false;
  face::Mood mood = face::Mood::kCalm;
  uint32_t milliamps = 0;
  uint32_t framesPerSecond = 0;
  uint32_t paintMicros = 0;
  uint32_t showMicros = 0;
  const char* showing = "face";  // or what Igorek has put instead of it: text, picture, dark
  uint32_t showingLeftSeconds = 0;  // 0 with something shown is until the next request
  uint32_t revision = 0;  // most recently accepted display command
  uint32_t presented = 0;  // command actually sent to HUB75, 0 while unavailable
  uint32_t freeHeap = 0;
  MirrorSettings settings;
};

std::string faceError(const std::string& problem);
std::string writeFaceStatus(const FaceStatus& status);

// The loudness of the voice comes in datagrams of plain text: "say 0.42".
bool readLoudness(const char* text, size_t length, float& loudness);

}  // namespace igortret

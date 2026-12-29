#pragma once

#include <WebServer.h>
#include <WiFiUdp.h>

#include <memory>
#include <vector>

#include "EyesProtocol.h"
#include "FaceRequest.h"
#include "Guest.h"
#include "display/DisplayRequest.h"
#include "MirrorSettings.h"
#include "face/BoyPainter.h"
#include "face/Face.h"
#include "face/MaskPainter.h"
#include "face/Portrait.h"

namespace igortret {

// The face as a guest of the lamp's engine: it has the screen until somebody chooses a picture, and
// takes it back later.
class FaceGuest final : public lamp::Guest {
 public:
  void begin(WebServer& server) override;
  void tick(uint32_t nowMs) override;
  bool isOnScreen() const override { return onScreen_; }
  bool takeScreenRequested() override;
  void draw(uint32_t nowMs, lamp::FrameBuffer& frame) override;
  void stepAside(uint32_t nowMs) override;
  std::string statusJson() const override;

 private:
  void handleRequest(WebServer& server);
  void handleDisplay(WebServer& server);
  void receivePicture(WebServer& server);
  void handlePicture(WebServer& server);
  void show(display::DisplayRequest&& request, uint32_t nowMs, const uint8_t* file = nullptr);
  void forgetCard();
  // True when it is shown; `answer` is the status then, or what is wrong.
  bool showOnDisplay(std::string& body, uint32_t nowMs, std::string& answer);
  bool isShowing(uint32_t nowMs) const;
  uint32_t paintShown(uint32_t nowMs);
  void sendFrameOverCable();
  // True when the request is carried out; `answer` is the status then, or what is wrong.
  bool obey(const std::string& body, uint32_t nowMs, std::string& answer);
  void carryOut(const FaceRequest& request, uint32_t nowMs);
  void takeScreen(uint32_t nowMs);
  void startCheck(int way, uint32_t nowMs);
  void stopCheck();
  void showCheck(uint32_t nowMs);
  void countFrame(uint32_t nowMs);
  void listenToEyes(uint32_t nowMs);
  // False when the line was not from the camera.
  bool heed(const EyesReport& report, uint32_t nowMs);
  void listenToVoice(uint32_t nowMs);
  void listenToCable(uint32_t nowMs);
  // On the night of the thirty-first of December the frame counts down and lets fireworks off by
  // itself, by its own clock.
  void greetNewYear(uint32_t nowMs);

  MirrorSettings settings_;
  face::Face face_;
  face::MaskPainter mask_;
  face::BoyPainter boy_;
  face::Canvas canvas_;
  bool here_ = false;
  face::Point drawnAt_{};
  float drawnSize_ = 1.0f;
  float drawnMix_ = 0.0f;
  std::unique_ptr<face::PortraitMorph> morph_;

  bool onScreen_ = true;
  bool screenAsked_ = false;  // the engine is told once, see Guest::takeScreenRequested

  display::DisplayRequest shown_;  // what is instead of the face; kFace is nothing
  uint32_t shownSinceMs_ = 0;
  uint32_t revision_ = 0;
  bool commandActive_ = false;
  uint32_t calendarMs_ = 0;    // when the date was looked at
  uint16_t greetedYear_ = 0;   // once is enough
  bool greeting_ = false;

  // A staging area lives only for the duration of one HTTP request.
  std::unique_ptr<uint8_t[]> uploading_;
  size_t received_ = 0;
  bool complete_ = false;
  int uploadError_ = 0;
  uint32_t steppedAsideMs_ = 0;

  bool checking_ = false;
  int checkWay_ = FaceRequest::kEveryWay;  // what was asked for
  int shownWay_ = -1;
  uint32_t checkSinceMs_ = 0;

  uint32_t frames_ = 0;
  uint32_t countedSinceMs_ = 0;
  uint32_t framesPerSecond_ = 0;
  uint32_t paintMicros_ = 0;

  WiFiUDP voice_;
  bool listening_ = false;
  char line_[48] = {};
  size_t lineLength_ = 0;
  std::string cableLine_;
};

}  // namespace igortret

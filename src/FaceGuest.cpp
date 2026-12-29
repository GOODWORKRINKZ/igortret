#include "FaceGuest.h"

#include <HardwareSerial.h>
#include <WiFi.h>
#include <esp_random.h>
#include <sys/time.h>

#include <algorithm>
#include <ctime>
#include <new>

#include "display/NewYear.h"
#include "effects/Crossfade.h"
#include "EyesProtocol.h"
#include "Hub75Output.h"
#include "IgortretBoard.h"
#include "PanelCheck.h"
#include "FramePage.h"

// Fail the link rather than ship without the guard from scripts/limit_http.py.
extern void igortretBoundedParser();

namespace igortret {

namespace {

constexpr int kVoicePacketsPerTick = 8;
constexpr size_t kLongestRequest = FaceRequest::kMaxBody;
// A picture of 32 x 32 is 3 KB, in base64 4 KB, with the words around it a little more.
constexpr size_t kLongestDisplayRequest = 6 * 1024;
constexpr size_t kCableBufferBytes = 4096;
constexpr uint32_t kFadeMs = 250;
constexpr char kDisplayWord[] = "display ";
constexpr uint32_t kCountMs = 1000;
constexpr uint32_t kCalendarMs = 250;
constexpr uint32_t kCheerMs = 30UL * 1000UL;
// 1 January 2026, as in the engine: an earlier date is a clock nobody has set yet.
constexpr time_t kClockIsSet = 1767225600;

HardwareSerial& eyes = Serial2;

// The clock and the time zone are the engine's: it sets those of the system.
bool readWall(std::tm& wall, uint32_t& millisecond) {
  timeval now;
  gettimeofday(&now, nullptr);
  if (now.tv_sec < kClockIsSet) return false;
  localtime_r(&now.tv_sec, &wall);
  millisecond = static_cast<uint32_t>(now.tv_usec / 1000);
  return true;
}

// The new year people mean when they ask for its picture: until the summer it is the current one.
uint16_t yearToGreet() {
  std::tm wall;
  uint32_t millisecond;
  if (!readWall(wall, millisecond)) return 0;
  return static_cast<uint16_t>(wall.tm_year + 1900 + (wall.tm_mon >= 6 ? 1 : 0));
}

}  // namespace

void FaceGuest::begin(WebServer& server) {
  igortretBoundedParser();
  // A picture sent over the cable is longer than the 256 bytes the port keeps by default.
  Serial.flush();
  Serial.end();
  Serial.setRxBufferSize(kCableBufferBytes);
  Serial.begin(115200);
  revision_ = esp_random();
  loadMirrorSettings(settings_);
  face_.setPortrait(settings_.who == Who::kBoy);
  setPanelMap(settings_.panels);
  setPanelLink(settings_.link);
  face_.stay(settings_.stays);
  eyes.begin(config::kEyesBaud, SERIAL_8N1, config::kEyesRxPin, config::kEyesTxPin);
  pinMode(config::kEyesRxPin, INPUT_PULLUP);  // Without a camera the wire is not left hanging.
  installFramePage(server);
  server.on("/api/frame", HTTP_GET, [&server]() { sendLogicalFrame(server); });
  server.on("/api/face", HTTP_GET, [this, &server]() { server.send(200, "application/json", statusJson().c_str()); });
  server.on("/api/face", HTTP_POST, [this, &server]() { handleRequest(server); });
  server.on("/api/display", HTTP_GET, [this, &server]() { server.send(200, "application/json", statusJson().c_str()); });
  server.on("/api/display", HTTP_POST, [this, &server]() { handleDisplay(server); });
  server.on("/api/display/picture", HTTP_POST, [this, &server]() { handlePicture(server); },
            [this, &server]() { receivePicture(server); });
}

void FaceGuest::handleRequest(WebServer& server) {
  std::string answer;
  const bool done = obey(server.arg("plain").c_str(), millis(), answer);
  const int code = done ? 200 : (answer == "{\"error\":\"busy\"}" ? 503 : 400);
  server.send(code, "application/json", answer.c_str());
}

void FaceGuest::handleDisplay(WebServer& server) {
  const String source = server.arg("plain");
  std::string body(source.c_str(), source.length());
  std::string answer;
  const bool done = showOnDisplay(body, millis(), answer);
  server.send(done ? 200 : 400, "application/json", answer.c_str());
}

bool FaceGuest::showOnDisplay(std::string& body, uint32_t nowMs, std::string& answer) {
  display::DisplayRequest request;
  std::string problem = "too long";
  if (body.size() > kLongestDisplayRequest || !display::readDisplayRequest(body, request, problem)) {
    answer = "{\"error\":\"" + problem + "\"}";
    return false;
  }
  show(std::move(request), nowMs);
  answer = statusJson();
  return true;
}

void FaceGuest::show(display::DisplayRequest&& request, uint32_t nowMs, const uint8_t* file) {
  stopCheck();
  if (request.kind != display::DisplayRequest::Kind::kFace) face_.cancelScore(nowMs);
  if (request.kind == display::DisplayRequest::Kind::kPicture) {
    // Commit a validated image once. Fades are applied *on the way out* of this canvas.
    display::paintPicture(request, canvas_, file);
    std::vector<uint8_t>().swap(request.rgb);
  }
  if (++revision_ == 0) ++revision_;
  commandActive_ = true;
  greeting_ = false;
  shown_ = std::move(request);
  if (shown_.scene.year == 0) shown_.scene.year = yearToGreet();
  shownSinceMs_ = nowMs;
  onScreen_ = true;
  screenAsked_ = true;
  if (shown_.kind == display::DisplayRequest::Kind::kFace) face_.wake(nowMs);
}

void FaceGuest::forgetCard() {
  commandActive_ = false;
  shown_ = display::DisplayRequest{};
}

void FaceGuest::receivePicture(WebServer& server) {
  constexpr size_t capacity = static_cast<size_t>(face::Canvas::kSize) * face::Canvas::kSize * 3U;
  const HTTPUpload& upload = server.upload();
  switch (upload.status) {
    case UPLOAD_FILE_START:
      if (uploading_ || complete_ || uploadError_) {
        uploadError_ = 400;  // More than one file.
        return;
      }
      received_ = 0;
      if (ESP.getFreeHeap() > capacity + 8192U) uploading_.reset(new (std::nothrow) uint8_t[capacity]);
      if (!uploading_) uploadError_ = 503;
      break;
    case UPLOAD_FILE_WRITE:
      if (!uploading_ || uploadError_) return;
      if (upload.currentSize > capacity - received_) {
        uploadError_ = 413;
        return;
      }
      memcpy(uploading_.get() + received_, upload.buf, upload.currentSize);
      received_ += upload.currentSize;
      break;
    case UPLOAD_FILE_ABORTED:
      uploading_.reset();
      uploadError_ = 400;
      break;
    case UPLOAD_FILE_END:
      complete_ = !uploadError_ && received_ == upload.totalSize;
      break;
  }
}

void FaceGuest::handlePicture(WebServer& server) {
  if (uploadError_ == 503) {
    server.send(503, "application/json", "{\"error\":\"busy\"}");
    return;
  }
  std::string problem = "expected one RGB file and optional width, height and seconds";
  display::DisplayRequest request;
  const String width = server.arg("width");
  const String height = server.arg("height");
  const String seconds = server.arg("seconds");
  const int known = int(server.hasArg("width")) + int(server.hasArg("height")) + int(server.hasArg("seconds"));
  if (uploadError_ || !complete_ || !uploading_ || server.args() != known ||
      !display::describeUpload(received_, server.hasArg("width") ? width.c_str() : nullptr,
                               server.hasArg("height") ? height.c_str() : nullptr,
                               server.hasArg("seconds") ? seconds.c_str() : nullptr, request, problem)) {
    server.send(uploadError_ == 413 ? 413 : 400, "application/json", ("{\"error\":\"" + problem + "\"}").c_str());
    return;
  }
  show(std::move(request), millis(), uploading_.get());
  uploading_.reset();
  server.send(200, "application/json", statusJson().c_str());
}

bool FaceGuest::takeScreenRequested() {
  const bool asked = screenAsked_;
  screenAsked_ = false;
  return asked;
}

bool FaceGuest::isShowing(uint32_t nowMs) const {
  return shown_.kind != display::DisplayRequest::Kind::kFace &&
         (shown_.forMs == 0 || nowMs - shownSinceMs_ < shown_.forMs);
}

// Paint the next card and return the fade factor. Pictures already live in canvas_.
uint32_t FaceGuest::paintShown(uint32_t nowMs) {
  const uint32_t passed = nowMs - shownSinceMs_;
  switch (shown_.kind) {
    case display::DisplayRequest::Kind::kText:
      shown_.card.paint(passed / display::TextCard::kPageMs % shown_.card.pageCount(), shown_.color, canvas_);
      break;
    case display::DisplayRequest::Kind::kScene:
      shown_.scene.paint(passed, canvas_);
      break;
    case display::DisplayRequest::Kind::kPicture:
      return kFadeMs;  // Live drawing must not blink each time another stroke arrives.
    default:
      canvas_.fill(face::Color{0, 0, 0});
      return kFadeMs;
  }
  uint32_t light = std::min(passed, kFadeMs);
  if (shown_.forMs) light = std::min(light, shown_.forMs - passed);
  return light;
}

void FaceGuest::sendFrameOverCable() {
  // Each row is a multiple of three, so no intermediate base64 padding is needed.
  uint8_t row[face::Canvas::kSize * 3];
  Serial.print("frame: ");
  for (int y = 0; y < face::Canvas::kSize; ++y) {
    for (int x = 0; x < face::Canvas::kSize; ++x) {
      const face::Color color = canvas_.at(x, y);
      row[x * 3] = color.r;
      row[x * 3 + 1] = color.g;
      row[x * 3 + 2] = color.b;
    }
    Serial.print(display::encodeBase64(row, sizeof(row)).c_str());
  }
  Serial.println();
}

bool FaceGuest::obey(const std::string& body, uint32_t nowMs, std::string& answer) {
  FaceRequest request;
  std::string problem = "too long";
  const bool clear = body.size() <= kLongestRequest && readFaceRequest(body, settings_, request, problem);
  if (clear) {
    // Reserve both snapshots before accepting any part of the request, including its first cue.
    if (request.needsMorph() && !morph_) {
      if (ESP.getFreeHeap() > sizeof(face::PortraitMorph) + 14000U && ESP.getMaxAllocHeap() > sizeof(face::PortraitMorph))
        morph_.reset(new (std::nothrow) face::PortraitMorph);
      if (!morph_) { answer = "{\"error\":\"busy\"}"; return false; }
    }
    carryOut(request, nowMs);
  }
  answer = clear ? statusJson() : faceError(problem);
  return clear;
}

void FaceGuest::carryOut(const FaceRequest& request, uint32_t nowMs) {
  if (request.hasSettings) {
    settings_ = request.settings;
    saveMirrorSettings(settings_);
    setPanelMap(settings_.panels);
    setPanelLink(settings_.link);
    face_.stay(settings_.stays);
  }
  if (request.hasCheck) {
    if (request.check) {
      startCheck(request.checkWay, nowMs);
    } else {
      stopCheck();
    }
  }
  if (request.hasWho) face_.setPortrait(request.settings.who == Who::kBoy);
  if (request.hasShow && request.show && (request.hasCue || request.hasScore)) face_.appear(nowMs);
  if (request.hasScore) face_.play(request.score, nowMs);
  if (request.hasCue) face_.direct(request.cue, request.moodForMs, nowMs);
  if (request.hasLoudness) {
    face_.speak(request.loudness, nowMs);
  }
  if (request.hasShow) {
    if (request.show) {
      if (!request.hasCheck) stopCheck();
      takeScreen(nowMs);
      screenAsked_ = true;
    } else {
      stepAside(nowMs);
    }
  }
  if (request.leave) {
    face_.leave(nowMs);
  }
}

void FaceGuest::takeScreen(uint32_t nowMs) {
  forgetCard();
  onScreen_ = true;
  face_.wake(nowMs);
}

void FaceGuest::startCheck(int way, uint32_t nowMs) {
  takeScreen(nowMs);
  face_.cancelScore(nowMs);
  checking_ = true;
  checkWay_ = way;
  shownWay_ = -1;
  checkSinceMs_ = nowMs;
}

void FaceGuest::stopCheck() {
  if (checking_) {
    checking_ = false;
    setPanelLink(settings_.link);
  }
}

void FaceGuest::showCheck(uint32_t nowMs) {
  const int number = checkWay_ == FaceRequest::kEveryWay ? panelcheck::wayAt(nowMs - checkSinceMs_) : checkWay_;
  if (number != shownWay_) {
    shownWay_ = number;
    const PanelLink& link = number == 0 ? settings_.link : panelcheck::way(number).link;
    setPanelLink(link);
    Serial.printf("check: %d is %u kHz, %s edge, blanking %u, light %.2f\n", number, link.clockKhz,
                  link.otherEdge ? "the other" : "the usual", link.blanking,
                  static_cast<double>(panelcheck::way(number).light));
  }
  panelcheck::paint(number, canvas_);
}

void FaceGuest::stepAside(uint32_t nowMs) {
  face_.cancelScore(nowMs);
  stopCheck();
  forgetCard();
  onScreen_ = false;
  steppedAsideMs_ = nowMs;
}

void FaceGuest::tick(uint32_t nowMs) {
  // WebServer::handleClient finishes synchronously before tick, including disconnects.
  uploading_.reset();
  received_ = 0;
  complete_ = false;
  uploadError_ = 0;
  if (shown_.kind != display::DisplayRequest::Kind::kFace && !isShowing(nowMs)) {
    forgetCard();
    face_.wake(nowMs);
    if (greeting_) face_.feel(face::Mood::kLaughing, kCheerMs, nowMs);
    greeting_ = false;
  }
  greetNewYear(nowMs);
  if (checking_ || !onScreen_ || isShowing(nowMs)) face_.advanceHidden(nowMs);
  if (morph_ && !face_.needsMorphBuffer()) morph_.reset();
  listenToEyes(nowMs);
  listenToVoice(nowMs);
  listenToCable(nowMs);
  if (!onScreen_ && settings_.backAfterSeconds != 0 && nowMs - steppedAsideMs_ >= settings_.backAfterSeconds * 1000UL) {
    takeScreen(nowMs);
  }
}

void FaceGuest::greetNewYear(uint32_t nowMs) {
  if (nowMs - calendarMs_ < kCalendarMs) return;
  calendarMs_ = nowMs;
  std::tm wall;
  uint32_t millisecond;
  int32_t untilMs;
  uint16_t year;
  if (!readWall(wall, millisecond) || !display::isNewYearNear(wall, millisecond, untilMs, year)) return;
  if (greetedYear_ == year) return;
  // Not over a picture chosen on the page, and not in a frame that was told to be dark.
  if (!onScreen_ || checking_ || shown_.kind == display::DisplayRequest::Kind::kDark) return;
  greetedYear_ = year;
  display::DisplayRequest request;
  request.kind = display::DisplayRequest::Kind::kScene;
  request.scene.theme = display::Postcard::Theme::kNewYear;
  request.scene.seed = esp_random();
  request.scene.year = year;
  request.scene.countdownMs = static_cast<uint32_t>(std::max<int32_t>(0, untilMs));
  request.forMs = static_cast<uint32_t>(display::kNewYearAfterMs + untilMs);
  show(std::move(request), nowMs);
  greeting_ = true;
  screenAsked_ = false;  // Nobody has asked: a frame that is switched off stays so, a movie goes on.
  Serial.printf("new year: %u in %d ms\n", year, untilMs);
}

void FaceGuest::listenToEyes(uint32_t nowMs) {
  while (eyes.available() > 0) {
    const char next = static_cast<char>(eyes.read());
    if (next != '\n') {
      if (lineLength_ < sizeof(line_)) {
        line_[lineLength_] = next;
      }
      ++lineLength_;
      continue;
    }
    const EyesReport report = lineLength_ <= sizeof(line_) ? readEyesLine(line_, lineLength_) : EyesReport{};
    lineLength_ = 0;
    heed(report, nowMs);
  }
}

bool FaceGuest::heed(const EyesReport& report, uint32_t nowMs) {
  switch (report.kind) {
    case EyesReport::Kind::kPerson:
      face_.see(face::Point{report.x, report.y}, nowMs);
      return true;
    case EyesReport::Kind::kNobody:
    case EyesReport::Kind::kHello:
      face_.openEyes(nowMs);
      return true;
    case EyesReport::Kind::kNothing:
      break;
  }
  return false;
}

void FaceGuest::listenToVoice(uint32_t nowMs) {
  if (!listening_) {
    if (WiFi.getMode() == WIFI_MODE_NULL) {
      return;
    }
    listening_ = voice_.begin(config::kVoicePort) == 1;
    return;
  }
  for (int left = kVoicePacketsPerTick; left > 0 && voice_.parsePacket() > 0; --left) {
    char text[16];
    const int length = voice_.read(text, sizeof(text));
    float loudness = 0.0f;
    if (length > 0 && readLoudness(text, static_cast<size_t>(length), loudness)) {
      face_.speak(loudness, nowMs);
    }
  }
}

// Whatever may be asked over the network may be asked over the cable as well, a line at a time.
// The camera is heard here too: a computer with both boards on USB passes its lines on, and they
// are not answered (eyes/tools/follow.py).
void FaceGuest::listenToCable(uint32_t nowMs) {
  while (Serial.available() > 0) {
    const char next = static_cast<char>(Serial.read());
    if (next != '\n') {
      if (next != '\r' && cableLine_.size() <= kLongestDisplayRequest) {
        cableLine_ += next;
      }
      continue;
    }
    if (heed(readEyesLine(cableLine_.c_str(), cableLine_.size()), nowMs)) {
      // The face shows what it has seen.
    } else if (cableLine_ == "frame") {
      sendFrameOverCable();
    } else if (cableLine_.rfind(kDisplayWord, 0) == 0) {
      std::string body = cableLine_.substr(sizeof(kDisplayWord) - 1);
      std::string answer;
      showOnDisplay(body, nowMs, answer);
      Serial.print("display: ");
      Serial.println(answer.c_str());
    } else if (!cableLine_.empty()) {
      std::string answer;
      obey(cableLine_, nowMs, answer);
      Serial.print("face: ");
      Serial.println(answer.c_str());
    }
    cableLine_.clear();
  }
}

void FaceGuest::countFrame(uint32_t nowMs) {
  ++frames_;
  const uint32_t passed = nowMs - countedSinceMs_;
  if (passed >= kCountMs) {
    framesPerSecond_ = (frames_ * 1000U + passed / 2U) / passed;
    frames_ = 0;
    countedSinceMs_ = nowMs;
  }
}

void FaceGuest::draw(uint32_t nowMs, lamp::FrameBuffer& frame) {
  countFrame(nowMs);
  const uint32_t startedUs = micros();
  const bool showing = isShowing(nowMs);
  uint32_t light = kFadeMs;
  if (checking_) {
    showCheck(nowMs);
  } else if (showing) {
    light = paintShown(nowMs);
  } else {
    const face::Instant instant = face_.live(nowMs);
    here_ = instant.presence > 0.5f;
    drawnAt_ = instant.at;
    drawnSize_ = instant.size;
    drawnMix_ = instant.boy;
    if (instant.boy > 0.0f && instant.boy < 1.0f && morph_) {
      morph_->paint(nowMs, instant, mask_, boy_, canvas_);
    } else if (instant.boy >= 0.5f) {
      boy_.paint(instant, canvas_);
    } else {
      mask_.paint(instant, canvas_);
    }
    face::drawWardrobe(instant, canvas_);
  }
  for (int row = 0; row < face::Canvas::kSize; ++row) {
    for (int column = 0; column < face::Canvas::kSize; ++column) {
      const face::Color color = canvas_.at(column, row);
      frame.setPixel(static_cast<int16_t>(row), static_cast<int16_t>(column), lamp::Rgb{color.r, color.g, color.b});
    }
  }
  if (light < kFadeMs) frame.fade(static_cast<uint8_t>(255U * light / kFadeMs));
  // The first frame after a source switch may still be 100% the previous image.
  const bool settled = nowMs - shownSinceMs_ >= lamp::effects::Crossfade::kDurationMs;
  stageRevision(commandActive_ && !checking_ && settled && light > 0 ? revision_ : 0);
  paintMicros_ = micros() - startedUs;
}

std::string FaceGuest::statusJson() const {
  const uint32_t nowMs = millis();
  FaceStatus status;
  status.onScreen = onScreen_;
  status.here = onScreen_ && !checking_ && !isShowing(nowMs) && here_;
  status.eyes = face_.hasEyes(nowMs);
  status.sees = face_.seesSomebody(nowMs);
  status.speaking = face_.isSpeaking();
  status.mood = face_.mood();
  status.playing = onScreen_ && !checking_ && !isShowing(nowMs) && face_.playing();
  status.at = drawnAt_;
  status.size = drawnSize_;
  status.mix = drawnMix_;
  status.targetBoy = face_.targetBoy();
  status.wear = face_.wearing();
  status.milliamps = estimatedMilliamps();
  status.framesPerSecond = framesPerSecond_;
  status.checking = checking_;
  status.paintMicros = paintMicros_;
  status.showMicros = showMicros();
  const bool showing = isShowing(nowMs);
  status.showing = showing ? display::kindName(shown_.kind) : "face";
  status.showingLeftSeconds =
      showing && shown_.forMs != 0 ? (shown_.forMs - (nowMs - shownSinceMs_) + 999U) / 1000U : 0U;
  status.revision = revision_;
  status.presented = commandActive_ && (showing || shown_.kind == display::DisplayRequest::Kind::kFace)
                         ? presentedRevision() : 0;
  status.freeHeap = ESP.getFreeHeap();
  status.settings = settings_;
  return writeFaceStatus(status);
}

}  // namespace igortret

namespace lamp {

Guest* guest() {
  static igortret::FaceGuest guest;
  return &guest;
}

}  // namespace lamp

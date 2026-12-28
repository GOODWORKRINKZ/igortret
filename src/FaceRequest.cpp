#include "FaceRequest.h"

#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <initializer_list>
#include <string.h>

#include "PanelCheck.h"
#include "display/TextCard.h"

namespace igortret {

namespace {

// Variant slots are larger in the 64-bit native tests than on the ESP32.
constexpr size_t kRoom = std::max<size_t>(FaceRequest::kMaxBody, JSON_OBJECT_SIZE(16) + JSON_ARRAY_SIZE(12) +
    face::Score::kMax * (JSON_OBJECT_SIZE(9) + 2 * JSON_ARRAY_SIZE(2) + JSON_ARRAY_SIZE(3)) + 512);
constexpr float kLongestMoodSeconds = 24.0f * 3600.0f;

const char* nameOf(Who who) {
  return who == Who::kBoy ? "boy" : "mask";
}

bool refuse(std::string& problem, const char* text) {
  problem = text;
  return false;
}

bool knownFields(JsonObjectConst object, std::initializer_list<const char*> fields, std::string& problem) {
  for (const JsonPairConst entry : object) {
    const char* key = entry.key().c_str();
    const bool known = std::any_of(fields.begin(), fields.end(), [key](const char* name) { return strcmp(key, name) == 0; });
    if (!known || entry.value().isNull()) {
      problem = known ? "null field: " : "unknown field: ";
      problem.append(key, std::min<size_t>(48, strlen(key)));
      return false;
    }
  }
  return true;
}

bool numberIn(JsonVariantConst field, float low, float high) {
  return field.is<float>() && field.as<float>() >= low && field.as<float>() <= high;
}

bool readPoint(JsonVariantConst value, face::Point& point, bool& present) {
  present = !value.isNull();
  if (!present) return true;
  if (!value.is<JsonArrayConst>() || value.size() != 2 || !numberIn(value[0], -1, 1) || !numberIn(value[1], -1, 1)) return false;
  point = {value[0].as<float>(), value[1].as<float>()};
  return true;
}

bool readCue(JsonObjectConst json, face::Act& cue, bool& present, std::string& problem) {
  if (!json["mood"].isNull() && !face::moodByName(json["mood"].as<const char*>(), cue.mood))
    return refuse(problem, "mood: no such mood");
  if (!json["gesture"].isNull() && !face::gestureByName(json["gesture"].as<const char*>(), cue.gesture))
    return refuse(problem, "gesture: nod, shake, wink, jump, peek or wander");
  if (!readPoint(json["at"], cue.at, cue.hasAt)) return refuse(problem, "at: [x,y], -1..1");
  if (!readPoint(json["look"], cue.look, cue.hasLook)) return refuse(problem, "look: [x,y], -1..1");
  if (json.containsKey("morph")) {
    const char* target = json["morph"].as<const char*>();
    if (target && strcmp(target, "mask") == 0) cue.morph = 0;
    else if (target && strcmp(target, "boy") == 0) cue.morph = 1;
    else return refuse(problem, "morph: mask or boy");
  }
  if (json.containsKey("wear")) {
    const auto items = json["wear"].as<JsonArrayConst>();
    if (items.isNull() || items.size() > 3) return refuse(problem, "wear: an array of up to three accessories");
    cue.hasWear = true;
    for (const auto value : items) {
      face::Accessory item;
      if (!face::accessoryByName(value.as<const char*>(), item)) return refuse(problem, "wear: hat, crown, glasses or bowtie");
      if (cue.wear & item) return refuse(problem, "wear: duplicate accessory");
      cue.wear |= item;
    }
    if ((cue.wear & face::kHat) && (cue.wear & face::kCrown)) return refuse(problem, "wear: choose a hat or a crown");
  }
  if (json.containsKey("size")) {
    if (!numberIn(json["size"], 0.5f, 1.6f)) return refuse(problem, "size: 0.5..1.6");
    cue.size = json["size"].as<float>();
  }
  if (json.containsKey("over")) {
    if (!numberIn(json["over"], 0.15f, 8)) return refuse(problem, "over: 0.15..8 seconds");
    cue.overMs = static_cast<uint32_t>(json["over"].as<float>() * 1000 + 0.5f);
  }
  if (json.containsKey("hold")) {
    if (!numberIn(json["hold"], 0, 10)) return refuse(problem, "hold: 0..10 seconds");
    cue.holdMs = static_cast<uint32_t>(json["hold"].as<float>() * 1000 + 0.5f);
  }
  present = cue.morph >= 0 || cue.hasWear || cue.hasAt || cue.hasLook || cue.size > 0.0f || cue.mood != face::Mood::kCount || cue.gesture != face::Gesture::kNone;
  return true;
}

bool readScore(JsonVariantConst json, face::Score& score, std::string& problem) {
  if (!json.is<JsonArrayConst>() || json.size() > face::Score::kMax) return refuse(problem, "acts: an array of at most 12 steps");
  for (JsonVariantConst step : json.as<JsonArrayConst>()) {
    bool present = false;
    if (!step.is<JsonObjectConst>()) return refuse(problem, "acts: expected a step object");
    const JsonObjectConst fields = step.as<JsonObjectConst>();
    if (!knownFields(fields, {"at", "size", "look", "mood", "gesture", "over", "hold", "wear", "morph"}, problem) ||
        !readCue(fields, score.acts[score.count], present, problem) || !present) {
      problem = "acts[" + std::to_string(score.count) + "]: " + (present || !problem.empty() ? problem : "empty step");
      return false;
    }
    ++score.count;
  }
  return true;
}

bool readLink(JsonVariantConst panels, PanelLink& link, std::string& problem) {
  const long clock = panels["clockKhz"] | static_cast<long>(link.clockKhz);
  if (clock < PanelLink::kSlowestKhz || clock > PanelLink::kFastestKhz) {
    return refuse(problem, "clockKhz: 1000..20000");
  }
  const int blanking = panels["blanking"] | static_cast<int>(link.blanking);
  if (blanking < 1 || blanking > PanelLink::kMostBlanking) {
    return refuse(problem, "blanking: 1..4 clocks");
  }
  const int drive = panels["drive"] | static_cast<int>(link.drive);
  if (drive < 0 || drive > PanelLink::kHardestDrive) {
    return refuse(problem, "drive: 0..3");
  }
  link.clockKhz = static_cast<uint16_t>(clock);
  link.drive = static_cast<uint8_t>(drive);
  link.blanking = static_cast<uint8_t>(blanking);
  link.otherEdge = panels["otherEdge"] | link.otherEdge;
  return true;
}

bool readPanels(JsonVariantConst json, MirrorSettings& settings, std::string& problem) {
  const JsonVariantConst panels = json["panels"];
  if (panels.isNull()) {
    return true;
  }
  if (!panels.is<JsonObjectConst>() || !knownFields(panels.as<JsonObjectConst>(),
      {"turns", "firstIsLower", "upperIsTurned", "lowerIsTurned", "clockKhz", "otherEdge", "blanking", "drive"}, problem)) {
    if (problem.empty()) problem = "panels: expected an object";
    return false;
  }
  for (const char* name : {"firstIsLower", "upperIsTurned", "lowerIsTurned", "otherEdge"}) {
    if (!panels[name].isNull() && !panels[name].is<bool>()) { problem = std::string(name) + ": expected a boolean"; return false; }
  }
  for (const char* name : {"turns", "clockKhz", "blanking", "drive"}) {
    if (!panels[name].isNull() && !panels[name].is<int>()) { problem = std::string(name) + ": expected an integer"; return false; }
  }
  PanelMap& map = settings.panels;
  const int turns = panels["turns"] | static_cast<int>(map.quarterTurns);
  if (turns < 0 || turns > 3) {
    return refuse(problem, "turns: 0..3 quarters clockwise");
  }
  map.quarterTurns = static_cast<uint8_t>(turns);
  map.firstIsLower = panels["firstIsLower"] | map.firstIsLower;
  map.upperIsTurned = panels["upperIsTurned"] | map.upperIsTurned;
  map.lowerIsTurned = panels["lowerIsTurned"] | map.lowerIsTurned;
  return readLink(panels, settings.link, problem);
}

bool readSettings(JsonVariantConst json, FaceRequest& request, std::string& problem) {
  const JsonVariantConst who = json["who"];
  if (!who.isNull()) {
    const char* name = who.as<const char*>();
    if (name == nullptr || (strcmp(name, "mask") != 0 && strcmp(name, "boy") != 0)) {
      return refuse(problem, "who: mask or boy");
    }
    request.hasWho = true;
    request.settings.who = strcmp(name, "boy") == 0 ? Who::kBoy : Who::kMask;
  }
  request.settings.stays = json["stay"] | request.settings.stays;
  const JsonVariantConst back = json["backAfter"];
  if (!back.isNull()) {
    if (!back.is<uint16_t>()) {
      return refuse(problem, "backAfter: seconds, 0 is never");
    }
    request.settings.backAfterSeconds = back.as<uint16_t>();
  }
  request.hasSettings = !who.isNull() || !json["stay"].isNull() || !back.isNull() || !json["panels"].isNull();
  return readPanels(json, request.settings, problem);
}

void addFlag(std::string& json, const char* name, bool value) {
  json += ",\"";
  json += name;
  json += value ? "\":true" : "\":false";
}

void addNumber(std::string& json, const char* name, uint32_t value) {
  json += ",\"";
  json += name;
  json += "\":";
  json += std::to_string(static_cast<unsigned long>(value));
}

}  // namespace

bool readFaceRequest(const std::string& body, const MirrorSettings& now, FaceRequest& request, std::string& problem) {
  request = FaceRequest{};
  request.settings = now;
  problem.clear();
  if (body.size() > FaceRequest::kMaxBody) return refuse(problem, "face request: at most 3072 bytes");
  DynamicJsonDocument document(kRoom);
  if (deserializeJson(document, body) || !document.is<JsonObject>()) {
    return refuse(problem, "not a JSON object");
  }
  const JsonObjectConst json = document.as<JsonObjectConst>();
  if (!knownFields(json, {"at", "size", "mood", "gesture", "look", "over", "for", "acts", "morph", "wear", "show", "say", "leave", "check",
                          "who", "stay", "backAfter", "panels"}, problem)) return false;
  for (const char* key : {"show", "stay", "leave"}) {
    if (json.containsKey(key) && !json[key].is<bool>()) { problem = std::string(key) + ": expected a boolean"; return false; }
  }
  if (!readCue(json, request.cue, request.hasCue, problem)) return false;
  if (json.containsKey("over") && !request.hasCue) return refuse(problem, "over: expected a cue");
  if (json.containsKey("for")) {
    if (request.cue.mood == face::Mood::kCount || !numberIn(json["for"], 0, kLongestMoodSeconds))
      return refuse(problem, "for: seconds for a mood, up to a day");
    request.moodForMs = static_cast<uint32_t>(json["for"].as<float>() * 1000);
  }
  if (json.containsKey("acts")) {
    if (request.hasCue || (json.containsKey("show") && !json["show"].as<bool>()) || (json["leave"] | false) || json.containsKey("check"))
      return refuse(problem, "acts: cannot also direct, leave, hide or check");
    request.hasScore = true;
    if (!readScore(json["acts"], request.score, problem)) return false;
  }
  if (!json["show"].isNull()) {
    request.hasShow = true;
    request.show = json["show"].as<bool>();
  }
  if (!json["say"].isNull()) {
    if (!numberIn(json["say"], 0, 1)) return refuse(problem, "say: 0..1");
    request.hasLoudness = true;
    request.loudness = json["say"].as<float>();
  }
  const JsonVariantConst check = json["check"];
  if (!check.isNull()) {
    if (!check.is<bool>() && !check.is<int>()) return refuse(problem, "check: expected a boolean or a number");
    request.hasCheck = true;
    const bool isWay = check.is<int>();
    request.check = isWay || check.as<bool>();
    request.checkWay = isWay ? check.as<int>() : FaceRequest::kEveryWay;
    if (isWay && (request.checkWay < 0 || request.checkWay > panelcheck::kWays)) {
      return refuse(problem, "check: true, false or a number of the way");
    }
  }
  request.leave = json["leave"] | false;
  return readSettings(json, request, problem);
}

// Field names come from the caller; let the JSON writer quote them even on the error path.
std::string faceError(const std::string& problem) {
  StaticJsonDocument<JSON_OBJECT_SIZE(1)> error;
  error["error"] = problem.c_str();
  std::string reply;
  serializeJson(error, reply);
  return reply;
}

std::string writeFaceStatus(const FaceStatus& status) {
  std::string json = "{\"who\":\"";
  json += nameOf(status.settings.who);
  json += "\",\"mood\":\"";
  json += face::moodName(status.mood);
  json += "\"";
  addFlag(json, "onScreen", status.onScreen);
  addFlag(json, "here", status.here);
  addFlag(json, "eyes", status.eyes);
  addFlag(json, "sees", status.sees);
  addFlag(json, "speaking", status.speaking);
  addFlag(json, "playing", status.playing);
  char position[72];
  snprintf(position, sizeof(position), ",\"at\":[%.3f,%.3f],\"size\":%.3f", static_cast<double>(status.at.x),
           static_cast<double>(status.at.y), static_cast<double>(status.size));
  json += position;
  snprintf(position, sizeof(position), ",\"mix\":%.3f,\"morph\":\"%s\",\"wear\":[", static_cast<double>(status.mix),
           status.targetBoy ? "boy" : "mask");
  json += position;
  bool first = true;
  for (const auto item : {face::kHat, face::kCrown, face::kGlasses, face::kBowtie}) {
    if (!(status.wear & item)) continue;
    json += first ? "\"" : ",\"";
    json += face::accessoryName(item);
    json += "\"";
    first = false;
  }
  json += "]";
  addFlag(json, "stay", status.settings.stays);
  addNumber(json, "backAfter", status.settings.backAfterSeconds);
  addNumber(json, "milliamps", status.milliamps);
  addNumber(json, "fps", status.framesPerSecond);
  addNumber(json, "paintUs", status.paintMicros);
  addNumber(json, "showUs", status.showMicros);
  addFlag(json, "checking", status.checking);
  json += ",\"showing\":\"";
  json += status.showing;
  json += "\"";
  addNumber(json, "left", status.showingLeftSeconds);
  addNumber(json, "revision", status.revision);
  addNumber(json, "presented", status.presented);
  addNumber(json, "freeHeap", status.freeHeap);
  // For whoever wants to know in advance whether his words will go on one screen.
  addNumber(json, "width", face::Canvas::kSize);
  addNumber(json, "height", face::Canvas::kSize);
  addNumber(json, "textLimit", display::TextCard::kLimit);
  json += ",\"textFits\":[";
  for (int size = 0; size < display::TextCard::kSizes; ++size) {
    const display::TextCard::Grid grid = display::TextCard::grid(size);
    json += size == 0 ? "[" : ",[";
    json += std::to_string(static_cast<int>(grid.columns)) + "," + std::to_string(static_cast<int>(grid.rows)) + "]";
  }
  json += "]";
  json += ",\"panels\":{\"turns\":" + std::to_string(static_cast<int>(status.settings.panels.quarterTurns));
  addFlag(json, "firstIsLower", status.settings.panels.firstIsLower);
  addFlag(json, "upperIsTurned", status.settings.panels.upperIsTurned);
  addFlag(json, "lowerIsTurned", status.settings.panels.lowerIsTurned);
  addNumber(json, "clockKhz", status.settings.link.clockKhz);
  addFlag(json, "otherEdge", status.settings.link.otherEdge);
  addNumber(json, "blanking", status.settings.link.blanking);
  addNumber(json, "drive", status.settings.link.drive);
  json += "},\"moods\":[";
  for (int mood = 0; mood < static_cast<int>(face::Mood::kCount); ++mood) {
    json += mood == 0 ? "\"" : ",\"";
    json += face::moodName(static_cast<face::Mood>(mood));
    json += "\"";
  }
  json += "]}";
  return json;
}

bool readLoudness(const char* text, size_t length, float& loudness) {
  constexpr char kWord[] = "say ";
  constexpr size_t kWordLength = sizeof(kWord) - 1U;
  char number[12];
  if (length <= kWordLength || length - kWordLength >= sizeof(number) || strncmp(text, kWord, kWordLength) != 0) {
    return false;
  }
  memcpy(number, text + kWordLength, length - kWordLength);
  number[length - kWordLength] = '\0';
  char* end = nullptr;
  const float value = strtof(number, &end);
  if (end == number || value < 0.0f || value > 1.0f) {
    return false;
  }
  loudness = value;
  return true;
}

}  // namespace igortret

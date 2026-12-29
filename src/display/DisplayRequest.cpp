#include "display/DisplayRequest.h"

#include <ArduinoJson.h>
#include <ctype.h>
#include <cmath>
#include <cstdlib>
#include <string.h>

#include <algorithm>
#include <initializer_list>
#include <utility>

namespace igortret::display {

namespace {

constexpr size_t kRoom = 1024;
constexpr size_t kLongestText = 600;  // bytes; TextCard keeps the count of letters

bool refuse(std::string& problem, const char* text) {
  problem = text;
  return false;
}

int valueOf(char symbol) {
  if (symbol >= 'A' && symbol <= 'Z') return symbol - 'A';
  if (symbol >= 'a' && symbol <= 'z') return symbol - 'a' + 26;
  if (symbol >= '0' && symbol <= '9') return symbol - '0' + 52;
  if (symbol == '+') return 62;
  if (symbol == '/') return 63;
  return -1;
}

int hexValue(char symbol) {
  if (symbol >= '0' && symbol <= '9') return symbol - '0';
  if (symbol >= 'a' && symbol <= 'f') return symbol - 'a' + 10;
  if (symbol >= 'A' && symbol <= 'F') return symbol - 'A' + 10;
  return -1;
}

bool readColor(JsonVariantConst json, face::Color& color, std::string& problem) {
  const char* text = json.as<const char*>();
  if (text == nullptr || json.as<JsonString>().size() != 7 || strlen(text) != 7 || text[0] != '#') {
    return refuse(problem, "color: #RRGGBB");
  }
  uint8_t channels[3];
  for (int i = 0; i < 3; ++i) {
    const int high = hexValue(text[1 + 2 * i]);
    const int low = hexValue(text[2 + 2 * i]);
    if (high < 0 || low < 0) {
      return refuse(problem, "color: #RRGGBB");
    }
    channels[i] = static_cast<uint8_t>(high * 16 + low);
  }
  color = face::Color{channels[0], channels[1], channels[2]};
  return true;
}

// Whoever writes a field wrongly has to hear of it: the name goes into the answer, only its
// letters and digits.
bool knowsAll(JsonObjectConst json, std::initializer_list<const char*> names, const char* where,
              std::string& problem) {
  for (const JsonPairConst field : json) {
    const char* name = field.key().c_str();
    const bool known = std::any_of(names.begin(), names.end(),
                                   [name](const char* one) { return strcmp(one, name) == 0; });
    if (!known) {
      problem = std::string("no such field") + where + ": ";
      for (size_t i = 0; name[i] != '\0' && i < 24; ++i) {
        problem += isalnum(static_cast<unsigned char>(name[i])) != 0 || name[i] == '_' ? name[i] : '?';
      }
      return false;
    }
  }
  return true;
}

bool readTime(double seconds, DisplayRequest& request, std::string& problem) {
  if (!std::isfinite(seconds) || seconds < 0 || seconds > DisplayRequest::kLongestSeconds ||
      (seconds > 0 && seconds < 0.001)) {
    return refuse(problem, "seconds: 0..86400 (0 until replaced, otherwise at least 0.001)");
  }
  request.forMs = static_cast<uint32_t>(seconds * 1000.0 + 0.5);
  return true;
}

bool dimension(const char* value, int& out) {
  if (!value || !*value) return false;
  out = 0;
  for (; *value; ++value) {
    if (*value < '0' || *value > '9') return false;
    out = 10 * out + (*value - '0');
    if (out > DisplayRequest::kLargestPicture) return false;
  }
  return out > 0;
}

bool readScene(JsonVariantConst value, DisplayRequest& request, std::string& problem) {
  constexpr const char* kThemes = "scene.theme: victory, support or newyear";
  if (!value.is<JsonObjectConst>()) return refuse(problem, "scene: {theme, seed}");
  if (!knowsAll(value.as<JsonObjectConst>(), {"theme", "seed", "countdown"}, " in scene", problem)) return false;
  if (!value["seed"].is<uint32_t>()) return refuse(problem, "scene.seed: unsigned 32-bit integer");
  auto theme = value["theme"].as<JsonString>();
  if (!theme.c_str() || theme.size() != 7) return refuse(problem, kThemes);
  if (!strcmp(theme.c_str(), "victory")) request.scene.theme = Postcard::Theme::kVictory;
  else if (!strcmp(theme.c_str(), "support")) request.scene.theme = Postcard::Theme::kSupport;
  else if (!strcmp(theme.c_str(), "newyear")) request.scene.theme = Postcard::Theme::kNewYear;
  else return refuse(problem, kThemes);
  request.scene.seed = value["seed"].as<uint32_t>();
  request.kind = DisplayRequest::Kind::kScene;
  request.forMs = 15000;  // A celebration is short even if the caller forgets a timeout.
  const bool newYear = request.scene.theme == Postcard::Theme::kNewYear;
  if (value.containsKey("countdown")) {
    if (!newYear || !value["countdown"].is<uint32_t>() || value["countdown"].as<uint32_t>() > DisplayRequest::kLongestCountdown) {
      return refuse(problem, "scene.countdown: whole seconds, 0..99, for newyear only");
    }
    request.scene.countdownMs = value["countdown"].as<uint32_t>() * 1000U;
  }
  if (newYear) request.forMs = request.scene.countdownMs + 60000U;  // three salutes and more
  return true;
}

bool readPicture(JsonVariantConst json, DisplayRequest& request, std::string& problem) {
  if (!json.is<JsonObjectConst>()) {
    return refuse(problem, "picture: {width, height, rgb}");
  }
  if (!knowsAll(json.as<JsonObjectConst>(), {"width", "height", "rgb"}, " in picture", problem)) {
    return false;
  }
  const int width = json["width"] | 0;
  const int height = json["height"] | 0;
  const char* rgb = json["rgb"].as<const char*>();
  if (width > DisplayRequest::kLargestJsonPicture || height > DisplayRequest::kLargestJsonPicture) {
    return refuse(problem, "picture: up to 32x32 here, bigger ones as a file to /api/display/picture");
  }
  if (width < 1 || height < 1 || rgb == nullptr) {
    return refuse(problem, "picture: {width, height: 1..32, rgb: base64 of width*height*3 bytes}");
  }
  const size_t pixels = static_cast<size_t>(width) * static_cast<size_t>(height);
  if (!json["width"].is<int>() || !json["height"].is<int>() || json["rgb"].as<JsonString>().size() != pixels * 4U ||
      strlen(rgb) != pixels * 4U || !decodeBase64(rgb, pixels * 4U, request.rgb) || request.rgb.size() != pixels * 3U) {
    request.rgb.clear();
    return refuse(problem, "picture: rgb must be base64 of width*height*3 bytes");
  }
  request.width = static_cast<uint8_t>(width);
  request.height = static_cast<uint8_t>(height);
  return true;
}

}  // namespace

bool decodeBase64(const char* text, size_t length, std::vector<uint8_t>& bytes) {
  bytes.clear();
  const size_t paddedLength = length;
  while (length > 0 && text[length - 1] == '=') {
    --length;
  }
  const size_t padding = paddedLength - length;
  if (length % 4 == 1 || padding > 2 || (padding != 0 && paddedLength % 4 != 0)) {
    return false;
  }
  bytes.reserve(length * 3 / 4);
  uint32_t buffer = 0;
  int bits = 0;
  for (size_t i = 0; i < length; ++i) {
    const int value = valueOf(text[i]);
    if (value < 0) {
      bytes.clear();
      return false;
    }
    buffer = (buffer << 6) | static_cast<uint32_t>(value);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      bytes.push_back(static_cast<uint8_t>(buffer >> bits));
    }
  }
  if (bits != 0 && (buffer & ((1U << bits) - 1U)) != 0) {
    bytes.clear();
    return false;
  }
  return true;
}

std::string encodeBase64(const uint8_t* bytes, size_t length) {
  static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string text;
  text.reserve((length + 2) / 3 * 4);
  for (size_t i = 0; i < length; i += 3) {
    const uint32_t chunk = static_cast<uint32_t>(bytes[i]) << 16 |
                           (i + 1 < length ? static_cast<uint32_t>(bytes[i + 1]) << 8 : 0U) |
                           (i + 2 < length ? static_cast<uint32_t>(bytes[i + 2]) : 0U);
    text += kAlphabet[(chunk >> 18) & 63U];
    text += kAlphabet[(chunk >> 12) & 63U];
    text += i + 1 < length ? kAlphabet[(chunk >> 6) & 63U] : '=';
    text += i + 2 < length ? kAlphabet[chunk & 63U] : '=';
  }
  return text;
}

bool readDisplayRequest(std::string& body, DisplayRequest& request, std::string& problem) {
  request = DisplayRequest{};
  StaticJsonDocument<kRoom> document;
  // A mutable buffer is read in place: the text of a picture is not copied into the document.
  if (body.empty() || body.find('\0') != std::string::npos || deserializeJson(document, &body[0], body.size()) || !document.is<JsonObject>()) {
    return refuse(problem, "not a JSON object");
  }
  const JsonObjectConst json = document.as<JsonObjectConst>();
  if (!knowsAll(document.as<JsonObjectConst>(),
                {"text", "color", "seconds", "picture", "clear", "dark", "face", "scene"}, "", problem)) {
    return false;
  }
  const bool text = json.containsKey("text");
  const bool picture = json.containsKey("picture");
  const bool scene = json.containsKey("scene");
  int actions = int(text) + int(picture) + int(scene);
  for (const char* key : {"face", "dark", "clear"}) {
    if (!json.containsKey(key)) continue;
    ++actions;
    if (!json[key].is<bool>() || !json[key].as<bool>()) return refuse(problem, "face, clear, dark: true only");
  }
  if (actions != 1) return refuse(problem, "one of: text, picture, scene, clear: true, face: true");
  if (json.containsKey("color") && !text) return refuse(problem, "color is for text only");
  if (text) {
    const char* words = json["text"].as<const char*>();
    if (!words || json["text"].as<JsonString>().size() != strlen(words) || strlen(words) > kLongestText || !request.card.read(words, strlen(words))) {
      return refuse(problem, "text: up to 120 letters of UTF-8, not only spaces");
    }
    request.kind = DisplayRequest::Kind::kText;
    if (json.containsKey("color") && !readColor(json["color"], request.color, problem)) return false;
  } else if (scene) {
    if (!readScene(json["scene"], request, problem)) return false;
  } else if (picture) {
    if (!readPicture(json["picture"], request, problem)) {
      return false;
    }
    request.kind = DisplayRequest::Kind::kPicture;
  } else {
    request.kind = json.containsKey("face") ? DisplayRequest::Kind::kFace : DisplayRequest::Kind::kDark;
  }
  if (!json.containsKey("seconds")) return true;
  if (!json["seconds"].is<double>() || request.kind == DisplayRequest::Kind::kFace) {
    return refuse(problem, "seconds: expected a number for text, picture, scene or clear");
  }
  return readTime(json["seconds"].as<double>(), request, problem);
}

bool describeUpload(size_t size, const char* width, const char* height, const char* seconds,
                    DisplayRequest& request, std::string& problem) {
  request = DisplayRequest{};
  const auto badSize = [&]() { return refuse(problem, "one RGB file, width and height: 1..64"); };
  if (!size || size > 3U * DisplayRequest::kLargestPicture * DisplayRequest::kLargestPicture) return badSize();
  int w = 1;
  int h = 1;
  if (!width && !height) {
    while (3U * w * w < size) ++w;
    h = w;
  } else if (!dimension(width, w) || !dimension(height, h)) {
    return badSize();
  }
  if (size != 3U * w * h) return badSize();
  if (seconds) {
    if (seconds[0] < '0' || seconds[0] > '9' || strspn(seconds, "0123456789.") != strlen(seconds)) {
      return refuse(problem, "seconds: 0..86400");
    }
    char* end = nullptr;
    const double value = std::strtod(seconds, &end);
    if (*end != 0) return refuse(problem, "seconds: 0..86400");
    if (!readTime(value, request, problem)) return false;
  }
  request.kind = DisplayRequest::Kind::kPicture;
  request.width = static_cast<uint8_t>(w);
  request.height = static_cast<uint8_t>(h);
  return true;
}

void paintPicture(const DisplayRequest& request, face::Canvas& canvas, const uint8_t* file) {
  canvas.fill(face::Color{0, 0, 0});
  if (!request.width || !request.height ||
      (!file && request.rgb.size() != static_cast<size_t>(request.width) * request.height * 3U)) return;
  const uint8_t* pixels = file ? file : request.rgb.data();
  constexpr int kSide = face::Canvas::kSize;
  const int scale = std::max(1, std::min(kSide / request.width, kSide / request.height));
  const int left = (kSide - request.width * scale) / 2;
  const int top = (kSide - request.height * scale) / 2;
  for (int y = 0; y < request.height * scale; ++y) {
    const uint8_t* row = pixels + static_cast<size_t>(y / scale) * request.width * 3U;
    for (int x = 0; x < request.width * scale; ++x) {
      const uint8_t* pixel = row + static_cast<size_t>(x / scale) * 3U;
      canvas.set(left + x, top + y, face::Color{pixel[0], pixel[1], pixel[2]});
    }
  }
}

const char* kindName(DisplayRequest::Kind kind) {
  switch (kind) {
    case DisplayRequest::Kind::kText:
      return "text";
    case DisplayRequest::Kind::kScene:
      return "scene";
    case DisplayRequest::Kind::kPicture:
      return "picture";
    case DisplayRequest::Kind::kDark:
      return "dark";
    default:
      return "face";
  }
}

}  // namespace igortret::display

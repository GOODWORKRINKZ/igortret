#pragma once

#include <stdint.h>

#include <string>
#include <vector>

#include "display/TextCard.h"
#include "display/Postcard.h"
#include "face/Canvas.h"

namespace igortret::display {

// One command, validated in full before it can replace the current picture.
struct DisplayRequest {
  enum class Kind : uint8_t { kText, kPicture, kDark, kFace, kScene };

  static constexpr uint32_t kLongestSeconds = 24U * 3600U;
  static constexpr int kLargestPicture = face::Canvas::kSize;
  // In JSON a picture is read whole and copied, and the chip has no room for two copies of a big
  // one: those go as a file, see readUploadedPicture.
  static constexpr int kLargestJsonPicture = 32;
  static constexpr uint32_t kLongestCountdown = 99;  // seconds: there is room for two digits

  Kind kind = Kind::kFace;
  TextCard card;
  Postcard scene;
  face::Color color{255, 220, 170};
  uint32_t forMs = 0;  // then the face comes back; 0 is until the next request

  // A picture: rows from the top, three bytes a pixel. It is made as big as the screen allows by a
  // whole number of times and put in the middle.
  uint8_t width = 0;
  uint8_t height = 0;
  std::vector<uint8_t> rgb;  // small JSON images only
};

// Reads the request. `body` may be changed: strings are read in place, a picture takes no copy of
// its text. False: `problem` says what is wrong, and nothing is to be shown.
bool readDisplayRequest(std::string& body, DisplayRequest& request, std::string& problem);

// Multipart picture: a single RGB file. If both sizes are absent infer a square.
// Query strings are checked in full; a typo must not make an image permanent.
bool describeUpload(size_t size, const char* width, const char* height, const char* seconds,
                    DisplayRequest& request, std::string& problem);

// Standard base64, with or without the padding. False on anything else.
bool decodeBase64(const char* text, size_t length, std::vector<uint8_t>& bytes);
std::string encodeBase64(const uint8_t* bytes, size_t length);

// Paints a picture of the request into the canvas, scaled and centred.
void paintPicture(const DisplayRequest& request, face::Canvas& canvas, const uint8_t* file = nullptr);

const char* kindName(DisplayRequest::Kind kind);

}  // namespace igortret::display

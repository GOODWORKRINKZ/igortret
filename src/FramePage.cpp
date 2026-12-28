#include "FramePage.h"
#include <WebServer.h>
#include "FramePageData.h"

namespace igortret {
namespace {
// The existing engine dashboard remains reachable for Wi-Fi, brightness, Lux and OTA.
const char kSettings[] PROGMEM = R"HTML(<!doctype html><html lang="ru"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Игортрет · настройки</title>
<link rel="icon" href="/favicon.svg"><link rel="stylesheet" href="/styles.css">
<script type="module" src="/script.js"></script></head><body><a href="/draw">← К холсту Игортрета</a>
<div id="app"></div></body></html>)HTML";
}
void installFramePage(WebServer& server) {
  const auto page = [&server]() {
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html; charset=utf-8", reinterpret_cast<const char*>(kFramePage), sizeof(kFramePage));
  };
  server.on("/", HTTP_GET, page);
  server.on("/draw", HTTP_GET, page);
  server.on("/screen", HTTP_GET, page);
  server.on("/settings", HTTP_GET, [&server]() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", kSettings);
  });
}
}  // namespace igortret

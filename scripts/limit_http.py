"""Keep big drawings out of the non-streaming Arduino request parser.

PlatformIO build middleware, for Arduino-ESP32 2.0.14 (espressif32@6.6.0).
Only the object in this build uses the adapter. Do not edit a shared package.
"""
from pathlib import Path

from SCons.Script import Import

Import('env')

# Before the Arduino WebServer creates plainBuf and another copy as a String.
# A form containing firmware is streamed to flash by the engine as before.
GUARD = r"""
    constexpr int jsonLimit = 6144;
    constexpr int pictureLimit = 3 * 64 * 64 + 2048;
    const int limit = isForm && _currentUri == "/api/display/picture" ? pictureLimit :
                      _currentUri == "/api/face" ? 3072 : jsonLimit;
    const bool firmware = isForm && _currentUri == "/api/update/upload";
    const bool oversized = _clientContentLength < 0 || (!firmware && _clientContentLength > limit);
    const bool busy = !isForm && _clientContentLength > 0 && !oversized &&
        (ESP.getMaxAllocHeap() < unsigned(_clientContentLength) + 1536U ||
         ESP.getFreeHeap() < unsigned(_clientContentLength) * 4U + 8192U);
    if (oversized || busy) {
      // Let an ordinary upload finish before closing its TCP connection.
      // Neither the bytes we store nor the time we wait scale with an arbitrary header.
      const uint32_t start = millis();
      int left = _clientContentLength;
      uint8_t discard[256];
      while (left > 0 && left <= 32768 && client.connected() && millis() - start < 1200U) {
        const int n = client.read(discard, left < 256 ? left : 256);
        if (n > 0) left -= n;
        else delay(1);
      }
      _contentLength = CONTENT_LENGTH_NOT_SET;
      send(oversized ? 413 : 503, "application/json",
           oversized ? "{\"error\":\"body too large; send RGB as multipart to /api/display/picture\"}"
                     : "{\"error\":\"busy\"}");
      return false;
    }
"""
COPY = r"""if (!arg.value.concat(plainBuf, plainLength)) {
            free(plainBuf);
            _contentLength = CONTENT_LENGTH_NOT_SET;
            send(503, "application/json", "{\"error\":\"busy\"}");
            return false;
          }"""


def bounded_request(env, node):
    source = Path(node.srcnode().get_abspath())
    if not source.as_posix().endswith('/WebServer/src/Parsing.cpp'):
        return node
    original = source.read_text(encoding='utf-8')
    before = '    if (!isForm){\n      size_t plainLength;'
    copy = 'arg.value = String(plainBuf);'
    if original.count(before) != 1 or original.count(copy) != 1:
        raise RuntimeError('WebServer changed: check the HTTP size limit before building')
    adapted = original.replace(before, GUARD + before).replace(copy, COPY)
    adapted += '\nvoid igortretBoundedParser() {}\n'
    target = Path(env.subst('$BUILD_DIR')) / 'bounded' / 'Parsing.cpp'
    target.parent.mkdir(exist_ok=True, parents=True)
    if not target.is_file() or target.read_text(encoding='utf-8') != adapted:
        target.write_text(adapted, encoding='utf-8')
    print('Igortret: bounded WebServer request parser')
    return env.File(str(target))


env.AddBuildMiddleware(bounded_request, '*Parsing.cpp')

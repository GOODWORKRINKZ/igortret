#include <esp_heap_caps.h>
#include <stdlib.h>

#include "face/Canvas.h"

namespace igortret::face {

// Asked for words only, the heap gives the instruction RAM first. The twelve kilobytes this leaves
// to everybody else are most of what a movie over the network and an open page need together.
volatile uint32_t* Canvas::wordMemory() {
  auto* words = static_cast<volatile uint32_t*>(heap_caps_malloc(kPixels * sizeof(uint32_t), MALLOC_CAP_32BIT));
  if (words == nullptr) abort();  // At the start there is always room for it.
  for (int i = 0; i < kPixels; ++i) words[i] = 0;
  return words;
}

}  // namespace igortret::face

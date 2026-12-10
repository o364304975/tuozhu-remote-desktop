#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Emit horizontal runs of changed tiles in an RGB565 frame. The source and
// previous frame have the same tightly packed dimensions; edge tiles may be
// smaller. Exact comparison avoids losing a pixel to a hash collision.
template <typename Emit>
void p4FrameDamage(const uint16_t* previous, const uint16_t* current,
                   int width, int height, Emit emit) {
  constexpr int tileWidth = 64, tileHeight = 32;
  for (int y = 0; y < height; y += tileHeight) {
    const int h = std::min(tileHeight, height - y);
    int run = -1;
    for (int x = 0; x < width; x += tileWidth) {
      const int w = std::min(tileWidth, width - x);
      bool changed = false;
      for (int row = 0; row < h && !changed; ++row) {
        const size_t offset = size_t(y + row) * width + x;
        changed = std::memcmp(previous + offset, current + offset,
                              size_t(w) * sizeof(uint16_t)) != 0;
      }
      if (changed && run < 0) run = x;
      if (!changed && run >= 0) { emit(run, y, x - run, h); run = -1; }
    }
    if (run >= 0) emit(run, y, width - run, h);
  }
}

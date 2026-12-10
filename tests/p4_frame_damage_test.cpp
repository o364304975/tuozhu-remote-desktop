#include "p4_frame_damage.h"
#include "p4_camera_display_status.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

int main() {
  constexpr int width = 137, height = 70;
  std::vector<uint16_t> before(width * height, 0), after = before, panel = before;
  auto apply = [&]() {
    size_t area = 0;
    int rectangles = 0;
    p4FrameDamage(before.data(), after.data(), width, height,
      [&](int x, int y, int w, int h) {
        assert(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= width && y + h <= height);
        ++rectangles;
        area += size_t(w) * h;
        for (int row = y; row < y + h; ++row) {
          const size_t offset = size_t(row) * width + x;
          std::copy_n(after.begin() + offset, w, panel.begin() + offset);
          std::copy_n(after.begin() + offset, w, before.begin() + offset);
        }
      });
    assert(panel == after && before == after);
    return std::pair<int, size_t>(rectangles, area);
  };
  assert(apply().first == 0);
  after[width * 69 + 136] = 0xffff; // partial tile at bottom right
  const auto small = apply();
  assert(small.first == 1 && small.second < width * height / 10);
  after[1] = 1;
  after[130] = 2; // non-adjacent tiles in the same band
  assert(apply().first == 2);
  std::fill(after.begin(), after.end(), 0xf0f0);
  assert(apply().second == width * height);

  // Many sparse and dense changes must produce exactly the same panel pixels
  // as replacing the entire frame, including tiles across all four edges.
  uint32_t random = 42;
  for (int frame = 0; frame < 100; ++frame) {
    for (int i = 0; i < (frame % 3 ? 100 : width * height); ++i) {
      random = random * 1664525u + 1013904223u;
      const size_t index = random % after.size();
      random = random * 1664525u + 1013904223u;
      after[index] = uint16_t(random >> 16);
    }
    apply();
  }

  P4CameraDisplayStatus camera, previous = camera;
  assert(camera == previous);
  camera.busy = true; assert(!(camera == previous)); previous = camera;
  camera.busy = false; assert(!(camera == previous)); previous = camera;
  camera.automatic = true; assert(!(camera == previous)); previous = camera;
  camera.nextUpdateAt = 123; assert(!(camera == previous)); previous = camera;
  std::strcpy(camera.blockedBy, "network"); assert(!(camera == previous));
}

#pragma once
#include <cstdint>
#include <ctime>
// Declared outside the camera feature gate: the live-view page always asks for
// the timing struct, even on builds where the camera service is compiled out.
struct P4CameraTiming {
  time_t capturedAt = 0;
  time_t nextUpdateAt = 0;
  bool busy = false;
  bool automatic = false;
  char blockedBy[24]{};
};
#if defined(BOARD_IS_WS_P4_7B)
#include <LovyanGFX.hpp>
#include <vector>
#include "bambu_state.h"
#include "p4_dashboard_layout.h"
#if defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
void initP4CameraService();
void registerP4CameraRoutes();
void startP4CameraService();
void tickP4CameraService();
void p4CameraVisibility(uint8_t slot, bool visible);
uint32_t p4CameraGeneration();
bool drawP4Camera(lgfx::LovyanGFX& target, const PrinterSlot& printer, int x, int y);
// Same frame, nearest-neighbour scaled into an arbitrary 16:9 box. The full
// "live view" page needs 704x396, which is 2.4x the 294x165 snapshot the panel
// card uses; a plain pushImage would leave three quarters of the frame empty.
bool drawP4CameraScaled(lgfx::LovyanGFX& target, const PrinterSlot& printer,
                        int x, int y, int w, int h);
// Row-strip resampler shared by the real and the host-preview camera paths.
// Strips keep the scratch buffer small (48 rows) instead of allocating a
// second full-screen RGB565 buffer next to the framebuffer sprite.
inline bool p4BlitCamera16x9(lgfx::LovyanGFX& target, const uint16_t* pixels,
                             int x, int y, int w, int h) {
  if (!pixels || w <= 0 || h <= 0) return false;
  constexpr int STRIP = 48;
  static std::vector<uint16_t> strip;
  strip.resize(static_cast<size_t>(w) * STRIP);
  for (int top = 0; top < h; top += STRIP) {
    const int rows = h - top < STRIP ? h - top : STRIP;
    for (int dy = 0; dy < rows; ++dy) {
      const int sy = p4ui::CAMERA_OFFSET_Y +
                     (top + dy) * p4ui::CAMERA_H / h;
      const uint16_t* src = pixels + sy * p4ui::IMAGE_W;
      uint16_t* dst = strip.data() + static_cast<size_t>(dy) * w;
      for (int dx = 0; dx < w; ++dx) dst[dx] = src[dx * p4ui::IMAGE_W / w];
    }
    target.pushImage(x, y + top, w, rows, strip.data());
  }
  return true;
}
bool p4CameraJobName(const PrinterSlot& printer, char* out, size_t capacity);
bool p4CameraBusy();
bool p4CameraHasImage(const PrinterSlot& printer);
void p4CameraTiming(const PrinterSlot& printer, P4CameraTiming& timing);
void followP4CameraDefault(bool& showCamera, bool& imageChosen,
                           uint32_t& lastGeneration, uint32_t generation,
                           bool hasCurrentImage);
#if defined(P4_PREVIEW)
#include "p4_dashboard_layout.h"
constexpr uint16_t p4PreviewCameraPaper = (p4ui::PANEL_BACKGROUND >> 8) | (p4ui::PANEL_BACKGROUND << 8);
inline std::vector<uint16_t> p4PreviewCamera(p4ui::IMAGE_W * p4ui::IMAGE_CONTENT_H, p4PreviewCameraPaper);
inline bool p4CameraBusy() { return false; }
inline bool p4CameraHasImage(const PrinterSlot&) { return true; }
inline void p4CameraTiming(const PrinterSlot&, P4CameraTiming& timing) {
  timing = {};
  timing.capturedAt = 1792937702;
  timing.nextUpdateAt = 1792937762;
  timing.automatic = true;
}
inline void followP4CameraDefault(bool& showCamera, bool& imageChosen,
                                  uint32_t& lastGeneration, uint32_t generation,
                                  bool hasCurrentImage) {
  if (lastGeneration == generation) return;
  lastGeneration = generation;
  if (!imageChosen && hasCurrentImage) showCamera = true;
}
inline uint32_t p4CameraGeneration() { return 12; }
inline bool p4CameraJobName(const PrinterSlot&, char* out, size_t capacity) {
  if (out && capacity) out[0] = 0;
  return false;
}
inline const uint16_t* p4PreviewCameraFrame() {
  // Synthetic 16:9 content, including all four corners; useful for proving
  // that the renderer does not crop the source or move the rest of the page.
  std::fill(p4PreviewCamera.begin(),p4PreviewCamera.end(),p4PreviewCameraPaper);
  for (int row = 0; row < p4ui::CAMERA_H; ++row) {
    for (int col = 0; col < p4ui::IMAGE_W; ++col) {
      p4PreviewCamera[(row+p4ui::CAMERA_OFFSET_Y) * p4ui::IMAGE_W + col] = ((col / 26 + row / 18) & 1) ? 0x001f : 0x07e0;
    }
  }
  return p4PreviewCamera.data();
}
inline bool drawP4Camera(lgfx::LovyanGFX& target, const PrinterSlot&, int x, int y) {
  target.pushImage(x, y, p4ui::IMAGE_W, p4ui::IMAGE_CONTENT_H, p4PreviewCameraFrame());
  return true;
}
inline bool drawP4CameraScaled(lgfx::LovyanGFX& target, const PrinterSlot&,
                               int x, int y, int w, int h) {
  return p4BlitCamera16x9(target, p4PreviewCameraFrame(), x, y, w, h);
}
#endif // P4_PREVIEW
#else
// P4 board, camera service compiled out: the live-view tab is hidden, but the
// renderer still compiles the page, so every entry point needs a stub.
inline void initP4CameraService() {}
inline void registerP4CameraRoutes() {}
inline void startP4CameraService() {}
inline void tickP4CameraService() {}
inline void p4CameraVisibility(uint8_t, bool) {}
inline void followP4CameraDefault(bool&, bool&, uint32_t&, uint32_t, bool) {}
inline bool p4CameraBusy() { return false; }
inline bool p4CameraHasImage(const PrinterSlot&) { return false; }
inline void p4CameraTiming(const PrinterSlot&, P4CameraTiming& timing) { timing = {}; }
inline uint32_t p4CameraGeneration() { return 0; }
inline bool p4CameraJobName(const PrinterSlot&, char* out, size_t capacity) {
  if (out && capacity) out[0] = 0;
  return false;
}
inline bool drawP4CameraScaled(lgfx::LovyanGFX&, const PrinterSlot&, int, int, int, int) {
  return false;
}
#endif // P4_CLOUD_CAMERA_EXPERIMENTAL
#else
// Non-P4 board: nothing here references LovyanGFX or PrinterSlot.
inline void initP4CameraService() {}
inline void registerP4CameraRoutes() {}
inline void startP4CameraService() {}
inline void tickP4CameraService() {}
inline void p4CameraVisibility(uint8_t, bool) {}
inline void followP4CameraDefault(bool&, bool&, uint32_t&, uint32_t, bool) {}
#endif

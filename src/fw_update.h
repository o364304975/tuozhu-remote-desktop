#pragma once
#include <cstdint>

// Device-side release check. The portal can ask GitHub from the browser, but a
// headless device has to answer two questions on its own: "is there a newer
// build than mine" and "which asset belongs to this panel". Both are here so
// the answer is the same whether it is read over HTTP or drawn on the screen.
struct FwUpdateInfo {
  bool     checked;      // at least one attempt finished (ok or not)
  bool     failed;       // the last attempt could not reach GitHub
  bool     available;    // latest tag is newer than FW_VERSION
  char     latest[24];   // tag as published, e.g. "V0.2"
  char     url[256];     // asset for this BOARD_VARIANT, empty if none matched
  char     detail[48];   // last error, or "" — shown by the portal only
  uint32_t checkedAtMs;  // millis() of the last finished attempt
};

// Cheap: call it from loop(). Spawns the network task when the interval has
// elapsed (or a check was requested) and the link is up; returns immediately.
void fwUpdateTick(bool linkUp);
void fwUpdateRequestCheck();
const FwUpdateInfo& fwUpdateInfo();

// True while a check is in flight — the portal shows "Checking..." instead of
// firing a second request every time the page is opened.
bool fwUpdateBusy();

#if !defined(ENABLE_OTA_AUTO)
// Boards built without the online-update path still compile the renderer and
// the web routes, so every entry point needs a body that does nothing.
inline void fwUpdateTick(bool) {}
inline void fwUpdateRequestCheck() {}
inline bool fwUpdateBusy() { return false; }
inline const FwUpdateInfo& fwUpdateInfo() {
  static const FwUpdateInfo empty{};
  return empty;
}
#endif

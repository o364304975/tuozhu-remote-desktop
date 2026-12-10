#pragma once
#include <cstdint>

// Keep the last route that actually returned an image for this printer. A
// failed attempt or an unknown route must not erase a working preference.
class P4CameraRoutePreference {
 public:
  bool preferRelay() const { return preferRelay_; }
  void observe(bool success, uint8_t connectionPath) {
    if (!success) return;
    if (connectionPath == 3) preferRelay_ = true;
    else if (connectionPath == 1 || connectionPath == 2) preferRelay_ = false;
  }
 private:
  bool preferRelay_ = true;
};

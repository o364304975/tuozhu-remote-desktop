#pragma once
#include <cstdint>

namespace bambu_camera {
// Keep a portion of the overall snapshot deadline for an alternate route.
// The first route can return early, in which case the alternate gets the rest.
constexpr uint32_t snapshotPreferredBudget(uint32_t totalMs, bool allowFallback) {
  return allowFallback ? totalMs - totalMs / 3 : totalMs;
}
constexpr uint32_t snapshotRemainingBudget(uint32_t totalMs, uint32_t elapsedMs) {
  return elapsedMs < totalMs ? totalMs - elapsedMs : 0;
}
}

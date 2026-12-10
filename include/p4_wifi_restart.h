#pragma once

#include <cstdint>

struct P4WifiRestartStats {
  uint32_t offlineMs;
  uint32_t attempts;
  uint32_t stationRestartAttempted;
  uint32_t internalFree;
  uint32_t internalLargest;
  uint32_t dmaFree;
  uint32_t dmaLargest;
  uint32_t psramFree;
  uint32_t heapFailures;
};

// Call from the Wi-Fi owner immediately before its fallback ESP.restart().
void p4WifiRecordRestart(uint32_t offlineMs, unsigned attempts, bool stationRestartAttempted);
// Consume the RTC marker in setup(), before starting the network workers.
void p4WifiReportPreviousRestart();
// The boot record, when present, remains immutable until the next restart.
const P4WifiRestartStats* p4WifiPreviousRestart();

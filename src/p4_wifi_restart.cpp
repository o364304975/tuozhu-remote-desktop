#include "p4_wifi_restart.h"

#if defined(BOARD_IS_WS_P4_7B)
#include <Arduino.h>
#include <atomic>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include "p4_tls_memory.h"

namespace {
// Change the marker when the RTC layout changes.
constexpr uint32_t kRestartMagic = 0x50345731;
constexpr uint32_t kInternalCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr uint32_t kDmaCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA;

struct RestartMarker {
  P4WifiRestartStats stats;
  volatile uint32_t magic;
};

RTC_NOINIT_ATTR RestartMarker pendingRestart;
P4WifiRestartStats previousRestart{};
bool previousRestartValid = false;
}

void p4WifiRecordRestart(uint32_t offlineMs, unsigned attempts, bool stationRestartAttempted) {
  pendingRestart.magic = 0;
  pendingRestart.stats = {
    offlineMs, attempts, uint32_t(stationRestartAttempted),
    static_cast<uint32_t>(heap_caps_get_free_size(kInternalCaps)),
    static_cast<uint32_t>(heap_caps_get_largest_free_block(kInternalCaps)),
    static_cast<uint32_t>(heap_caps_get_free_size(kDmaCaps)),
    static_cast<uint32_t>(heap_caps_get_largest_free_block(kDmaCaps)),
    static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
    p4HeapAllocationFailures(),
  };
  std::atomic_thread_fence(std::memory_order_release);
  pendingRestart.magic = kRestartMagic;
  std::atomic_thread_fence(std::memory_order_seq_cst);
}

void p4WifiReportPreviousRestart() {
  const esp_reset_reason_t reason = esp_reset_reason();
  previousRestartValid = pendingRestart.magic == kRestartMagic && reason == ESP_RST_SW;
  if (previousRestartValid) previousRestart = pendingRestart.stats;
  pendingRestart.magic = 0;
  Serial.printf("[boot] reset_reason=%d\n", int(reason));
  if (!previousRestartValid) return;

  const auto& stats = previousRestart;
  Serial.printf("[wifi-restart] previous_boot offline_ms=%lu attempts=%lu station_restart_attempted=%lu "
                "internal_free=%lu internal_largest=%lu dma_free=%lu dma_largest=%lu "
                "psram_free=%lu heap_failures=%lu\n",
                (unsigned long)stats.offlineMs, (unsigned long)stats.attempts,
                (unsigned long)stats.stationRestartAttempted, (unsigned long)stats.internalFree,
                (unsigned long)stats.internalLargest, (unsigned long)stats.dmaFree,
                (unsigned long)stats.dmaLargest, (unsigned long)stats.psramFree,
                (unsigned long)stats.heapFailures);
}

const P4WifiRestartStats* p4WifiPreviousRestart() {
  return previousRestartValid ? &previousRestart : nullptr;
}
#endif

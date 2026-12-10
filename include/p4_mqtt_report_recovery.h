#pragma once
#include "bambu_state.h"

// Owned by one printer's MQTT worker. A broker can keep answering PINGREQ
// after the subscription has stopped delivering usable printer reports.
class P4MqttReportRecovery {
 public:
  enum class Action { None, RequestStatus, Reconnect };

  void beginSession(BambuState& state) {
    state.awaitingPrintStatus = true;
    probePending_ = false;
  }

  // Called on a connected socket after its initial pushall. Only a report
  // carrying the job state can confirm which print survived a reporting gap.
  Action poll(uint32_t now, bool cloud, BambuState& state, uint32_t lastRequest) {
    // Running printers normally send deltas. While idle, even fresh heater
    // deltas cannot confirm that a print-start notification wasn't missed.
    const uint32_t lastReport = state.printing ? state.lastPrintDataMs : state.lastPrintStateMs;
    const uint32_t cloudStaleMs = state.printing ? BAMBU_PRINT_STALE_TIMEOUT
                                                 : BAMBU_CLOUD_IDLE_PUSHALL_INTERVAL;
    const uint32_t staleMs = cloud ? cloudStaleMs : BAMBU_STALE_TIMEOUT;
    if (!state.awaitingPrintStatus && uint32_t(now - lastReport) < staleMs) {
      probePending_ = false;
      reconnectCoolingDown_ = false;
      return Action::None;
    }
    state.awaitingPrintStatus = true;

    if (probePending_ && uint32_t(now - probeAt_) >= replyTimeoutMs &&
        (!reconnectCoolingDown_ || uint32_t(now - reconnectAt_) >= silentReconnectIntervalMs)) {
      probePending_ = false;
      reconnectCoolingDown_ = true;
      reconnectAt_ = now;
      return Action::Reconnect;
    }

    // A powered-off cloud printer looks like a silent subscription. Keep
    // polling slowly after the first rebuild, even if no report ever arrived.
    const uint32_t retryMs = cloud ? (reconnectCoolingDown_ ? BAMBU_CLOUD_IDLE_PUSHALL_INTERVAL
                                                           : BAMBU_PRINT_STALE_TIMEOUT)
                                   : BAMBU_PUSHALL_INTERVAL;
    if (uint32_t(now - lastRequest) < retryMs) return Action::None;
    probePending_ = true;
    probeAt_ = now;
    return Action::RequestStatus;
  }

 private:
  static constexpr uint32_t replyTimeoutMs = 30000;
  static constexpr uint32_t silentReconnectIntervalMs = 15 * 60 * 1000;
  uint32_t probeAt_ = 0, reconnectAt_ = 0;
  bool probePending_ = false, reconnectCoolingDown_ = false;
};

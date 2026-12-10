#pragma once
#include <cstdint>
#include <esp_wifi.h>
#include "p4_hosted_probe.h"

// The owner has requested STA mode. This RPC works even without an AP or DHCP.
inline bool p4WifiDriverFault(esp_err_t result, wifi_mode_t mode, bool transportFailure) {
  if (result == ESP_OK)
    return mode == WIFI_MODE_NULL || mode == WIFI_MODE_AP || mode == WIFI_MODE_NAN;
  // Hosted 2.13.1 also returns ESP_FAIL for local RPC setup errors. Only a
  // transport failure reported by Hosted during this query disambiguates it.
  if (result == ESP_FAIL) return transportFailure;
  return result == ESP_ERR_WIFI_NOT_INIT || result == ESP_ERR_TIMEOUT || result == ESP_ERR_WIFI_TIMEOUT;
}

struct P4WifiDriverProbeThreshold {
  uint32_t lostLinkDelayMs;
  uint32_t startupDelayMs;
  unsigned minimumAttempts;

  bool due(uint32_t noIpDurationMs, unsigned attempts, bool hadIpSinceBoot) const {
    const uint32_t delayMs = hadIpSinceBoot ? lostLinkDelayMs : startupDelayMs;
    return attempts >= minimumAttempts && noIpDurationMs >= delayMs;
  }
};

enum class P4WifiAction : uint8_t { Wait, Connect, RestartStation, ProbeDriver };

struct P4WifiOutage {
  uint32_t since = 0;
  uint32_t lastAttempt = 0;
  unsigned attempts = 0;
  bool active = false;
  bool hadIp = false;
  bool stationRestarted = false;
  bool stationRestartRequested = false;
  P4HostedProbeEvidence driverFailures;

  void begin(uint32_t now) {
    if (active) return;
    active = true;
    since = now;
  }

  void reset() {
    active = false;
    attempts = 0;
    stationRestarted = false;
    stationRestartRequested = false;
    driverFailures.clear();
  }

  void connected() {
    hadIp = true;
    reset();
  }

  void attempted(P4WifiAction action, uint32_t now) {
    ++attempts;
    lastAttempt = now;
    if (action == P4WifiAction::RestartStation) {
      stationRestarted = true;
      stationRestartRequested = false;
      driverFailures.clear();
    }
  }

  bool confirmDriverFault(bool fault, uint32_t now) {
    if (active && stationRestarted && fault) return driverFailures.recordFailure(now);
    driverFailures.clear();
    return false;
  }
};

struct P4WifiRecoveryPolicy {
  P4WifiDriverProbeThreshold driverProbe;
  uint32_t dhcpWaitMs;
  uint32_t stationDelayMs;
  uint32_t startupStationDelayMs;

  bool waitingForDhcp(bool associated, uint32_t associatedAt, uint32_t now) const {
    return associated && uint32_t(now - associatedAt) < dhcpWaitMs;
  }

  P4WifiAction next(P4WifiOutage& outage, uint32_t now, uint32_t retryMs,
                    bool associated, uint32_t associatedAt, bool otaActive) const {
    using Action = P4WifiAction;
    if (!outage.active || otaActive) {
      outage.driverFailures.clear();
      return Action::Wait;
    }
    if (outage.stationRestartRequested && !outage.stationRestarted) return Action::RestartStation;
    // DHCP starts at association, which can occur late in a connection attempt.
    if (waitingForDhcp(associated, associatedAt, now)) {
      outage.driverFailures.clear();
      return Action::Wait;
    }
    if (outage.attempts && uint32_t(now - outage.lastAttempt) < retryMs) return Action::Wait;
    const uint32_t offlineMs = now - outage.since;
    const uint32_t stationAfter = outage.hadIp ? stationDelayMs : startupStationDelayMs;
    if (!outage.stationRestarted && outage.attempts >= 4 && offlineMs >= stationAfter)
      return Action::RestartStation;
    if (outage.stationRestarted && driverProbe.due(offlineMs, outage.attempts, outage.hadIp))
      return Action::ProbeDriver;
    return Action::Connect;
  }
};

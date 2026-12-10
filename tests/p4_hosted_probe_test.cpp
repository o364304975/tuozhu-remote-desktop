#include "config.h"
#include "p4_hosted_probe.h"
#include "p4_wifi_reboot_policy.h"
#include <cassert>
#include <cstdint>
#include <initializer_list>

namespace {
using Action = P4WifiAction;
constexpr P4WifiRecoveryPolicy policy{
  {P4_WIFI_LOST_LINK_PROBE_MS, P4_WIFI_STARTUP_PROBE_MS, P4_WIFI_DRIVER_PROBE_MIN_ATTEMPTS},
  P4_WIFI_DHCP_WAIT_MS, P4_WIFI_STA_RESTART_MS, P4_WIFI_STARTUP_STA_MS,
};

void testProbeEvidence() {
  P4HostedProbeEvidence evidence;
  assert(!evidence.recordFailure(0));
  assert(!evidence.recordFailure(29999));  // multiple MQTT slots cannot force an instant rebuild
  assert(evidence.recordFailure(30000));
  assert(!evidence.recordFailure(60000)); // a rebuild consumes the evidence

  evidence.clear(); // a successful probe or a fresh association clears it
  assert(!evidence.recordFailure(1000));
  assert(!evidence.recordFailure(301001)); // old failure is not evidence of a current fault
  assert(evidence.recordFailure(331001));

  evidence.clear();
  assert(!evidence.recordFailure(UINT32_MAX - 10000));
  assert(evidence.recordFailure(20000)); // millis() rollover
}

void testPreviouslyOnlineRecovery() {
  P4WifiOutage outage;
  outage.connected();
  assert(policy.next(outage, 0, 10000, false, 0, false) == Action::Wait);
  outage.begin(0);
  for (uint32_t now = 0; now <= 40000; now += 10000) {
    assert(policy.next(outage, now, 10000, false, 0, false) == Action::Connect);
    outage.attempted(Action::Connect, now);
  }
  outage.begin(60000);
  assert(outage.since == 0); // millisecond zero is a valid outage start.
  assert(policy.next(outage, 69999, 30000, false, 0, false) == Action::Wait);
  assert(policy.next(outage, 70000, 30000, false, 0, false) == Action::Connect);
  outage.attempted(Action::Connect, 70000);
  assert(policy.next(outage, P4_WIFI_STA_RESTART_MS, 30000, false, 0, false) == Action::Wait);
  assert(policy.next(outage, 100000, 30000, false, 0, true) == Action::Wait);
  assert(policy.next(outage, 100000, 30000, false, 0, false) == Action::RestartStation);
  outage.attempted(Action::RestartStation, 100000);
  assert(outage.stationRestarted);
  assert(policy.next(outage, 129999, 30000, false, 0, false) == Action::Wait);
  assert(policy.next(outage, 130000, 30000, false, 0, false) == Action::Connect);

  outage.connected();
  assert(!outage.active && !outage.attempts && !outage.stationRestarted);
  assert(outage.hadIp);
  const uint32_t nextOutage = 250000;
  outage.begin(nextOutage);
  assert(policy.next(outage, nextOutage, 10000, false, 0, false) == Action::Connect);
  for (uint32_t offset = 0; offset <= 20000; offset += 10000)
    outage.attempted(Action::Connect, nextOutage + offset);
  assert(policy.next(outage, nextOutage + P4_WIFI_STA_RESTART_MS, 10000, false, 0, false) == Action::Connect);
  outage.attempted(Action::Connect, nextOutage + 30000);
  assert(policy.next(outage, nextOutage + P4_WIFI_STA_RESTART_MS - 1, 10000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, nextOutage + P4_WIFI_STA_RESTART_MS, 30000, false, 0, false) == Action::RestartStation);
}

void testDhcpAndConfirmedStaleAssociation() {
  P4WifiOutage outage;
  outage.connected();
  const uint32_t connectionStart = 1000;
  const uint32_t retryMs = WIFI_BACKOFF_PHASE2_MS;
  outage.begin(connectionStart);
  outage.attempted(Action::Connect, connectionStart);
  const uint32_t associatedAt = connectionStart + 28000;
  const uint32_t dhcpDeadline = associatedAt + P4_WIFI_DHCP_WAIT_MS;
  assert(policy.next(outage, connectionStart + retryMs, retryMs, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, dhcpDeadline - 1, retryMs, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, dhcpDeadline, retryMs, true, associatedAt, false) == Action::Connect);

  // The C6 probe confirmed the old association was invalid, so DHCP wait no
  // longer applies. Let the OTA owner finish before restarting the station.
  outage.stationRestartRequested = true;
  const uint32_t confirmed = associatedAt + 1000;
  assert(policy.next(outage, confirmed, retryMs, true, associatedAt, true) == Action::Wait);
  assert(policy.next(outage, confirmed, retryMs, true, associatedAt, false) == Action::RestartStation);
  outage.attempted(Action::RestartStation, confirmed);
  assert(!outage.stationRestartRequested);
  assert(policy.next(outage, confirmed + retryMs - 1, retryMs, false, 0, false) == Action::Wait);
  outage.connected();
  assert(!outage.stationRestartRequested);
}

void testStartupGraceBeforeDriverProbe() {
  P4WifiOutage outage;
  outage.begin(0);
  for (uint32_t now = 0; now <= 30000; now += 10000)
    outage.attempted(Action::Connect, now);
  assert(policy.next(outage, P4_WIFI_STA_RESTART_MS, 30000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, P4_WIFI_STARTUP_STA_MS - 1, 30000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, P4_WIFI_STARTUP_STA_MS, 30000, false, 0, false) == Action::RestartStation);
  outage.attempted(Action::RestartStation, P4_WIFI_STARTUP_STA_MS);
  const uint32_t retryMs = WIFI_BACKOFF_PHASE3_MS;
  assert(policy.next(outage, P4_WIFI_STARTUP_PROBE_MS, retryMs, false, 0, false) == Action::Connect);
  assert(policy.next(outage, P4_WIFI_STARTUP_PROBE_MS, retryMs, false, 0, true) == Action::Wait);

  while (outage.attempts < policy.driverProbe.minimumAttempts)
    outage.attempted(Action::Connect, outage.lastAttempt + retryMs);
  assert(policy.next(outage, P4_WIFI_STARTUP_PROBE_MS - 1, retryMs, false, 0, false) == Action::Connect);
  // A connection just started when the deadline expires must get a chance.
  outage.attempted(Action::Connect, P4_WIFI_STARTUP_PROBE_MS - 1);
  const uint32_t deadline = P4_WIFI_STARTUP_PROBE_MS - 1 + retryMs;
  assert(policy.next(outage, deadline - 1, retryMs, false, 0, false) == Action::Wait);
  const uint32_t associatedAt = deadline - 1000;
  assert(policy.next(outage, deadline, retryMs, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, deadline, retryMs, false, 0, true) == Action::Wait);
  assert(policy.next(outage, deadline, retryMs, false, 0, false) == Action::ProbeDriver);
  const bool transportFault = p4WifiDriverFault(ESP_FAIL, WIFI_MODE_MAX, true);
  assert(!outage.confirmDriverFault(transportFault, deadline));
  outage.attempted(Action::ProbeDriver, deadline);
  assert(policy.next(outage, deadline + retryMs - 1, retryMs, false, 0, false) == Action::Wait);
  assert(policy.next(outage, deadline + retryMs, retryMs, false, 0, false) == Action::ProbeDriver);
  assert(outage.confirmDriverFault(transportFault, deadline + retryMs));

  const unsigned minimum = policy.driverProbe.minimumAttempts;
  assert(!policy.driverProbe.due(P4_WIFI_LOST_LINK_PROBE_MS - 1, minimum, true));
  assert(policy.driverProbe.due(P4_WIFI_LOST_LINK_PROBE_MS, minimum, true));
  assert(!policy.driverProbe.due(P4_WIFI_LOST_LINK_PROBE_MS, minimum - 1, true));
}

void testLongOutageWithResponsiveDriver(bool previouslyOnline, bool associated) {
  P4WifiOutage outage;
  if (previouslyOnline) outage.connected();
  outage.begin(0);
  uint32_t associatedAt = 0;
  unsigned restarts = 0, probes = 0;
  // Without association this covers a missing AP or rejected credentials.
  // With association, DHCP never gives the station an address.
  for (uint32_t now = 0; now <= 6 * 60 * 60 * 1000; now += 1000) {
    const auto action = policy.next(outage, now, WIFI_BACKOFF_PHASE3_MS, associated, associatedAt, false);
    if (action == Action::Wait) continue;
    if (action == Action::RestartStation) ++restarts;
    if (action == Action::ProbeDriver) {
      ++probes;
      assert(restarts == 1);
      assert(!outage.confirmDriverFault(p4WifiDriverFault(ESP_OK, WIFI_MODE_STA, false), now));
    }
    outage.attempted(action, now);
    associatedAt = now;
  }
  assert(restarts == 1 && probes > 300);
  outage.connected();
  assert(!outage.active && outage.hadIp);
}

void testPostRestartEvidence() {
  for (auto mode : {WIFI_MODE_STA, WIFI_MODE_APSTA, WIFI_MODE_MAX})
    assert(!p4WifiDriverFault(ESP_OK, mode, true));
  for (auto mode : {WIFI_MODE_NULL, WIFI_MODE_AP, WIFI_MODE_NAN})
    assert(p4WifiDriverFault(ESP_OK, mode, false));
  for (auto error : {ESP_ERR_WIFI_NOT_CONNECT, ESP_ERR_WIFI_CONN, ESP_ERR_INVALID_ARG, ESP_ERR_NO_MEM})
    assert(!p4WifiDriverFault(error, WIFI_MODE_MAX, true));
  assert(!p4WifiDriverFault(ESP_FAIL, WIFI_MODE_MAX, false));
  assert(p4WifiDriverFault(ESP_FAIL, WIFI_MODE_MAX, true));
  for (auto error : {ESP_ERR_TIMEOUT, ESP_ERR_WIFI_TIMEOUT, ESP_ERR_WIFI_NOT_INIT})
    assert(p4WifiDriverFault(error, WIFI_MODE_MAX, false));

  P4WifiOutage outage;
  outage.begin(0);
  assert(!outage.confirmDriverFault(true, 0));
  assert(!outage.confirmDriverFault(true, 60000));
  outage.attempted(Action::RestartStation, 61000);
  assert(!outage.confirmDriverFault(true, 120000));
  assert(!outage.confirmDriverFault(false, 180000)); // responsive or inconclusive RPC
  assert(!outage.confirmDriverFault(true, 240000));
  assert(policy.next(outage, 241000, 60000, false, 0, true) == Action::Wait); // OTA
  assert(!outage.confirmDriverFault(true, 300000));
  assert(policy.next(outage, 301000, 60000, true, 300000, false) == Action::Wait); // DHCP
  assert(!outage.confirmDriverFault(true, 360000));
  assert(!outage.confirmDriverFault(true, 380000)); // same burst of failures
  assert(outage.confirmDriverFault(true, 420000));

  assert(!outage.confirmDriverFault(true, 480000));
  assert(!outage.confirmDriverFault(true, 800000)); // previous observation expired
  outage.connected();
  outage.begin(820000);
  outage.attempted(Action::RestartStation, 830000);
  assert(!outage.confirmDriverFault(true, 900000));
  outage.reset(); // new settings
  outage.begin(910000);
  outage.attempted(Action::RestartStation, 920000);
  assert(!outage.confirmDriverFault(true, 970000));
}

void testOutageAcrossMillisRollover() {
  const uint32_t start = UINT32_MAX - 15000;
  P4WifiOutage outage;
  outage.connected();
  outage.begin(start);
  for (uint32_t offset = 0; offset <= 30000; offset += 10000) {
    assert(policy.next(outage, start + offset, 10000, false, 0, false) == Action::Connect);
    outage.attempted(Action::Connect, start + offset);
  }
  assert(policy.next(outage, start + P4_WIFI_STA_RESTART_MS - 1, 10000, false, 0, false) == Action::Connect);
  assert(policy.next(outage, start + P4_WIFI_STA_RESTART_MS, 10000, false, 0, false) == Action::RestartStation);

  const uint32_t associatedAt = UINT32_MAX - 1000;
  assert(policy.next(outage, associatedAt + P4_WIFI_DHCP_WAIT_MS - 1, 10000, true, associatedAt, false) == Action::Wait);
  assert(policy.next(outage, associatedAt + P4_WIFI_DHCP_WAIT_MS, 10000, true, associatedAt, false) == Action::Connect);
}
}

int main() {
  testProbeEvidence();
  testPreviouslyOnlineRecovery();
  testDhcpAndConfirmedStaleAssociation();
  testStartupGraceBeforeDriverProbe();
  for (bool previouslyOnline : {false, true})
    for (bool associated : {false, true})
      testLongOutageWithResponsiveDriver(previouslyOnline, associated);
  testPostRestartEvidence();
  testOutageAcrossMillisRollover();
}

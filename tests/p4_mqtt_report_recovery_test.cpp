#include "p4_mqtt_report_recovery.h"
#include "p4_telemetry.h"
#include <cassert>

using Action = P4MqttReportRecovery::Action;

struct Slot {
  P4MqttReportRecovery recovery;
  BambuState state{};
  uint32_t lastRequest = 0;

  void subscribe(uint32_t initialPushall) {
    state.connected = true;
    recovery.beginSession(state);
    lastRequest = initialPushall;
  }

  void report(uint32_t now, const char* json) {
    JsonDocument doc;
    assert(!deserializeJson(doc, json));
    auto print = doc["print"].as<JsonObjectConst>();
    state.lastUpdate = now;
    if (mergeP4ReportedPrintState(print, state, now) || print["bed_temper"].is<int>())
      state.lastPrintDataMs = now;
  }

  Action tick(uint32_t now, bool cloud = true) {
    Action action = recovery.poll(now, cloud, state, lastRequest);
    if (action == Action::RequestStatus) lastRequest = now;
    return action;
  }
};

constexpr auto running = R"({"print":{"gcode_state":"RUNNING"}})";
constexpr auto temperature = R"({"print":{"bed_temper":50}})";
constexpr auto finished = R"({"print":{"gcode_state":"FINISH"}})";
constexpr auto preparing = R"({"print":{"gcode_state":"PREPARE"}})";

void interruptedPrint(uint32_t start, bool cloud) {
  Slot slot;
  slot.subscribe(start);
  slot.report(start, running);
  slot.state.progress = 38;
  uint32_t stale = start + (cloud ? BAMBU_PRINT_STALE_TIMEOUT : BAMBU_STALE_TIMEOUT);
  slot.report(stale - 1, R"({"info":{"command":"get_version"}})");
  assert(slot.tick(stale - 1, cloud) == Action::None);
  assert(slot.tick(stale, cloud) == Action::RequestStatus);
  assert(slot.state.awaitingPrintStatus && slot.state.printing && slot.state.progress == 38);
  slot.report(stale + 1000, temperature);
  slot.report(stale + 2000, R"({"print":{"gcode_state":"UNKNOWN"}})");
  assert(slot.tick(stale + 29999, cloud) == Action::None);
  assert(slot.tick(stale + 30000, cloud) == Action::Reconnect);
  assert(slot.state.gcodeStateId == GCODE_RUNNING);

  uint32_t next = stale + 32000;
  slot.subscribe(next);
  slot.report(next, temperature);
  assert(slot.tick(next, cloud) == Action::None && slot.state.awaitingPrintStatus);
  slot.report(next + 1, finished);
  assert(slot.tick(next + 1, cloud) == Action::None);
  assert(!slot.state.awaitingPrintStatus && !slot.state.printing && slot.state.gcodeStateId == GCODE_FINISH);
  slot.report(next + 2, preparing);
  assert(slot.state.printing && slot.state.gcodeStateId == GCODE_PREPARE);
}

int main() {
  interruptedPrint(1500, true);
  interruptedPrint(UINT32_MAX - 20000, false);

  // First subscription to a silent or powered-off cloud printer. A lost
  // initial response must not depend on a first report to start recovery.
  Slot silent;
  silent.subscribe(2000);
  assert(silent.tick(121999) == Action::None);
  assert(silent.tick(122000) == Action::RequestStatus);
  assert(silent.tick(152000) == Action::Reconnect);
  silent.subscribe(155000);
  unsigned probes = 0, rebuilds = 0;
  uint32_t previousProbe = 155000;
  for (uint32_t now = 155000; now < 1100000; now += 1000) {
    const auto action = silent.tick(now);
    if (action == Action::RequestStatus) {
      assert(now - previousProbe >= BAMBU_CLOUD_IDLE_PUSHALL_INTERVAL);
      previousProbe = now;
      ++probes;
    }
    if (action == Action::Reconnect) {
      assert(now >= 1052000);
      ++rebuilds;
      silent.subscribe(now);
    }
  }
  assert(probes == 2 && rebuilds == 1);

  // Temperature deltas do not hide a dropped print-start notification. A
  // timely state response cancels the probe without cycling the connection.
  Slot idle;
  idle.subscribe(1000);
  idle.report(1000, R"({"print":{"gcode_state":"IDLE"}})");
  for (uint32_t now = 2000; now < 301000; now += 1000) {
    idle.report(now, temperature);
    assert(idle.tick(now) == Action::None);
  }
  assert(idle.tick(301000) == Action::RequestStatus);
  idle.report(330999, running);
  assert(idle.tick(331000) == Action::None && idle.state.printing && !idle.state.awaitingPrintStatus);
  for (uint32_t now = 340000; now < 900000; now += 10000) {
    idle.report(now, temperature);
    assert(idle.tick(now) == Action::None);
  }
}

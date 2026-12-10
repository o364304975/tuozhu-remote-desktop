#pragma once

#include <ArduinoJson.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "bambu_state.h"

// Firmware generations mix JSON strings and numbers. A missing/null field
// leaves the cached reading alone; a reported numeric zero is a real reading.
inline bool readAmsNumber(JsonVariantConst field, double& value) {
  if (field.is<const char*>()) {
    const char* text = field.as<const char*>();
    char* end = nullptr;
    value = strtod(text, &end);
    if (end == text) return false;
    while (*end == ' ' || *end == '\t') ++end;
    return !*end && std::isfinite(value);
  }
  if (!field.is<double>()) return false;
  value = field.as<double>();
  return std::isfinite(value);
}

inline bool readAmsId(JsonVariantConst field, uint8_t& id) {
  double value;
  if (!readAmsNumber(field, value) || value < 0 || value > 255 || value != floor(value)) return false;
  id = static_cast<uint8_t>(value);
  return true;
}

inline int findAmsUnit(const AmsState& state, uint8_t id, uint8_t base = 0) {
  for (uint8_t i = 0; i < state.unitCount && i < AMS_MAX_UNITS; ++i)
    if (state.units[i].present && state.units[i].id == id && state.units[i].trayBase == base) return i;
  return -1;
}

inline void mergeAmsReadings(AmsUnit& unit, JsonObjectConst fields) {
  double value;
  if (readAmsNumber(fields["humidity"], value) && value >= 0 && value <= 100) {
    if (value > 5) {
      unit.humidityRaw = static_cast<uint8_t>(value);
      unit.humidityRawKnown = true;
    } else unit.humidity = static_cast<uint8_t>(value);
  }
  if (readAmsNumber(fields["humidity_raw"], value) && value >= 0 && value <= 100) {
    unit.humidityRaw = static_cast<uint8_t>(value);
    unit.humidityRawKnown = true;
  }
  if (readAmsNumber(fields["temp"], value)) {
    unit.temp = static_cast<float>(value);
    unit.tempKnown = true;
  }
}

inline int amsDryTime(JsonObjectConst fields) {
  double value;
  if ((readAmsNumber(fields["dry_time"], value) || readAmsNumber(fields["left_dry_time"], value)) &&
      value >= 0 && value <= 65535) return static_cast<int>(value);
  return -1;
}

// Older reports may omit the push_status msg flag. Only replace the inventory
// when it lists every known unit and all its slots. Sparse updates name changes.
inline bool completeAmsInventory(const AmsState& state, JsonArrayConst units) {
  if (!units.size()) return false;
  for (uint8_t i = 0; i < state.unitCount; ++i) {
    const AmsUnit& old = state.units[i];
    bool found = false;
    for (JsonObjectConst unit : units) {
      uint8_t id;
      if (readAmsId(unit["id"], id) && id == old.id &&
          unit["tray"].size() >= old.trayBase + old.trayCount) { found = true; break; }
    }
    if (!found) return false;
  }
  return true;
}

inline void mergeAmsReading2(AmsUnit& unit, JsonObjectConst fields) {
  double value;
  if (readAmsNumber(fields["humidity"], value) && value >= 0 && value <= 100) {
    if (value > 5) {
      unit.humidityRaw2 = static_cast<uint8_t>(value);
      unit.humidityRawKnown2 = true;
    } else unit.humidity2 = static_cast<uint8_t>(value);
  }
  if (readAmsNumber(fields["humidity_raw"], value) && value >= 0 && value <= 100) {
    unit.humidityRaw2 = static_cast<uint8_t>(value);
    unit.humidityRawKnown2 = true;
  }
  if (readAmsNumber(fields["temp"], value)) {
    unit.temp2 = static_cast<float>(value);
    unit.tempKnown2 = true;
  }
}

inline void mergeAmsZones(AmsUnit& group, JsonArrayConst zones) {
  // A single reported zone updates its readings, but cannot reassign a
  // group already mapped using the complete list of zones.
  if (zones.size() > 1 || group.zone == AMS_ZONE_NONE) {
    uint8_t best = 0, second = 0;
    uint8_t bestId = AMS_ZONE_NONE, secondId = AMS_ZONE_NONE;
    for (JsonObjectConst zone : zones) {
      uint8_t zid;
      if (!readAmsId(zone["zone_id"], zid) || zid == AMS_ZONE_NONE) continue;
      uint8_t mask = 0;
      for (JsonVariantConst slot : zone["zone_slots"].as<JsonArrayConst>()) {
        uint8_t tid;
        if (readAmsId(slot, tid) && tid >= group.trayBase && tid - group.trayBase < 4)
          mask |= 1u << (tid - group.trayBase);
      }
      const uint8_t occupied = __builtin_popcount(mask);
      if (!occupied) continue;
      // Keep the two best-covering zones: a four-slot page can straddle a
      // boundary, and both readings are real for the trays on it.
      if (occupied > best || (occupied == best && zid < bestId)) {
        second = best; secondId = bestId;
        best = occupied; bestId = zid;
      } else if (occupied > second || (occupied == second && zid < secondId)) {
        second = occupied; secondId = zid;
      }
    }
    if (bestId != AMS_ZONE_NONE) group.zone = bestId;
    group.zone2 = (secondId != AMS_ZONE_NONE && secondId != group.zone)
        ? secondId : AMS_ZONE_NONE;
  }
  for (JsonObjectConst zone : zones) {
    uint8_t zid;
    if (!readAmsId(zone["zone_id"], zid)) continue;
    if (zid == group.zone) mergeAmsReadings(group, zone);
    else if (group.zone2 != AMS_ZONE_NONE && zid == group.zone2) mergeAmsReading2(group, zone);
  }
}

inline void mergeAmsUnits(AmsState& state, JsonArrayConst units, bool snapshot) {
  const AmsState previous = state;
  uint8_t ids[AMS_MAX_UNITS];
  uint8_t count = 0;
  auto addId = [&](uint8_t id) {
    for (uint8_t i = 0; i < count; ++i) if (ids[i] == id) return;
    if (count < AMS_MAX_UNITS) ids[count++] = id;
  };
  if (!snapshot) for (uint8_t i = 0; i < previous.unitCount; ++i) addId(previous.units[i].id);
  for (JsonObjectConst unit : units) {
    uint8_t id;
    if (readAmsId(unit["id"], id)) addId(id);
  }

  state.unitCount = 0;
  state.anyDrying = false;
  memset(state.units, 0, sizeof(state.units));
  memset(state.trays, 0, sizeof(state.trays));
  for (auto& tray : state.trays) tray.remain = -1;
  if (previous.activeTray < AMS_MAX_TRAYS) state.activeTray = 255;
  for (uint8_t n = 0; n < count && state.unitCount < AMS_MAX_UNITS; ++n) {
    const uint8_t id = ids[n];
    JsonObjectConst fields;
    for (JsonObjectConst unit : units) {
      uint8_t uid;
      if (readAmsId(unit["id"], uid) && uid == id) { fields = unit; break; }
    }
    const JsonArrayConst trays = fields["tray"];
    uint8_t slots = 0;
    for (JsonObjectConst tray : trays) {
      uint8_t tid;
      if (readAmsId(tray["id"], tid) && tid < 12 && tid >= slots) slots = tid + 1;
    }
    const uint8_t first = state.unitCount;
    int heated = first;
    uint16_t oldRemain = 0, oldTotal = 0;
    const JsonArrayConst zones = fields["zone_info"];
    int dry = amsDryTime(fields);
    for (JsonObjectConst zone : zones) {
      uint8_t zid;
      if (readAmsId(zone["zone_id"], zid) && zid == 0) {
        const int zoneDry = amsDryTime(zone);
        if (zoneDry >= 0) dry = zoneDry;
      }
    }
    for (uint8_t base = 0; base < 12 && state.unitCount < AMS_MAX_UNITS; base += AMS_TRAYS_PER_UNIT) {
      const int oldIndex = findAmsUnit(previous, id, base);
      if (base && base >= slots && (oldIndex < 0 || (snapshot && !trays.isNull()))) break;
      const uint8_t index = state.unitCount++;
      AmsUnit& group = state.units[index];
      group.zone = AMS_ZONE_NONE;
      // Zero-initialised memory would read as zone 0, i.e. "this page straddles
      // two zones", so the absence of a second zone must be explicit.
      group.zone2 = AMS_ZONE_NONE;
      if (oldIndex >= 0) {
        group = previous.units[oldIndex];
        if (group.dryRemainMin) { oldRemain = group.dryRemainMin; oldTotal = group.dryTotalMin; }
        if (index < AMS_TRAY_UNITS && oldIndex < AMS_TRAY_UNITS) {
          if (!snapshot || trays.isNull())
            memcpy(&state.trays[index * 4], &previous.trays[oldIndex * 4], 4 * sizeof(AmsTray));
          if (previous.activeTray < AMS_MAX_TRAYS && previous.activeTray / 4 == oldIndex)
            state.activeTray = index * 4 + previous.activeTray % 4;
        }
      }
      group.id = id;
      group.present = true;
      group.trayBase = base;
      const uint8_t extent = slots <= base ? 0 : (slots - base < 4 ? slots - base : 4);
      if ((snapshot && !trays.isNull()) || extent > group.trayCount) group.trayCount = extent;
      group.dryRemainMin = group.dryTotalMin = 0;
      if (group.zone == AMS_ZONE_NONE) mergeAmsReadings(group, fields);

      mergeAmsZones(group, zones);
      if (group.zone == 0 && state.units[heated].zone != 0) heated = index;
    }
    AmsUnit& dryer = state.units[heated];
    dryer.dryRemainMin = dry < 0 ? oldRemain : static_cast<uint16_t>(dry);
    dryer.dryTotalMin = dryer.dryRemainMin ? (oldTotal > dryer.dryRemainMin ? oldTotal : dryer.dryRemainMin) : 0;
    if (dryer.dryRemainMin) state.anyDrying = true;
  }
  state.trayUnitCount = state.unitCount < AMS_TRAY_UNITS ? state.unitCount : AMS_TRAY_UNITS;
}

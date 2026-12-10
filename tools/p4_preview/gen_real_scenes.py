#!/usr/bin/env python3
"""Turn captured cloud reports into preview scenes.

The pre-compaction summary of what the dashboard shows was synthetic; this
feeds the renderer the pushall snapshots actually captured from the printers so
the preview shows what the board would show. Field selection mirrors
bambu_mqtt.cpp:

  chamber   : print.chamber_temper, else print.ctc.info.temp,
              else print.device.ctc.info.temp
  part fan  : device.airduct.parts[] func 0 (state is a 0..65536 fraction)
  aux fans  : func 5 / func 6 (left / right), exhaust is func 2
  chamber fn: func 10
  nozzle    : print.nozzle_temper; nozzle_type is copied verbatim by the
              firmware (cloud printers report the HS01 code, not the long name)

Usage: python gen_real_scenes.py --capture <dir> --out real_scenes.h
"""
import argparse
import json
import pathlib

STATE_ID = {
    "IDLE": "GCODE_IDLE",
    "PREPARE": "GCODE_PREPARE",
    "RUNNING": "GCODE_RUNNING",
    "PAUSE": "GCODE_PAUSE",
    "FINISH": "GCODE_FINISH",
    "FAILED": "GCODE_FAILED",
}

# serial prefix -> the MODEL() entry the firmware looks up (display_p4.cpp)
SCENES = [
    ("26A", "A2L", "fillRealA2L"),
    ("32X", "H3C", "fillRealH3C"),
    ("20P", "X2D", "fillRealX2D"),
]


def rgb565(value):
    """Bambu tray_color is RRGGBBAA."""
    if not value or len(value) < 6:
        return 0
    r = int(value[0:2], 16)
    g = int(value[2:4], 16)
    b = int(value[4:6], 16)
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def num(v, default=0):
    if v is None or v == "":
        return default
    try:
        return float(v)
    except (TypeError, ValueError):
        return default


def as_int(v, default=0):
    try:
        return int(v)
    except (TypeError, ValueError):
        return default


def chamber_temp(p):
    """The firmware's own fallback chain."""
    if "chamber_temper" in p:
        return num(p["chamber_temper"])
    ctc = p.get("ctc")
    if isinstance(ctc, dict):
        info = ctc.get("info")
        if isinstance(info, dict) and info.get("temp") is not None:
            return num(info["temp"])
    dev = p.get("device")
    if isinstance(dev, dict):
        ctc = dev.get("ctc")
        if isinstance(ctc, dict):
            info = ctc.get("info")
            if isinstance(info, dict) and info.get("temp") is not None:
                return num(info["temp"])
    return 0.0


def airduct(p):
    """(part, auxLeft, auxRight, exhaust, chamberFan, funcMask)."""
    dev = p.get("device") or {}
    ad = dev.get("airduct") or {}
    part = aux_l = aux_r = exhaust = chamber = 0
    mask = 0
    for entry in ad.get("parts") or []:
        func = as_int(entry.get("func"), -1)
        pct = int(round(num(entry.get("state")) / 65536.0))
        pct = max(0, min(100, pct))
        if 0 <= func < 32:
            mask |= 1 << func
        if func == 0:
            part = pct
        elif func == 5:
            aux_l = pct
        elif func == 6:
            aux_r = pct
        elif func == 2:
            exhaust = pct
        elif func == 10:
            chamber = pct
    return part, aux_l, aux_r, exhaust, chamber, mask


def emit_scene(prefix, label, fn_name, serial, p):
    state = (p.get("gcode_state") or "IDLE").upper()
    state_id = STATE_ID.get(state, "GCODE_OTHER")
    printing = state in ("RUNNING", "PAUSE", "PREPARE")
    part, aux_l, aux_r, exhaust, chamber, mask = airduct(p)
    nozzle = num(p.get("nozzle_temper"))
    nozzle_t = num(p.get("nozzle_target_temper"))
    bed = num(p.get("bed_temper"))
    bed_t = num(p.get("bed_target_temper"))
    ctemp = chamber_temp(p)
    wifi = p.get("wifi_signal")
    if isinstance(wifi, str) and wifi.endswith("dBm"):
        wifi = as_int(wifi[:-3], 0)
    else:
        wifi = as_int(wifi, 0)

    lines = []
    a = lines.append
    a(f"// {label}  serial {serial}  state {state}  source: cloud pushall")
    a(f"static void {fn_name}(PrinterSlot& p) {{")
    a(f'  snprintf(p.config.name,sizeof(p.config.name),"{label}");')
    a(f'  snprintf(p.config.serial,sizeof(p.config.serial),"{serial}");')
    a('  snprintf(p.config.ip,sizeof(p.config.ip),"192.0.2.20");')
    a("  auto& s=p.state;")
    a(f"  s.connected=true; s.printing={'true' if printing else 'false'};")
    a(f'  snprintf(s.gcodeState,sizeof(s.gcodeState),"{state}");')
    a(f"  s.gcodeStateId={state_id};")
    a(f"  s.progress={as_int(p.get('mc_percent'))};")
    a(f"  s.remainingMinutes={as_int(p.get('mc_remaining_time'))};")
    a(f"  s.layerNum={as_int(p.get('layer_num'))}; s.totalLayers={as_int(p.get('total_layer_num'))};")
    a(f"  s.nozzleTemp={nozzle:g}; s.nozzleTarget={nozzle_t:g};")
    # bambu_mqtt.cpp decides dual nozzle from print.device.extruder.info[>=2],
    # not from the nine replaceable nozzles an H3C keeps in device.nozzle.info.
    extruder = ((p.get("device") or {}).get("extruder") or {}).get("info") or []
    if len(extruder) >= 2:
        a("  s.dualNozzle=true;")
        for i, entry in enumerate(extruder[:2]):
            if entry.get("temp") is not None:
                a(f"  s.nozzleTempN[{i}]={num(entry['temp']):g}; "
                  f"s.nozzleTargetN[{i}]={num(p.get('nozzle_target_temper')):g};")
        sled = ((p.get("device") or {}).get("nozzle") or {}).get("state")
        active = (as_int(sled) >> 4) & 0x0F
        a(f"  s.activeNozzle={0 if active > 1 else active};")

    # Multi-nozzle tool changer: device.nozzle.info[] with one record per
    # nozzle position (addr_id), each carrying its own temp / filament / tip.
    nz = ((p.get("device") or {}).get("nozzle") or {})
    nz_info = nz.get("info") or []
    if len(nz_info) >= 4:
        a(f"  s.nozzleCount={min(len(nz_info), 9)}; s.multiNozzle=true;")
        tar = as_int(nz.get("tar_id"), 255)
        src = as_int(nz.get("src_id"), 255)
        a(f"  s.nozzleActive={tar if 0 <= tar < 9 else src if 0 <= src < 9 else 255};")
        for k, entry in enumerate(nz_info[:9]):
            addr = as_int(entry.get("addr_id"), k)
            if not 0 <= addr < 9:
                continue
            raw_temp = num(entry.get("temp"))
            if raw_temp > 1000:
                raw_temp = raw_temp % 65536
            dia = num(entry.get("diameter"))
            dia_x100 = int(dia * 100 + 0.5) if 0 < dia < 2 else 0
            stat = as_int(entry.get("stat"), 0)
            fila = entry.get("fila_id") or ""
            loaded = 1 if (stat & 0x80 or (fila and not fila.startswith("null"))) else 0
            color = rgb565(entry.get("color_m")) if loaded else 0
            tip = 1 if (entry.get("type") == "HT01") else 0
            a(f"  s.nozzles[{addr}].temp={raw_temp:.1f}f; s.nozzles[{addr}].diaX100={dia_x100}; "
              f"s.nozzles[{addr}].colorRgb565=0x{color:04x}; s.nozzles[{addr}].type={tip}; "
              f"s.nozzles[{addr}].loaded={loaded};")
    a(f"  s.bedTemp={bed:g}; s.bedTarget={bed_t:g};")
    a(f"  s.chamberTemp={ctemp:g};")
    a(f"  s.wifiSignal={wifi}; s.speedLevel={as_int(p.get('spd_lvl'), 2)};")
    a(f"  s.coolingFanPct={part}; s.auxFanPct={aux_l}; s.auxFanRightPct={aux_r};")
    a(f"  s.exhaustFanPct={exhaust}; s.chamberFanPct={chamber};")
    a(f"  s.airductFuncs=0x{mask:x}u; s.fanGearSeen=true;")
    a(f"  s.nozzleDiameter={num(p.get('nozzle_diameter'), 0.4):g}f;")
    a(f'  snprintf(s.nozzleType,sizeof(s.nozzleType),"%s",(const char*)"{p.get("nozzle_type") or ""}");')
    name = (p.get("subtask_name") or "").replace('"', '\\"')
    a(f'  snprintf(s.subtaskName,sizeof(s.subtaskName),"%s",(const char*)"{name}");')
    a("  s.p4Known=0xffffffff;")

    ams = p.get("ams") or {}
    units = ams.get("ams") or []
    if units:
        # mergeAmsUnits() splits one unit id into groups of four trays, keyed by
        # trayBase 0/4/8. An H3C reports one unit id=32 holding nine trays, which
        # becomes three groups, not one. Trays are indexed group*4 + tray%4.
        groups = []
        slots_by_uid = {}
        for unit in units:
            uid = as_int(unit.get("id"))
            trays = unit.get("tray") or []
            slots = 0
            for tray in trays:
                tid = as_int(tray.get("id"), -1)
                if 0 <= tid < 12 and tid + 1 > slots:
                    slots = tid + 1
            slots_by_uid[uid] = slots
            for base in range(0, 12, 4):
                if len(groups) >= 4:
                    break
                if base and base >= slots:
                    break
                groups.append((uid, base, trays))

        a(f"  s.ams.present=true; s.ams.unitCount={len(groups)}; s.ams.trayUnitCount={min(len(groups), 4)};")
        a(f"  s.ams.activeTray={as_int(ams.get('tray_now'), 255)};")
        for g, (uid, base, trays) in enumerate(groups):
            extent = max(0, min(4, slots_by_uid[uid] - base))
            a(f"  s.ams.units[{g}].present=true; s.ams.units[{g}].id={uid}; "
              f"s.ams.units[{g}].trayBase={base}; s.ams.units[{g}].trayCount={extent};")
            unit = next(u for u in units if as_int(u.get("id")) == uid)
            # mergeAmsZones() picks the two zones whose zone_slots overlap this
            # group's four trays most; ties go to the lower zone_id, and a zone
            # with no overlap never applies. H3C keeps its readings only in
            # zone_info (two zones) and its boundary falls inside page two, so
            # one page can legitimately own two readings.
            zones = unit.get("zone_info") or []
            best, chosen, second, chosen2 = 0, None, 0, None
            for zone in zones:
                slots = zone.get("zone_slots") or []
                occupied = sum(1 for tid in slots
                               if base <= as_int(tid, -1) < base + 4)
                if not occupied:
                    continue
                zid = as_int(zone.get("zone_id"), -1)
                if occupied > best or (occupied == best and (chosen is None or zid < chosen)):
                    second, chosen2 = best, chosen
                    best, chosen = occupied, zid
                elif occupied > second or (occupied == second and (chosen2 is None or zid < chosen2)):
                    second, chosen2 = occupied, zid

            def zone_by_id(zid):
                return next((z for z in zones if as_int(z.get("zone_id"), -1) == zid), None)

            reading = zone_by_id(chosen) if chosen is not None else unit
            other = zone_by_id(chosen2) if chosen2 is not None else None
            a(f"  s.ams.units[{g}].zone={255 if chosen is None else chosen};")
            a(f"  s.ams.units[{g}].zone2={255 if other is None else chosen2};")
            hum = reading.get("humidity")
            hum_raw = reading.get("humidity_raw")
            if hum is not None:
                a(f"  s.ams.units[{g}].humidity={as_int(hum)};")
            if hum_raw is not None:
                # The printer reports a real RH percentage; never derive it from
                # the 0-5 comfort level, which is a different scale.
                a(f"  s.ams.units[{g}].humidityRaw={as_int(hum_raw)}; "
                  f"s.ams.units[{g}].humidityRawKnown=true;")
            temp = reading.get("temp")
            if temp is not None:
                a(f"  s.ams.units[{g}].temp={num(temp):.1f}f; s.ams.units[{g}].tempKnown=true;")
            if other is not None:
                if other.get("humidity_raw") is not None:
                    a(f"  s.ams.units[{g}].humidityRaw2={as_int(other.get('humidity_raw'))}; "
                      f"s.ams.units[{g}].humidityRawKnown2=true;")
                elif other.get("humidity") is not None:
                    a(f"  s.ams.units[{g}].humidity2={as_int(other.get('humidity'))};")
                if other.get("temp") is not None:
                    a(f"  s.ams.units[{g}].temp2={num(other.get('temp')):.1f}f; "
                      f"s.ams.units[{g}].tempKnown2=true;")
            for tray in trays:
                tid = as_int(tray.get("id"), -1)
                if tid < base or tid >= base + 4:
                    continue
                idx = g * 4 + (tid - base)
                ttype = tray.get("tray_type") or ""
                remain = as_int(tray.get("remain"), -1)
                a(f"  s.ams.trays[{idx}].present={('true' if ttype else 'false')}; "
                  f"s.ams.trays[{idx}].colorRgb565=0x{rgb565(tray.get('tray_color')):04x}; "
                  f"s.ams.trays[{idx}].remain={remain};")
                if ttype:
                    a(f'  snprintf(s.ams.trays[{idx}].type,sizeof(s.ams.trays[{idx}].type),"%s",(const char*)"{ttype}");')
    a("}")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--capture", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    root = pathlib.Path(args.capture)
    bodies = ["// AUTO-GENERATED by gen_real_scenes.py from cloud-capture/*.json",
              "// Do not edit: rerun the generator after a new capture.",
              "#pragma once",
              "#include \"bambu_state.h\"",
              "#include <cstdio>",
              ""]
    for prefix, label, fn in SCENES:
        match = next((p for p in root.glob("*.json") if p.stem.startswith(prefix)), None)
        if not match:
            bodies.append(f"// {label}: no capture for prefix {prefix}")
            continue
        payload = json.loads(match.read_text(encoding="utf-8"))
        bodies.append(emit_scene(prefix, label, fn, match.stem, payload))
        bodies.append("")
    pathlib.Path(args.out).write_text("\n".join(bodies) + "\n", encoding="utf-8")
    print(f"wrote {args.out} ({len(bodies)} blocks)")


if __name__ == "__main__":
    main()

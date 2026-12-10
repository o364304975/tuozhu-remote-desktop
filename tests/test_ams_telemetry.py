"""Exercise the real ArduinoJson AMS merge against full and delta reports."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
JSON_INCLUDE = next((ROOT / '.pio/libdeps').glob('ws_p4_lcd_7b*/ArduinoJson/src'), None)


class AmsTelemetryTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++") and JSON_INCLUDE, "Build the P4 env first")
    def test_numeric_string_zero_and_delta_reports(self):
        arduino = r'''
        #pragma once
        #include <cstdint>
        #include <cstddef>
        #include <cstring>
        #include <cstdio>
        '''
        source = r'''
        #include <cassert>
        #include "ams_telemetry.h"
        int main() {
          AmsState state{};
          JsonDocument doc;
          auto apply = [&](const char* json, bool snapshot) {
            assert(!deserializeJson(doc, json));
            mergeAmsUnits(state, doc.as<JsonArrayConst>(), snapshot);
          };
          // Two AMS2 units at 0% and 1%, one legacy AMS without a raw sensor.
          apply(R"([{"id":"0","humidity":"5","humidity_raw":"0","temp":"29.5"},
                     {"id":1,"humidity":5,"humidity_raw":1,"temp":30},
                     {"id":"2","humidity":"5","temp":"27"}])", true);
          assert(state.unitCount == 3);
          assert(state.units[0].humidityRawKnown && state.units[0].humidityRaw == 0);
          assert(state.units[1].humidityRawKnown && state.units[1].humidityRaw == 1);
          assert(!state.units[2].humidityRawKnown);
          char label[24];
          formatAmsHumidity(label, sizeof(label), state.units[0]);
          assert(strcmp(label, "0%") == 0);
          formatAmsHumidity(label, sizeof(label), state.units[2]);
          assert(strcmp(label, "L5") == 0);
          // One-unit delta must retain every other unit and previous humidity.
          apply(R"([{"id":"1","temp":"32","left_dry_time":15}])", false);
          assert(state.unitCount == 3 && state.units[0].humidityRawKnown);
          assert(state.units[1].humidityRaw == 1 && state.units[1].temp == 32);
          assert(state.anyDrying && state.units[1].dryRemainMin == 15);
          // Reordering a full unit list must retain values by raw id.
          apply(R"([{"id":2,"humidity":5},{"id":"1"},{"id":0}])", true);
          assert(!state.units[0].humidityRawKnown && state.units[0].id == 2);
          assert(state.units[1].humidityRawKnown && state.units[1].humidityRaw == 1);
          assert(state.units[2].humidityRawKnown && state.units[2].humidityRaw == 0);
          // Malformed values do not erase a valid cached reading.
          apply(R"([{"id":"1","humidity_raw":null},{"id":0,"humidity_raw":"bad"}])", false);
          assert(state.units[1].humidityRaw == 1 && state.units[2].humidityRawKnown);
          // A real zero and a stopped dryer replace previous nonzero values.
          apply(R"([{"id":1,"humidity_raw":0,"dry_time":"0"}])", false);
          assert(state.units[1].humidityRaw == 0 && state.units[1].humidityRawKnown);
          assert(!state.anyDrying);
          // Newer units use four-slot display groups, but readings and slot
          // ownership follow the physical IDs across partial/reordered reports.
          apply(R"([{"id":32,"tray":[{"id":0},{"id":4},{"id":8}],
                    "zone_info":[{"zone_id":1,"zone_slots":[0,1,2,3],"humidity_raw":27},
                                 {"zone_id":"0","zone_slots":[4,5,6,7,8],"humidity_raw":"0","dry_time":"50"}]},
                    {"id":128,"tray":[{"id":0}]}])", true);
          assert(state.unitCount==4 && state.units[0].zone==1 && state.units[1].zone==0);
          assert(state.units[1].humidityRawKnown && state.units[1].humidityRaw==0);
          assert(state.units[1].dryRemainMin==50 && state.units[2].dryRemainMin==0);
          assert(state.units[2].trayBase==8 && state.units[2].trayCount==1);
          state.trays[8].present=true; state.trays[8].weightG=750; state.activeTray=8;
          const char* delta = R"([{"id":"32","tray":[{"id":"5"}],
                                  "humidity_raw":22,"zone_info":[{"zone_id":1,"zone_slots":[0,4,8],"humidity_raw":19,"dry_time":0}]}])";
          assert(!deserializeJson(doc,delta));
          assert(!completeAmsInventory(state,doc.as<JsonArrayConst>()));
          apply(delta,false);
          assert(state.units[0].humidityRaw==19 && state.units[1].zone==0 && state.units[1].humidityRaw==0);
          assert(state.units[1].dryRemainMin==50 && state.trays[8].weightG==750 && state.unitCount==4);
          apply(R"([{"id":128},{"id":32}])",true);
          assert(state.units[3].id==32 && state.trays[12].weightG==750 && state.activeTray==12);
          apply(R"([{"id":32,"tray":[{"id":0},{"id":1},{"id":2},{"id":3},{"id":4},{"id":5},{"id":6}]}])",true);
          assert(state.unitCount==2 && state.units[1].trayCount==3 && state.activeTray==255);
          apply("[]",true);
          assert(!state.unitCount && !state.anyDrying);
        }
        '''
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "Arduino.h").write_text(arduino)
            (folder / "probe.cpp").write_text(source)
            exe = folder / "probe"
            subprocess.run(["c++", "-std=c++11", "-DARDUINOJSON_ENABLE_ARDUINO_STRING=0",
                            "-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0", "-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0",
                            "-DARDUINOJSON_ENABLE_PROGMEM=0", "-I", tmp, "-I", str(JSON_INCLUDE),
                            "-I", str(ROOT / "include"), "-I", str(ROOT / "src"),
                            str(folder / "probe.cpp"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    @unittest.skipUnless(shutil.which("c++") and JSON_INCLUDE, "Build the P4 env first")
    def test_h3c_nine_trays_with_two_humidity_zones(self):
        # Trimmed from the pushall reply of a live H3C. One unit with id "32"
        # holds nine trays, and the readings live only in zone_info - the unit
        # itself reports no humidity or temperature, which is why the dashboard
        # shows blank readings unless the zone is matched.
        arduino = r'''
        #pragma once
        #include <cstdint>
        #include <cstddef>
        #include <cstring>
        #include <cstdio>
        '''
        source = r'''
        #include <cassert>
        #include "ams_telemetry.h"
        int main() {
          AmsState state{};
          JsonDocument doc;
          const char* report = R"JSON([{"id":"32","info":"240002006",
            "tray":[{"id":0,"tray_type":"PLA","remain":100},{"id":1,"tray_type":"PLA","remain":100},
                    {"id":2,"tray_type":"PLA","remain":100},{"id":3,"tray_type":"PLA","remain":100},
                    {"id":4,"tray_type":"PLA","remain":100},{"id":5},
                    {"id":6,"tray_type":"PETG","remain":21},{"id":7},
                    {"id":8,"tray_type":"PETG","remain":100}],
            "zone_info":[
              {"zone_id":0,"zone_slots":[5,7],"humidity":"5","humidity_raw":"13","temp":"26.1","dry_time":0},
              {"zone_id":1,"zone_slots":[0,1,2,3,4,6,8],"humidity":"5","humidity_raw":"16","temp":"25.9","dry_time":0}]}])JSON";
          assert(!deserializeJson(doc, report));
          mergeAmsUnits(state, doc.as<JsonArrayConst>(), true);

          // Nine trays become three pages of four, the last holding tray 8.
          assert(state.unitCount == 3);
          assert(state.trayUnitCount == 3);
          assert(state.units[0].id == 32 && state.units[0].trayBase == 0);
          assert(state.units[1].trayBase == 4 && state.units[1].trayCount == 4);
          assert(state.units[2].trayBase == 8 && state.units[2].trayCount == 1);

          // Zone 1 owns slots 0-4/6/8 and wins page one outright. Page two
          // overlaps both zones by two slots, so the lower zone id applies -
          // and because half its trays belong to the other zone, both readings
          // are kept, not just the winner's.
          assert(state.units[0].zone == 1 && state.units[0].humidityRaw == 16);
          assert(state.units[0].zone2 == AMS_ZONE_NONE);
          assert(state.units[1].zone == 0 && state.units[1].humidityRaw == 13);
          assert(state.units[1].zone2 == 1 && state.units[1].humidityRaw2 == 16);
          assert(state.units[1].humidityRawKnown2);
          assert(state.units[2].zone == 1 && state.units[2].humidityRaw == 16);
          assert(state.units[2].zone2 == AMS_ZONE_NONE);
          char pair[40];
          formatAmsHumidityPair(pair, sizeof(pair), state.units[1]);
          assert(!strcmp(pair, "13%/16%"));
          formatAmsHumidityPair(pair, sizeof(pair), state.units[0]);
          assert(!strcmp(pair, "16%"));
          assert(state.units[0].tempKnown && state.units[0].temp > 25.8f && state.units[0].temp < 26.0f);
          assert(state.units[1].tempKnown && state.units[1].temp > 26.0f && state.units[1].temp < 26.2f);
        }
        '''
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "Arduino.h").write_text(arduino)
            (folder / "probe.cpp").write_text(source)
            exe = folder / "probe"
            subprocess.run(["c++", "-std=c++11", "-DARDUINOJSON_ENABLE_ARDUINO_STRING=0",
                            "-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0", "-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0",
                            "-DARDUINOJSON_ENABLE_PROGMEM=0", "-I", tmp, "-I", str(JSON_INCLUDE),
                            "-I", str(ROOT / "include"), "-I", str(ROOT / "src"),
                            str(folder / "probe.cpp"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

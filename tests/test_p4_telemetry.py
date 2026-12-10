"""Exercise P4 telemetry and report recovery with the real ArduinoJson implementation."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[1]
JSON_INCLUDE = next((ROOT / '.pio/libdeps').glob('ws_p4_lcd_7b*/ArduinoJson/src'), None)

@unittest.skipUnless(shutil.which('c++') and JSON_INCLUDE, 'Build P4 first')
class P4TelemetryTests(unittest.TestCase):
    def run_probe(self, source, output, *extra_sources):
        subprocess.run(['c++', '-std=c++17', '-DBOARD_IS_WS_P4_7B=1',
            '-DARDUINOJSON_ENABLE_ARDUINO_STRING=0', '-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0',
            '-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0', '-DARDUINOJSON_ENABLE_PROGMEM=0',
            '-I', str(ROOT/'tools/p4_preview/stubs'), '-I', str(JSON_INCLUDE),
            '-I', str(ROOT/'include'), '-I', str(ROOT/'src'), str(source), *map(str, extra_sources), '-o', str(output)], check=True)
        subprocess.run([str(output)], check=True, timeout=10)

    def test_silent_subscription_and_next_print(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.run_probe(ROOT/'tests/p4_mqtt_report_recovery_test.cpp', Path(tmp)/'probe')

    def test_hms_lookup_uses_the_printer_model_and_keeps_fatal_errors(self):
        source = r'''
#include "settings.h"
#include "hms_lookup.h"
#include <cassert>
P4UiSettings p4UiSettings;
int main() {
    assert(!hmsIsDescribed("20P", 0x07002000, 0x00020025));
    assert(hmsIsDescribed("00M", 0x07002000, 0x00020025));
    assert(hmsLookupText("00M", 0x07002000, 0x00020025));
    assert(hmsIsDescribed("???", 0x07002000, 0x00020025));
    assert(hmsIsDescribed("20P", 0xffffffff, 0x0001ffff));
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            probe = Path(tmp) / 'hms.cpp'
            probe.write_text(source)
            self.run_probe(probe, Path(tmp) / 'probe', ROOT / 'src/hms_lookup.cpp')

    def test_nozzle_metadata_is_keyed_by_extruder_and_retained_on_delta(self):
        source = r'''
#include "p4_telemetry.h"
#include <cassert>
int main() {
 BambuState s{}; JsonDocument doc;
 auto merge=[&](const char* json) { assert(!deserializeJson(doc,json)); mergeP4NozzleMetadata(doc.as<JsonObjectConst>(),s); };
 merge(R"({"device":{"nozzle":{"info":[{"id":1,"diameter":"0.4","type":"AH01"},{"id":0,"diameter":0.6,"type":"hardened_steel"}]}}})");
 assert(s.nozzleDiameterN[0]>.59f && s.nozzleDiameterN[1]>.39f);
 assert(strcmp(s.nozzleTypeN[1],"AH01")==0);
 merge(R"({"device":{"nozzle":{"info":[{"id":1,"type":"stainless_steel"}]}}})");
 assert(s.nozzleDiameterN[1]>.39f && strcmp(s.nozzleTypeN[0],"hardened_steel")==0);
 merge(R"({"device":{"nozzle":{"info":[{"id":1,"diameter":"bad"},{"id":0,"diameter":null},{"id":2,"diameter":0.8},{"diameter":0.2}]}}})");
 assert(s.nozzleDiameterN[0]>.59f && s.nozzleDiameterN[1]>.39f);
 merge(R"({"device":{"nozzle":{"info":[{"id":1,"diameter":"nan"},{"id":0,"diameter":-1}]}}})");
 assert(s.nozzleDiameterN[0]>.59f && s.nozzleDiameterN[1]>.39f);
 merge("{}"); assert(s.nozzleDiameterN[0]>.59f);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            (p/'probe.cpp').write_text(source)
            self.run_probe(p/'probe.cpp', p/'probe')

if __name__=='__main__': unittest.main()

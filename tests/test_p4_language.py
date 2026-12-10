import re
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def vlw_glyphs(data):
    count, = struct.unpack_from('>I', data)
    return [struct.unpack_from('>I', data, 24 + 28 * i)[0] for i in range(count)]


class DashboardLanguageTests(unittest.TestCase):
    def test_fonts_cover_both_catalogues_and_upstream_glyphs(self):
        # Fields explicitly drawn in P4 Sans include user-supplied printer and
        # job names. Check the actual upstream font, including Extended Latin.
        inter = (ROOT / 'include/fonts/inter_20.h').read_text()
        upstream = vlw_glyphs(bytes(int(b, 16) for b in re.findall(r'0x([\dA-F]{2})', inter)))
        labels = (ROOT / 'src/p4_dashboard_text.h').read_text()
        stages = (ROOT / 'include/bambu_state.h').read_text()
        messages = re.findall(r'"([^"\n]*)"', labels) + re.findall(r'return Chinese \? "([^"]+)"', stages)
        needed = set(upstream) | {ord(c) for text in messages for c in text}
        for size in (20, 24):
            with self.subTest(size=size):
                glyphs = vlw_glyphs((ROOT / f'assets/p4/p4_sans_{size}.vlw').read_bytes())
                self.assertEqual(glyphs, sorted(set(glyphs)))
                self.assertFalse(needed.difference(glyphs))

    def test_translated_formats_take_the_same_arguments(self):
        labels = (ROOT / 'src/p4_dashboard_text.h').read_text()
        for key, en, zh in re.findall(r'constexpr Message (\w+)\{"([^"]*)", "([^"]*)"\}', labels):
            with self.subTest(key=key):
                self.assertTrue(en and zh)
                self.assertEqual(re.findall(r'%[.\d]*[dfsux]', en), re.findall(r'%[.\d]*[dfsux]', zh))

    def test_language_fallback_stage_ids_and_custom_labels(self):
        source = r'''
#include "settings.h"
#include "timezones.h"
#include <cassert>
int main() {
  using L = P4Language;
  for (auto current : {L::English, L::SimplifiedChinese}) {
    assert(p4LanguageFromTag(nullptr, current) == current);
    assert(p4LanguageFromTag("", current) == current);
    assert(p4LanguageFromTag("unknown", current) == current);
    assert(p4LanguageFromTag("en", current) == L::English);
    assert(p4LanguageFromTag("zh-CN", current) == L::SimplifiedChinese);
    assert(p4LanguageFromTag(p4LanguageTag(current), L::English) == current);
  }
  BambuState state{};
  state.gcodeStateId = GCODE_RUNNING;
  for (int stage = -128; stage <= 127; ++stage) {
    state.stgCur = stage;
    const char* en = runningStageLabel(state);
    const char* zh = runningStageLabel<true>(state);
    assert(bool(en) == bool(zh));
    if (en) assert(*zh && strcmp(en, zh) != 0);
  }
  state.stgCur = 1;
  assert(strcmp(runningStageLabel(state), "Bed Leveling") == 0);
  assert(strcmp(runningStageLabel<true>(state), "热床调平") == 0);
  state.gcodeStateId = GCODE_PAUSE;
  assert(!runningStageLabel(state) && !runningStageLabel<true>(state));
  strcpy(state.subtaskName, "Łódź 收纳盒");
  assert(strcmp(jobDisplayName<true>(state), jobDisplayName(state)) == 0);
  state.caliSubtask = true;
  strcpy(state.subtaskName, "flow_rate_fine");
  assert(strcmp(jobDisplayName<true>(state), "流量比例校准 (2/2)") == 0);
  assert(strcmp(jobDisplayName(state), "Flow Rate Calibration (2/2)") == 0);

  tm local{};
  local.tm_min = 7; local.tm_sec = 9;
  char clock[20];
  formatLocalClock(clock, sizeof(clock), local, false);
  assert(strcmp(clock, "12:07 AM") == 0);
  formatLocalClock(clock, sizeof(clock), local, true, true);
  assert(strcmp(clock, "00:07:09") == 0);
  local.tm_hour = 12;
  formatLocalClock(clock, sizeof(clock), local, false, true);
  assert(strcmp(clock, "12:07:09 PM") == 0);
  local.tm_hour = 13;
  formatLocalClock(clock, sizeof(clock), local, false);
  assert(strcmp(clock, "1:07 PM") == 0);

  GaugeLabels labels{};
  char buf[GAUGE_LABEL_LEN + 4];
  assert(strcmp(nozzleGaugeLabel(labels, 'L', "左喷嘴", buf), "左喷嘴") == 0);
  strcpy(labels.nozzle, "Düse");
  assert(strcmp(nozzleGaugeLabel(labels, 'L', "左喷嘴", buf), "Düse L") == 0);
  strcpy(labels.nozzleLeft, "左侧");
  assert(strcmp(nozzleGaugeLabel(labels, 'L', "Nozzle L", buf), "左侧") == 0);
  assert(strcmp(nozzleGaugeLabel(labels, 'R', "Nozzle R", buf), "Düse R") == 0);
}
'''
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / 'language-test'
            subprocess.run(['c++', '-std=c++17', '-DBOARD_IS_WS_P4_7B=1', '-DP4_SETTINGS_NO_ALIAS',
                            '-I', ROOT / 'tools/p4_preview/stubs', '-I', ROOT / 'include', '-I', ROOT / 'src',
                            '-x', 'c++', '-', '-o', exe], input=source, text=True, check=True)
            subprocess.run([exe], check=True)

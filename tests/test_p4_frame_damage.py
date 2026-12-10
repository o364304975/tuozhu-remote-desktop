import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class P4FrameDamageTests(unittest.TestCase):
    def test_partial_updates_match_the_complete_frame(self):
        output = ROOT / ".cache/p4-frame-damage-test"
        output.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["c++", "-std=c++17", "-O2", "-I", str(ROOT / "include"),
                        str(ROOT / "tests/p4_frame_damage_test.cpp"), "-o", str(output)], check=True)
        subprocess.run([str(output)], check=True, timeout=10)

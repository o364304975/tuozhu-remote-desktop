import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class P4HostedProbeTests(unittest.TestCase):
    def test_transport_rebuild_requires_separate_recent_failures(self):
        output = ROOT / ".cache/p4-hosted-probe-test"
        output.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["c++", "-std=c++17", "-O2", "-I", str(ROOT / "tests/p4_stubs"), "-I", str(ROOT / "include"),
                        str(ROOT / "tests/p4_hosted_probe_test.cpp"), "-o", str(output)], check=True)
        subprocess.run([str(output)], check=True, timeout=10)

import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class P4SnapshotBudgetTests(unittest.TestCase):
    def test_fallback_shares_the_total_timeout(self):
        output = ROOT / ".cache/p4-snapshot-budget-test"
        output.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["c++", "-std=c++17", "-O2", "-I", str(ROOT / "lib/BambuTUTK/src"),
                        "-I", str(ROOT / "include"),
                        str(ROOT / "tests/p4_snapshot_budget_test.cpp"), "-o", str(output)], check=True)
        subprocess.run([str(output)], check=True, timeout=10)

#!/usr/bin/env python3
"""Headless C++ Engine Verification Tests: Coupled Geology, Ventilation, Equipment Rescheduling & Processing."""

import csv
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENGINE_BIN = ROOT / "engine" / "mine_engine"
DATA_DIR = ROOT / "data"


def run_headless(ticks=100, dt=5.0, fail_equip=None, export_dir=None):
    cmd = [
        str(ENGINE_BIN),
        "--headless",
        "--data-dir", str(DATA_DIR),
        "--ticks", str(ticks),
        "--dt", str(dt),
    ]
    if fail_equip:
        cmd.extend(["--fail-equip", fail_equip])
    if export_dir:
        cmd.extend(["--export-dir", str(export_dir)])
    proc = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(proc.stdout)


class TestEnginePhysics(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not ENGINE_BIN.exists():
            raise RuntimeError(f"C++ engine binary not found at {ENGINE_BIN}; run make first.")

    def test_excavation_matches_geological_model_and_exports(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            state = run_headless(ticks=100, dt=5.0, export_dir=tmpdir)
            geo = state["geology_summary"]

            # Exact conservation: initial_ore_tonnes - remaining_ore_tonnes == mined_ore_tonnes
            expected_rem = geo["initial_ore_tonnes"] - geo["mined_ore_tonnes"]
            self.assertAlmostEqual(geo["remaining_ore_tonnes"], expected_rem, delta=10.0)
            self.assertGreater(geo["mined_ore_tonnes"], 1000.0)
            self.assertGreater(geo["mined_blocks"], 10)

            # Verify CSV exports written and non-empty
            for fname in ("production_report.csv", "ventilation_report.csv", "blocks_snapshot.csv"):
                p = Path(tmpdir) / fname
                self.assertTrue(p.exists(), f"Missing export {fname}")
                with open(p) as f:
                    rows = list(csv.reader(f))
                self.assertGreater(len(rows), 5)

    def test_ventilation_kirchhoff_conservation_and_safe_bounds(self):
        state = run_headless(ticks=100, dt=5.0)
        vent = state["ventilation"]
        self.assertLess(vent["kirchhoff_max_imbalance_m3s"], 1e-3)
        self.assertAlmostEqual(vent["total_intake_m3s"], vent["total_exhaust_m3s"], delta=0.5)
        self.assertGreater(vent["total_intake_m3s"], 80.0)
        self.assertGreater(vent["min_o2_pct"], 19.5)
        self.assertLess(vent["max_wet_bulb_c"], 28.5)

    def test_processing_mass_balance(self):
        state = run_headless(ticks=100, dt=5.0)
        plant = state["plant"]
        self.assertGreater(plant["total_feed_t"], 5.0)
        self.assertAlmostEqual(
            plant["total_feed_t"],
            plant["total_conc_t"] + plant["total_tails_t"],
            delta=0.05,
        )
        self.assertGreater(plant["cu_recovery_pct"], 70.0)
        self.assertLess(plant["cu_recovery_pct"], 98.0)

    def test_equipment_failure_triggers_automatic_replan(self):
        baseline = run_headless(ticks=90, dt=5.0)
        failed = run_headless(ticks=90, dt=5.0, fail_equip="LHD-01")

        lhd1 = next(e for e in failed["fleet"] if e["id"] == "LHD-01")
        self.assertEqual(lhd1["status"], "FAILED")
        self.assertGreater(failed["schedule"]["replan_count"], baseline["schedule"]["replan_count"])
        self.assertLess(
            failed["schedule"]["forecast_shift_tonnes"],
            baseline["schedule"]["forecast_shift_tonnes"] + 1e-6,
        )
        msgs = [ev["message"] for ev in failed["events"]]
        self.assertTrue(any("LHD-01 FAILED" in m for m in msgs))

    def test_main_fan_failure_triggers_vent_interlocks(self):
        baseline = run_headless(ticks=90, dt=5.0)
        fan_out = run_headless(ticks=90, dt=5.0, fail_equip="FAN-MAIN-01")

        self.assertLess(fan_out["ventilation"]["total_intake_m3s"], baseline["ventilation"]["total_intake_m3s"] * 0.45)
        self.assertGreater(fan_out["ventilation"]["alerts_active"], 3)
        vent_holds = [t for t in fan_out["schedule"]["tasks"] if t["status"] == "VENT_HOLD"]
        self.assertGreater(len(vent_holds), 0)


if __name__ == "__main__":
    unittest.main()

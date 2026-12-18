#!/usr/bin/env python3
"""Tests for Session 1 Geological Model and Engineering Math Reference Library."""

import csv
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "python"))

from calculations import mine_math as mm  # noqa: E402


class TestGeologyAndMath(unittest.TestCase):
    def test_generated_geology_files_exist_and_valid(self):
        data_dir = ROOT / "data"
        self.assertTrue((data_dir / "drillholes.csv").exists())
        self.assertTrue((data_dir / "block_model.csv").exists())
        self.assertTrue((data_dir / "block_model.json").exists())
        self.assertTrue((data_dir / "mine_layout.json").exists())

        with open(data_dir / "block_model.json") as f:
            bm = json.load(f)
        self.assertEqual(bm["summary"]["total_blocks"], 6912)
        self.assertGreater(bm["summary"]["ore_blocks"], 500)
        self.assertGreater(bm["summary"]["avg_ore_cu_pct"], 0.8)

        with open(data_dir / "drillholes.csv") as f:
            rows = list(csv.DictReader(f))
        self.assertGreater(len(rows), 150)
        for r in rows[:20]:
            self.assertGreater(float(r["density"]), 2.0)
            self.assertGreaterEqual(float(r["cu_pct"]), 0.0)

    def test_grade_tonnage_monotonic(self):
        with open(ROOT / "data" / "block_model.json") as f:
            blocks = json.load(f)["blocks"]
        curve = mm.grade_tonnage_curve(blocks, [0.4, 0.85, 1.2, 1.8])
        for i in range(len(curve) - 1):
            self.assertGreaterEqual(curve[i]["tonnes"], curve[i + 1]["tonnes"])
            self.assertLessEqual(curve[i]["cu_eq_pct"], curve[i + 1]["cu_eq_pct"])

    def test_kuz_ram_and_bond(self):
        frag = mm.kuz_ram_fragmentation(rock_factor_a=8.5, blast_vol_m3=100.0, explosive_kg=105.0)
        self.assertGreater(frag["p80_mm"], frag["x50_mm"])
        self.assertGreater(frag["x50_mm"], 10.0)

        w = mm.bond_grinding_energy_kwh_t(bwi_kwh_t=15.5, f80_um=14000.0, p80_um=90.0)
        self.assertGreater(w, 8.0)
        self.assertLess(w, 25.0)

    def test_ventilation_formulas(self):
        r1 = mm.atkinson_resistance(0.012, 100.0, 5.2, 5.0)
        r2 = mm.atkinson_resistance(0.012, 200.0, 5.2, 5.0)
        self.assertAlmostEqual(r2, 2.0 * r1, places=8)

        wb = mm.stull_wet_bulb_c(25.0, 65.0)
        self.assertLess(wb, 25.0)
        self.assertGreater(wb, 16.0)

        c_out = mm.steady_state_gas_concentration(inlet_conc=2.0, source_rate=100.0, airflow_m3s=20.0)
        self.assertAlmostEqual(c_out, 7.0, places=6)

    def test_flotation_mass_and_metal_balance(self):
        mb = mm.flotation_mass_balance(feed_tph=100.0, feed_cu_pct=1.6, feed_au_gpt=0.9, p80_grind_um=90.0)
        self.assertAlmostEqual(mb["feed_tph"], mb["conc_tph"] + mb["tails_tph"], places=3)
        cu_in = mb["feed_tph"] * 1.6 / 100.0
        cu_out = mb["conc_tph"] * mb["conc_cu_pct"] / 100.0 + mb["tails_tph"] * mb["tails_cu_pct"] / 100.0
        self.assertAlmostEqual(cu_in, cu_out, places=3)


if __name__ == "__main__":
    unittest.main()

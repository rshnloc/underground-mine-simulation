#!/usr/bin/env python3
"""
Independent Underground Mining Engineering Reference Calculations (Python).
Used for design calibration, Session 1-6 analytical validation, and C++ cross-checking.
"""

import math
from typing import Dict, List, Tuple


def compute_nsr(cu_pct: float, au_gpt: float, cu_rec: float = 0.90, au_rec: float = 0.82,
                cu_price: float = 9200.0, au_price: float = 2350.0) -> float:
    """Net Smelter Return in USD/tonne of ore."""
    cu_rev = (cu_pct / 100.0) * cu_rec * cu_price
    au_rev = (au_gpt / 31.1035) * au_rec * au_price
    return cu_rev + au_rev


def grade_tonnage_curve(blocks: List[Dict], cutoffs: List[float]) -> List[Dict]:
    """Compute grade-tonnage curve across CuEq % cutoffs."""
    curve = []
    for c in cutoffs:
        sel = [b for b in blocks if b["cu_eq_pct"] >= c]
        tonnes = sum(b["tonnage"] for b in sel)
        if tonnes > 0:
            cu_avg = sum(b["tonnage"] * b["cu_pct"] for b in sel) / tonnes
            au_avg = sum(b["tonnage"] * b["au_gpt"] for b in sel) / tonnes
            cu_eq_avg = sum(b["tonnage"] * b["cu_eq_pct"] for b in sel) / tonnes
        else:
            cu_avg = au_avg = cu_eq_avg = 0.0
        curve.append({
            "cutoff_cu_eq_pct": c,
            "tonnes": round(tonnes, 1),
            "cu_pct": round(cu_avg, 3),
            "au_gpt": round(au_avg, 3),
            "cu_eq_pct": round(cu_eq_avg, 3),
            "metal_cu_t": round(tonnes * cu_avg / 100.0, 2),
        })
    return curve


def classify_ground_support(rmr: float) -> str:
    """Bieniawski RMR ground support guideline for 5m underground openings."""
    if rmr >= 70.0:
        return "Spot Rockbolts (2.4m)"
    if rmr >= 55.0:
        return "Pattern Bolts (1.5m x 1.5m) + Mesh"
    if rmr >= 40.0:
        return "Pattern Bolts (1.2m) + Mesh + 50mm Shotcrete"
    return "Heavy Shotcrete (100mm) + Steel Sets"


def kuz_ram_fragmentation(rock_factor_a: float, blast_vol_m3: float, explosive_kg: float,
                          rws_anfo: float = 100.0, hole_diam_mm: float = 45.0,
                          burden_m: float = 1.1, spacing_m: float = 1.2, bench_m: float = 3.8) -> Dict[str, float]:
    """
    Kuz-Ram fragmentation model:
      X50 = A * (V0 / Qe)^0.8 * Qe^(1/6) * (115 / RWS)^(19/30)  (cm)
      P80 = X50 * (ln(5) / ln(2))^(1 / n)
    Returns X50 (mm), P80 (mm), powder_factor (kg/m3), and uniformity index n.
    """
    if explosive_kg <= 0.0 or blast_vol_m3 <= 0.0:
        return {"x50_mm": 0.0, "p80_mm": 0.0, "powder_factor_kg_m3": 0.0, "n": 1.0}

    pf = explosive_kg / blast_vol_m3
    x50_cm = rock_factor_a * ((blast_vol_m3 / explosive_kg) ** 0.8) * (explosive_kg ** (1.0 / 6.0)) * ((115.0 / rws_anfo) ** (19.0 / 30.0))

    # Cunningham uniformity index (simplified underground drift geometry)
    b_ratio = spacing_m / max(0.2, burden_m)
    n = (2.2 - 14.0 * (burden_m / max(10.0, hole_diam_mm))) * math.sqrt((1.0 + b_ratio) / 2.0) * (1.0 - 0.05)
    n = max(0.75, min(2.2, n))

    # Rosin-Rammler: R(x) = exp(-(x/xc)^n), X50 = xc * ln(2)^(1/n), X80 = xc * ln(5)^(1/n)
    p80_cm = x50_cm * ((math.log(5.0) / math.log(2.0)) ** (1.0 / n))
    return {
        "x50_mm": round(x50_cm * 10.0, 1),
        "p80_mm": round(p80_cm * 10.0, 1),
        "powder_factor_kg_m3": round(pf, 3),
        "n": round(n, 3),
    }


def atkinson_resistance(friction_k: float, length_m: float, width_m: float, height_m: float,
                        shock_factor: float = 0.15, regulator_r: float = 0.0) -> float:
    """
    Atkinson resistance R (N*s^2/m^8 = kg/m^7):
      R = (k * L * P) / A^3 * (1 + shock_factor) + regulator_r
    """
    area = max(0.5, width_m * height_m)
    perim = 2.0 * (width_m + height_m)
    r_friction = (friction_k * max(1.0, length_m) * perim) / (area ** 3)
    return r_friction * (1.0 + shock_factor) + max(0.0, regulator_r)


def fan_pressure_pa(q_m3s: float, p_shutoff_pa: float = 2800.0, b_coeff: float = 0.28, rpm_ratio: float = 1.0) -> float:
    """Quadratic main fan pressure curve scaled by affinity laws (P ~ N^2, Q ~ N)."""
    if rpm_ratio <= 0.01:
        return 0.0
    q_eff = max(0.0, q_m3s) / rpm_ratio
    p_base = p_shutoff_pa - b_coeff * q_eff * q_eff
    return max(0.0, p_base * (rpm_ratio ** 2))


def stull_wet_bulb_c(temp_c: float, rh_pct: float) -> float:
    """Stull (2011) empirical wet-bulb temperature formula (accurate within ~0.3 C)."""
    rh = max(5.0, min(100.0, rh_pct))
    t = temp_c
    tw = (
        t * math.atan(0.151977 * math.sqrt(rh + 8.313659))
        + math.atan(t + rh)
        - math.atan(rh - 1.676331)
        + 0.00391838 * (rh ** 1.5) * math.atan(0.023101 * rh)
        - 4.686035
    )
    return tw


def steady_state_gas_concentration(inlet_conc: float, source_rate: float, airflow_m3s: float) -> float:
    """Analytical steady-state well-mixed airway gas concentration: C_out = C_in + S / Q."""
    q = max(1e-4, airflow_m3s)
    return inlet_conc + source_rate / q


def bond_grinding_energy_kwh_t(bwi_kwh_t: float, f80_um: float, p80_um: float) -> float:
    """Bond's Third Theory of Comminution: W = 10 * Wi * (1/sqrt(P80) - 1/sqrt(F80))."""
    f80 = max(100.0, f80_um)
    p80 = max(20.0, min(f80 * 0.9, p80_um))
    return 10.0 * bwi_kwh_t * (1.0 / math.sqrt(p80) - 1.0 / math.sqrt(f80))


def flotation_mass_balance(feed_tph: float, feed_cu_pct: float, feed_au_gpt: float,
                           p80_grind_um: float, target_conc_cu_pct: float = 27.0) -> Dict[str, float]:
    """
    Metallurgical flotation circuit recovery and strict two-product mass balance:
      F = C + T
      F * f = C * c + T * t
    Recovery depends on head grade and grind liberation P80.
    """
    if feed_tph <= 0.0 or feed_cu_pct <= 0.0:
        return {
            "feed_tph": 0.0, "conc_tph": 0.0, "tails_tph": 0.0,
            "cu_recovery_pct": 0.0, "au_recovery_pct": 0.0,
            "conc_cu_pct": 0.0, "tails_cu_pct": 0.0,
            "cu_recovered_tph": 0.0, "au_recovered_gph": 0.0,
        }

    # Liberation penalty if P80 > 95 um; grade uplift factor
    grind_factor = max(0.72, min(1.03, 1.0 - 0.0022 * (p80_grind_um - 90.0)))
    grade_factor = min(1.02, 0.90 + 0.045 * math.log1p(feed_cu_pct))
    cu_rec = max(0.55, min(0.955, 0.915 * grind_factor * grade_factor))
    au_rec = max(0.45, min(0.91, 0.84 * grind_factor * grade_factor))

    # Metal recovered
    cu_in_feed_tph = feed_tph * (feed_cu_pct / 100.0)
    cu_rec_tph = cu_in_feed_tph * cu_rec
    conc_cu_pct = max(feed_cu_pct + 5.0, min(32.0, target_conc_cu_pct))
    conc_tph = cu_rec_tph / (conc_cu_pct / 100.0)
    conc_tph = min(feed_tph * 0.45, conc_tph)  # physical mass pull clamp

    tails_tph = feed_tph - conc_tph
    tails_cu_tph = cu_in_feed_tph - cu_rec_tph
    tails_cu_pct = (tails_cu_tph / max(1e-6, tails_tph)) * 100.0
    au_rec_gph = feed_tph * feed_au_gpt * au_rec

    return {
        "feed_tph": round(feed_tph, 4),
        "conc_tph": round(conc_tph, 4),
        "tails_tph": round(tails_tph, 4),
        "cu_recovery_pct": round(cu_rec * 100.0, 2),
        "au_recovery_pct": round(au_rec * 100.0, 2),
        "conc_cu_pct": round(conc_cu_pct, 3),
        "tails_cu_pct": round(tails_cu_pct, 4),
        "cu_recovered_tph": round(cu_rec_tph, 4),
        "au_recovered_gph": round(au_rec_gph, 2),
    }


def equipment_availability(mtbf_h: float, mttr_h: float) -> float:
    """Inherent operational availability = MTBF / (MTBF + MTTR)."""
    return mtbf_h / max(1e-6, mtbf_h + mttr_h)

#!/usr/bin/env python3
"""
Session 1: Geological Modelling, Synthetic Exploration Drillholes,
3D Ordinary Kriging Block Model Estimation, and Mine Layout Generator.

Uses pure Python standard library (zero external packages required).
"""

import csv
import json
import math
import os
import random
from pathlib import Path
from typing import Dict, List, Tuple


# Grid geometry: 24 x 16 x 18 = 6,912 blocks of 8m x 8m x 8m
NX, NY, NZ = 24, 16, 18
BLOCK_SIZE = 8.0
ORIGIN_X, ORIGIN_Y, ORIGIN_Z = 0.0, -128.0, 0.0  # y = -128m to 0m (surface = 0m)

# Economic & rock parameters (configurable simulation constants)
CU_PRICE_USD_PER_T = 9200.0
AU_PRICE_USD_PER_OZ = 2350.0
CUTOFF_CU_EQ_PCT = 0.85


def true_mineralization_field(x: float, y: float, z: float, rng: random.Random, noisy: bool = True) -> Dict:
    """
    Underlying 3D geological ground-truth representing two plunging Cu-Au sulfide lenses
    hosted in granodiorite/skarn country rock with a weaker fault zone.
    """
    # Primary lens: plunges East-Down from (64, -28, 72) to (148, -108, 86)
    t1 = max(0.0, min(1.0, (x - 56.0) / 96.0))
    c1_x = 56.0 + 96.0 * t1
    c1_y = -28.0 - 80.0 * t1
    c1_z = 74.0 + 10.0 * math.sin(t1 * math.pi)
    d1 = math.sqrt(((x - c1_x) / 22.0) ** 2 + ((y - c1_y) / 14.0) ** 2 + ((z - c1_z) / 18.0) ** 2)

    # Secondary hanging-wall lens on Level 2-3
    t2 = max(0.0, min(1.0, (x - 76.0) / 68.0))
    c2_x = 76.0 + 68.0 * t2
    c2_y = -58.0 - 44.0 * t2
    c2_z = 48.0 + 8.0 * t2
    d2 = math.sqrt(((x - c2_x) / 16.0) ** 2 + ((y - c2_y) / 11.0) ** 2 + ((z - c2_z) / 14.0) ** 2)

    lobe1 = math.exp(-1.75 * d1 * d1)
    lobe2 = 0.85 * math.exp(-1.9 * d2 * d2)
    ore_signal = max(lobe1, lobe2)

    noise_cu = rng.gauss(0.0, 0.14) if noisy else 0.0
    noise_au = rng.gauss(0.0, 0.08) if noisy else 0.0

    cu_pct = max(0.04, 0.10 + 3.65 * ore_signal + noise_cu * (0.3 + ore_signal))
    au_gpt = max(0.02, 0.05 + 2.25 * (ore_signal ** 1.1) + noise_au * (0.3 + ore_signal))
    s_pct = max(0.2, 0.4 + 4.8 * ore_signal)

    # Fault plane passing obliquely near x + 0.5*z = 135 lowers Rock Mass Rating (RMR)
    fault_dist = abs((x + 0.45 * z) - 138.0)
    fault_penalty = 18.0 * math.exp(-((fault_dist / 14.0) ** 2))
    depth = max(0.0, -y)

    # Host rock is stronger granodiorite (RMR ~72-78), skarn ore is ~54-66
    rmr = 76.0 - 15.0 * ore_signal - fault_penalty + (rng.gauss(0.0, 2.0) if noisy else 0.0)
    rmr = max(28.0, min(88.0, rmr))

    if ore_signal >= 0.48:
        lithology = "Massive Sulfide Ore"
        density = 3.25 + 0.35 * ore_signal
        bwi = 15.2 - 1.4 * ore_signal  # Sulfide ore slightly softer to grind than barren hornfels
    elif ore_signal >= 0.22:
        lithology = "Skarn Mineralized"
        density = 2.95 + 0.25 * ore_signal
        bwi = 16.5
    elif fault_penalty > 9.0:
        lithology = "Fractured Shear Zone"
        density = 2.68
        bwi = 13.8
    else:
        lithology = "Granodiorite Host"
        density = 2.74
        bwi = 17.4

    # Geothermal gradient: 18 C surface + 0.032 C/m depth (elevated gradient for meaningful cooling load)
    rock_temp_c = 18.0 + 0.032 * depth
    # Minor methane / strata gas emission increases slightly with depth and shear zone
    ch4_emission = 0.00012 * (1.0 + depth / 100.0) * (1.0 + 0.8 * (fault_penalty / 18.0))

    return {
        "cu_pct": round(cu_pct, 4),
        "au_gpt": round(au_gpt, 4),
        "s_pct": round(s_pct, 3),
        "rmr": round(rmr, 2),
        "density": round(density, 3),
        "bwi": round(bwi, 2),
        "lithology": lithology,
        "rock_temp_c": round(rock_temp_c, 2),
        "ch4_emission": round(ch4_emission, 7),
    }


def generate_drillholes(seed: int = 42) -> List[Dict]:
    """Generate 18 surface & underground fan diamond drillhole assay intervals (CSV-ready)."""
    rng = random.Random(seed)
    holes = []

    # Surface exploration drill collars targeting the ore zone
    collars = [
        ("DH-01", 60.0, 0.0, 74.0, 90.0, -78.0, 128.0),
        ("DH-02", 78.0, 0.0, 76.0, 90.0, -76.0, 128.0),
        ("DH-03", 96.0, 0.0, 80.0, 90.0, -74.0, 128.0),
        ("DH-04", 116.0, 0.0, 82.0, 90.0, -75.0, 128.0),
        ("DH-05", 136.0, 0.0, 80.0, 90.0, -78.0, 128.0),
        ("DH-06", 74.0, 0.0, 50.0, 100.0, -75.0, 124.0),
        ("DH-07", 96.0, 0.0, 52.0, 100.0, -75.0, 124.0),
        ("DH-08", 120.0, 0.0, 54.0, 95.0, -76.0, 124.0),
        ("DH-09", 84.0, 0.0, 96.0, 80.0, -72.0, 120.0),
        ("DH-10", 112.0, 0.0, 98.0, 80.0, -72.0, 120.0),
        ("DH-11", 52.0, 0.0, 62.0, 90.0, -70.0, 112.0),
        ("DH-12", 148.0, 0.0, 68.0, 270.0, -72.0, 124.0),
        ("DH-13", 36.0, 0.0, 72.0, 90.0, -82.0, 120.0),
        ("DH-14", 162.0, 0.0, 82.0, 270.0, -80.0, 124.0),
        # Underground definition fan holes drilled from Level 1 & Level 2 access
        ("UG-15", 42.0, -40.0, 68.0, 85.0, -8.0, 112.0),
        ("UG-16", 42.0, -40.0, 68.0, 105.0, -24.0, 112.0),
        ("UG-17", 42.0, -72.0, 68.0, 85.0, -10.0, 112.0),
        ("UG-18", 42.0, -72.0, 68.0, 102.0, -22.0, 112.0),
    ]

    interval_len = 8.0
    for hole_id, cx, cy, cz, az_deg, dip_deg, total_len in collars:
        az = math.radians(az_deg)
        dip = math.radians(dip_deg)  # negative = downward
        dx = math.cos(dip) * math.sin(az)
        dy = math.sin(dip)
        dz = math.cos(dip) * math.cos(az)

        d = 0.0
        while d < total_len:
            d_to = min(total_len, d + interval_len)
            mid = 0.5 * (d + d_to)
            sx = cx + dx * mid
            sy = cy + dy * mid
            sz = cz + dz * mid
            if 0.0 <= sx <= NX * BLOCK_SIZE and ORIGIN_Y <= sy <= 0.0 and 0.0 <= sz <= NZ * BLOCK_SIZE:
                sample = true_mineralization_field(sx, sy, sz, rng, noisy=True)
                holes.append({
                    "hole_id": hole_id,
                    "collar_x": cx,
                    "collar_y": cy,
                    "collar_z": cz,
                    "azimuth_deg": az_deg,
                    "dip_deg": dip_deg,
                    "from_m": round(d, 2),
                    "to_m": round(d_to, 2),
                    "x": round(sx, 2),
                    "y": round(sy, 2),
                    "z": round(sz, 2),
                    **sample,
                })
            d = d_to

    return holes


def solve_linear_system(A: List[List[float]], b: List[float]) -> List[float]:
    """Gaussian elimination with partial pivoting for small Ordinary Kriging matrices."""
    n = len(b)
    M = [row[:] + [b[i]] for i, row in enumerate(A)]

    for col in range(n):
        pivot_row = max(range(col, n), key=lambda r: abs(M[r][col]))
        M[col], M[pivot_row] = M[pivot_row], M[col]
        pivot = M[col][col]
        if abs(pivot) < 1e-12:
            continue
        inv_p = 1.0 / pivot
        for j in range(col, n + 1):
            M[col][j] *= inv_p
        for r in range(n):
            if r != col and abs(M[r][col]) > 1e-14:
                factor = M[r][col]
                for j in range(col, n + 1):
                    M[r][j] -= factor * M[col][j]

    return [M[i][n] for i in range(n)]


def spherical_cov(h: float, nugget: float = 0.08, sill: float = 1.0, rng_m: float = 48.0) -> float:
    """Spherical variogram covariance C(h) = sill - gamma(h)."""
    if h < 1e-9:
        return sill
    if h >= rng_m:
        return 0.0
    r = h / rng_m
    gamma = nugget + (sill - nugget) * (1.5 * r - 0.5 * r * r * r)
    return max(0.0, sill - gamma)


def anisotropic_dist(ax: float, ay: float, az: float, bx: float, by: float, bz: float) -> float:
    """Anisotropic distance rotated slightly along the plunging ore trend."""
    dx = ax - bx
    dy = ay - by
    dz = az - bz
    # Rotate ~38 deg in X-Y plane so plunge continuity aligns with mineralization
    theta = math.radians(-38.0)
    u = dx * math.cos(theta) - dy * math.sin(theta)
    v = dx * math.sin(theta) + dy * math.cos(theta)
    # Greater continuity along plunge (u) and strike (dz) than across thickness (v)
    return math.sqrt((u / 1.35) ** 2 + (v / 0.75) ** 2 + (dz / 1.0) ** 2)


def estimate_block_model(samples: List[Dict]) -> List[Dict]:
    """
    Estimate 3D block grades (Cu %, Au g/t, S %) and RMR using 3D Ordinary Kriging
    from the exploration drillhole composites (with k=10 nearest samples).
    """
    blocks = []
    sample_coords = [(s["x"], s["y"], s["z"]) for s in samples]
    k_neighbors = 10

    bid = 0
    for ix in range(NX):
        cx = ORIGIN_X + (ix + 0.5) * BLOCK_SIZE
        for iy in range(NY):
            cy = ORIGIN_Y + (iy + 0.5) * BLOCK_SIZE
            for iz in range(NZ):
                cz = ORIGIN_Z + (iz + 0.5) * BLOCK_SIZE

                # Find k nearest composites using anisotropic search distance
                dists = []
                for idx, (sx, sy, sz) in enumerate(sample_coords):
                    d = anisotropic_dist(cx, cy, cz, sx, sy, sz)
                    dists.append((d, idx))
                dists.sort(key=lambda t: t[0])
                nearest = dists[:k_neighbors]

                k = len(nearest)
                # Build Ordinary Kriging system (k+1) x (k+1)
                K = [[0.0] * (k + 1) for _ in range(k + 1)]
                rhs = [0.0] * (k + 1)

                for i in range(k):
                    _, idx_i = nearest[i]
                    xi, yi, zi = sample_coords[idx_i]
                    for j in range(i, k):
                        _, idx_j = nearest[j]
                        xj, yj, zj = sample_coords[idx_j]
                        hij = anisotropic_dist(xi, yi, zi, xj, yj, zj)
                        cov = spherical_cov(hij)
                        if i == j:
                            cov += 0.02  # numerical regularization
                        K[i][j] = cov
                        K[j][i] = cov
                    K[i][k] = 1.0
                    K[k][i] = 1.0
                    hi0 = nearest[i][0]
                    rhs[i] = spherical_cov(hi0)
                K[k][k] = 0.0
                rhs[k] = 1.0

                sol = solve_linear_system(K, rhs)
                weights = sol[:k]

                # Clamp extreme negative kriging weights cleanly and renormalize
                clamped = [max(0.0, w) for w in weights]
                w_sum = sum(clamped)
                if w_sum <= 1e-9:
                    # Inverse-distance fallback
                    inv_d = [1.0 / max(1.0, d) ** 2 for d, _ in nearest]
                    s_inv = sum(inv_d)
                    clamped = [v / s_inv for v in inv_d]
                else:
                    clamped = [w / w_sum for w in clamped]

                cu_est = sum(clamped[i] * samples[nearest[i][1]]["cu_pct"] for i in range(k))
                au_est = sum(clamped[i] * samples[nearest[i][1]]["au_gpt"] for i in range(k))
                s_est = sum(clamped[i] * samples[nearest[i][1]]["s_pct"] for i in range(k))
                rmr_est = sum(clamped[i] * samples[nearest[i][1]]["rmr"] for i in range(k))
                dens_est = sum(clamped[i] * samples[nearest[i][1]]["density"] for i in range(k))
                bwi_est = sum(clamped[i] * samples[nearest[i][1]]["bwi"] for i in range(k))

                # Cu equivalent %: Cu% + 0.65 * Au(g/t)
                cu_eq = cu_est + 0.65 * au_est
                if cu_eq >= 1.8:
                    zone = "High-Grade Ore"
                    lith = "Massive Sulfide Ore"
                elif cu_eq >= CUTOFF_CU_EQ_PCT:
                    zone = "Indicated Ore"
                    lith = "Skarn Mineralized"
                elif cu_eq >= 0.45:
                    zone = "Low-Grade Marginal"
                    lith = "Skarn Mineralized"
                else:
                    zone = "Waste"
                    lith = "Granodiorite Host" if rmr_est >= 60.0 else "Fractured Shear Zone"

                depth = max(0.0, -cy)
                rock_temp_c = 18.0 + 0.032 * depth
                ch4_emission = 0.00012 * (1.0 + depth / 100.0) * (1.4 if rmr_est < 56.0 else 1.0)
                volume = BLOCK_SIZE ** 3
                tonnage = volume * dens_est
                nsr_usd_t = (
                    (cu_est / 100.0) * 0.90 * CU_PRICE_USD_PER_T
                    + (au_est / 31.1035) * 0.82 * AU_PRICE_USD_PER_OZ
                )

                blocks.append({
                    "id": bid,
                    "ix": ix,
                    "iy": iy,
                    "iz": iz,
                    "x": round(cx, 2),
                    "y": round(cy, 2),
                    "z": round(cz, 2),
                    "size": BLOCK_SIZE,
                    "cu_pct": round(cu_est, 4),
                    "au_gpt": round(au_est, 4),
                    "cu_eq_pct": round(cu_eq, 4),
                    "s_pct": round(s_est, 3),
                    "rmr": round(rmr_est, 2),
                    "density": round(dens_est, 3),
                    "bwi": round(bwi_est, 2),
                    "tonnage": round(tonnage, 2),
                    "nsr_usd_t": round(nsr_usd_t, 2),
                    "zone": zone,
                    "lithology": lith,
                    "rock_temp_c": round(rock_temp_c, 2),
                    "ch4_emission": round(ch4_emission, 7),
                    "mined": 0,
                })
                bid += 1

    return blocks


def build_mine_layout() -> Dict:
    """
    Construct the 3D underground mine network:
    - Surface Portal, Crusher Pad, Waste Dump, Fresh Air Intake Raise, Main Exhaust Fan Collar
    - Spiral Decline Ramp (realistic ~12.5-14.3% truck grades) to Levels -40m, -72m, -104m
    - Multi-level flow-through ventilation drives (closed loops for Hardy-Cross)
    - Dead-end stope crosscuts & development headings intersecting the 3D Cu-Au lenses
    """
    nodes = [
        # Surface nodes (y = 0)
        {"id": "N_CRUSHER", "name": "Primary Crusher & ROM Pad", "x": -18.0, "y": 0.0, "z": 18.0, "type": "CRUSHER", "is_surface": True},
        {"id": "N_WASTE", "name": "Surface Waste Dump", "x": -18.0, "y": 0.0, "z": 52.0, "type": "WASTE_DUMP", "is_surface": True},
        {"id": "N_PORTAL", "name": "Mine Portal (Fresh Intake 1)", "x": 8.0, "y": 0.0, "z": 22.0, "type": "PORTAL", "is_surface": True},
        {"id": "N_INT_TOP", "name": "Fresh Air Intake Collar", "x": 28.0, "y": 0.0, "z": 116.0, "type": "INTAKE", "is_surface": True},
        {"id": "N_EXH_TOP", "name": "Main Exhaust Fan Collar", "x": 168.0, "y": 0.0, "z": 116.0, "type": "EXHAUST", "is_surface": True},

        # Decline Ramp Nodes (~13% grade)
        {"id": "N_DEC_1", "name": "Decline Switchback 1", "x": 152.0, "y": -20.0, "z": 22.0, "type": "RAMP", "is_surface": False},
        {"id": "N_L1_ACC", "name": "Level -40m Ramp Access", "x": 36.0, "y": -40.0, "z": 46.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_DEC_2", "name": "Decline Switchback 2", "x": 152.0, "y": -56.0, "z": 24.0, "type": "RAMP", "is_surface": False},
        {"id": "N_L2_ACC", "name": "Level -72m Ramp Access", "x": 36.0, "y": -72.0, "z": 46.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_DEC_3", "name": "Decline Switchback 3", "x": 152.0, "y": -88.0, "z": 24.0, "type": "RAMP", "is_surface": False},
        {"id": "N_L3_ACC", "name": "Level -104m Ramp Access", "x": 36.0, "y": -104.0, "z": 46.0, "type": "JUNCTION", "is_surface": False},

        # Fresh Air Intake Raise Stations (x=28, z=116)
        {"id": "N_INT_L1", "name": "L1 Intake Station", "x": 28.0, "y": -40.0, "z": 116.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_INT_L2", "name": "L2 Intake Station", "x": 28.0, "y": -72.0, "z": 116.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_INT_L3", "name": "L3 Intake Station", "x": 28.0, "y": -104.0, "z": 116.0, "type": "JUNCTION", "is_surface": False},

        # Exhaust Raise Stations (x=168, z=116)
        {"id": "N_EXH_L1", "name": "L1 Exhaust Station", "x": 168.0, "y": -40.0, "z": 116.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_EXH_L2", "name": "L2 Exhaust Station", "x": 168.0, "y": -72.0, "z": 116.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_EXH_L3", "name": "L3 Exhaust Station", "x": 168.0, "y": -104.0, "z": 116.0, "type": "JUNCTION", "is_surface": False},

        # Level 1 (-40m) Footwall Drive & Stope Crosscuts
        {"id": "N_L1_W", "name": "L1 West Drive", "x": 64.0, "y": -40.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L1_C", "name": "L1 Central Drive", "x": 96.0, "y": -40.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L1_E", "name": "L1 East Drive", "x": 144.0, "y": -40.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L1_ST1", "name": "L1 Stope A1 Face", "x": 66.0, "y": -40.0, "z": 72.0, "type": "STOPE", "is_surface": False},
        {"id": "N_L1_ST2", "name": "L1 Stope A2 Face", "x": 84.0, "y": -40.0, "z": 74.0, "type": "STOPE", "is_surface": False},

        # Level 2 (-72m) Footwall Drive & Stope Crosscuts
        {"id": "N_L2_W", "name": "L2 West Drive", "x": 64.0, "y": -72.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L2_C", "name": "L2 Central Drive", "x": 102.0, "y": -72.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L2_E", "name": "L2 East Drive", "x": 138.0, "y": -72.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L2_ST1", "name": "L2 Stope B1 Face", "x": 120.0, "y": -72.0, "z": 74.0, "type": "STOPE", "is_surface": False},
        {"id": "N_L2_ST2", "name": "L2 Stope B2 Face", "x": 92.0, "y": -72.0, "z": 46.0, "type": "STOPE", "is_surface": False},

        # Level 3 (-104m) Deep Exploration & Stope Headings
        {"id": "N_L3_W", "name": "L3 West Drive", "x": 64.0, "y": -104.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L3_C", "name": "L3 Central Drive", "x": 112.0, "y": -104.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L3_E", "name": "L3 East Drive", "x": 148.0, "y": -104.0, "z": 106.0, "type": "JUNCTION", "is_surface": False},
        {"id": "N_L3_ST1", "name": "L3 Stope C1 Face", "x": 144.0, "y": -104.0, "z": 74.0, "type": "STOPE", "is_surface": False},
    ]

    def edge(eid, name, u, v, w=5.2, h=5.0, k=0.012, progress=1.0, ore=False, vent_raise=False, surface=False, aux_fan="", reg_r=0.0):
        return {
            "id": eid,
            "name": name,
            "from": u,
            "to": v,
            "width": w,
            "height": h,
            "friction_k": k,
            "progress": progress,  # 1.0 = fully excavated, < 1.0 = active / planned heading
            "is_ore_heading": ore,
            "is_vent_raise": vent_raise,
            "is_surface": surface,
            "aux_fan_id": aux_fan,
            "regulator_r": reg_r,
        }

    edges = [
        # Surface haulage roads (no underground vent resistance; flagged is_surface)
        edge("E_SURF_CRUSH", "Surface Haul Road to Crusher", "N_PORTAL", "N_CRUSHER", w=8.0, h=6.0, k=0.001, progress=1.0, surface=True),
        edge("E_SURF_WASTE", "Surface Haul Road to Waste Dump", "N_PORTAL", "N_WASTE", w=8.0, h=6.0, k=0.001, progress=1.0, surface=True),

        # Decline Ramp
        edge("E_DEC_1", "Upper Decline Ramp", "N_PORTAL", "N_DEC_1", w=5.5, h=5.2, k=0.014, progress=1.0),
        edge("E_DEC_2", "Decline to Level -40m", "N_DEC_1", "N_L1_ACC", w=5.5, h=5.2, k=0.014, progress=1.0),
        edge("E_DEC_3", "Decline L1-L2 Switchback", "N_L1_ACC", "N_DEC_2", w=5.5, h=5.2, k=0.014, progress=1.0),
        edge("E_DEC_4", "Decline to Level -72m", "N_DEC_2", "N_L2_ACC", w=5.5, h=5.2, k=0.014, progress=1.0),
        edge("E_DEC_5", "Decline L2-L3 Switchback", "N_L2_ACC", "N_DEC_3", w=5.5, h=5.2, k=0.014, progress=0.65),
        edge("E_DEC_6", "Decline to Level -104m", "N_DEC_3", "N_L3_ACC", w=5.5, h=5.2, k=0.014, progress=0.0),

        # Intake Raise (circular 3.8m equivalent)
        edge("E_INT_1", "Intake Raise Upper", "N_INT_TOP", "N_INT_L1", w=3.8, h=3.8, k=0.009, progress=1.0, vent_raise=True),
        edge("E_INT_2", "Intake Raise L1-L2", "N_INT_L1", "N_INT_L2", w=3.8, h=3.8, k=0.009, progress=1.0, vent_raise=True),
        edge("E_INT_3", "Intake Raise L2-L3", "N_INT_L2", "N_INT_L3", w=3.8, h=3.8, k=0.009, progress=0.5, vent_raise=True),

        # Exhaust Raise (circular 4.2m equivalent, main fan at N_EXH_TOP)
        edge("E_EXH_3", "Exhaust Raise L3-L2", "N_EXH_L3", "N_EXH_L2", w=4.2, h=4.2, k=0.009, progress=0.0, vent_raise=True),
        edge("E_EXH_2", "Exhaust Raise L2-L1", "N_EXH_L2", "N_EXH_L1", w=4.2, h=4.2, k=0.009, progress=1.0, vent_raise=True),
        edge("E_EXH_1", "Exhaust Raise Main Collar", "N_EXH_L1", "N_EXH_TOP", w=4.2, h=4.2, k=0.009, progress=1.0, vent_raise=True),

        # Level 1 (-40m) Flow-Through Loop & Stopes
        edge("E_L1_ACC_W", "L1 Ramp Crosscut", "N_L1_ACC", "N_L1_W", w=5.2, h=5.0, k=0.013, progress=1.0),
        edge("E_L1_INT_W", "L1 Intake Crosscut", "N_INT_L1", "N_L1_W", w=5.0, h=5.0, k=0.012, progress=1.0),
        edge("E_L1_DRV_WC", "L1 Footwall Drive West", "N_L1_W", "N_L1_C", w=5.2, h=5.0, k=0.012, progress=1.0, reg_r=0.06),
        edge("E_L1_DRV_CE", "L1 Footwall Drive East", "N_L1_C", "N_L1_E", w=5.2, h=5.0, k=0.012, progress=1.0),
        edge("E_L1_EXH", "L1 Exhaust Crosscut", "N_L1_E", "N_EXH_L1", w=5.0, h=5.0, k=0.012, progress=1.0),
        edge("E_L1_ST1", "L1 Stope A1 Ore Crosscut", "N_L1_W", "N_L1_ST1", w=5.4, h=5.2, k=0.015, progress=0.80, ore=True, aux_fan="FAN-AUX-01"),
        edge("E_L1_ST2", "L1 Stope A2 Ore Crosscut", "N_L1_C", "N_L1_ST2", w=5.4, h=5.2, k=0.015, progress=0.45, ore=True, aux_fan="FAN-AUX-01"),

        # Level 2 (-72m) Flow-Through Loop & Stopes
        edge("E_L2_ACC_W", "L2 Ramp Crosscut", "N_L2_ACC", "N_L2_W", w=5.2, h=5.0, k=0.013, progress=1.0),
        edge("E_L2_INT_W", "L2 Intake Crosscut", "N_INT_L2", "N_L2_W", w=5.0, h=5.0, k=0.012, progress=1.0),
        edge("E_L2_DRV_WC", "L2 Footwall Drive West", "N_L2_W", "N_L2_C", w=5.2, h=5.0, k=0.012, progress=1.0, reg_r=0.02),
        edge("E_L2_DRV_CE", "L2 Footwall Drive East", "N_L2_C", "N_L2_E", w=5.2, h=5.0, k=0.012, progress=1.0),
        edge("E_L2_EXH", "L2 Exhaust Crosscut", "N_L2_E", "N_EXH_L2", w=5.0, h=5.0, k=0.012, progress=1.0),
        edge("E_L2_ST1", "L2 Stope B1 Ore Crosscut", "N_L2_E", "N_L2_ST1", w=5.4, h=5.2, k=0.015, progress=0.60, ore=True, aux_fan="FAN-AUX-02"),
        edge("E_L2_ST2", "L2 Stope B2 Hanging-Wall Crosscut", "N_L2_C", "N_L2_ST2", w=5.4, h=5.2, k=0.015, progress=0.25, ore=True, aux_fan="FAN-AUX-02"),

        # Level 3 (-104m) Deep Development & Stope
        edge("E_L3_ACC_W", "L3 Ramp Crosscut", "N_L3_ACC", "N_L3_W", w=5.2, h=5.0, k=0.013, progress=0.0),
        edge("E_L3_INT_W", "L3 Intake Crosscut", "N_INT_L3", "N_L3_W", w=5.0, h=5.0, k=0.012, progress=0.0),
        edge("E_L3_DRV_WC", "L3 Footwall Drive West", "N_L3_W", "N_L3_C", w=5.2, h=5.0, k=0.012, progress=0.0),
        edge("E_L3_DRV_CE", "L3 Footwall Drive East", "N_L3_C", "N_L3_E", w=5.2, h=5.0, k=0.012, progress=0.0),
        edge("E_L3_EXH", "L3 Exhaust Crosscut", "N_L3_E", "N_EXH_L3", w=5.0, h=5.0, k=0.012, progress=0.0),
        edge("E_L3_ST1", "L3 Stope C1 Deep Ore Crosscut", "N_L3_E", "N_L3_ST1", w=5.4, h=5.2, k=0.015, progress=0.0, ore=True, aux_fan="FAN-AUX-02"),
    ]

    return {"nodes": nodes, "edges": edges}


def write_outputs(out_dir: Path, drillholes: List[Dict], blocks: List[Dict], layout: Dict) -> Dict:
    out_dir.mkdir(parents=True, exist_ok=True)

    dh_path = out_dir / "drillholes.csv"
    if drillholes:
        with open(dh_path, "w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=list(drillholes[0].keys()))
            writer.writeheader()
            writer.writerows(drillholes)

    bm_csv_path = out_dir / "block_model.csv"
    if blocks:
        with open(bm_csv_path, "w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=list(blocks[0].keys()))
            writer.writeheader()
            writer.writerows(blocks)

    ore_blocks = [b for b in blocks if b["cu_eq_pct"] >= CUTOFF_CU_EQ_PCT]
    total_tonnes = sum(b["tonnage"] for b in blocks)
    ore_tonnes = sum(b["tonnage"] for b in ore_blocks)
    avg_cu = sum(b["tonnage"] * b["cu_pct"] for b in ore_blocks) / max(1.0, ore_tonnes)
    avg_au = sum(b["tonnage"] * b["au_gpt"] for b in ore_blocks) / max(1.0, ore_tonnes)

    summary = {
        "grid": {"nx": NX, "ny": NY, "nz": NZ, "block_size": BLOCK_SIZE, "origin": [ORIGIN_X, ORIGIN_Y, ORIGIN_Z]},
        "cutoff_cu_eq_pct": CUTOFF_CU_EQ_PCT,
        "total_blocks": len(blocks),
        "ore_blocks": len(ore_blocks),
        "total_tonnes": round(total_tonnes, 1),
        "ore_tonnes": round(ore_tonnes, 1),
        "avg_ore_cu_pct": round(avg_cu, 3),
        "avg_ore_au_gpt": round(avg_au, 3),
        "contained_cu_tonnes": round(ore_tonnes * avg_cu / 100.0, 2),
        "contained_au_oz": round(ore_tonnes * avg_au / 31.1035, 1),
    }

    bm_json_path = out_dir / "block_model.json"
    with open(bm_json_path, "w") as f:
        json.dump({"summary": summary, "blocks": blocks}, f)

    layout_path = out_dir / "mine_layout.json"
    with open(layout_path, "w") as f:
        json.dump(layout, f, indent=2)

    return summary


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    data_dir = root / "data"
    drillholes = generate_drillholes(seed=42)
    blocks = estimate_block_model(drillholes)
    layout = build_mine_layout()
    summary = write_outputs(data_dir, drillholes, blocks, layout)
    print("Generated geological model & mine layout:")
    print(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()

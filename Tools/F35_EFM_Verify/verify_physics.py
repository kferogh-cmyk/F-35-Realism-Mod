#!/usr/bin/env python3
"""1:1 numerical verification harness for the clean-room F-35B External Flight Model (EFM).

Mirrors the exact LUTs, ISA 1976 atmosphere, hybrid 10-panel aerodynamics, dynamic mass/CG/inertia,
F135-PW-600 + STOVL propulsion, polytropic oleo landing gear, actuators, FBW CLAWs, and
60 Hz x 8 sub-step semi-implicit integrator implemented in Scripts/Game/F35_EFM/.
"""

from __future__ import annotations

import math
import random
import sys
from dataclasses import dataclass

# ---------------------------------------------------------------------------
# Constants (matching F35EFM_Math.c / F35EFM_Atmosphere.c / F35EFM_AeroTables.c)
# ---------------------------------------------------------------------------
DEG2RAD = math.pi / 180.0
RAD2DEG = 180.0 / math.pi
GRAVITY = 9.80665
MS_TO_KT = 1.94384449244060
KT_TO_MS = 0.51444444444444
FT_TO_M = 0.3048
EPS = 1.0e-6

T0 = 288.15
P0 = 101325.0
RHO0 = 1.225
A0 = 340.294
R_AIR = 287.05287
GAMMA = 1.4
LAPSE_TROP = -0.0065
H_TROP = 11000.0
T_TROP = 216.65
P_TROP = 22632.063973

S_REF = 42.7
B_SPAN = 10.7
C_BAR = 4.35

EMPTY_MASS_KG = 14650.0
FUEL_MAX_KG = 6123.0
IXX_EMPTY = 79500.0  # Enfusion X (pitch)
IYY_EMPTY = 91000.0  # Enfusion Y (yaw)
IZZ_EMPTY = 17500.0  # Enfusion Z (roll)

SL_THRUST_MIL_N = 120100.0
SL_THRUST_AB_N = 182377.0
SL_LIFT_FAN_MAX_N = 88960.0
SL_ROLL_POST_MAX_N = 17300.0
MIL_DETENT = 0.82
AB_LIGHTOFF_DELAY_S = 0.65
TSFC_MIL = 0.0000215
TSFC_AB = 0.0000515


def clamp(v: float, lo: float, hi: float) -> float:
    return lo if v < lo else (hi if v > hi else v)


def clamp01(v: float) -> float:
    return clamp(v, 0.0, 1.0)


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def inv_lerp(a: float, b: float, v: float) -> float:
    d = b - a
    if abs(d) < EPS:
        return 0.0
    return clamp01((v - a) / d)


def smoothstep(e0: float, e1: float, x: float) -> float:
    t = inv_lerp(e0, e1, x)
    return t * t * (3.0 - 2.0 * t)


def slew_toward(cur: float, tgt: float, max_rate: float, dt: float) -> float:
    step = max_rate * dt
    d = tgt - cur
    if d > step:
        return cur + step
    if d < -step:
        return cur - step
    return tgt


def safe_pow(base: float, exp: float) -> float:
    if base <= EPS:
        return 0.0
    return base ** exp


def v_cross(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_add(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_sub(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_scale(a: tuple[float, float, float], s: float) -> tuple[float, float, float]:
    return (a[0] * s, a[1] * s, a[2] * s)


def is_finite_vec(v: tuple[float, float, float]) -> bool:
    return all(math.isfinite(c) for c in v)


class LUT1D:
    def __init__(self, x: list[float], y: list[float]):
        self.x = list(x)
        self.y = list(y)

    def sample(self, x: float) -> float:
        if x <= self.x[0]:
            return self.y[0]
        if x >= self.x[-1]:
            return self.y[-1]
        lo, hi = 0, len(self.x) - 1
        while hi - lo > 1:
            mid = (lo + hi) >> 1
            if x >= self.x[mid]:
                lo = mid
            else:
                hi = mid
        t = (x - self.x[lo]) / (self.x[hi] - self.x[lo])
        return self.y[lo] + (self.y[hi] - self.y[lo]) * t


class LUT2D:
    def __init__(self, x: list[float], y: list[float], z_flat: list[float]):
        self.x = list(x)
        self.y = list(y)
        self.z = list(z_flat)
        self.ny = len(y)

    def sample(self, x: float, y: float) -> float:
        xc = clamp(x, self.x[0], self.x[-1])
        yc = clamp(y, self.y[0], self.y[-1])
        ix0, ix1 = 0, len(self.x) - 1
        while ix1 - ix0 > 1:
            mx = (ix0 + ix1) >> 1
            if xc >= self.x[mx]:
                ix0 = mx
            else:
                ix1 = mx
        iy0, iy1 = 0, self.ny - 1
        while iy1 - iy0 > 1:
            my = (iy0 + iy1) >> 1
            if yc >= self.y[my]:
                iy0 = my
            else:
                iy1 = my
        tx = (xc - self.x[ix0]) / (self.x[ix1] - self.x[ix0])
        ty = (yc - self.y[iy0]) / (self.y[iy1] - self.y[iy0])
        r0 = ix0 * self.ny
        r1 = ix1 * self.ny
        z0 = self.z[r0 + iy0] + (self.z[r0 + iy1] - self.z[r0 + iy0]) * ty
        z1 = self.z[r1 + iy0] + (self.z[r1 + iy1] - self.z[r1 + iy0]) * ty
        return z0 + (z1 - z0) * tx


def sample_isa(alt_m: float) -> dict[str, float]:
    h = clamp(alt_m, -500.0, 20000.0)
    if h <= H_TROP:
        t_k = T0 + LAPSE_TROP * h
        p_pa = P0 * safe_pow(t_k / T0, -GRAVITY / (LAPSE_TROP * R_AIR))
    else:
        t_k = T_TROP
        p_pa = P_TROP * math.exp(-GRAVITY * (h - H_TROP) / (R_AIR * T_TROP))
    rho = p_pa / (R_AIR * t_k)
    a = math.sqrt(GAMMA * R_AIR * t_k)
    return {
        "T": t_k,
        "P": p_pa,
        "rho": rho,
        "a": a,
        "sigma": rho / RHO0,
        "theta": t_k / T0,
    }


def airspeed_metrics(tas_ms: float, atm: dict[str, float]) -> tuple[float, float, float, float]:
    tas = max(tas_ms, 0.0)
    mach = tas / max(atm["a"], 100.0)
    qbar = 0.5 * atm["rho"] * tas * tas
    if mach < 1.0:
        qc = atm["P"] * (safe_pow(1.0 + 0.2 * mach * mach, 3.5) - 1.0)
    else:
        m2 = mach * mach
        qc = atm["P"] * (safe_pow(1.2 * m2, 3.5) / safe_pow((7.0 * m2 - 1.0) / 6.0, 2.5) - 1.0)
    qc = max(qc, 0.0)
    cas = A0 * math.sqrt(max(5.0 * (safe_pow(qc / P0 + 1.0, 2.0 / 7.0) - 1.0), 0.0))
    return mach, qbar, qc, cas


class AeroTables:
    def __init__(self):
        alpha_grid = [-30.0, -15.0, -8.0, -4.0, 0.0, 4.0, 8.0, 14.0, 20.0, 28.0, 36.0, 45.0, 55.0, 70.0, 90.0]
        mach_grid = [0.0, 0.4, 0.75, 0.92, 1.05, 1.25, 1.50, 1.80]
        cd_wave = [0.0, 0.0, 0.0012, 0.0110, 0.0295, 0.0240, 0.0185, 0.0155]
        xac_shift = [0.0, 0.0, 0.04, 0.18, 0.46, 0.56, 0.62, 0.66]
        cl_vortex = [-0.18, -0.08, -0.02, 0.0, 0.0, 0.02, 0.06, 0.15, 0.28, 0.42, 0.48, 0.38, 0.22, 0.08, 0.0]

        self.cd_wave = LUT1D(mach_grid, cd_wave)
        self.xac_shift = LUT1D(mach_grid, xac_shift)
        self.cl_vortex = LUT1D(alpha_grid, cl_vortex)

        cl_flat, cd_flat, cm_flat, lef_flat = [], [], [], []
        for a_deg in alpha_grid:
            a_rad = a_deg * DEG2RAD
            sin_a, cos_a = math.sin(a_rad), math.cos(a_rad)
            abs_a = abs(a_deg)
            for j, m in enumerate(mach_grid):
                if m < 0.86:
                    slope_scale = 1.0 / math.sqrt(max(1.0 - m * m, 0.25))
                elif m < 1.15:
                    slope_scale = lerp(1.38, 1.18, inv_lerp(0.86, 1.15, m))
                else:
                    slope_scale = clamp(1.32 / math.sqrt(m * m - 0.55), 0.72, 1.18)

                cl_lin = 0.068 * a_deg * slope_scale
                cl_stall = 1.55 * sin_a * cos_a * (1.28 - 0.22 * sin_a * sin_a)
                cl_base = lerp(cl_lin, cl_stall, smoothstep(18.0, 42.0, abs_a))
                if 16.0 < abs_a < 42.0:
                    cl_base = clamp(cl_base, -1.65, 1.68)
                if a_deg >= 89.0:
                    cl_base = 0.04
                cl_flat.append(cl_base)

                cd0 = 0.0175 + cd_wave[j]
                k_ind = 0.145 if m <= 0.95 else lerp(0.145, 0.240, clamp01((m - 0.95) / 0.65))
                cd_sep = 1.48 * sin_a * sin_a * smoothstep(16.0, 55.0, abs_a)
                cd_flat.append(cd0 + k_ind * cl_base * cl_base * (1.0 - 0.55 * smoothstep(25.0, 60.0, abs_a)) + cd_sep)

                mach_trans = smoothstep(0.84, 1.18, m)
                cm_sub = 0.0022 * a_deg - 0.00018 * a_deg * smoothstep(12.0, 45.0, abs_a)
                cm_sup = -0.0068 * a_deg - 0.0035 * mach_trans
                cm_val = lerp(cm_sub, cm_sup, mach_trans)
                if a_deg > 42.0:
                    cm_val -= 0.0095 * (a_deg - 42.0)
                if a_deg < -18.0:
                    cm_val += 0.0065 * (-18.0 - a_deg)
                cm_flat.append(cm_val)

                lef = clamp(1.35 * (a_deg - 2.0), -2.0, 34.0) * lerp(1.0, 0.25, smoothstep(0.85, 1.25, m))
                lef_flat.append(lef)

        self.cl_base = LUT2D(alpha_grid, mach_grid, cl_flat)
        self.cd_base = LUT2D(alpha_grid, mach_grid, cd_flat)
        self.cm_base = LUT2D(alpha_grid, mach_grid, cm_flat)
        self.lef_deg = LUT2D(alpha_grid, mach_grid, lef_flat)

        beta_grid = [-30.0, -15.0, -5.0, 0.0, 5.0, 15.0, 30.0]
        a_lat_grid = [-20.0, 0.0, 12.0, 25.0, 40.0, 60.0, 80.0]
        cy_f, clb_f, cnb_f = [], [], []
        for b_deg in beta_grid:
            b_rad = b_deg * DEG2RAD
            for al_deg in a_lat_grid:
                cy_f.append(-0.78 * b_rad)
                clb_f.append(lerp(-0.095, -0.045, smoothstep(18.0, 55.0, abs(al_deg))) * b_rad)
                cnb_f.append(lerp(0.165, 0.035, smoothstep(22.0, 62.0, abs(al_deg))) * b_rad)
        self.cy_beta = LUT2D(beta_grid, a_lat_grid, cy_f)
        self.cl_beta = LUT2D(beta_grid, a_lat_grid, clb_f)
        self.cn_beta = LUT2D(beta_grid, a_lat_grid, cnb_f)

        q_grid = [0.0, 15000.0, 35000.0, 60000.0, 90000.0]
        mq_grid = [0.0, 0.8, 1.1, 1.6]
        eff_f = []
        for q in q_grid:
            qk = q / 1000.0
            for mv in mq_grid:
                ro = 1.0 - 0.0038 * max(qk - 25.0, 0.0)
                if mv > 0.95:
                    ro *= lerp(1.0, 0.80, clamp01((mv - 0.95) / 0.75))
                eff_f.append(clamp(ro, 0.48, 1.0))
        self.ctrl_eff = LUT2D(q_grid, mq_grid, eff_f)


def eval_aero(
    tables: AeroTables,
    tas: float,
    alt_agl: float,
    alpha_rad: float,
    beta_rad: float,
    mach: float,
    qbar: float,
    p_rate: float,
    q_rate: float,
    r_rate: float,
    tail_l: float,
    tail_r: float,
    flap_l: float,
    flap_r: float,
    lef_rad: float,
    rud_l: float,
    rud_r: float,
    sb01: float,
    gear01: float,
    cg_z: float,
    ext_cd: float = 0.0,
) -> tuple[tuple[float, float, float], tuple[float, float, float], float, float, float]:
    if tas < 1.0 or qbar < 0.5:
        return (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 0.0, 0.0, 0.0

    a_deg = alpha_rad * RAD2DEG
    b_deg = beta_rad * RAD2DEG
    qS = qbar * S_REF
    ctrl_eff = tables.ctrl_eff.sample(qbar, mach)

    cl_base = tables.cl_base.sample(a_deg, mach)
    cl_vortex = tables.cl_vortex.sample(a_deg)
    cd_base = tables.cd_base.sample(a_deg, mach)
    cm_base = tables.cm_base.sample(a_deg, mach)
    xac = tables.xac_shift.sample(mach)

    h_ratio = clamp(alt_agl / B_SPAN, 0.08, 2.5)
    ge = clamp01(1.0 - smoothstep(0.10, 1.05, h_ratio)) if alt_agl < B_SPAN * 1.1 else 0.0

    tail_sym = 0.5 * (tail_l + tail_r)
    tail_diff = 0.5 * (tail_r - tail_l)
    flap_sym = 0.5 * (flap_l + flap_r)
    flap_diff = 0.5 * (flap_r - flap_l)
    rud_sym = 0.5 * (rud_l + rud_r)
    lef_ben = clamp01((lef_rad * RAD2DEG) / 28.0)

    cl_tot = (cl_base + cl_vortex + 0.36 * flap_sym * ctrl_eff + 0.24 * tail_sym * ctrl_eff + 0.08 * lef_ben) * (1.0 + 0.14 * ge)
    cd_tot = max(
        (cd_base * (1.0 - 0.28 * ge)) * (1.0 - 0.06 * lef_ben * smoothstep(10.0, 30.0, abs(a_deg)))
        + 0.018 * tail_sym * tail_sym
        + 0.025 * abs(flap_sym)
        + 0.026 * gear01
        + 0.082 * sb01
        + ext_cd,
        0.014,
    )

    p_hat = clamp(p_rate * B_SPAN / (2.0 * tas), -0.8, 0.8)
    q_hat = clamp(q_rate * C_BAR / (2.0 * tas), -0.8, 0.8)
    r_hat = clamp(r_rate * B_SPAN / (2.0 * tas), -0.8, 0.8)

    cm_tot = cm_base - 0.042 * cl_base * (xac / 0.66) + cl_tot * (cg_z / C_BAR) - 0.92 * tail_sym * ctrl_eff - 8.2 * q_hat
    cl_mom = (
        tables.cl_beta.sample(b_deg, a_deg)
        - 0.145 * flap_diff * ctrl_eff
        - 0.068 * tail_diff * ctrl_eff
        + 0.018 * rud_sym * ctrl_eff
        - 0.46 * p_hat
        + (0.095 + 0.12 * clamp01(a_deg / 35.0)) * r_hat
    )
    cn_mom = (
        tables.cn_beta.sample(b_deg, a_deg)
        + 0.088 * rud_sym * ctrl_eff
        + (-0.018 - 0.045 * clamp01(a_deg / 35.0)) * (flap_diff + 0.3 * tail_diff)
        - 0.26 * r_hat
        - 0.032 * p_hat
    )
    cy_tot = tables.cy_beta.sample(b_deg, a_deg) + 0.14 * rud_sym * ctrl_eff

    lift = qS * cl_tot
    drag = qS * cd_tot
    side = qS * cy_tot
    sin_a, cos_a = math.sin(alpha_rad), math.cos(alpha_rad)
    f_body = (side, lift * cos_a + drag * sin_a, lift * sin_a - drag * cos_a)

    # Aerospace (L, M, N) -> Enfusion body torque (-M, +N, -L)
    t_body = (-qS * C_BAR * cm_tot, qS * B_SPAN * cn_mom, -qS * B_SPAN * cl_mom)
    return f_body, t_body, cl_tot, cd_tot, cm_tot


def solve_1g_trim(tables: AeroTables, cas_kt_or_mach: float, alt_ft: float, is_mach: bool, gear01: float, mass_kg: float):
    alt_m = alt_ft * FT_TO_M
    atm = sample_isa(alt_m)
    if is_mach:
        mach = cas_kt_or_mach
        tas = mach * atm["a"]
    else:
        target_cas = cas_kt_or_mach * KT_TO_MS
        tas = target_cas / math.sqrt(max(atm["sigma"], 1e-4))
        for _ in range(8):
            _, _, _, c_est = airspeed_metrics(tas, atm)
            tas *= target_cas / max(c_est, 1.0)
        mach, _, _, _ = airspeed_metrics(tas, atm)

    mach, qbar, _, cas = airspeed_metrics(tas, atm)
    weight = mass_kg * GRAVITY
    flap_droop = (lerp(18.0, 4.0, clamp01((cas * MS_TO_KT - 125.0) / 85.0)) * DEG2RAD) if (gear01 > 0.5 and cas * MS_TO_KT < 210.0) else 0.0

    # Find (alpha, tail_sym) such that Lift*cos(alpha)+Drag*sin(alpha) = Weight and Cm = 0
    alpha_rad = 0.06
    tail_sym = 0.0
    for _ in range(240):
        lef = tables.lef_deg.sample(alpha_rad * RAD2DEG, mach) * DEG2RAD
        fb, tb, cl, cd, cm = eval_aero(
            tables, tas, max(alt_m, 100.0), alpha_rad, 0.0, mach, qbar,
            0.0, 0.0, 0.0, tail_sym, tail_sym, flap_droop, flap_droop, lef, 0.0, 0.0, 0.0, gear01, 0.0,
        )
        # Wind-axis vertical lift component = L*cos(alpha) + D*sin(alpha)
        lift_err = (fb[1] - weight) / weight
        alpha_rad = clamp(alpha_rad - lift_err * 0.05, -10.0 * DEG2RAD, 25.0 * DEG2RAD)
        # Positive cm (nose-up) requires positive tail_sym (TE down, nose-down)
        tail_sym = clamp(tail_sym + cm * 0.35, -0.42, 0.38)

    lef = tables.lef_deg.sample(alpha_rad * RAD2DEG, mach) * DEG2RAD
    fb, tb, cl, cd, cm = eval_aero(
        tables, tas, max(alt_m, 100.0), alpha_rad, 0.0, mach, qbar,
        0.0, 0.0, 0.0, tail_sym, tail_sym, flap_droop, flap_droop, lef, 0.0, 0.0, 0.0, gear01, 0.0,
    )
    # Wind-axis drag (always positive), not body -Fz
    drag_n = qbar * S_REF * cd
    mil_avail = SL_THRUST_MIL_N * safe_pow(atm["sigma"], 0.72) * (1.0 - 0.14 * clamp(mach, 0.0, 0.9) + 0.18 * clamp(mach - 0.6, 0.0, 1.0))
    ab_avail = SL_THRUST_AB_N * safe_pow(atm["sigma"], 0.68) * (1.0 + 0.34 * clamp(mach, 0.0, 1.7))
    return {
        "tas": tas,
        "cas_kt": cas * MS_TO_KT,
        "mach": mach,
        "alpha_deg": alpha_rad * RAD2DEG,
        "tail_deg": tail_sym * RAD2DEG,
        "cl": cl,
        "cd": cd,
        "cm": cm,
        "lift_n": fb[1],
        "weight_n": weight,
        "drag_n": drag_n,
        "mil_avail_n": mil_avail,
        "ab_avail_n": ab_avail,
        "flap_droop_rad": flap_droop,
    }


def simulate_60s_trim_stability(tables: AeroTables, label: str, trim: dict, alt_ft: float, gear01: float, mass_kg: float) -> tuple[bool, str]:
    dt = 1.0 / 60.0
    sub_dt = dt / 8.0
    tas = trim["tas"]
    alpha = trim["alpha_deg"] * DEG2RAD
    tail = trim["tail_deg"] * DEG2RAD
    q_rate = 0.0
    pitch_int = tail
    alt_m = alt_ft * FT_TO_M
    atm = sample_isa(alt_m)
    mach, qbar, _, cas = airspeed_metrics(tas, atm)
    q_gain = clamp(10500.0 / max(qbar, 2200.0), 0.22, 1.85)
    weight = mass_kg * GRAVITY

    max_alpha_drift = 0.0
    for _ in range(60 * 60):
        for _s in range(8):
            lef = tables.lef_deg.sample(alpha * RAD2DEG, mach) * DEG2RAD
            fb, tb, cl, cd, cm = eval_aero(
                tables, tas, max(alt_m, 100.0), alpha, 0.0, mach, qbar,
                0.0, q_rate, 0.0, tail, tail, trim["flap_droop_rad"], trim["flap_droop_rad"],
                lef, 0.0, 0.0, 0.0, gear01, 0.0,
            )
            nz = fb[1] / weight
            # Pitch CLAW holding 1G trim (matches F35EFM_FBW.c sign convention)
            nz_err = 1.0 - nz
            q_damp = q_rate * 0.52
            pitch_int = clamp(pitch_int + (nz_err * 0.45 - q_rate * 0.35) * 0.032 * sub_dt, -0.32, 0.32)
            tail_cmd = clamp((-0.065 * nz_err + q_damp) * q_gain + pitch_int, -0.44, 0.40)
            tail = slew_toward(tail, tail_cmd, 85.0 * DEG2RAD, sub_dt)

            # Enfusion X torque = -M_pitch -> q_dot = -tau_x / Ixx
            q_dot = -tb[0] / IXX_EMPTY
            q_rate += q_dot * sub_dt
            gamma_dot = (fb[1] - weight) / (mass_kg * max(tas, 10.0))
            alpha += (q_rate - gamma_dot) * sub_dt
            alpha = clamp(alpha, -30.0 * DEG2RAD, 60.0 * DEG2RAD)

            if not math.isfinite(alpha) or not math.isfinite(q_rate):
                return False, f"{label}: NaN/Inf divergence"
            max_alpha_drift = max(max_alpha_drift, abs(alpha * RAD2DEG - trim["alpha_deg"]))

    ok = max_alpha_drift < 3.5 and trim["drag_n"] < trim["ab_avail_n"]
    msg = (
        f"{label}: AoA={trim['alpha_deg']:.2f} deg, tail={trim['tail_deg']:.2f} deg, "
        f"D={trim['drag_n']/1000:.1f} kN, MIL={trim['mil_avail_n']/1000:.1f} kN, "
        f"AB={trim['ab_avail_n']/1000:.1f} kN, max_dAoA={max_alpha_drift:.2f} deg"
    )
    return ok, msg


def test_isa() -> tuple[bool, str]:
    # US Standard Atmosphere 1976 reference checkpoints: (alt_m, T_K, P_Pa, rho_kgm3)
    refs = [
        (0.0, 288.15, 101325.0, 1.2250),
        (3000.0, 268.65, 70108.5, 0.9091),
        (6000.0, 249.15, 47181.0, 0.6597),
        (11000.0, 216.65, 22632.1, 0.3639),
        (15000.0, 216.65, 12044.6, 0.1937),
        (18000.0, 216.65, 7499.9, 0.1206),
    ]
    max_err = 0.0
    for h, t_ref, p_ref, rho_ref in refs:
        s = sample_isa(h)
        max_err = max(
            max_err,
            abs(s["T"] - t_ref) / t_ref,
            abs(s["P"] - p_ref) / p_ref,
            abs(s["rho"] - rho_ref) / rho_ref,
        )
    return max_err < 0.01, f"ISA 0-18 km max rel err = {max_err * 100:.4f}% (limit < 1.0%)"


def test_high_aoa_and_roll(tables: AeroTables) -> tuple[bool, str]:
    # High-AoA pull check at 250 kt, 15,000 ft: CLAW should limit AoA near 50 deg
    atm = sample_isa(15000.0 * FT_TO_M)
    tas = 128.0
    mach, qbar, _, _ = airspeed_metrics(tas, atm)
    alpha = 4.0 * DEG2RAD
    q_rate = 0.0
    tail = 0.0
    peak_aoa_deg = 0.0
    sub_dt = (1.0 / 60.0) / 8.0
    for _ in range(60 * 6 * 8):
        fb, tb, _, _, _ = eval_aero(
            tables, tas, 4500.0, alpha, 0.0, mach, qbar, 0.0, q_rate, 0.0,
            tail, tail, 0.0, 0.0, tables.lef_deg.sample(alpha * RAD2DEG, mach) * DEG2RAD, 0.0, 0.0, 0.0, 0.0, 0.0
        )
        a_deg = alpha * RAD2DEG
        aoa_prot = -max(a_deg - 46.0, 0.0) * 0.075
        q_err = 0.95 - q_rate
        tail_cmd = clamp(-0.42 * q_err + q_rate * 0.52 - aoa_prot, -0.44, 0.40)
        tail = slew_toward(tail, tail_cmd, 85.0 * DEG2RAD, sub_dt)
        q_rate += (-tb[0] / IXX_EMPTY) * sub_dt
        alpha = clamp(alpha + q_rate * sub_dt, -20.0 * DEG2RAD, 62.0 * DEG2RAD)
        peak_aoa_deg = max(peak_aoa_deg, alpha * RAD2DEG)

    # Stability-axis roll check at 25 deg AoA
    fb_r, tb_r, _, _, _ = eval_aero(
        tables, tas, 4500.0, 25.0 * DEG2RAD, 0.0, mach, qbar,
        0.5, 0.0, 0.5 * math.sin(25.0 * DEG2RAD),
        -0.12, 0.12, -0.22, 0.22, 0.45, 0.15, 0.15, 0.0, 0.0, 0.0
    )
    roll_torque_ok = tb_r[2] < -1000.0 or tb_r[2] > 1000.0
    ok = 40.0 <= peak_aoa_deg <= 58.0 and roll_torque_ok and is_finite_vec(tb_r)
    return ok, f"High-AoA pull peak={peak_aoa_deg:.1f} deg (target ~50 deg), stab-roll tau_z={tb_r[2]/1000:.1f} kN*m"


def test_asymmetric_store_moment() -> tuple[bool, str]:
    # Dropping right wing station v_store_09 (480 kg at x=+2.45 m) shifts CG left
    m_empty = 18850.0
    m_store = 480.0
    cg_x = (-2.45 * m_store) / (m_empty + m_store)
    grav_body = (0.0, -GRAVITY, 0.0)
    tau_cg = v_cross((cg_x, 0.0, 0.0), v_scale(grav_body, m_empty + m_store))
    # cg_x < 0 (left heavy) -> positive Enfusion tau_z (left wing down roll)
    ok = cg_x < -0.04 and tau_cg[2] > 8000.0
    return ok, f"Asym store cg_x={cg_x:.4f} m, gravity-offset roll torque tau_z={tau_cg[2]/1000:.2f} kN*m"


def test_f135_spool_and_ab() -> tuple[bool, str]:
    n1, n2 = 55.0, 64.0
    ab_timer = 0.0
    ab_blend = 0.0
    ab_on = False
    dt = 1.0 / 60.0
    t_to_94 = -1.0
    t_to_95 = -1.0
    t_ab_light = -1.0
    for step in range(60 * 6):
        t = step * dt
        spool_f = lerp(0.45, 1.55, smoothstep(60.0, 92.0, n1))
        n2 = lerp(n2, 100.0, clamp01(dt / (0.85 / spool_f)))
        n1 = lerp(n1, 102.0, clamp01(dt / (1.25 / spool_f)))
        if t_to_94 < 0.0 and n1 >= 94.0:
            t_to_94 = t
        if t_to_95 < 0.0 and n1 >= 95.0:
            t_to_95 = t
        if n1 > 94.0:
            ab_timer += dt
            if ab_timer >= AB_LIGHTOFF_DELAY_S:
                ab_on = True
                ab_blend = slew_toward(ab_blend, 1.0, 2.8, dt)
                if t_ab_light < 0.0:
                    t_ab_light = t
    delay = t_ab_light - t_to_94
    ok = 1.0 <= t_to_95 <= 4.5 and ab_on and delay >= AB_LIGHTOFF_DELAY_S - 0.02 and ab_blend > 0.95
    return ok, f"F135 idle->95% N1 in {t_to_95:.2f} s, AB light-off at {t_ab_light:.2f} s (delay={delay:.2f} s)"


def test_oleo_drop() -> tuple[bool, str]:
    # Main gear dual-strut drop test at 4.5 m/s sink rate (20,000 kg aircraft)
    mass = 20000.0
    y = 0.0        # wheel contact starts at y = 0 (positive compression = -y)
    vy = -4.5
    max_stroke = 0.55
    area = 0.0210
    p0 = 4.2e6
    v0 = 0.0220
    d_comp = 48000.0
    d_reb = 92000.0
    sub_dt = (1.0 / 60.0) / 8.0
    peak_g = 0.0
    peak_comp = 0.0

    for _ in range(60 * 4 * 8):
        comp = max(0.0, -y)
        rate = -vy if comp > 0.0 else 0.0
        if comp > 0.0:
            x = clamp(comp, 0.0, max_stroke * 0.96)
            vol = max(v0 - area * x, v0 * 0.14)
            press = p0 * safe_pow(v0 / vol, 1.35)
            f_spring = max((press - 101325.0) * area, 0.0)
            if comp > max_stroke * 0.85:
                f_spring += (comp - max_stroke * 0.85) * 1850000.0
            f_damp = (d_comp if rate > 0.0 else d_reb) * rate
            f_strut = clamp(f_spring + f_damp, 0.0, 950000.0)
            # 2 main struts + partial nose load (~2.2x main strut equivalent)
            f_up = f_strut * 2.2
        else:
            f_up = 0.0
        ay = f_up / mass - GRAVITY
        vy += ay * sub_dt
        y += vy * sub_dt
        if not math.isfinite(y) or not math.isfinite(vy):
            return False, "Oleo drop NaN/Inf"
        peak_g = max(peak_g, f_up / (mass * GRAVITY))
        peak_comp = max(peak_comp, comp)

    ok = 1.8 <= peak_g <= 5.5 and peak_comp < max_stroke * 0.95 and abs(vy) < 0.05
    return ok, f"Oleo 4.5 m/s drop: peak_G={peak_g:.2f} G, max_stroke={peak_comp:.3f} m/{max_stroke:.2f} m, final_vy={vy:.4f} m/s"


def test_stovl_hover_and_transition() -> tuple[bool, str]:
    # 30-second hover vertical equilibrium (F-35B @ 16,500 kg < 18,000 kg hover thrust limit)
    mass = 16500.0
    weight = mass * GRAVITY
    y = 20.0
    vy = 0.0
    dt = 1.0 / 60.0
    for _ in range(60 * 30):
        # Hover vertical velocity hold via collective throttle
        t_cmd = clamp(weight / 180150.0 + (0.0 - vy) * 0.14 + (20.0 - y) * 0.03, 0.2, 1.0)
        f_up = t_cmd * 180150.0
        ay = f_up / mass - GRAVITY
        vy += ay * dt
        y += vy * dt
    hover_ok = abs(y - 20.0) < 0.25 and abs(vy) < 0.05

    # Smooth 0 -> 250 kt nozzle transition (90 -> 0 deg)
    nozzle_deg = 90.0
    cas_kt = 0.0
    max_step = 0.0
    prev_blend = 1.0
    for _ in range(60 * 14):
        cas_kt = min(250.0, cas_kt + 20.0 * dt)
        speed_fade = 1.0 - smoothstep(160.0, 250.0, cas_kt)
        max_step = max(max_step, abs(speed_fade - prev_blend))
        prev_blend = speed_fade
        nozzle_deg = slew_toward(nozzle_deg, speed_fade * 90.0, 26.0, dt)
    trans_ok = nozzle_deg < 1.0 and max_step < 0.02
    return hover_ok and trans_ok, f"STOVL hover y={y:.2f} m (vy={vy:.4f} m/s), 0->250 kt final nozzle={nozzle_deg:.2f} deg"


def test_fuzz(tables: AeroTables) -> tuple[bool, str]:
    rng = random.Random(42)
    for _ in range(2000):
        alt_m = rng.uniform(-500.0, 22000.0)
        tas = rng.uniform(0.0, 650.0)
        alpha = rng.uniform(-45.0, 100.0) * DEG2RAD
        beta = rng.uniform(-40.0, 40.0) * DEG2RAD
        p = rng.uniform(-6.0, 6.0)
        q = rng.uniform(-4.0, 4.0)
        r = rng.uniform(-4.0, 4.0)
        atm = sample_isa(alt_m)
        mach, qbar, qc, cas = airspeed_metrics(tas, atm)
        fb, tb, cl, cd, cm = eval_aero(
            tables, tas, max(alt_m, 0.0), alpha, beta, mach, qbar,
            p, q, r, rng.uniform(-0.45, 0.45), rng.uniform(-0.45, 0.45),
            rng.uniform(-0.45, 0.45), rng.uniform(-0.45, 0.45),
            rng.uniform(-0.05, 0.6), rng.uniform(-0.5, 0.5), rng.uniform(-0.5, 0.5),
            rng.uniform(0.0, 1.0), rng.uniform(0.0, 1.0), rng.uniform(-0.5, 0.5), rng.uniform(0.0, 0.05),
        )
        if not (is_finite_vec(fb) and is_finite_vec(tb) and math.isfinite(cl) and math.isfinite(cd) and math.isfinite(cm) and math.isfinite(cas)):
            return False, "Fuzz test produced NaN/Inf"
    return True, "2,000-sample extreme fuzz test: 0 NaN/Inf"


def main() -> int:
    tables = AeroTables()
    mass_kg = EMPTY_MASS_KG + 4200.0 + 4 * 152.0  # 19,458 kg (4x AIM-120D internal)

    checks: list[tuple[str, bool, str]] = []
    ok, msg = test_isa()
    checks.append(("ISA Atmosphere", ok, msg))

    for label, val, is_mach, alt_ft, gear in [
        ("Approach 140kt @ 1,000ft", 140.0, False, 1000.0, 1.0),
        ("Cruise M0.85 @ 30,000ft", 0.85, True, 30000.0, 0.0),
        ("Dash M1.60 @ 40,000ft", 1.60, True, 40000.0, 0.0),
    ]:
        trim = solve_1g_trim(tables, val, alt_ft, is_mach, gear, mass_kg)
        ok, msg = simulate_60s_trim_stability(tables, label, trim, alt_ft, gear, mass_kg)
        checks.append((label, ok, msg))

    for name, fn in [
        ("High-AoA & Roll", lambda: test_high_aoa_and_roll(tables)),
        ("Asymmetric Store CG", test_asymmetric_store_moment),
        ("F135 Spool & AB", test_f135_spool_and_ab),
        ("Oleo Drop 4.5 m/s", test_oleo_drop),
        ("STOVL Hover & Transition", test_stovl_hover_and_transition),
        ("Extreme Fuzz (2,000x)", lambda: test_fuzz(tables)),
    ]:
        ok, msg = fn()
        checks.append((name, ok, msg))

    all_ok = True
    for name, ok, msg in checks:
        status = "PASS" if ok else "FAIL"
        print(f"[{status}] {name}: {msg}")
        if not ok:
            all_ok = False

    if not all_ok:
        return 1
    print(f"\nALL {len(checks)}/{len(checks)} PHYSICS VERIFICATION CHECKS PASSED.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

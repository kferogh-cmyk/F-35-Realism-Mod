#!/usr/bin/env python3
"""1:1 numerical envelope validation harness for the upgraded 480 Hz coupled 6-DOF F-35B EFM.

Mirrors F-35 Realism Mod/Scripts/Game/F35_EFM/ line-for-line:
- ISA 1976 atmosphere + compressible airdata (Mach/qbar/qc/CAS/EAS)
- Flat-array LUT aerodynamic tables + 10-panel solver + wing-to-tail downwash transport lag
- Per-station external store drag & interference forces at physical pylon offsets
- Dynamic mass, 3D CG, full 3x3 inertia tensor (Ixx, Iyy, Izz, Ixy, Ixz, Iyz) + exact inverse
- Euler gyroscopic cross-terms -omega x (I * omega) + F135 rotor precession -omega x H_rotor
- F135-PW-600 + balanced STOVL propulsion (Lift Fan, 3BSM, roll posts, louver vanes)
- Once-per-frame cached ground-plane landing gear with 480 Hz shadow-kinematic projection
- Gain-scheduled inner-loop FBW CLAWs with anti-windup and control allocation
- Instantaneous force-based filtered load factor (nx, ny, nz)
- 60 Hz x 8 shadow-kinematic semi-implicit Euler integration
"""

from __future__ import annotations

import math
import random
import sys
from dataclasses import dataclass

# ---------------------------------------------------------------------------
# Constants (matching F35EFM_*.c)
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
L_TAIL = 4.10

EMPTY_MASS_KG = 14700.0
FUEL_MAX_KG = 6123.0
IXX_EMPTY = 79500.0
IYY_EMPTY = 91000.0
IZZ_EMPTY = 17500.0
IYZ_EMPTY = -3200.0

SL_THRUST_MIL_N = 120100.0
SL_THRUST_AB_N = 182377.0
SL_STOVL_TOTAL_N = 185000.0
SL_LIFT_FAN_MAX_N = 98000.0
SL_ROLL_POST_MAX_N = 17300.0
MIL_DETENT = 0.82
AB_LIGHTOFF_DELAY_S = 0.65
TSFC_MIL = 0.0000215
TSFC_AB = 0.0000515

NOZZLE_Z = -3.75
LIFT_FAN_Z = 3.35
ROLL_POST_X = 3.80
ROLL_POST_Z = -0.10
ROTOR_H_CORE_MAX = 3600.0
ROTOR_H_FAN_MAX = 450.0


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


def v_dot(a, b) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_scale(a, s: float):
    return (a[0] * s, a[1] * s, a[2] * s)


def v_len(v) -> float:
    return math.sqrt(v_dot(v, v))


def v_norm(v, fallback):
    lsq = v_dot(v, v)
    if lsq < EPS * EPS:
        return fallback
    inv = 1.0 / math.sqrt(lsq)
    return (v[0] * inv, v[1] * inv, v[2] * inv)


def is_finite_vec(v) -> bool:
    return all(math.isfinite(c) for c in v)


def to_local(wdir, mat):
    return (v_dot(wdir, mat[0]), v_dot(wdir, mat[1]), v_dot(wdir, mat[2]))


def to_world(ldir, mat):
    return (
        mat[0][0] * ldir[0] + mat[1][0] * ldir[1] + mat[2][0] * ldir[2],
        mat[0][1] * ldir[0] + mat[1][1] * ldir[1] + mat[2][1] * ldir[2],
        mat[0][2] * ldir[0] + mat[1][2] * ldir[1] + mat[2][2] * ldir[2],
    )


def pt_to_world(lpt, mat):
    return v_add(mat[3], to_world(lpt, mat))


def integrate_basis(mat, omega_world, dt: float):
    w_mag = v_len(omega_world)
    angle = w_mag * dt
    if angle <= 1.0e-7:
        return
    k = v_scale(omega_world, 1.0 / w_mag)
    c = math.cos(angle)
    s = math.sin(angle)
    omc = 1.0 - c
    for i in range(3):
        v = mat[i]
        kv = v_dot(k, v)
        mat[i] = v_add(v_add(v_scale(v, c), v_scale(v_cross(k, v), s)), v_scale(k, kv * omc))
    mat[2] = v_norm(mat[2], (0.0, 0.0, 1.0))
    mat[0] = v_norm(v_cross(mat[1], mat[2]), (1.0, 0.0, 0.0))
    mat[1] = v_cross(mat[2], mat[0])


def mat_from_euler(pitch_rad: float, roll_rad: float = 0.0, yaw_rad: float = 0.0, pos=(0.0, 0.0, 0.0)):
    # Build orthonormal Enfusion basis (+X right, +Y up, +Z fwd)
    cp, sp = math.cos(pitch_rad), math.sin(pitch_rad)
    cy, sy = math.cos(yaw_rad), math.sin(yaw_rad)
    fwd = (sy * cp, sp, cy * cp)
    world_up = (0.0, 1.0, 0.0)
    right0 = v_norm(v_cross(world_up, fwd), (1.0, 0.0, 0.0))
    up0 = v_cross(fwd, right0)
    cr, sr = math.cos(roll_rad), math.sin(roll_rad)
    right = v_add(v_scale(right0, cr), v_scale(up0, -sr))
    up = v_add(v_scale(up0, cr), v_scale(right0, sr))
    return [right, up, fwd, pos]


def attitude_from_mat(mat):
    fwd = mat[2]
    right = mat[0]
    horiz = math.sqrt(fwd[0] * fwd[0] + fwd[2] * fwd[2])
    pitch = math.atan2(fwd[1], max(horiz, 1.0e-4))
    heading = math.atan2(fwd[0], fwd[2])
    roll = math.atan2(-right[1], mat[1][1])
    return roll, pitch, heading


def compute_alpha_beta(v_rel_body):
    vx, vy, vz = v_rel_body
    spd = math.sqrt(vx * vx + vy * vy + vz * vz)
    if spd < 0.25:
        return 0.0, 0.0, spd
    alpha = math.atan2(-vy, vz)
    beta = math.atan2(vx, math.sqrt(vy * vy + vz * vz))
    return alpha, beta, spd


def enf_omega_to_aero(w):
    return (-w[2], -w[0], w[1])


def aero_moments_to_enf(L: float, M: float, N: float):
    return (-M, N, -L)


# ---------------------------------------------------------------------------
# Lookup tables & ISA
# ---------------------------------------------------------------------------
class LUT1D:
    def __init__(self, x, y):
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
    def __init__(self, x, y, z_flat):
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


def sample_isa(alt_m: float):
    h = clamp(alt_m, -500.0, 20000.0)
    if h <= H_TROP:
        t_k = T0 + LAPSE_TROP * h
        p_pa = P0 * safe_pow(t_k / T0, -GRAVITY / (LAPSE_TROP * R_AIR))
    else:
        t_k = T_TROP
        p_pa = P_TROP * math.exp(-GRAVITY * (h - H_TROP) / (R_AIR * T_TROP))
    rho = p_pa / (R_AIR * t_k)
    a = math.sqrt(GAMMA * R_AIR * t_k)
    return {"T": t_k, "P": p_pa, "rho": rho, "a": a, "sigma": rho / RHO0, "theta": t_k / T0}


def airspeed_metrics(tas_ms: float, atm):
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


# ---------------------------------------------------------------------------
# Subsystems mirroring F35EFM_*.c
# ---------------------------------------------------------------------------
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


@dataclass
class FuelTank:
    cap: float
    fuel: float
    pos: tuple[float, float, float]
    prio: int


@dataclass
class StoreStation:
    idx: int
    mass: float
    pos: tuple[float, float, float]
    ext_cd: float
    in_bay: bool
    attached: bool


class MassBalance:
    def __init__(self, fuel_kg: float = 4200.0):
        self.tanks = [
            FuelTank(1450.0, 1080.0, (0.0, 0.20, 1.35), 1),
            FuelTank(1323.0, 990.0, (0.0, 0.25, -1.65), 1),
            FuelTank(1650.0, 1250.0, (0.0, 0.15, -0.15), 2),
            FuelTank(850.0, 640.0, (-2.35, 0.08, -0.45), 0),
            FuelTank(850.0, 640.0, (2.35, 0.08, -0.45), 0),
        ]
        self.stores = [
            StoreStation(0, 85.0, (-4.95, 0.02, -0.95), 0.0022, False, False),
            StoreStation(1, 240.0, (-3.60, -0.35, -0.65), 0.0042, False, False),
            StoreStation(2, 480.0, (-2.45, -0.42, -0.45), 0.0068, False, False),
            StoreStation(3, 152.0, (-0.78, -0.45, 0.25), 0.0, True, True),
            StoreStation(4, 152.0, (-0.42, -0.45, 0.25), 0.0, True, True),
            StoreStation(5, 290.0, (0.00, -0.68, -0.15), 0.0055, False, False),
            StoreStation(6, 152.0, (0.42, -0.45, 0.25), 0.0, True, True),
            StoreStation(7, 152.0, (0.78, -0.45, 0.25), 0.0, True, True),
            StoreStation(8, 480.0, (2.45, -0.42, -0.45), 0.0068, False, False),
            StoreStation(9, 240.0, (3.60, -0.35, -0.65), 0.0042, False, False),
            StoreStation(10, 85.0, (4.95, 0.02, -0.95), 0.0022, False, False),
        ]
        self.set_fuel(fuel_kg)

    def set_fuel(self, fuel_kg: float):
        frac = clamp(fuel_kg, 0.0, FUEL_MAX_KG) / FUEL_MAX_KG
        for t in self.tanks:
            t.fuel = t.cap * frac
        self.recompute(0.0)

    def burn(self, flow: float, dt: float):
        to_burn = flow * dt
        if to_burn <= 0.0:
            return
        for prio in (0, 1, 2):
            if to_burn <= 0.0:
                break
            avail = sum(t.fuel for t in self.tanks if t.prio == prio and t.fuel > 0.0)
            if avail <= 0.0:
                continue
            burn_now = min(to_burn, avail)
            ratio = burn_now / avail
            for t in self.tanks:
                if t.prio == prio and t.fuel > 0.0:
                    t.fuel = max(0.0, t.fuel * (1.0 - ratio))
            to_burn -= burn_now

    def recompute(self, gear01: float):
        m = EMPTY_MASS_KG
        mr = (0.0, 0.0, 0.0)
        fuel = 0.0
        cd_sum = 0.0
        for t in self.tanks:
            m += t.fuel
            fuel += t.fuel
            mr = v_add(mr, v_scale(t.pos, t.fuel))
        for s in self.stores:
            if not s.attached:
                continue
            m += s.mass
            mr = v_add(mr, v_scale(s.pos, s.mass))
            if not s.in_bay:
                cd_sum += s.ext_cd
        mr = v_add(mr, (0.0, -0.05 * gear01 * 480.0, 0.02 * gear01 * 480.0))
        self.mass = m
        self.fuel = fuel
        self.ext_cd = cd_sum
        self.cg = v_scale(mr, 1.0 / max(m, 1.0))

        ixx, iyy, izz = IXX_EMPTY, IYY_EMPTY, IZZ_EMPTY
        ixy, ixz, iyz = 0.0, 0.0, IYZ_EMPTY
        for t in self.tanks:
            d = v_sub(t.pos, self.cg)
            ixx += t.fuel * (d[1] ** 2 + d[2] ** 2)
            iyy += t.fuel * (d[0] ** 2 + d[2] ** 2)
            izz += t.fuel * (d[0] ** 2 + d[1] ** 2)
            ixy += t.fuel * d[0] * d[1]
            ixz += t.fuel * d[0] * d[2]
            iyz += t.fuel * d[1] * d[2]
        for s in self.stores:
            if not s.attached:
                continue
            d = v_sub(s.pos, self.cg)
            ixx += s.mass * (d[1] ** 2 + d[2] ** 2)
            iyy += s.mass * (d[0] ** 2 + d[2] ** 2)
            izz += s.mass * (d[0] ** 2 + d[1] ** 2)
            ixy += s.mass * d[0] * d[1]
            ixz += s.mass * d[0] * d[2]
            iyz += s.mass * d[1] * d[2]

        self.ixx, self.iyy, self.izz = ixx, iyy, izz
        self.ixy, self.ixz, self.iyz = ixy, ixz, iyz

        a00, a11, a22 = ixx, iyy, izz
        a01, a02, a12 = -ixy, -ixz, -iyz
        c00 = a11 * a22 - a12 * a12
        c01 = a02 * a12 - a01 * a22
        c02 = a01 * a12 - a02 * a11
        c11 = a00 * a22 - a02 * a02
        c12 = a01 * a02 - a00 * a12
        c22 = a00 * a11 - a01 * a01
        det = a00 * c00 + a01 * c01 + a02 * c02
        if det > 1.0e6:
            id_ = 1.0 / det
            self.inv = (c00 * id_, c01 * id_, c02 * id_, c11 * id_, c12 * id_, c22 * id_)
        else:
            self.inv = (1.0 / a00, 0.0, 0.0, 1.0 / a11, 0.0, 1.0 / a22)

    def mul_inertia(self, w):
        a01, a02, a12 = -self.ixy, -self.ixz, -self.iyz
        return (
            self.ixx * w[0] + a01 * w[1] + a02 * w[2],
            a01 * w[0] + self.iyy * w[1] + a12 * w[2],
            a02 * w[0] + a12 * w[1] + self.izz * w[2],
        )

    def solve_inv(self, tau):
        i00, i01, i02, i11, i12, i22 = self.inv
        return (
            i00 * tau[0] + i01 * tau[1] + i02 * tau[2],
            i01 * tau[0] + i11 * tau[1] + i12 * tau[2],
            i02 * tau[0] + i12 * tau[1] + i22 * tau[2],
        )


@dataclass
class Panel:
    pid: int
    pos: tuple[float, float, float]
    area_frac: float
    lift_scale: float
    stall_deg: float
    is_vert: bool


class AeroModel:
    def __init__(self, tables: AeroTables):
        self.tables = tables
        self.panels = [
            Panel(0, (-2.05, 0.05, -0.35), 0.22, 1.00, 22.0, False),
            Panel(1, (2.05, 0.05, -0.35), 0.22, 1.00, 22.0, False),
            Panel(2, (-4.25, 0.08, -0.85), 0.14, 1.05, 19.5, False),
            Panel(3, (4.25, 0.08, -0.85), 0.14, 1.05, 19.5, False),
            Panel(4, (-1.75, 0.10, -4.55), 0.09, 1.00, 28.0, False),
            Panel(5, (1.75, 0.10, -4.55), 0.09, 1.00, 28.0, False),
            Panel(6, (-1.85, 1.45, -4.35), 0.085, 1.00, 26.0, True),
            Panel(7, (1.85, 1.45, -4.35), 0.085, 1.00, 26.0, True),
            Panel(8, (0.0, 0.15, 2.15), 0.07, 1.15, 36.0, False),
            Panel(9, (0.0, 0.0, 0.25), 0.12, 0.35, 45.0, False),
        ]
        self.alpha_wing_lag = 0.0
        self.dw_init = False

    def reset(self):
        self.alpha_wing_lag = 0.0
        self.dw_init = False

    def evaluate(self, v_rel_body, omega_body, alt_agl, alpha, beta, a_dot, tas, mach, qbar, act, mass: MassBalance, gear01: float, dt: float, cas_kt: float = 0.0):
        if tas < 1.0 or qbar < 0.5:
            self.alpha_wing_lag = alpha
            self.dw_init = True
            return (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 0.0, 0.0, 0.0

        a_deg = alpha * RAD2DEG
        b_deg = beta * RAD2DEG
        qS = qbar * S_REF

        tau_dw = L_TAIL / max(tas, 15.0)
        if not self.dw_init:
            self.alpha_wing_lag = alpha
            self.dw_init = True
        else:
            dw_a = clamp01(dt / (tau_dw + dt))
            self.alpha_wing_lag += (alpha - self.alpha_wing_lag) * dw_a
        d_eps_da = 0.38 * (1.0 - 0.55 * smoothstep(28.0, 55.0, abs(a_deg)))
        delta_a_dw = d_eps_da * (alpha - self.alpha_wing_lag)

        ctrl_eff = self.tables.ctrl_eff.sample(qbar, mach)
        cl_base = self.tables.cl_base.sample(a_deg, mach)
        cl_vortex = self.tables.cl_vortex.sample(a_deg)
        cd_base = self.tables.cd_base.sample(a_deg, mach)
        cm_base = self.tables.cm_base.sample(a_deg, mach)
        xac = self.tables.xac_shift.sample(mach)

        ge = clamp01(1.0 - smoothstep(0.10, 1.05, clamp(alt_agl / B_SPAN, 0.08, 2.5))) if alt_agl < B_SPAN * 1.1 else 0.0

        tail_sym = 0.5 * (act["tail_l"] + act["tail_r"])
        tail_diff = 0.5 * (act["tail_r"] - act["tail_l"])
        flap_sym = 0.5 * (act["flap_l"] + act["flap_r"])
        flap_diff = 0.5 * (act["flap_r"] - act["flap_l"])
        rud_sym = 0.5 * (act["rud_l"] + act["rud_r"])
        lef_ben = clamp01((act["lef"] * RAD2DEG) / 28.0)

        cl_tot = (cl_base + cl_vortex + 0.36 * flap_sym * ctrl_eff + 0.24 * tail_sym * ctrl_eff + 0.08 * lef_ben) * (1.0 + 0.14 * ge)
        cd_tot = max(
            (cd_base * (1.0 - 0.28 * ge)) * (1.0 - 0.06 * lef_ben * smoothstep(10.0, 30.0, abs(a_deg)))
            + 0.018 * tail_sym * tail_sym + 0.025 * abs(flap_sym)
            + 0.026 * gear01 + 0.082 * act["sb"] + 0.042 * act.get("fan_door", 0.0),
            0.014,
        )

        p_r, q_r, r_r = enf_omega_to_aero(omega_body)
        p_hat = clamp(p_r * B_SPAN / (2.0 * tas), -0.8, 0.8)
        q_hat = clamp(q_r * C_BAR / (2.0 * tas), -0.8, 0.8)
        r_hat = clamp(r_r * B_SPAN / (2.0 * tas), -0.8, 0.8)
        ad_hat = clamp(a_dot * C_BAR / (2.0 * tas), -0.5, 0.5)

        xflow_ae = smoothstep(20.0, 60.0, cas_kt) * (1.0 - smoothstep(110.0, 175.0, cas_kt))
        sin_noz_ae = clamp01(math.sin(clamp(act.get("nozzle_deg", 0.0), 0.0, 95.0) * DEG2RAD))
        cm_tot = cm_base - 0.042 * cl_base * (xac / 0.66) - 0.92 * tail_sym * ctrl_eff + (0.025 + 0.022 * sin_noz_ae * xflow_ae) * act.get("fan_door", 0.0) - 8.2 * q_hat - 1.65 * delta_a_dw - 0.6 * ad_hat
        cl_mom = (
            self.tables.cl_beta.sample(b_deg, a_deg)
            - 0.145 * flap_diff * ctrl_eff
            - 0.068 * tail_diff * ctrl_eff
            + 0.018 * rud_sym * ctrl_eff
            - 0.46 * p_hat
            + (0.095 + 0.12 * clamp01(a_deg / 35.0)) * r_hat
        )
        cn_mom = (
            self.tables.cn_beta.sample(b_deg, a_deg)
            + 0.088 * rud_sym * ctrl_eff
            + (-0.018 - 0.045 * clamp01(a_deg / 35.0)) * (flap_diff + 0.3 * tail_diff)
            - 0.26 * r_hat
            - 0.032 * p_hat
        )
        cy_tot = self.tables.cy_beta.sample(b_deg, a_deg) + 0.14 * rud_sym * ctrl_eff

        sin_a, cos_a = math.sin(alpha), math.cos(alpha)
        rho_o2 = qbar / (tas * tas)

        # Panel differential + tail downwash lag
        tp_x = tp_y = tp_z = 0.0
        for p in self.panels:
            if p.is_vert or p.pid in (8, 9):
                continue
            r_rel = v_sub(p.pos, mass.cg)
            v_loc = v_add(v_rel_body, v_cross(omega_body, r_rel))
            a_loc, _, v_l = compute_alpha_beta(v_loc)
            if v_l < 2.0:
                continue
            d_alpha = a_loc - alpha
            if p.pid in (4, 5):
                a_loc += delta_a_dw
                d_alpha += delta_a_dw
            sf = 1.0 - smoothstep(p.stall_deg, p.stall_deg + 18.0, abs(a_loc * RAD2DEG))
            d_cl = lerp(-1.1, 3.6, sf) * d_alpha * p.lift_scale
            q_pa = rho_o2 * v_l * v_l * (S_REF * p.area_frac)
            dl = q_pa * d_cl * 0.42
            dd = q_pa * abs(d_cl) * 0.22 * (1.2 - sf)
            df = (0.0, dl * cos_a + dd * sin_a, dl * sin_a - dd * cos_a)
            dt_ = v_cross(r_rel, df)
            tp_x += dt_[0]
            tp_y += dt_[1]
            tp_z += dt_[2]

        # Per-station external store drag & interference forces
        sf_b = (0.0, 0.0, 0.0)
        st_b = (0.0, 0.0, 0.0)
        m_wave = 1.0 + 0.85 * smoothstep(0.85, 1.15, mach)
        for s in mass.stores:
            if not s.attached or s.in_bay or s.ext_cd <= 0.0:
                continue
            r_rel = v_sub(s.pos, mass.cg)
            v_loc = v_add(v_rel_body, v_cross(omega_body, r_rel))
            v_lsq = v_dot(v_loc, v_loc)
            if v_lsq < 1.0:
                continue
            v_dir = v_scale(v_loc, 1.0 / math.sqrt(v_lsq))
            qS_s = rho_o2 * v_lsq * S_REF * s.ext_cd
            d_n = qS_s * m_wave
            l_int = -qS_s * (0.45 + 0.90 * clamp(cl_base, -1.0, 1.5))
            y_int = -qS_s * 1.6 * beta
            fs = v_add(v_scale(v_dir, -d_n), (y_int, l_int * cos_a, l_int * sin_a))
            sf_b = v_add(sf_b, fs)
            st_b = v_add(st_b, v_cross(r_rel, fs))

        lift_n = qS * cl_tot
        drag_n = qS * cd_tot
        side_n = qS * cy_tot
        whole_f = (side_n, lift_n * cos_a + drag_n * sin_a, lift_n * sin_a - drag_n * cos_a)
        cg_tau = v_cross(v_scale(mass.cg, -1.0), whole_f)
        base_tau = aero_moments_to_enf(qS * B_SPAN * cl_mom, qS * C_BAR * cm_tot, qS * B_SPAN * cn_mom)
        tot_f = v_add(whole_f, sf_b)
        tot_tau = v_add(v_add(base_tau, (tp_x, tp_y, tp_z)), v_add(cg_tau, st_b))
        return tot_f, tot_tau, cl_tot, cd_tot + mass.ext_cd, cm_tot


class Propulsion:
    def __init__(self, n1=85.0, n2=88.0):
        self.n1 = n1
        self.n2 = n2
        self.ab_timer = 0.0
        self.ab_blend = 0.0
        self.main_thrust = 0.0
        self.fan_thrust = 0.0
        self.fuel_flow = 0.0

    def step(self, thr, nozzle_deg, fan_door, roll_post_cmd, yaw_vane, stovl_pitch_cmd, fan_vane, stovl_b, atm, v_rel_body, mach, alt_agl, cg, dt, cas_kt=0.0):
        thr = clamp01(thr)
        sigma = clamp(atm["sigma"], 0.05, 1.35)
        theta = clamp(atm["theta"], 0.65, 1.25)
        dry_frac = clamp01(thr / MIL_DETENT)
        n2_t = lerp(64.0, 100.0, dry_frac)
        n1_t = lerp(55.0, 102.0, dry_frac * dry_frac * 0.25 + dry_frac * 0.75)
        sf = lerp(0.45, 1.55, smoothstep(60.0, 92.0, self.n1))
        self.n2 = lerp(self.n2, n2_t, clamp01(dt / (0.85 / sf)))
        self.n1 = lerp(self.n1, n1_t, clamp01(dt / (1.25 / sf)))

        ab_allowed = stovl_b < 0.20 and self.n1 > 94.0
        if ab_allowed and thr > MIL_DETENT + 0.02:
            self.ab_timer += dt
            if self.ab_timer >= AB_LIGHTOFF_DELAY_S:
                self.ab_blend = slew_toward(self.ab_blend, max(0.28, inv_lerp(MIL_DETENT, 1.0, thr)), 2.8, dt)
        else:
            self.ab_timer = max(0.0, self.ab_timer - dt * 2.5)
            self.ab_blend = slew_toward(self.ab_blend, 0.0, 5.0, dt)

        mil_lapse = safe_pow(sigma, 0.72) * (1.0 - 0.14 * clamp(mach, 0.0, 0.9) + 0.14 * clamp(mach - 0.6, 0.0, 0.8))
        dsi_loss = max(mach - 1.35, 0.0) * 0.24
        ab_lapse = safe_pow(sigma, 0.68) * max(1.0 + 0.16 * clamp(mach, 0.0, 1.55) - dsi_loss, 0.45)
        n1_scale = safe_pow(clamp(self.n1 / 100.0, 0.0, 1.05), 3.15)
        avail_mil = SL_THRUST_MIL_N * mil_lapse
        avail_ab = SL_THRUST_AB_N * ab_lapse
        core_t = avail_mil * clamp01(n1_scale) + max(avail_ab - avail_mil, 0.0) * self.ab_blend

        fan_active = clamp01(smoothstep(0.55, 0.95, fan_door) * stovl_b)
        noz_r_bal = clamp(nozzle_deg, 0.0, 95.0) * DEG2RAD
        sin_noz = clamp01(math.sin(noz_r_bal))
        xflow = smoothstep(15.0, 55.0, cas_kt) * (1.0 - smoothstep(105.0, 165.0, cas_kt))
        jet_suck = 0.0
        suckdown = 1.0
        if fan_active > 0.05 and alt_agl < 8.5:
            hf = 1.0 - clamp01(alt_agl / 8.5)
            suckdown = 1.0 - 0.065 * hf * hf + 0.03 * smoothstep(4.0, 1.0, alt_agl)

        fan_b = 0.0
        f_fan_y = 0.0
        f_fan_z = 0.0
        main_t = core_t
        roll_l = roll_r = ram_drag = 0.0
        if fan_active > 0.01:
            stovl_avail = SL_STOVL_TOTAL_N * safe_pow(sigma, 0.75) * suckdown
            shaft = stovl_avail * clamp01(n1_scale)
            vert_share = clamp01(sin_noz * fan_active)
            noz_nom = lerp(core_t, shaft * 0.440, vert_share)
            post_base = shaft * 0.0325 * vert_share
            pitch_auth = clamp01(fan_active * smoothstep(0.02, 0.25, sin_noz))
            p_shift = clamp(stovl_pitch_cmd, -1.0, 1.0) * 0.22 * shaft * pitch_auth
            main_t = max(noz_nom - p_shift * 0.55, 0.0)
            fan_arm = max(LIFT_FAN_Z - cg[2], 0.5)
            noz_arm = max(cg[2] - NOZZLE_Z, 0.5)
            fan_bal = (main_t * sin_noz * noz_arm) / fan_arm
            fan_b = clamp(fan_bal + p_shift, 0.0, SL_LIFT_FAN_MAX_N * suckdown) * smoothstep(0.01, 0.15, fan_active)
            p_diff = SL_ROLL_POST_MAX_N * 0.65 * vert_share * clamp(roll_post_cmd, -1.0, 1.0)
            roll_l = max(0.0, post_base + p_diff)
            roll_r = max(0.0, post_base - p_diff)
            vane = clamp(fan_vane, -0.28, 0.40)
            f_fan_y = fan_b * math.cos(vane)
            f_fan_z = fan_b * math.sin(vane)
            ram_drag = (fan_b / 360.0) * max(v_rel_body[2], 0.0)
            jet_suck = 0.055 * (fan_b + main_t * sin_noz) * xflow

        noz_r = noz_r_bal
        f_noz = (-main_t * math.sin(yaw_vane) * fan_active * 0.35, main_t * math.sin(noz_r), main_t * math.cos(noz_r))
        f_body = (f_noz[0], f_noz[1] + f_fan_y + roll_l + roll_r - jet_suck, f_noz[2] + f_fan_z - ram_drag)

        r_noz = v_sub((0.0, -0.15, NOZZLE_Z), cg)
        r_fan = v_sub((0.0, 0.75, LIFT_FAN_Z), cg)
        r_pl = v_sub((-ROLL_POST_X, 0.0, ROLL_POST_Z), cg)
        r_pr = v_sub((ROLL_POST_X, 0.0, ROLL_POST_Z), cg)
        t_body = v_add(
            v_add(v_cross(r_noz, f_noz), v_cross(r_fan, (0.0, f_fan_y, f_fan_z - ram_drag * 0.6))),
            v_add(v_cross(r_pl, (0.0, roll_l, 0.0)), v_cross(r_pr, (0.0, roll_r, 0.0))),
        )

        self.main_thrust = main_t
        self.fan_thrust = fan_b
        dry_flow = max(core_t - (avail_ab - avail_mil) * self.ab_blend, 0.0) * TSFC_MIL * math.sqrt(theta)
        ab_flow = max(avail_ab - avail_mil, 0.0) * self.ab_blend * TSFC_AB * math.sqrt(theta)
        self.fuel_flow = max(dry_flow + ab_flow, 0.18)
        return f_body, t_body

    def rotor_h(self):
        return (0.0, ROTOR_H_FAN_MAX * clamp01(self.fan_thrust / 89000.0), ROTOR_H_CORE_MAX * clamp01(self.n2 / 100.0))


class Actuators:
    def __init__(self, nozzle_deg=0.0, fan_door=0.0, tail=0.0):
        self.state = {
            "tail_l": tail, "tail_r": tail,
            "flap_l": 0.0, "flap_r": 0.0,
            "lef": 0.0, "rud_l": 0.0, "rud_r": 0.0,
            "sb": 0.0, "nozzle_deg": nozzle_deg,
            "fan_door": fan_door, "fan_vane": 0.0,
        }

    def step(self, cmd, dt: float):
        d2r = DEG2RAD
        s = self.state
        s["tail_l"] = slew_toward(s["tail_l"], clamp(cmd["tail_l"], -28 * d2r, 24 * d2r), 85 * d2r, dt)
        s["tail_r"] = slew_toward(s["tail_r"], clamp(cmd["tail_r"], -28 * d2r, 24 * d2r), 85 * d2r, dt)
        s["flap_l"] = slew_toward(s["flap_l"], clamp(cmd["flap_l"], -25 * d2r, 32 * d2r), 95 * d2r, dt)
        s["flap_r"] = slew_toward(s["flap_r"], clamp(cmd["flap_r"], -25 * d2r, 32 * d2r), 95 * d2r, dt)
        s["lef"] = slew_toward(s["lef"], clamp(cmd["lef"], -2 * d2r, 34 * d2r), 42 * d2r, dt)
        s["rud_l"] = slew_toward(s["rud_l"], clamp(cmd["rud_l"], -30 * d2r, 30 * d2r), 90 * d2r, dt)
        s["rud_r"] = slew_toward(s["rud_r"], clamp(cmd["rud_r"], -30 * d2r, 30 * d2r), 90 * d2r, dt)
        s["nozzle_deg"] = slew_toward(s["nozzle_deg"], clamp(cmd["nozzle_deg"], 0.0, 95.0), 38.0, dt)
        s["fan_door"] = slew_toward(s["fan_door"], clamp01(cmd["fan_door"]), 0.45, dt)
        s["fan_vane"] = slew_toward(s["fan_vane"], clamp(cmd["fan_vane"], -15 * d2r, 22 * d2r), 55 * d2r, dt)


class FBW:
    def __init__(self, pitch_int=0.0):
        self.pitch_int = pitch_int
        self.roll_int = 0.0
        self.yaw_int = 0.0
        self.stovl_pitch_int = 0.0
        self.stovl_roll_int = 0.0
        self.pitch_cmd_filt = 0.0
        self.beta_dot_filt = 0.0
        self.prev_beta = 0.0
        self.stovl_blend = 0.0

    def step(self, inp, air, tables: AeroTables, act_state, wow: bool, mass_kg: float, dt: float):
        a_deg = air["alpha"] * RAD2DEG
        b_deg = air["beta"] * RAD2DEG
        cas_kt = air["cas"] * MS_TO_KT
        q = air["qbar"]

        lef = tables.lef_deg.sample(a_deg, air["mach"]) * DEG2RAD
        stovl_mode = inp.get("stovl_mode", False)
        stovl_req = clamp01(inp["stovl_noz"]) if stovl_mode else 0.0
        weight_n = max(mass_kg * GRAVITY, 60000.0)
        wing_cap = q * S_REF * 0.92
        vert_def = clamp01(1.0 - clamp01(wing_cap / weight_n))
        req_sin = clamp(vert_def * 0.92 - air["vy"] * 0.10, 0.0, 0.95)
        req_sin *= smoothstep(0.0, 0.14, vert_def)
        noz_min_safe = math.atan2(req_sin, math.sqrt(max(1.0 - req_sin * req_sin, 1.0e-6))) * RAD2DEG
        noz_max_speed = lerp(90.0, 0.0, smoothstep(135.0, 215.0, cas_kt))
        brake_extra = 0.0
        if stovl_req > 0.95 and cas_kt < 50.0 and air["vrel_z"] > 1.5:
            brake_extra = clamp((air["vrel_z"] - 1.5) * 0.6, 0.0, 5.0)
        pilot_noz = clamp(stovl_req * 90.0 + brake_extra, 0.0, 95.0)
        if wow:
            noz_cmd = min(pilot_noz, noz_max_speed + brake_extra)
        elif stovl_mode:
            noz_cmd = min(max(pilot_noz, noz_min_safe), noz_max_speed + brake_extra)
        elif self.stovl_blend > 0.05 and vert_def > 0.05:
            noz_cmd = min(noz_min_safe, noz_max_speed)
        else:
            noz_cmd = 0.0
        keep = (stovl_mode and (stovl_req > 0.05 or noz_cmd > 2.5) and cas_kt < 215.0) or ((not wow) and self.stovl_blend > 0.05 and noz_cmd > 2.5)
        self.stovl_blend = slew_toward(self.stovl_blend, 1.0 if keep else 0.0, 0.55, dt)
        fan_door_cmd = 1.0 if (self.stovl_blend > 0.10 or act_state["nozzle_deg"] > 5.0) else 0.0
        stovl_w = clamp01(self.stovl_blend * (1.0 - smoothstep(115.0, 175.0, cas_kt)))

        ctrl_eff = tables.ctrl_eff.sample(q, air["mach"])
        eff_q = max(q * ctrl_eff, 1800.0)
        q_gain = clamp(12000.0 / eff_q, 0.14, 2.40)

        act_tail_sym = 0.5 * (act_state["tail_l"] + act_state["tail_r"])
        act_flap_diff = 0.5 * (act_state["flap_r"] - act_state["flap_l"])
        act_rud_sym = 0.5 * (act_state["rud_l"] + act_state["rud_r"])

        # 1. Pitch CLAW
        self.pitch_cmd_filt += (clamp(inp["pitch"], -1.0, 1.0) - self.pitch_cmd_filt) * clamp01(dt / (0.08 + dt))
        p_cmd = self.pitch_cmd_filt
        speed_blend = smoothstep(155.0, 230.0, cas_kt)
        g_target = (1.0 + p_cmd * 6.0) if p_cmd >= 0.0 else (1.0 + p_cmd * 4.0)
        cos_bank = clamp(math.cos(air["roll"]), 0.50, 1.0)
        cos_pitch = clamp(math.cos(air["pitch"]), 0.50, 1.0)
        g_level = clamp(cos_pitch / cos_bank, 0.5, 2.0)
        g_ref = clamp(lerp(g_level, g_target, abs(p_cmd)), -3.0, 7.0)

        q_steady = GRAVITY * (g_ref - cos_pitch * cos_bank) / max(air["tas"], 45.0)
        q_excess = air["q"] - q_steady
        g_err = (g_ref - air["nz"]) - 0.85 * q_excess
        u_g = (-0.095 * g_err + 0.22 * q_excess) * q_gain

        if abs(p_cmd) < 0.04:
            u_low = (-0.068 * (g_ref - air["nz"]) + 0.24 * air["q"]) * q_gain
        elif p_cmd > 0.0:
            a_ref = 49.5 if p_cmd > 0.85 else lerp(a_deg, 50.0, p_cmd)
            u_low = (-0.036 * (a_ref - a_deg) + 0.68 * air["q"]) * clamp(q_gain, 0.35, 2.0)
        else:
            u_low = (-0.34 * (p_cmd * 0.85 - air["q"]) + 0.24 * air["q"]) * clamp(q_gain, 0.35, 2.0)

        u_pitch = lerp(u_low, u_g, speed_blend)
        aoa_ex = max(a_deg - 47.5, 0.0)
        if aoa_ex > 0.0:
            u_aoa = (aoa_ex * 0.065 + max(air["q"], 0.0) * 0.62) * clamp(q_gain, 0.40, 2.10)
            if u_aoa > u_pitch:
                u_pitch = u_aoa
        g_ex = max(air["nz"] - 6.65, 0.0)
        if g_ex > 0.0:
            u_gp = (g_ex * 0.14 + max(q_excess, 0.0) * 0.22) * q_gain
            if u_gp > u_pitch:
                u_pitch = u_gp

        tail_raw = u_pitch + self.pitch_int
        tail_sym = clamp(tail_raw, -0.44, 0.40)
        if wow or stovl_w > 0.25 or q < 1200.0:
            self.pitch_int *= clamp01(1.0 - dt * 5.0)
        else:
            int_err = 0.0
            if abs(inp["pitch"]) < 0.05:
                int_err = (g_ref - air["nz"]) * 0.55 - air["q"] * 0.42
            elif speed_blend > 0.5 and g_ex < 0.1 and aoa_ex < 0.5:
                int_err = (g_ref - air["nz"]) * 0.18
            int_d = -int_err * 0.065
            push_sat = (tail_raw > 0.40 and int_d > 0.0) or (tail_raw < -0.44 and int_d < 0.0)
            if not push_sat and abs(tail_sym - act_tail_sym) <= 0.08:
                self.pitch_int += int_d * dt
            self.pitch_int += (tail_sym - tail_raw) * 2.0 * dt
            self.pitch_int = clamp(self.pitch_int, -0.36, 0.36)
        tail_sym = clamp(u_pitch + self.pitch_int, -0.44, 0.40)

        # STOVL UCL demands
        stovl_pitch_cmd = roll_post_cmd = yaw_vane = fan_vane = 0.0
        stovl_roll_aero = 0.0
        u_yaw_stovl = 0.0
        if self.stovl_blend > 0.01:
            pb = lerp(0.5, 7.5, smoothstep(30.0, 110.0, cas_kt))
            pb = lerp(pb, 3.5, smoothstep(135.0, 185.0, cas_kt))
            p_tgt = pb * DEG2RAD + inp["pitch"] * 0.28
            p_att_err = p_tgt - air["pitch"]
            ps_raw = p_att_err * 3.0 - air["q"] * 2.5 + self.stovl_pitch_int
            ps_cl = clamp(ps_raw, -1.0, 1.0)
            if wow:
                self.stovl_pitch_int *= clamp01(1.0 - dt * 5.0)
            else:
                if ps_raw == ps_cl:
                    self.stovl_pitch_int += p_att_err * 0.55 * dt
                self.stovl_pitch_int = clamp(self.stovl_pitch_int + (ps_cl - ps_raw) * 2.0 * dt, -0.65, 0.65)
            stovl_pitch_cmd = ps_cl * self.stovl_blend
            stovl_tail = clamp(-ps_cl * 0.36 * clamp(q_gain, 0.35, 1.8), -0.44, 0.40)
            tail_sym = lerp(tail_sym, stovl_tail, stovl_w)
            if stovl_w > 0.25 and not wow:
                self.pitch_int += (clamp(stovl_tail, -0.32, 0.32) - self.pitch_int) * clamp01(dt * 3.0)

            fan_vane = clamp(-air["vrel_z"] * 0.035, -0.14, 0.14)
            if (not wow) and pilot_noz < act_state["nozzle_deg"] - 3.0:
                fan_vane = 0.314 * clamp01((act_state["nozzle_deg"] - pilot_noz) / 40.0)
            elif (not wow) and pilot_noz > act_state["nozzle_deg"] + 3.0 and air["vrel_z"] > 2.0:
                fan_vane = -0.21

            r_att_err = inp["roll"] * 0.45 - air["roll"]
            rs_raw = r_att_err * 2.6 - air["p"] * 1.9 + self.stovl_roll_int
            rs_cl = clamp(rs_raw, -1.0, 1.0)
            if wow:
                self.stovl_roll_int *= clamp01(1.0 - dt * 5.0)
            else:
                if rs_raw == rs_cl:
                    self.stovl_roll_int += r_att_err * 0.45 * dt
                self.stovl_roll_int = clamp(self.stovl_roll_int + (rs_cl - rs_raw) * 2.0 * dt, -0.50, 0.50)
            roll_post_cmd = rs_cl * self.stovl_blend
            stovl_roll_aero = clamp(-rs_cl * 0.35, -0.42, 0.42)
            u_yaw_stovl = clamp((inp["yaw"] * 0.85 - air["r"]) * 0.55 - air["beta"] * 0.65 * smoothstep(20.0, 70.0, cas_kt), -0.32, 0.32)
            yaw_vane = u_yaw_stovl * self.stovl_blend
        else:
            self.stovl_pitch_int *= clamp01(1.0 - dt * 4.0)
            self.stovl_roll_int *= clamp01(1.0 - dt * 4.0)

        # 2. Roll CLAW
        p_stab = air["p"] * math.cos(air["alpha"]) + air["r"] * math.sin(air["alpha"])
        p_roll_cmd = inp["roll"] * 4.2 * lerp(1.0, 0.45, smoothstep(18.0, 42.0, abs(a_deg)))
        p_err = p_roll_cmd - p_stab
        roll_dyn = -(0.32 * p_err) * clamp(q_gain, 0.24, 1.75)
        roll_raw = roll_dyn + self.roll_int
        roll_cmd = clamp(roll_raw, -0.42, 0.42)
        if wow or self.stovl_blend > 0.45 or q < 1500.0:
            self.roll_int *= clamp01(1.0 - dt * 5.0)
        else:
            ri_d = -p_err * 0.22 + (air["roll"] * 0.12 if abs(inp["roll"]) < 0.05 else 0.0)
            r_sat = (roll_raw > 0.42 and ri_d > 0.0) or (roll_raw < -0.42 and ri_d < 0.0)
            if not r_sat and abs(roll_cmd * 0.90 - act_flap_diff) <= 0.12:
                self.roll_int += ri_d * dt
            self.roll_int += (roll_cmd - roll_raw) * 2.0 * dt
            self.roll_int = clamp(self.roll_int, -0.28, 0.28)
        roll_cmd = clamp(roll_dyn + self.roll_int, -0.42, 0.42)
        roll_cmd = lerp(roll_cmd, stovl_roll_aero, stovl_w)

        m_alloc = smoothstep(0.85, 1.35, air["mach"])
        tail_diff = roll_cmd * lerp(0.50, 0.72, m_alloc)
        flap_diff = roll_cmd * lerp(0.90, 0.55, m_alloc)
        flap_droop = (lerp(18.0, 4.0, clamp01((cas_kt - 125.0) / 85.0)) * DEG2RAD) if (inp.get("gear_down", False) and cas_kt < 210.0) else 0.0
        if (self.stovl_blend > 0.10 or act_state["fan_door"] > 0.25) and cas_kt < 210.0:
            flap_droop = max(flap_droop, lerp(18.0, 0.0, smoothstep(130.0, 210.0, cas_kt)) * DEG2RAD)

        # 3. Yaw CLAW
        raw_bd = clamp((air["beta"] - self.prev_beta) / max(dt, 1.0e-4), -4.0, 4.0)
        self.prev_beta = air["beta"]
        self.beta_dot_filt += (raw_bd - self.beta_dot_filt) * clamp01(dt / (0.02 + dt))
        r_coord = clamp(p_stab * math.sin(air["alpha"]), -1.5, 1.5)
        rud_dyn = (inp["yaw"] * 0.48 + 0.028 * b_deg + 0.24 * self.beta_dot_filt + 0.50 * (r_coord - air["r"])) * clamp(q_gain, 0.22, 1.55)
        rud_raw = rud_dyn + self.yaw_int
        rud_cmd = clamp(rud_raw, -0.50, 0.50)
        if wow or self.stovl_blend > 0.45 or q < 1500.0:
            self.yaw_int *= clamp01(1.0 - dt * 5.0)
        else:
            yi_d = 0.045 * b_deg if abs(inp["yaw"]) < 0.05 else 0.0
            y_sat = (rud_raw > 0.50 and yi_d > 0.0) or (rud_raw < -0.50 and yi_d < 0.0)
            if not y_sat and abs(rud_cmd - act_rud_sym) <= 0.12:
                self.yaw_int += yi_d * dt
            self.yaw_int += (rud_cmd - rud_raw) * 2.0 * dt
            self.yaw_int = clamp(self.yaw_int, -0.32, 0.32)
        rud_cmd = clamp(rud_dyn + self.yaw_int, -0.50, 0.50)

        rud_cmd = lerp(rud_cmd, clamp(u_yaw_stovl * 1.2, -0.50, 0.50), stovl_w)
        if self.stovl_blend > 0.01:
            a_sc = 1.0 - 0.35 * self.stovl_blend * (1.0 - stovl_w)
            tail_diff *= a_sc
            flap_diff *= a_sc

        return {
            "tail_l": tail_sym - tail_diff,
            "tail_r": tail_sym + tail_diff,
            "flap_l": flap_droop - flap_diff,
            "flap_r": flap_droop + flap_diff,
            "lef": lef,
            "rud_l": rud_cmd,
            "rud_r": rud_cmd,
            "nozzle_deg": noz_cmd,
            "fan_door": fan_door_cmd,
            "fan_vane": fan_vane,
            "roll_post": roll_post_cmd,
            "yaw_vane": yaw_vane,
            "stovl_pitch": stovl_pitch_cmd,
        }


@dataclass
class GearStrut:
    attach: tuple[float, float, float]
    rest_len: float
    max_stroke: float
    area: float
    p0: float
    v0: float
    d_comp: float
    d_reb: float
    corner: float
    steerable: bool
    comp: float = 0.0
    in_contact: bool = False
    has_hit: bool = False
    hit_pos: tuple[float, float, float] = (0.0, 0.0, 0.0)
    hit_norm: tuple[float, float, float] = (0.0, 1.0, 0.0)

    def oleo_force(self, comp_m: float, rate_ms: float) -> float:
        x = clamp(comp_m, 0.0, self.max_stroke * 0.96)
        vol = max(self.v0 - self.area * x, self.v0 * 0.14)
        press = self.p0 * safe_pow(self.v0 / vol, 1.35)
        spring = max((press - 101325.0) * self.area * smoothstep(0.0, 0.025, comp_m), 0.0)
        if comp_m > self.max_stroke * 0.85:
            spring += (comp_m - self.max_stroke * 0.85) * 1850000.0
        damp = (self.d_comp if rate_ms > 0.0 else self.d_reb) * rate_ms
        return clamp(spring + damp, 0.0, 950000.0)


class LandingGear:
    def __init__(self, gear_down=True):
        self.struts = [
            GearStrut((0.0, -0.75, 4.40), 1.00, 0.52, 0.0110, 1.65e6, 0.0085, 32000.0, 68000.0, 75000.0, True),
            GearStrut((-2.15, -0.75, -1.05), 1.00, 0.55, 0.0210, 2.05e6, 0.0175, 62000.0, 145000.0, 145000.0, False),
            GearStrut((2.15, -0.75, -1.05), 1.00, 0.55, 0.0210, 2.05e6, 0.0175, 62000.0, 145000.0, 145000.0, False),
        ]
        self.gear01 = 1.0 if gear_down else 0.0
        self.wow = False
        self.raycast_count = 0

    def query_ground(self, mat, ground_y: float = 0.0):
        # 3 raycasts total per 60 Hz frame against flat plane y = ground_y
        if self.gear01 < 0.85:
            for s in self.struts:
                s.has_hit = False
            return
        for s in self.struts:
            self.raycast_count += 1
            attach_w = pt_to_world(s.attach, mat)
            down_w = v_scale(mat[1], -1.0)
            ray_dist = s.rest_len + 0.65
            if down_w[1] < -1e-4:
                t = (ground_y - attach_w[1]) / down_w[1]
                if 0.0 <= t < ray_dist:
                    s.has_hit = True
                    s.hit_pos = v_add(attach_w, v_scale(down_w, t))
                    s.hit_norm = (0.0, 1.0, 0.0)
                    continue
            s.has_hit = False

    def step_substep(self, mat, vel_w, omega_b, cg, dt_sub: float):
        f_tot = (0.0, 0.0, 0.0)
        t_tot = (0.0, 0.0, 0.0)
        self.wow = False
        if self.gear01 < 0.85:
            return f_tot, t_tot
        vel_b = to_local(vel_w, mat)
        for s in self.struts:
            if not s.has_hit:
                s.in_contact = False
                s.comp = slew_toward(s.comp, 0.0, 2.5, dt_sub)
                continue
            n = s.hit_norm
            cos_t = max(v_dot(mat[1], n), 0.35)
            wheel_ext_w = pt_to_world((s.attach[0], s.attach[1] - s.rest_len, s.attach[2]), mat)
            comp_m = -v_dot(v_sub(wheel_ext_w, s.hit_pos), n) / cos_t
            if comp_m <= 0.0:
                s.in_contact = False
                s.comp = slew_toward(s.comp, 0.0, 2.5, dt_sub)
                continue
            s.in_contact = True
            self.wow = True
            c_cl = clamp(comp_m, 0.0, s.max_stroke)
            s.comp = c_cl
            r_c = v_sub((s.attach[0], s.attach[1] - (s.rest_len - c_cl), s.attach[2]), cg)
            v_c_w = to_world(v_add(vel_b, v_cross(omega_b, r_c)), mat)
            rate = clamp(-v_dot(v_c_w, n) / cos_t, -15.0, 15.0)
            fn = s.oleo_force(c_cl, rate)
            f_w = v_scale(n, fn)
            f_b = to_local(f_w, mat)
            f_tot = v_add(f_tot, f_b)
            t_tot = v_add(t_tot, v_cross(r_c, f_b))
        return f_tot, t_tot


# ---------------------------------------------------------------------------
# Coupled 480 Hz 6-DOF Sim Runner
# ---------------------------------------------------------------------------
class F35Sim:
    def __init__(self, tables: AeroTables, alt_m: float, tas: float, alpha_deg: float, gear_down=False, fuel_kg=4200.0):
        self.tables = tables
        self.mass = MassBalance(fuel_kg)
        self.mass.recompute(1.0 if gear_down else 0.0)
        self.aero = AeroModel(tables)
        self.prop = Propulsion()
        self.act = Actuators()
        self.fbw = FBW()
        self.gear = LandingGear(gear_down)

        alpha = alpha_deg * DEG2RAD
        self.mat = mat_from_euler(alpha, 0.0, 0.0, (0.0, alt_m, 0.0))
        self.vel_w = (0.0, 0.0, tas)
        self.omega_b = (0.0, 0.0, 0.0)
        self.prev_alpha = alpha
        self.prev_beta = 0.0
        self.filt_nx = 0.0
        self.filt_ny = 0.0
        self.filt_nz = 1.0
        self.ground_y = 0.0

    def step_frame(self, inp, dt_total: float = 1.0 / 60.0):
        sub_dt = dt_total / 8.0
        filt_a = clamp01(sub_dt / (0.006 + sub_dt))
        grav_w = (0.0, -GRAVITY, 0.0)
        atm = sample_isa(self.mat[3][1])
        self.gear.query_ground(self.mat, self.ground_y)

        last_info = None
        for _ in range(8):
            vel_b = to_local(self.vel_w, self.mat)
            roll, pitch, heading = attitude_from_mat(self.mat)
            p_r, q_r, r_r = enf_omega_to_aero(self.omega_b)
            alpha, beta, tas = compute_alpha_beta(vel_b)
            a_dot = clamp((alpha - self.prev_alpha) / sub_dt, -6.0, 6.0)
            self.prev_alpha = alpha
            self.prev_beta = beta
            mach, qbar, _, cas = airspeed_metrics(tas, atm)
            alt_agl = max(self.mat[3][1] - self.ground_y, 0.0)

            air = {
                "alpha": alpha, "beta": beta, "tas": tas, "mach": mach,
                "qbar": qbar, "cas": cas, "roll": roll, "pitch": pitch,
                "heading": heading, "p": p_r, "q": q_r, "r": r_r,
                "nx": self.filt_nx, "ny": self.filt_ny, "nz": self.filt_nz,
                "vy": self.vel_w[1], "vrel_z": vel_b[2],
            }
            cmd = self.fbw.step(inp, air, self.tables, self.act.state, self.gear.wow, self.mass.mass, sub_dt)
            self.act.step(cmd, sub_dt)

            f_aero, t_aero, cl, cd, cm = self.aero.evaluate(
                vel_b, self.omega_b, alt_agl, alpha, beta, a_dot, tas, mach, qbar,
                self.act.state, self.mass, self.gear.gear01, sub_dt, cas * MS_TO_KT,
            )
            f_prop, t_prop = self.prop.step(
                inp["throttle"], self.act.state["nozzle_deg"], self.act.state["fan_door"],
                cmd["roll_post"], cmd["yaw_vane"], cmd["stovl_pitch"], self.act.state["fan_vane"],
                self.fbw.stovl_blend, atm, vel_b, mach, alt_agl, self.mass.cg, sub_dt, cas * MS_TO_KT,
            )
            if inp.get("burn_fuel", False):
                self.mass.burn(self.prop.fuel_flow, sub_dt)
                self.mass.recompute(self.gear.gear01)
            f_gear, t_gear = self.gear.step_substep(self.mat, self.vel_w, self.omega_b, self.mass.cg, sub_dt)

            f_tot = v_add(v_add(f_aero, f_prop), f_gear)
            t_tot = v_add(v_add(t_aero, t_prop), t_gear)

            inv_w = 1.0 / max(self.mass.mass * GRAVITY, 1.0)
            self.filt_ny += (clamp(f_tot[0] * inv_w, -5.0, 5.0) - self.filt_ny) * filt_a
            self.filt_nz += (clamp(f_tot[1] * inv_w, -6.0, 12.0) - self.filt_nz) * filt_a
            self.filt_nx += (clamp(f_tot[2] * inv_w, -5.0, 5.0) - self.filt_nx) * filt_a

            accel_w = v_add(v_scale(to_world(f_tot, self.mat), 1.0 / max(self.mass.mass, 1.0)), grav_w)
            self.vel_w = v_add(self.vel_w, v_scale(accel_w, sub_dt))
            self.mat[3] = v_add(self.mat[3], v_scale(self.vel_w, sub_dt))

            i_w = self.mass.mul_inertia(self.omega_b)
            gyro = v_cross(self.omega_b, i_w)
            rotor = v_cross(self.omega_b, self.prop.rotor_h())
            rhs = v_sub(v_sub(t_tot, gyro), rotor)
            alpha_b = self.mass.solve_inv(rhs)
            alpha_b = (clamp(alpha_b[0], -45.0, 45.0), clamp(alpha_b[1], -45.0, 45.0), clamp(alpha_b[2], -45.0, 45.0))
            self.omega_b = v_add(self.omega_b, v_scale(alpha_b, sub_dt))
            integrate_basis(self.mat, to_world(self.omega_b, self.mat), sub_dt)

            last_info = {
                "alpha_deg": alpha * RAD2DEG, "beta_deg": beta * RAD2DEG,
                "pitch_deg": pitch * RAD2DEG, "roll_deg": roll * RAD2DEG,
                "tas": tas, "cas_kt": cas * MS_TO_KT, "mach": mach,
                "nz": self.filt_nz, "q": q_r, "p": p_r, "r": r_r,
                "cl": cl, "cd": cd, "cm": cm,
                "drag_n": qbar * S_REF * cd,
            }
        return last_info


def solve_trim(tables: AeroTables, val: float, alt_ft: float, is_mach: bool, gear_down: bool, fuel_kg=4200.0):
    alt_m = alt_ft * FT_TO_M
    atm = sample_isa(alt_m)
    if is_mach:
        tas = val * atm["a"]
    else:
        tc = val * KT_TO_MS
        tas = tc / math.sqrt(max(atm["sigma"], 1e-4))
        for _ in range(10):
            _, _, _, c_est = airspeed_metrics(tas, atm)
            tas *= tc / max(c_est, 1.0)
    mach, qbar, _, cas = airspeed_metrics(tas, atm)
    sim = F35Sim(tables, alt_m, tas, 4.0, gear_down, fuel_kg)
    w = sim.mass.mass * GRAVITY
    fd = (lerp(18.0, 4.0, clamp01((cas * MS_TO_KT - 125.0) / 85.0)) * DEG2RAD) if (gear_down and cas * MS_TO_KT < 210.0) else 0.0

    alpha = 0.06
    tail = 0.0
    for _ in range(250):
        lef = tables.lef_deg.sample(alpha * RAD2DEG, mach) * DEG2RAD
        act = {"tail_l": tail, "tail_r": tail, "flap_l": fd, "flap_r": fd, "lef": lef, "rud_l": 0.0, "rud_r": 0.0, "sb": 0.0}
        v_rel = (0.0, -tas * math.sin(alpha), tas * math.cos(alpha))
        fb, tb, cl, cd, cm = sim.aero.evaluate(v_rel, (0.0, 0.0, 0.0), max(alt_m, 100.0), alpha, 0.0, 0.0, tas, mach, qbar, act, sim.mass, 1.0 if gear_down else 0.0, 1.0 / 480.0)
        # Include vertical component of forward thrust (body +Z tilted up by alpha) in steady 1G trim
        drag_wind = qbar * S_REF * cd
        thrust_req = drag_wind / max(math.cos(alpha), 0.2)
        total_up = fb[1] * math.cos(alpha) + (fb[2] + thrust_req) * math.sin(alpha)
        lift_err = (total_up - w) / w
        alpha = clamp(alpha - lift_err * 0.05, -10 * DEG2RAD, 25 * DEG2RAD)
        # Enfusion tb[0] = -M_pitch; positive M_pitch (tb[0] < 0) needs positive tail (TE down)
        tail = clamp(tail - (tb[0] / max(qbar * S_REF * C_BAR, 100.0)) * 0.35, -0.42, 0.38)

    drag_n = qbar * S_REF * cd
    mil_av = SL_THRUST_MIL_N * safe_pow(atm["sigma"], 0.72) * (1.0 - 0.14 * clamp(mach, 0.0, 0.9) + 0.18 * clamp(mach - 0.6, 0.0, 1.0))
    ab_av = SL_THRUST_AB_N * safe_pow(atm["sigma"], 0.68) * (1.0 + 0.34 * clamp(mach, 0.0, 1.7))
    return {"tas": tas, "mach": mach, "cas_kt": cas * MS_TO_KT, "alpha_deg": alpha * RAD2DEG, "tail": tail, "fd": fd, "drag_n": drag_n, "mil_n": mil_av, "ab_n": ab_av}


# ---------------------------------------------------------------------------
# Envelope Verification Tests
# ---------------------------------------------------------------------------
def test_benchmarks_and_isa():
    refs = [
        (0.0, 288.15, 101325.0, 1.2250),
        (3000.0, 268.65, 70108.5, 0.9091),
        (11000.0, 216.65, 22632.1, 0.3639),
        (18000.0, 216.65, 7499.9, 0.1206),
    ]
    max_err = max(
        max(abs(sample_isa(h)["T"] - tr) / tr, abs(sample_isa(h)["P"] - pr) / pr, abs(sample_isa(h)["rho"] - rr) / rr)
        for h, tr, pr, rr in refs
    )
    ok = (
        abs(EMPTY_MASS_KG - 14700.0) <= 100.0
        and abs(S_REF - 42.7) <= 0.1
        and abs(SL_THRUST_MIL_N - 120100.0) <= 1000.0
        and abs(SL_THRUST_AB_N - 182377.0) <= 1500.0
        and abs(SL_STOVL_TOTAL_N - 185000.0) <= 2000.0
        and max_err < 0.01
    )
    return ok, f"empty={EMPTY_MASS_KG:.0f}kg S={S_REF}m2 MIL={SL_THRUST_MIL_N/1e3:.1f}kN AB={SL_THRUST_AB_N/1e3:.1f}kN Hover={SL_STOVL_TOTAL_N/1e3:.1f}kN ISA_err={max_err*100:.4f}%"


def test_60s_trim(tables: AeroTables, label: str, val: float, alt_ft: float, is_mach: bool, gear_down: bool):
    tr = solve_trim(tables, val, alt_ft, is_mach, gear_down)
    sim = F35Sim(tables, alt_ft * FT_TO_M, tr["tas"], tr["alpha_deg"], gear_down)
    sim.fbw.pitch_int = tr["tail"]
    sim.act.state["tail_l"] = tr["tail"]
    sim.act.state["tail_r"] = tr["tail"]
    sim.act.state["flap_l"] = tr["fd"]
    sim.act.state["flap_r"] = tr["fd"]
    sim.act.state["lef"] = tables.lef_deg.sample(tr["alpha_deg"], tr["mach"]) * DEG2RAD

    if tr["drag_n"] < tr["mil_n"]:
        n1_req = clamp((tr["drag_n"] / max(tr["mil_n"], 1.0)) ** (1.0 / 3.15), 0.55, 1.02)
        dry_f = clamp01((n1_req * 100.0 - 55.0) / 47.0)
        thr_est = clamp01(dry_f * MIL_DETENT)
        sim.prop = Propulsion(n1=n1_req * 100.0, n2=lerp(64.0, 100.0, dry_f))
    else:
        thr_est = clamp01(MIL_DETENT + (1.0 - MIL_DETENT) * (tr["drag_n"] - tr["mil_n"]) / max(tr["ab_n"] - tr["mil_n"], 1.0))
        sim.prop = Propulsion(n1=102.0, n2=100.0)
        sim.prop.ab_timer = AB_LIGHTOFF_DELAY_S
        sim.prop.ab_blend = max(0.28, inv_lerp(MIL_DETENT, 1.0, thr_est))

    max_d_aoa = 0.0
    max_nz_err = 0.0
    max_q = 0.0
    thr_int = thr_est
    for _ in range(60 * 60):
        tas_cur = v_len(sim.vel_w)
        spd_err = tr["tas"] - tas_cur
        thr_int = clamp01(thr_int + spd_err * 0.012 * (1.0 / 60.0))
        thr = clamp01(thr_int + spd_err * 0.045)
        info = sim.step_frame({"pitch": 0.0, "roll": 0.0, "yaw": 0.0, "throttle": thr, "gear_down": gear_down, "stovl_noz": 0.0})
        if not (math.isfinite(info["alpha_deg"]) and math.isfinite(info["nz"])):
            return False, f"{label}: NaN divergence"
        max_d_aoa = max(max_d_aoa, abs(info["alpha_deg"] - tr["alpha_deg"]))
        max_nz_err = max(max_nz_err, abs(info["nz"] - 1.0))
        max_q = max(max_q, abs(info["q"]))

    ok = max_d_aoa < 2.5 and max_nz_err < 0.15 and max_q < 0.05 and tr["drag_n"] < tr["ab_n"]
    return ok, f"AoA={tr['alpha_deg']:.2f}deg tail={tr['tail']*RAD2DEG:.2f}deg D={tr['drag_n']/1e3:.1f}kN AB={tr['ab_n']/1e3:.1f}kN max_dAoA={max_d_aoa:.2f}deg max_|Nz-1|={max_nz_err:.3f}g"


def test_step_pulls(tables: AeroTables):
    # High-speed G-command pull at M0.85 @ 15,000 ft
    tr_hi = solve_trim(tables, 0.85, 15000.0, True, False)
    sim_hi = F35Sim(tables, 15000.0 * FT_TO_M, tr_hi["tas"], tr_hi["alpha_deg"], False)
    sim_hi.fbw.pitch_int = tr_hi["tail"]
    sim_hi.act.state["tail_l"] = sim_hi.act.state["tail_r"] = tr_hi["tail"]
    peak_nz = 0.0
    nz_hist = []
    q_hist = []
    for f in range(60 * 6):
        p_in = 0.0 if f < 30 else 1.0
        info = sim_hi.step_frame({"pitch": p_in, "roll": 0.0, "yaw": 0.0, "throttle": 0.90, "gear_down": False, "stovl_noz": 0.0})
        peak_nz = max(peak_nz, info["nz"])
        if f >= 60 * 4:
            nz_hist.append(info["nz"])
            q_hist.append(info["q"])
    steady_nz = sum(nz_hist) / len(nz_hist)
    nz_span = max(nz_hist) - min(nz_hist)
    hi_ok = (peak_nz <= 7.35) and (6.65 <= steady_nz <= 7.25) and (nz_span < 0.35)

    # Low-speed AoA-command pull at 175 kt @ 5,000 ft
    tr_lo = solve_trim(tables, 175.0, 5000.0, False, False)
    sim_lo = F35Sim(tables, 5000.0 * FT_TO_M, tr_lo["tas"], tr_lo["alpha_deg"], False)
    sim_lo.fbw.pitch_int = tr_lo["tail"]
    sim_lo.act.state["tail_l"] = sim_lo.act.state["tail_r"] = tr_lo["tail"]
    peak_aoa = 0.0
    aoa_hist = []
    for f in range(60 * 7):
        p_in = 0.0 if f < 30 else 1.0
        info = sim_lo.step_frame({"pitch": p_in, "roll": 0.0, "yaw": 0.0, "throttle": 0.82, "gear_down": False, "stovl_noz": 0.0})
        peak_aoa = max(peak_aoa, info["alpha_deg"])
        if f >= 60 * 5:
            aoa_hist.append(info["alpha_deg"])
    steady_aoa = sum(aoa_hist) / len(aoa_hist)
    aoa_span = max(aoa_hist) - min(aoa_hist)
    lo_ok = (peak_aoa <= 52.5) and (45.5 <= steady_aoa <= 52.0) and (aoa_span < 2.5)

    return hi_ok and lo_ok, (
        f"Hi-spd +7G: peak={peak_nz:.2f}g steady={steady_nz:.2f}g span={nz_span:.2f}g | "
        f"Lo-spd AoA: peak={peak_aoa:.1f}deg steady={steady_aoa:.1f}deg span={aoa_span:.1f}deg"
    )


def test_asymmetric_store(tables: AeroTables):
    tr = solve_trim(tables, 0.85, 30000.0, True, False)
    sim = F35Sim(tables, 30000.0 * FT_TO_M, tr["tas"], tr["alpha_deg"], False)
    sim.mass.stores[8].attached = True  # Right inboard pylon 480 kg, CD=0.0068 at x=+2.45
    sim.mass.recompute(0.0)
    sim.fbw.pitch_int = tr["tail"]
    sim.act.state["tail_l"] = sim.act.state["tail_r"] = tr["tail"]
    for _ in range(60 * 15):
        info = sim.step_frame({"pitch": 0.0, "roll": 0.0, "yaw": 0.0, "throttle": 0.72, "gear_down": False, "stovl_noz": 0.0})
    flap_diff_deg = 0.5 * (sim.act.state["flap_r"] - sim.act.state["flap_l"]) * RAD2DEG
    tail_diff_deg = 0.5 * (sim.act.state["tail_r"] - sim.act.state["tail_l"]) * RAD2DEG
    rud_deg = 0.5 * (sim.act.state["rud_l"] + sim.act.state["rud_r"]) * RAD2DEG
    ok = (abs(flap_diff_deg) > 0.3 or abs(tail_diff_deg) > 0.2) and abs(rud_deg) > 0.3 and abs(info["roll_deg"]) < 8.0 and abs(info["beta_deg"]) < 5.0
    return ok, f"flapDiff={flap_diff_deg:.2f}deg tailDiff={tail_diff_deg:.2f}deg rud={rud_deg:.2f}deg roll={info['roll_deg']:.2f}deg beta={info['beta_deg']:.2f}deg"


def test_oleo_drop(tables: AeroTables):
    # Wheel rests at y = -1.75 relative to origin -> start at y = 1.75, vy = -4.5 m/s
    sim = F35Sim(tables, 1.75, 0.0, 0.0, gear_down=True, fuel_kg=4200.0)
    sim.vel_w = (0.0, -4.5, 0.0)
    peak_g = 0.0
    peak_comp = 0.0
    bounces = 0
    was_contact = False
    ever_contact = False
    for _ in range(60 * 6):
        info = sim.step_frame({"pitch": 0.0, "roll": 0.0, "yaw": 0.0, "throttle": 0.0, "gear_down": True, "stovl_noz": 0.0})
        if not math.isfinite(sim.mat[3][1]) or not math.isfinite(sim.vel_w[1]):
            return False, "NaN/Inf in oleo drop"
        peak_g = max(peak_g, info["nz"])
        peak_comp = max(peak_comp, max(s.comp for s in sim.gear.struts))
        if sim.gear.wow:
            if ever_contact and not was_contact:
                bounces += 1
            ever_contact = True
            was_contact = True
        else:
            was_contact = False
    vy_f = sim.vel_w[1]
    ok = bounces <= 2 and peak_g < 5.5 and peak_comp < 0.55 and abs(vy_f) < 0.05 and abs(info["pitch_deg"]) < 3.0 and abs(info["roll_deg"]) < 1.0
    return ok, f"bounces={bounces} peak_G={peak_g:.2f}g max_stroke={peak_comp:.3f}m final_vy={vy_f:.4f}m/s pitch={info['pitch_deg']:.2f}deg roll={info['roll_deg']:.2f}deg"


def _cas_kt(sim):
    return airspeed_metrics(v_len(sim.vel_w), sample_isa(sim.mat[3][1]))[3] * MS_TO_KT


def run_accel_transition(tables, trace=False):
    sim = F35Sim(tables, 120.0, 0.0, 0.0, gear_down=False, fuel_kg=1800.0)
    sim.fbw.stovl_blend = 1.0
    sim.act.state["nozzle_deg"] = 90.0
    sim.act.state["fan_door"] = 1.0
    sim.prop = Propulsion(n1=98.0, n2=98.0)
    m = {"min_y": 1e9, "min_vy": 1e9, "max_aoa": 0.0, "max_p": 0.0, "max_r": 0.0, "min_nz": 9.0, "max_nz": 0.0}
    for f in range(60 * 40):
        cas = _cas_kt(sim)
        # Pilot slams STOVL lever to CTOL and gives full dry power; UCL owns the conversion
        t_cmd = 0.80 if cas < 240.0 else 0.60
        info = sim.step_frame({"pitch": 0.0, "roll": 0.0, "yaw": 0.0, "throttle": t_cmd, "gear_down": False, "stovl_mode": True, "stovl_noz": 0.0})
        if not math.isfinite(info["cas_kt"]):
            return None
        m["min_y"] = min(m["min_y"], sim.mat[3][1])
        m["min_vy"] = min(m["min_vy"], sim.vel_w[1])
        if info["cas_kt"] > 50.0:
            m["max_aoa"] = max(m["max_aoa"], abs(info["alpha_deg"]))
            m["min_nz"] = min(m["min_nz"], info["nz"])
            m["max_nz"] = max(m["max_nz"], info["nz"])
        m["max_p"] = max(m["max_p"], abs(info["pitch_deg"]))
        m["max_r"] = max(m["max_r"], abs(info["roll_deg"]))
        if trace and f % 120 == 0:
            print(f"  A t={f/60:5.1f} y={sim.mat[3][1]:6.1f} vy={sim.vel_w[1]:+5.2f} cas={info['cas_kt']:5.1f} aoa={info['alpha_deg']:+6.1f} pit={info['pitch_deg']:+5.1f} noz={sim.act.state['nozzle_deg']:5.1f} fan={sim.prop.fan_thrust/1e3:5.1f} nz={info['nz']:.2f}")
    m["end_cas"] = info["cas_kt"]
    m["end_noz"] = sim.act.state["nozzle_deg"]
    m["end_door"] = sim.act.state["fan_door"]
    return m


def run_decel_transition(tables, trace=False):
    # Established at 210 kt level at 120 m (CTOL), pilot selects STOVL + hover nozzle and reduces power
    atm = sample_isa(120.0)
    tas = 210.0 * KT_TO_MS / math.sqrt(atm["sigma"])
    sim = F35Sim(tables, 120.0, tas, 3.0, gear_down=False, fuel_kg=1800.0)
    sim.prop = Propulsion(n1=90.0, n2=92.0)
    m = {"min_y": 1e9, "max_aoa": 0.0, "max_p": 0.0, "max_r": 0.0}
    for f in range(60 * 130):
        cas = _cas_kt(sim)
        vy = sim.vel_w[1]
        h_err = 120.0 - sim.mat[3][1]
        if cas > 130.0:
            t_cmd = clamp(0.62 * (1.0 - clamp01((cas - 150.0) / 35.0)) + clamp(h_err * 0.02 - vy * 0.05, -0.10, 0.20), 0.0, 0.85)
        elif cas > 40.0:
            t_cmd = clamp(0.55 + h_err * 0.03 - vy * 0.10, 0.30, 0.80)
        else:
            t_cmd = clamp(0.72 + h_err * 0.05 - vy * 0.14, 0.40, 0.85)
        p_stick = clamp(h_err * 0.004 - vy * 0.05, -0.30, 0.30) if cas > 60.0 else 0.0
        info = sim.step_frame({"pitch": p_stick, "roll": 0.0, "yaw": 0.0, "throttle": t_cmd, "gear_down": False, "stovl_mode": True, "stovl_noz": 1.0})
        if not math.isfinite(info["cas_kt"]):
            return None
        m["min_y"] = min(m["min_y"], sim.mat[3][1])
        if info["cas_kt"] > 50.0:
            m["max_aoa"] = max(m["max_aoa"], abs(info["alpha_deg"]))
        m["max_p"] = max(m["max_p"], abs(info["pitch_deg"]))
        m["max_r"] = max(m["max_r"], abs(info["roll_deg"]))
        if trace and f % 480 == 0:
            print(f"  D t={f/60:5.1f} y={sim.mat[3][1]:6.1f} vy={vy:+5.2f} cas={info['cas_kt']:5.1f} aoa={info['alpha_deg']:+6.1f} pit={info['pitch_deg']:+5.1f} noz={sim.act.state['nozzle_deg']:5.1f} fan={sim.prop.fan_thrust/1e3:5.1f} thr={t_cmd:.2f}")
    m["end_cas"] = info["cas_kt"]
    m["end_noz"] = sim.act.state["nozzle_deg"]
    m["end_door"] = sim.act.state["fan_door"]
    return m


def test_stovl_hover_and_transition(tables: AeroTables, trace=False):
    # 30 s 6-DOF hover equilibrium @ 16,500 kg
    sim = F35Sim(tables, 20.0, 0.0, 0.0, gear_down=True, fuel_kg=1800.0)
    sim.fbw.stovl_blend = 1.0
    sim.act.state["nozzle_deg"] = 90.0
    sim.act.state["fan_door"] = 1.0
    sim.prop = Propulsion(n1=98.0, n2=98.0)
    max_pitch = max_roll = max_vz = 0.0
    h_int = 0.72
    for _ in range(60 * 30):
        h_err = 20.0 - sim.mat[3][1]
        vy = sim.vel_w[1]
        h_int = clamp(h_int + h_err * 0.018 * (1.0 / 60.0), 0.50, 0.82)
        t_cmd = clamp(h_int + h_err * 0.08 - vy * 0.14, 0.30, 0.82)
        info = sim.step_frame({"pitch": 0.0, "roll": 0.0, "yaw": 0.0, "throttle": t_cmd, "gear_down": True, "stovl_mode": True, "stovl_noz": 1.0})
        max_pitch = max(max_pitch, abs(info["pitch_deg"]))
        max_roll = max(max_roll, abs(info["roll_deg"]))
        max_vz = max(max_vz, abs(sim.vel_w[2]))
    hover_ok = abs(sim.mat[3][1] - 20.0) < 0.35 and max_pitch < 2.0 and max_roll < 1.0 and max_vz < 0.5

    a = run_accel_transition(tables, trace)
    d = run_decel_transition(tables, trace)
    if a is None or d is None:
        return False, "NaN in STOVL transition"
    a_ok = (a["min_y"] >= 108.0 and a["min_vy"] > -3.5 and a["max_aoa"] < 16.0 and a["max_p"] < 12.0 and a["max_r"] < 2.0
            and 0.80 <= a["min_nz"] and a["max_nz"] <= 1.30 and a["end_cas"] >= 230.0 and a["end_noz"] < 0.5 and a["end_door"] < 0.05)
    d_ok = (d["end_cas"] < 6.0 and d["end_noz"] >= 85.0 and d["end_door"] > 0.95 and d["min_y"] >= 95.0
            and d["max_p"] < 14.0 and d["max_r"] < 2.0 and d["max_aoa"] < 17.0)
    return hover_ok and a_ok and d_ok, (
        f"Hover y={sim.mat[3][1]:.2f}m p={max_pitch:.2f} r={max_roll:.2f} vz={max_vz:.2f} | "
        f"Accel minY={a['min_y']:.1f} minVy={a['min_vy']:.2f} aoa={a['max_aoa']:.1f} p={a['max_p']:.1f} r={a['max_r']:.2f} "
        f"nz=[{a['min_nz']:.2f},{a['max_nz']:.2f}] cas={a['end_cas']:.0f} noz={a['end_noz']:.1f} | "
        f"Decel cas={d['end_cas']:.1f} noz={d['end_noz']:.1f} door={d['end_door']:.2f} minY={d['min_y']:.1f} p={d['max_p']:.1f} r={d['max_r']:.2f} aoa={d['max_aoa']:.1f}"
    )


def test_coupling_and_fuzz(tables: AeroTables):
    mb = MassBalance(4200.0)
    p_dyn = Propulsion(n1=96.0, n2=98.0)
    w_test = (0.0, 0.0, 2.5)  # Pure roll rate
    gyro = v_cross(w_test, mb.mul_inertia(w_test))
    rotor = v_cross((1.2, 0.0, 0.0), p_dyn.rotor_h())
    coupling_ok = abs(gyro[0]) > 100.0 and abs(rotor[1]) > 100.0

    rng = random.Random(1337)
    aero = AeroModel(tables)
    for _ in range(2000):
        alt = rng.uniform(-500.0, 22000.0)
        tas = rng.uniform(0.0, 650.0)
        a = rng.uniform(-45.0, 100.0) * DEG2RAD
        b = rng.uniform(-40.0, 40.0) * DEG2RAD
        atm = sample_isa(alt)
        m, q, _, cas = airspeed_metrics(tas, atm)
        act = {"tail_l": rng.uniform(-0.45, 0.45), "tail_r": rng.uniform(-0.45, 0.45), "flap_l": rng.uniform(-0.45, 0.45), "flap_r": rng.uniform(-0.45, 0.45), "lef": rng.uniform(0.0, 0.5), "rud_l": rng.uniform(-0.5, 0.5), "rud_r": rng.uniform(-0.5, 0.5), "sb": rng.uniform(0.0, 1.0)}
        v_rel = (tas * math.sin(b), -tas * math.sin(a) * math.cos(b), tas * math.cos(a) * math.cos(b))
        fb, tb, cl, cd, cm = aero.evaluate(v_rel, (rng.uniform(-4, 4), rng.uniform(-4, 4), rng.uniform(-6, 6)), max(alt, 0.0), a, b, rng.uniform(-3, 3), tas, m, q, act, mb, rng.uniform(0, 1), 1.0 / 480.0)
        if not (is_finite_vec(fb) and is_finite_vec(tb) and math.isfinite(cl) and math.isfinite(cd) and math.isfinite(cm) and math.isfinite(cas)):
            return False, "Fuzz test NaN/Inf"
    return coupling_ok, f"Iyz_gyro_x={gyro[0]/1e3:.2f}kNm rotor_prec_y={rotor[1]/1e3:.2f}kNm fuzz=2000/2000 clean"


def main() -> int:
    tables = AeroTables()
    checks = [
        ("Benchmarks & ISA", *test_benchmarks_and_isa()),
        ("Trim 145kt @ 1,000ft (gear dn)", *test_60s_trim(tables, "145kt", 145.0, 1000.0, False, True)),
        ("Trim M0.85 @ 30,000ft", *test_60s_trim(tables, "M0.85", 0.85, 30000.0, True, False)),
        ("Trim M1.60 @ 40,000ft", *test_60s_trim(tables, "M1.60", 1.60, 40000.0, True, False)),
        ("Step Pulls (+7G & ~50deg AoA)", *test_step_pulls(tables)),
        ("Asymmetric Wing Pylon Store", *test_asymmetric_store(tables)),
        ("Oleo Drop 4.5 m/s", *test_oleo_drop(tables)),
        ("STOVL Hover & 0->250kt Trans", *test_stovl_hover_and_transition(tables)),
        ("3x3 Coupling, Rotor & Fuzz", *test_coupling_and_fuzz(tables)),
    ]
    all_ok = True
    for name, ok, msg in checks:
        print(f"[{'PASS' if ok else 'FAIL'}] {name}: {msg}")
        if not ok:
            all_ok = False
    if not all_ok:
        return 1
    print(f"\nALL {len(checks)}/{len(checks)} 480 Hz 6-DOF ENVELOPE CHECKS PASSED.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

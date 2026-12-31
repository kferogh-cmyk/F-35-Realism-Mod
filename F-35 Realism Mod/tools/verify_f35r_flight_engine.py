#!/usr/bin/env python3
"""Closed-loop 6-DOF numerical verification mirror of the F-35B clean-sheet flight engine.

Mirrors the exact equations in:
  * F35R_Atmosphere.c
  * F35R_MassProperties.c
  * F35R_AeroEngine.c
  * F35R_PropulsionEngine.c
  * F35R_LandingGearEngine.c
  * F35R_FlightControlSystem.c
  * F35R_FlightPhysicsEngine.c

Runs 6 multi-second closed-loop rigid-body 6-DOF flight scenarios:
  1. Static ground settlement & parking brakes (dt = 0.033 s, low FPS stability)
  2. CTOL takeoff roll & rotation (no tailstrike, no AutoGear)
  3. Up & Away 1g trim, +7g pull, 50 deg AoA limit, unrestricted 360 deg continuous roll
  4. Supersonic Mach 1.60 dash at 35,000 ft & Mach tuck trim compensation
  5. 3-Post STOVL hover trim, asymmetric GBU-12 roll trim, overweight sink & SRVL
  6. PRO mode post-stall departure (> 52 deg AoA + rudder)
"""
import math
import sys

GRAVITY = 9.81
DEG2RAD = math.pi / 180.0
RAD2DEG = 180.0 / math.pi
PI2 = 2.0 * math.pi
PI_HALF = 0.5 * math.pi

def clamp(x, lo, hi):
    return lo if x < lo else (hi if x > hi else x)

def smoothstep01(a, b, x):
    d = b - a
    if abs(d) < 1e-5:
        return 0.0
    t = clamp((x - a) / d, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)

def wrap_pi(a):
    while a > math.pi:
        a -= PI2
    while a < -math.pi:
        a += PI2
    return a

def vadd(a, b): return (a[0]+b[0], a[1]+b[1], a[2]+b[2])
def vsub(a, b): return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def vmul(a, s): return (a[0]*s, a[1]*s, a[2]*s)
def vdot(a, b): return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
def vcross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def vlen(a): return math.sqrt(vdot(a, a))
def vnorm(a):
    l = vlen(a)
    return (a[0]/l, a[1]/l, a[2]/l) if l > 1e-9 else (0.0, 0.0, 1.0)

def rodrigues(v, axis, angle):
    c = math.cos(angle)
    s = math.sin(angle)
    k = vnorm(axis)
    kd = vdot(k, v)
    kv = vcross(k, v)
    return (
        v[0]*c + kv[0]*s + k[0]*kd*(1.0-c),
        v[1]*c + kv[1]*s + k[1]*kd*(1.0-c),
        v[2]*c + kv[2]*s + k[2]*kd*(1.0-c),
    )

# Atmosphere (mirrors F35R_Atmosphere.c)
T0, P0, RHO0, A0 = 288.15, 101325.0, 1.225, 340.294
R_AIR, G0, LAPSE, BARO_EXP, G_OVER_R = 287.05287, 9.80665, 0.0065, 5.25588, 0.0341632
TROP_M, SQRT_GR = 11000.0, 20.0468
MS_TO_KTS = 1.943844

def get_temp_k(alt_m, sl_c=15.0):
    alt = clamp(alt_m, 0.0, 20000.0)
    tsl = clamp(sl_c + 273.15, 210.0, 360.0)
    return max(180.0, tsl - LAPSE * min(alt, TROP_M))

def get_press_pa(alt_m, sl_c=15.0, sl_p=101325.0):
    alt = clamp(alt_m, 0.0, 20000.0)
    tsl = clamp(sl_c + 273.15, 210.0, 360.0)
    if alt <= TROP_M:
        return sl_p * ((max(180.0, tsl - LAPSE * alt) / tsl) ** BARO_EXP)
    tt = max(180.0, tsl - LAPSE * TROP_M)
    pt = sl_p * ((tt / tsl) ** BARO_EXP)
    return pt * math.exp(-G_OVER_R * (alt - TROP_M) / tt)

def get_rho(alt_m, sl_c=15.0, sl_p=101325.0):
    return get_press_pa(alt_m, sl_c, sl_p) / (R_AIR * get_temp_k(alt_m, sl_c))

def get_sound(alt_m, sl_c=15.0):
    return SQRT_GR * math.sqrt(get_temp_k(alt_m, sl_c))

def tas_to_cas(tas, alt_m, sl_c=15.0, sl_p=101325.0):
    p = get_press_pa(alt_m, sl_c, sl_p)
    m = tas / max(get_sound(alt_m, sl_c), 200.0)
    if m <= 0.001:
        return 0.0
    if m <= 1.0:
        qc = p * ((1.0 + 0.2*m*m)**3.5 - 1.0)
    else:
        m2 = m*m
        qc = p * (((1.2*m2)**3.5) * ((6.0/(7.0*m2-1.0))**2.5) - 1.0)
    return A0 * math.sqrt(max(5.0 * ((qc/P0 + 1.0)**(2.0/7.0) - 1.0), 0.0))

def cas_to_tas(cas, alt_m, sl_c=15.0, sl_p=101325.0):
    if cas <= 0.05:
        return 0.0
    p = max(get_press_pa(alt_m, sl_c, sl_p), 100.0)
    a = max(get_sound(alt_m, sl_c), 200.0)
    mc = cas / A0
    qc = P0 * ((1.0 + 0.2*mc*mc)**3.5 - 1.0)
    ratio = qc / p + 1.0
    if ratio <= 1.892929:
        return math.sqrt(max(5.0*(ratio**(2.0/7.0) - 1.0), 0.0)) * a
    m = clamp(1.0 + 0.35*math.sqrt(max(ratio - 1.892929, 0.0)), 1.02, 2.6)
    for _ in range(6):
        m2 = m*m
        denom = 7.0*m2 - 1.0
        fv = ((1.2*m2)**3.5) * ((6.0/denom)**2.5)
        err = fv - ratio
        if abs(err) < 0.0005:
            break
        df = fv * (7.0/m - 35.0*m/denom)
        m = clamp(m - err/df, 1.001, 3.0)
    return m * a

class SimParams:
    empty_mass = 14729.0
    max_fuel = 6123.0
    wing_area = 42.7
    wing_span = 10.7
    mac = 4.6
    oswald_e = 0.76
    cd0_clean = 0.0195
    wave_peak = 0.029
    wave_sup = 0.021
    cl_alpha_sub = 3.15
    vortex_kv = 1.15
    cl0 = 0.08
    gear_cl_bonus = 0.28
    ge_lift = 0.14
    ge_ind_red = 0.25
    gear_cd0 = 0.028
    stovl_cd0 = 0.038
    thrust_mil = 120100.0
    thrust_ab = 182377.0
    thrust_hover = 180150.0
    placard_mach = 1.60
    placard_cas = 700.0
    nozzle_max = 95.0
    nozzle_full_b = 0.65
    fan_start = 0.05
    fan_end = 0.75
    hover_tau = 0.60
    hover_up = 5.0
    hover_dn = 2.5
    hover_lean = 0.012
    hover_att = 2.5
    hover_hold_g = 0.80
    hover_hold_max = 2.0
    fan_mdot_frac = 0.48
    fan_exit_v = 260.0
    suck_peak = 0.075
    fountain_g = 0.035
    hgi_base = 0.04
    hgi_tail = 0.055
    hgi_xw = 0.035
    pos_g_clean = 7.0
    pos_g_heavy = 5.5
    neg_g = -3.0
    max_aoa = 50.0
    max_roll_deg = 218.0
    roll_aoa0 = 18.0
    roll_span = 48.0
    spool_low = 0.26
    spool_mid = 0.68
    spool_ab = 0.45
    decel_dry = 0.45
    decel_ab = 0.85
    ab_delay = 0.22
    rundown = 0.18

FM = SimParams()

class State:
    def __init__(self, fuel=4000.0, alt=0.0, speed=0.0, gear_up=False, stovl=False, stores=None):
        self.right = (1.0, 0.0, 0.0)
        self.up = (0.0, 1.0, 0.0)
        self.fwd = (0.0, 0.0, 1.0)
        self.pos = (0.0, alt, 0.0)
        self.vel_w = (0.0, 0.0, speed)
        self.p = self.q = self.r = 0.0
        self.fuel = fuel
        self.stores = stores or [] # list of (mass, cd0, (x,y,z))
        self.gear_anim = 1.0 if gear_up else 0.0
        self.gear_up_cmd = gear_up
        self.stovl_cmd = stovl
        self.stovl_blend = 1.0 if stovl else 0.0
        self.door_open = 1.0 if stovl else 0.0
        self.fan_clutch = 1.0 if stovl else 0.0
        self.eng_cmd = True
        self.eng_start = 1.0
        self.rpm = 1.0 if stovl else (0.15 if speed < 5 else 0.65)
        self.n2 = 0.9 if stovl else 0.72
        self.ab_timer = 0.0
        self.pro = False
        self.air_brake = False
        self.bays_open = False
        self.in_thr = 0.5
        self.in_coll = 0.0
        self.in_pitch = 0.0
        self.in_roll = 0.0
        self.in_yaw = 0.0
        self.in_brake = False
        self.wow = False
        self.on_belly = False
        self.stab_l = self.stab_r = 0.0
        self.flap_l = self.flap_r = 0.0
        self.lef_l = self.lef_r = 0.0
        self.rud_l = self.rud_r = 0.0
        self.toe_in = 0.0
        self.bsm_p = 90.0 if stovl else 0.0
        self.bsm_p_cmd = self.bsm_p
        self.bsm_y = self.bsm_y_cmd = 0.0
        self.vavbn = self.vavbn_cmd = 0.0
        self.t_fan = self.t_fan_cmd = 0.0
        self.t_bsm = self.t_bsm_cmd = 0.0
        self.t_rpl = self.t_rpl_cmd = 0.0
        self.t_rpr = self.t_rpr_cmd = 0.0
        self.t_ctol = 0.0
        self.t_dry_max = 0.0
        self.hover_avail = 180150.0
        self.hover_dem = 0.5 if stovl else 0.0
        self.rotor_h = 0.0
        self.pitch_int = 0.0
        self.roll_int = 0.0
        self.hold_valid = False
        self.hold_pitch = 0.0
        self.hover_hold_alt = False
        self.hover_hold_y = alt
        self.hover_hold_hdg = False
        self.hover_hdg = 0.0
        self.claw = 0
        self.prev_claw = -1
        self.g_lim = False
        self.aoa_lim = False
        self.load_g = 1.0
        self.ncmd = 1.0
        self.aoa = self.beta = 0.0
        self.prev_aoa = self.prev_beta = 0.0
        self.beta_dot = 0.0
        self.wr_phase = 0.0
        self.pitch_rad = self.bank_rad = self.hdg_rad = self.gamma_rad = 0.0
        self.tas = self.cas = self.mach = self.qbar = 0.0
        self.rho = 1.225
        self.mass = 18000.0
        self.cg = (0.0, 2.15, 0.38)
        self.cg_mac = 23.9
        self.ixx, self.iyy, self.izz, self.ixz = 37800.0, 158400.0, 184200.0, 4850.0
        self.ext_cd0 = 0.0
        self.asym_roll = 0.0
        self.asym_yaw = 0.0
        self.aero_f = (0.0, 0.0, 0.0)
        self.aero_m = (0.0, 0.0, 0.0)
        self.prop_f = (0.0, 0.0, 0.0)
        self.prop_m = (0.0, 0.0, 0.0)
        self.gear_f_w = (0.0, 0.0, 0.0)
        self.gear_m = (0.0, 0.0, 0.0)
        self.strut_n = self.strut_l = self.strut_r = 0.0
        self.p_cmd = self.q_cmd = self.r_cmd = 0.0
        self.active_g = 7.0
        self.onspeed_deg = 11.5
        self.max_pitch_wow = 0.0
        self.max_bank = 0.0
        self.max_g = 0.0
        self.max_aoa_deg = 0.0
        self.roll_accum = 0.0
        self.prev_bank_u = 0.0
        self.total_drag = 0.0
        self.air_vel_b = (0.0, 0.0, speed)

    def w2b(self, w): return (vdot(w, self.right), vdot(w, self.up), vdot(w, self.fwd))
    def b2w(self, b):
        return (
            self.right[0]*b[0] + self.up[0]*b[1] + self.fwd[0]*b[2],
            self.right[1]*b[0] + self.up[1]*b[1] + self.fwd[1]*b[2],
            self.right[2]*b[0] + self.up[2]*b[1] + self.fwd[2]*b[2],
        )
    def rot_vel_b(self, d):
        dx, dy, dz = d
        return (self.r*dz + self.p*dy, self.q*dz - self.p*dx, -self.q*dy - self.r*dx)

def f2m(d, f):
    dx, dy, dz = d
    fx, fy, fz = f
    return (-dx*fy + dy*fx, dz*fy - dy*fz, dz*fx - dx*fz)

def update_mass(st):
    em = FM.empty_mass
    fk = clamp(st.fuel, 0.0, FM.max_fuel)
    pts = [
        (em, (0.0, 2.34, 0.38)),
        (fk*0.28, (0.0, 2.28, 1.55)),
        (fk*0.23, (-1.65, 2.30, -0.25)),
        (fk*0.23, (1.65, 2.30, -0.25)),
        (fk*0.26, (0.0, 2.22, -2.10)),
    ]
    st.ext_cd0 = 0.0
    st.asym_roll = 0.0
    st.asym_yaw = 0.0
    for sm, cd, sp in st.stores:
        pts.append((sm, sp))
        st.ext_cd0 += cd
        st.asym_roll += sm * sp[0]
        st.asym_yaw += cd * sp[0]
    m_tot = sum(p[0] for p in pts)
    cg = vmul((sum(p[0]*p[1][0] for p in pts), sum(p[0]*p[1][1] for p in pts), sum(p[0]*p[1][2] for p in pts)), 1.0/m_tot)
    ixxO = 37800.0
    iyyO = 158400.0
    izzO = 184200.0
    ixzO = 4850.0
    for m, (x, y, z) in pts:
        ixxO += m*(x*x + y*y)
        iyyO += m*(y*y + z*z)
        izzO += m*(x*x + z*z)
        ixzO -= m*z*y
    cx, cy, cz = cg
    st.mass = m_tot
    st.cg = cg
    st.cg_mac = ((1.48 - cz) / FM.mac) * 100.0
    st.ixx = max(22000.0, ixxO - m_tot*(cx*cx + cy*cy))
    st.iyy = max(90000.0, iyyO - m_tot*(cy*cy + cz*cz))
    st.izz = max(110000.0, izzO - m_tot*(cx*cx + cz*cz))
    st.ixz = clamp(ixzO + m_tot*cz*cy, -18000.0, 18000.0)

def compute_lift_slope(mach):
    if mach < 0.85:
        return FM.cl_alpha_sub / math.sqrt(max(1.0 - mach*mach, 0.25))
    if mach <= 1.02:
        p = FM.cl_alpha_sub / math.sqrt(1.0 - 0.85*0.85)
        return p + (FM.cl_alpha_sub*1.48 - p) * smoothstep01(0.85, 1.02, mach)
    return clamp(4.0 / math.sqrt(max(mach*mach - 1.0, 0.04)), 2.0, FM.cl_alpha_sub*1.48)

def compute_wave_drag(mach):
    if mach <= 0.88: return 0.0
    if mach <= 1.08: return FM.wave_peak * smoothstep01(0.88, 1.08, mach)
    return FM.wave_peak + (FM.wave_sup - FM.wave_peak) * smoothstep01(1.08, 1.60, mach)

def eval_panel_aero(alpha, cl_alpha, kv, stall_rad, cd0, k_ind, cd_max90):
    aa = min(abs(alpha), math.pi)
    eff_a, flip = (aa, 1.0) if aa <= PI_HALF else (math.pi - aa, -1.0)
    sa, ca = math.sin(eff_a), math.cos(eff_a)
    cl_pre = cl_alpha*sa*ca + kv*sa*sa*ca
    blend = smoothstep01(stall_rad, stall_rad + 0.34, eff_a)
    cl_flat = 1.12 * math.sin(2.0*eff_a)
    cl_mag = cl_pre*(1.0 - blend) + cl_flat*blend
    if eff_a > 0.05 and blend > 0.001:
        cl_mag = max(cl_mag, cl_flat*blend*0.92)
    cl = (-cl_mag * flip) if alpha < 0.0 else (cl_mag * flip)
    cd_ind = k_ind * cl_pre * cl_pre * (1.0 - 0.85*blend)
    cd_sep = cd_max90 * sa * sa * (0.28*smoothstep01(0.28, stall_rad, eff_a) + 0.72*blend)
    return cl, cd0 + cd_ind + cd_sep

def acc_panel(st, pos_l, n_b, area, q_sc, cl_a, kv, stall_r, cd0, k_ind, cd90, d_alpha, cl_bias, fsum, msum):
    off = vsub(pos_l, st.cg)
    vl = vadd(st.air_vel_b, st.rot_vel_b(off))
    vf, vn = vl[2], vdot(vl, n_b)
    v2 = vf*vf + vn*vn
    if v2 < 1.0:
        return fsum, msum
    ql = 0.5 * st.rho * v2 * q_sc
    vm = math.sqrt(v2)
    al = math.atan2(-vn, vf) + d_alpha
    cl, cd = eval_panel_aero(al, cl_a, kv, stall_r, cd0, k_ind, cd90)
    cl += cl_bias * clamp(1.0 - abs(al)/0.75, 0.0, 1.0)
    uf, un = vf/vm, vn/vm
    fl, fd = ql*area*cl, ql*area*cd
    cf = -fd*uf - fl*un
    cn = -fd*un + fl*uf
    fp = (n_b[0]*cn, n_b[1]*cn, n_b[2]*cn + cf)
    return vadd(fsum, fp), vadd(msum, f2m(off, fp))

def compute_aero(st):
    st.aero_f = (0.0, 0.0, 0.0)
    st.aero_m = (0.0, 0.0, 0.0)
    st.total_drag = 0.0
    if st.tas < 1.0:
        return
    m = st.mach
    cl_a = compute_lift_slope(m)
    gd = 1.0 - st.gear_anim
    ac_z = -0.38*smoothstep01(0.88, 1.25, m) + 0.09*smoothstep01(1.25, 1.60, m)
    ge_l = ge_i = 1.0
    if st.pos[1] < FM.wing_span:
        ge = clamp(1.0 - st.pos[1]/FM.wing_span, 0.0, 1.0) * (1.0 - 0.70*st.stovl_blend)
        ge_l = 1.0 + FM.ge_lift*ge
        ge_i = 1.0 - FM.ge_ind_red*ge
    ar = (FM.wing_span**2) / FM.wing_area
    k_ind = (1.0 / (math.pi*ar*FM.oswald_e)) * (1.0 + 0.52*smoothstep01(0.88, 1.35, m)) * ge_i
    fs, ms = (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
    nup = (0.0, 1.0, 0.0)
    bb = clamp(-st.beta*0.42, -0.14, 0.14)
    wr_e = smoothstep01(26.0, 35.0, abs(st.aoa)*RAD2DEG) * (1.0 - smoothstep01(45.0, 53.0, abs(st.aoa)*RAD2DEG))
    wr_l = wr_e * (0.095 if st.pro else 0.032) * math.sin(st.wr_phase) if wr_e > 0.001 else 0.0
    fs, ms = acc_panel(st, (-1.55, 2.36, 0.68+ac_z), nup, 11.8, ge_l, cl_a, FM.vortex_kv*(1+clamp(-st.beta*0.25,-0.18,0.18)), 0.628+bb, 0.002, k_ind, 1.18, wr_l*0.4, FM.cl0+wr_l, fs, ms)
    fs, ms = acc_panel(st, (1.55, 2.36, 0.68+ac_z), nup, 11.8, ge_l, cl_a, FM.vortex_kv*(1+clamp(st.beta*0.25,-0.18,0.18)), 0.628-bb, 0.002, k_ind, 1.18, -wr_l*0.4, FM.cl0-wr_l, fs, ms)
    fs, ms = acc_panel(st, (-3.65, 2.41, -0.18+ac_z), nup, 9.55, ge_l, cl_a*0.96, FM.vortex_kv*0.65, 0.56+clamp(st.lef_l*0.32,0,0.16)+bb*0.6, 0.002, k_ind*1.05, 1.15, st.flap_l*0.52+gd*0.055, FM.cl0*0.65, fs, ms)
    fs, ms = acc_panel(st, (3.65, 2.41, -0.18+ac_z), nup, 9.55, ge_l, cl_a*0.96, FM.vortex_kv*0.65, 0.56+clamp(st.lef_r*0.32,0,0.16)-bb*0.6, 0.002, k_ind*1.05, 1.15, st.flap_r*0.52+gd*0.055, FM.cl0*0.65, fs, ms)
    dw = 0.34 * clamp(st.aoa, -0.55, 0.72) * (1.0 - 0.35*smoothstep01(0.90, 1.40, m))
    eta_s = 0.94 - 0.24*smoothstep01(50.0, 70.0, abs(st.aoa)*RAD2DEG)*(1.0 - smoothstep01(72.0, 90.0, abs(st.aoa)*RAD2DEG))
    ss = clamp(cl_a*0.95, 2.4, 4.8)
    fs, ms = acc_panel(st, (-1.61, 2.42, -4.44), nup, 5.85, eta_s, ss, 0.38, 0.56, 0.003, 0.22, 1.12, -dw + st.stab_l*0.92, 0.0, fs, ms)
    fs, ms = acc_panel(st, (1.61, 2.42, -4.44), nup, 5.85, eta_s, ss, 0.38, 0.56, 0.003, 0.22, 1.12, -dw + st.stab_r*0.92, 0.0, fs, ms)
    v_eta = 0.92*(1.0 - 0.42*smoothstep01(34.0, 58.0, abs(st.aoa)*RAD2DEG))
    vs = clamp(cl_a*0.82, 1.8, 3.8)
    fs, ms = acc_panel(st, (-1.83, 3.55, -4.23), (0.906308, 0.422618, 0.0), 4.35, v_eta, vs, 0.15, 0.48, 0.002, 0.25, 1.15, -(st.rud_l+st.toe_in)*0.55, 0.0, fs, ms)
    fs, ms = acc_panel(st, (1.81, 3.54, -4.22), (0.906308, -0.422618, 0.0), 4.35, v_eta, vs, 0.15, 0.48, 0.002, 0.25, 1.15, -(st.rud_r-st.toe_in)*0.55, 0.0, fs, ms)
    cd_b = FM.cd0_clean + st.ext_cd0*(1+0.85*smoothstep01(0.88,1.18,m)) + compute_wave_drag(m) + (0.014 if st.bays_open else 0.0) + (0.135*(1-0.3*smoothstep01(0.85,1.25,m)) if st.air_brake else 0.0) + FM.stovl_cd0*st.door_open + FM.gear_cd0*gd + 0.0028*clamp(abs(st.asym_roll/2500.0), 0, 2)
    vu = vmul(st.air_vel_b, 1.0/max(st.tas, 1.0))
    fs = vadd(fs, vmul(vu, -st.qbar*FM.wing_area*cd_b))
    sb = math.sin(clamp(st.beta, -PI_HALF, PI_HALF))
    fs = (fs[0] - 0.34*st.qbar*FM.wing_area*sb*abs(sb) - 0.24*st.qbar*FM.wing_area*st.beta, fs[1], fs[2])
    qr = st.qbar * FM.wing_area
    vsf = max(st.tas, 15.0)
    ms = (
        ms[0] - qr*10.7*0.045*(st.p*10.7/(2*vsf)),
        ms[1] - qr*4.6*0.42*(st.q*4.6/(2*vsf)) + qr*4.6*0.032*(1-0.55*smoothstep01(0.92,1.25,m))*math.sin(2*st.aoa)*0.5,
        ms[2] - qr*10.7*0.095*(st.r*10.7/(2*vsf)) + qr*st.asym_yaw,
    )
    st.aero_f, st.aero_m = fs, ms
    st.total_drag = max(0.0, -vdot(fs, vu))

def compute_dry_max(alt_m, mach):
    delta = get_press_pa(alt_m) / P0
    theta = get_temp_k(alt_m) / T0
    return FM.thrust_mil * (max(delta, 0.02)**0.72) * clamp(max(theta, 0.55)**-0.55, 0.72, 1.18) * (1.0 + 0.18*mach*mach) * (1.0 - 0.34*max(0.0, mach - 0.88))

def compute_thrust_ctol(rpm, alt_m, mach, cas_ms, blend):
    if rpm <= 0.05: return 0.0
    dm = compute_dry_max(alt_m, mach)
    if rpm <= 1.0:
        t = dm * rpm * rpm
    else:
        delta = get_press_pa(alt_m) / P0
        theta = get_temp_k(alt_m) / T0
        dsi = 1.0 - 0.14*smoothstep01(1.35, 1.62, mach)
        am = FM.thrust_ab * (max(delta, 0.02)**0.68) * clamp(max(theta, 0.55)**-0.45, 0.76, 1.16) * dsi * (1.0 + 0.55*(max(mach, 0.0)**1.35))
        t = dm + (am - dm) * clamp((rpm - 1.0)*2.0, 0.0, 1.0)
    lim = min(1.0 - smoothstep01(FM.placard_mach, FM.placard_mach+0.06, mach), 1.0 - smoothstep01(FM.placard_cas, FM.placard_cas+25.0, cas_ms*MS_TO_KTS))
    noz = FM.nozzle_max * smoothstep01(0.0, FM.nozzle_full_b, blend) * DEG2RAD
    fan_a = smoothstep01(FM.fan_start, FM.fan_end, blend)
    return t * lim * clamp(math.cos(noz)*(1.0 - 0.30*fan_a), 0.0, 1.0)

def compute_hover_avail(st):
    delta = get_press_pa(st.pos[1]) / P0
    theta = get_temp_k(st.pos[1]) / T0
    agl = max(st.pos[1], 0.0)
    near_g = 1.0 - smoothstep01(0.0, 4.0, agl)
    suck = FM.suck_peak * clamp(smoothstep01(0.0, 4.0, agl)*(1.0-smoothstep01(5.0, 16.0, agl)) + 0.45*near_g, 0.0, 1.0)
    fount = FM.fountain_g * (1.0 - smoothstep01(0.0, 5.0, agl)) * (1.0 - smoothstep01(0.10, 0.32, abs(st.bank_rad)))
    bhgi = FM.hgi_base * (1.0 - smoothstep01(0.0, 3.5, agl))
    gef = clamp(1.0 - suck + fount - bhgi, 0.80, 1.04)
    return FM.thrust_hover * (max(delta, 0.02)**0.75) * clamp(max(theta, 0.55)**-0.65, 0.70, 1.16) * clamp(st.rpm, 0.0, 1.0) * gef

def step_sim(st, dt):
    sub = 3 if dt > 0.022 else (2 if dt > 0.012 else 1)
    sdt = dt / sub
    update_mass(st)
    for _ in range(sub):
        st.vel_b = st.w2b(st.vel_w)
        st.air_vel_b = st.vel_b
        st.tas = vlen(st.vel_w)
        st.rho = get_rho(max(st.pos[1], 0.0))
        st.mach = st.tas / max(get_sound(max(st.pos[1], 0.0)), 200.0)
        st.cas = tas_to_cas(st.tas, max(st.pos[1], 0.0))
        st.qbar = 0.5 * st.rho * st.tas * st.tas
        st.pitch_rad = math.asin(clamp(st.fwd[1], -1.0, 1.0))
        st.bank_rad = math.atan2(-vdot(st.right, (0,1,0)), vdot(st.up, (0,1,0)))
        st.hdg_rad = math.atan2(st.fwd[0], st.fwd[2])
        st.gamma_rad = math.asin(clamp(st.vel_w[1]/max(st.tas, 1.0), -1.0, 1.0))
        if st.tas > 1.5:
            vx, vy, vz = st.air_vel_b
            st.aoa = math.atan2(-vy, vz)
            st.beta = math.atan2(vx, max(math.sqrt(vy*vy + vz*vz), 0.5))
        else:
            st.aoa = st.beta = 0.0
        st.beta_dot = clamp((st.beta - st.prev_beta)/sdt, -4.0, 4.0)
        st.prev_aoa, st.prev_beta = st.aoa, st.beta
        st.wr_phase = (st.wr_phase + sdt*7.8) % PI2

        # Gear actuator (no AutoGear!)
        want_up = st.gear_up_cmd and not st.wow
        st.gear_anim = min(1.0, st.gear_anim + sdt/4.0) if want_up else max(0.0, st.gear_anim - sdt/4.0)

        # Spool & actuators
        tgt_rpm = 0.15 + 0.85*clamp(st.in_thr, 0.0, 1.0)
        if st.in_thr > 1.02 and st.stovl_blend < 0.04:
            tgt_rpm = 1.0 + (st.in_thr - 1.0)*5.0
        if st.stovl_blend > 0.05:
            tgt_rpm = max(tgt_rpm, clamp(st.hover_dem*1.15 + 0.12, 0.55 if st.wow else 0.85, 1.0))
        if tgt_rpm > 1.005 and st.rpm >= 0.96 and st.ab_timer < FM.ab_delay:
            st.ab_timer = min(FM.ab_delay, st.ab_timer + sdt)
            if st.ab_timer < FM.ab_delay: tgt_rpm = 1.0
        elif tgt_rpm <= 1.005:
            st.ab_timer = max(0.0, st.ab_timer - sdt*2.0)
        if tgt_rpm > st.rpm:
            ar = FM.spool_low if st.rpm < 0.65 else (FM.spool_ab if st.rpm >= 1.0 else FM.spool_mid)
            st.rpm += min(tgt_rpm - st.rpm, ar*sdt)
        elif tgt_rpm < st.rpm:
            dr = FM.decel_ab if st.rpm > 1.0 else FM.decel_dry
            st.rpm = max(0.0, st.rpm - min(st.rpm - tgt_rpm, dr*sdt))
        st.n2 = 0.62 + 0.38*clamp(st.rpm, 0, 1)
        st.fan_clutch = smoothstep01(FM.fan_start, FM.fan_end, st.stovl_blend)
        st.door_open = smoothstep01(0.0, 0.30, st.stovl_blend)
        st.rotor_h = 1850.0 * st.n2 * (1.0 - 0.65*st.fan_clutch)
        st.bsm_p += clamp(st.bsm_p_cmd - st.bsm_p, -42.0*sdt, 42.0*sdt)
        st.bsm_y += clamp(st.bsm_y_cmd - st.bsm_y, -36.0*sdt, 36.0*sdt)
        st.vavbn += clamp(st.vavbn_cmd - st.vavbn, -48.0*sdt, 48.0*sdt)
        tr = clamp(sdt*9.5, 0.0, 1.0)
        st.t_fan += (st.t_fan_cmd - st.t_fan)*tr
        st.t_bsm += (st.t_bsm_cmd - st.t_bsm)*tr
        st.t_rpl += (st.t_rpl_cmd - st.t_rpl)*tr
        st.t_rpr += (st.t_rpr_cmd - st.t_rpr)*tr

        # Propulsion forces (use pre-step rpm/actuators)
        st.hover_avail = compute_hover_avail(st)
        st.t_dry_max = compute_dry_max(max(st.pos[1], 0.0), st.mach) * (1.0 - 0.14*smoothstep01(1.35, 1.62, st.mach))
        tm = st.t_bsm
        if st.stovl_blend < 0.01:
            tm = compute_thrust_ctol(st.rpm, max(st.pos[1], 0.0), st.mach, st.cas, 0.0)
            st.t_bsm = tm
        nr, yr = st.bsm_p*DEG2RAD, st.bsm_y*DEG2RAD
        st.t_ctol = max(0.0, tm*math.cos(nr))
        pf, pm = (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
        f_bsm = (-tm*math.sin(yr), tm*math.sin(nr), tm*math.cos(nr)*math.cos(yr))
        z_bsm = -4.58 + 0.93*smoothstep01(0.0, 90.0, st.bsm_p)
        y_bsm = 2.42 - 0.57*smoothstep01(0.0, 90.0, st.bsm_p)
        pf, pm = vadd(pf, f_bsm), vadd(pm, f2m(vsub((0.0, y_bsm, z_bsm), st.cg), f_bsm))
        if st.t_fan > 1.0:
            vr = st.vavbn*DEG2RAD
            ff = (0.0, st.t_fan*math.cos(vr), -st.t_fan*math.sin(vr))
            pf, pm = vadd(pf, ff), vadd(pm, f2m(vsub((0.0, 1.55, 4.15), st.cg), ff))
        if st.stovl_blend > 0.01 and st.tas > 1.0:
            ram = clamp(((st.hover_avail*FM.fan_mdot_frac)/FM.fan_exit_v)*st.tas*st.fan_clutch, 0.0, 48000.0)
            fr = vmul(st.air_vel_b, -ram/st.tas)
            pf, pm = vadd(pf, fr), vadd(pm, f2m(vsub((0.0, 3.25, 3.60), st.cg), fr))
        if st.t_rpl > 1.0:
            frl = (st.t_rpl*0.087156, st.t_rpl*0.996195, 0.0)
            pf, pm = vadd(pf, frl), vadd(pm, f2m(vsub((-2.80, 2.33, -0.30), st.cg), frl))
        if st.t_rpr > 1.0:
            frr = (-st.t_rpr*0.087156, st.t_rpr*0.996195, 0.0)
            pf, pm = vadd(pf, frr), vadd(pm, f2m(vsub((2.80, 2.33, -0.30), st.cg), frr))
        st.prop_f, st.prop_m = pf, pm

        compute_aero(st)

        # Control laws (mirrors F35R_FlightControlSystem.c)
        cas_kts = st.cas * MS_TO_KTS
        t_g = clamp((st.mass - 21500.0)/4000.0, 0.0, 1.0)
        st.active_g = FM.pos_g_clean + (FM.pos_g_heavy - FM.pos_g_clean)*t_g
        st.onspeed_deg = clamp(11.0 + (st.mass - 16500.0)*0.00035, 10.5, 13.0)
        st.g_lim = st.aoa_lim = False
        if st.wow and st.stovl_blend < 0.35: mode = 0
        elif st.stovl_blend >= 0.35: mode = 3
        elif st.pro: mode = 4
        elif st.gear_anim < 0.5 and cas_kts < 220.0: mode = 2
        else: mode = 1
        if mode != st.prev_claw:
            if (st.prev_claw == 2 and mode == 1) or (st.prev_claw == 1 and mode == 2):
                st.hold_valid = False; st.pitch_int = 0.0
            if mode != 3:
                st.hover_hold_alt = st.hover_hold_hdg = False
            st.prev_claw = mode
        st.claw = mode
        st.t_fan_cmd = st.t_rpl_cmd = st.t_rpr_cmd = st.bsm_y_cmd = st.vavbn_cmd = st.hover_dem = 0.0
        st.bsm_p_cmd = 0.0
        st.t_bsm_cmd = st.t_ctol

        if mode == 0:
            st.hold_valid = False; st.pitch_int = 0.0
            pc = st.in_pitch * 11.0 * DEG2RAD if st.tas > 25.0 else 0.0
            pd = st.pitch_rad * RAD2DEG
            if st.tas > 25.0:
                if pd > 11.5 and pc > 0.0: pc = min(pc, (13.5 - pd)*DEG2RAD*2.2)
                if st.in_pitch <= 0.04 and pd > 1.0: pc = min(pc, -st.pitch_rad*1.4)
            st.q_cmd, st.p_cmd, st.r_cmd = pc, clamp(-st.bank_rad*1.8, -0.5, 0.5), st.in_yaw*0.45
        elif mode == 4:
            qsc = max(0.35, smoothstep01(1000.0, 11000.0, st.qbar))
            st.q_cmd = st.in_pitch * 1.35 * qsc
            st.p_cmd = st.in_roll * (FM.max_roll_deg*1.25*DEG2RAD) * qsc
            st.r_cmd = st.in_yaw * 0.85
        elif mode == 3:
            b = st.stovl_blend
            fan_a = smoothstep01(FM.fan_start, FM.fan_end, b)
            avail = max(st.hover_avail, 1.0)
            ffwd = vnorm((st.fwd[0], 0.0, st.fwd[2]))
            frgt = (ffwd[2], 0.0, -ffwd[0])
            if vdot(frgt, st.right) < 0: frgt = vmul(frgt, -1.0)
            cl_cmd = st.in_coll * (7.5 if st.in_coll >= 0 else 5.0)
            if abs(st.in_coll) < 0.02 and not st.wow and b > 0.90:
                if not st.hover_hold_alt and abs(st.vel_w[1]) < 0.6:
                    st.hover_hold_alt = True; st.hover_hold_y = st.pos[1]
                if st.hover_hold_alt:
                    cl_cmd = clamp((st.hover_hold_y - st.pos[1])*FM.hover_hold_g, -FM.hover_hold_max, FM.hover_hold_max)
            trc = smoothstep01(0.45, 0.92, b) * (1.0 - smoothstep01(28.0, 52.0, cas_kts))
            ax = clamp((-st.in_pitch*18.0 - vdot(st.vel_w, ffwd))/FM.hover_tau, -4.5, 4.5)*trc
            ay = clamp((st.in_roll*10.0 - vdot(st.vel_w, frgt))/FM.hover_tau, -4.2, 4.2)*trc
            az = clamp((cl_cmd - st.vel_w[1])/FM.hover_tau, -FM.hover_dn, FM.hover_up)
            fvr = clamp(st.mass*(GRAVITY + az) - st.aero_f[1]*math.cos(st.bank_rad), 0.0, avail)
            if st.wow and st.in_coll <= 0.04: fvr = 0.0
            srvl_p = 0.14*(1.0 - trc)*smoothstep01(0.82, 1.0, fvr/avail)
            pt = clamp(-ax*FM.hover_lean + srvl_p, -0.14, 0.18)
            bt = clamp(ay*FM.hover_lean*1.15, -0.16, 0.16)
            yt = st.in_yaw*0.65
            if abs(st.in_yaw) < 0.03 and b > 0.85 and not st.wow:
                if not st.hover_hold_hdg: st.hover_hold_hdg = True; st.hover_hdg = st.hdg_rad
                yt = clamp(wrap_pi(st.hover_hdg - st.hdg_rad)*1.4, -0.4, 0.4)
            st.q_cmd = clamp((pt - st.pitch_rad)*FM.hover_att, -0.9, 0.9)
            st.p_cmd = clamp((bt - st.bank_rad)*FM.hover_att, -1.1, 1.1)
            st.r_cmd = clamp(yt, -0.8, 0.8)
            p_err_h = st.p_cmd - st.p
            st.roll_int = clamp(st.roll_int + p_err_h*sdt, -0.8, 0.8)
            mp_r = st.iyy*(st.q_cmd - st.q)*3.8
            lr_r = st.ixx*(p_err_h*4.5 + st.roll_int*2.2) - st.cg[0]*fvr
            ny_r = st.izz*(st.r_cmd - st.r)*3.0
            zf = max(4.15 - st.cg[2], 1.5)
            zb = max(st.cg[2] - (-3.65), 1.5)
            cr = avail / 186400.0
            mf, mb, mrp = 89000.0*cr, 80000.0*cr, 8700.0*cr
            vn = fvr * fan_a
            rpb = clamp(vn*0.048, 0.0, mrp*0.65)
            rpd = clamp(lr_r/(2.0*2.80), -mrp*0.65, mrp*0.65)
            trpl, trpr = clamp(rpb+rpd, 0.0, mrp), clamp(rpb-rpd, 0.0, mrp)
            fmv = max(0.0, vn - (trpl + trpr))
            tf = clamp((fmv*zb + mp_r)/(zf + zb), 0.0, mf)
            tbv = clamp(fmv - tf, 0.0, mb)
            st.t_fan_cmd, st.t_bsm_cmd, st.t_rpl_cmd, st.t_rpr_cmd = tf, tbv, trpl, trpr
            if trc < 0.5 and b > 0.85:
                srvl_tilt = 18.0 * (1.0 - trc) * smoothstep01(35.0, 60.0, cas_kts) * clamp(st.in_thr, 0.25, 1.0)
                st.bsm_p_cmd = clamp(90.0 - srvl_tilt, 65.0, 95.0)
            else:
                st.bsm_p_cmd = 90.0
            st.vavbn_cmd = clamp(-ax*3.2, -10.0, 22.0)
            st.bsm_y_cmd = clamp(ny_r/max(tbv*zb, 15000.0)*RAD2DEG, -12.0, 12.0)
            st.hover_dem = clamp((tf+tbv+trpl+trpr)/avail, 0.0, 1.0)
        else:
            ve = max(st.tas, 35.0)
            qs = st.qbar * FM.wing_area
            cl_a = compute_lift_slope(st.mach)
            cl_max, _ = eval_panel_aero(FM.max_aoa*DEG2RAD, cl_a, FM.vortex_kv*0.85, 0.62, 0.01, 0.14, 1.15)
            cl_max = max(0.45, cl_max + FM.cl0 + FM.gear_cl_bonus*(1-st.gear_anim))
            n_av = clamp(qs*cl_max/(st.mass*GRAVITY), 1.2, st.active_g)
            ir = clamp(st.ixx/37800.0, 0.80, 1.55)
            qsc_r = max(0.35, smoothstep01(1200.0, 12000.0, st.qbar))
            aoa_sc = clamp(1.0 - max(0.0, abs(st.aoa)*RAD2DEG - FM.roll_aoa0)/FM.roll_span, 0.32, 1.0)
            tr_sc = 1.0 - 0.16*smoothstep01(0.88,1.05,st.mach)*(1-0.35*smoothstep01(1.08,1.35,st.mach))
            p_max = FM.max_roll_deg*DEG2RAD*qsc_r*aoa_sc*tr_sc/math.sqrt(ir)
            ps = st.in_roll * p_max
            asafe = clamp(st.aoa, -0.35, 0.87)
            rb_cmd, yc_cmd = ps*math.cos(asafe), ps*math.sin(asafe)
            if mode == 2:
                osr = st.onspeed_deg * DEG2RAD
                at = clamp(osr + st.in_pitch*((11.5 if st.in_pitch>=0 else 13.0)*DEG2RAD), -2*DEG2RAD, 22*DEG2RAD)
                ae = at - st.aoa
                st.pitch_int = clamp(st.pitch_int + ae*sdt, -0.25, 0.25)
                qc = ae*2.2 + st.pitch_int*0.85
            else:
                n1g = math.cos(st.pitch_rad)*math.cos(st.bank_rad)
                nzc = smoothstep01(230.0, 275.0, cas_kts)
                if abs(st.in_pitch) < 0.02:
                    if abs(st.bank_rad) < 1.15 and abs(st.pitch_rad) < 0.95:
                        if not st.hold_valid: st.hold_valid = True; st.hold_pitch = st.gamma_rad; st.pitch_int = 0.0
                        pe = st.hold_pitch - st.gamma_rad
                        st.pitch_int = clamp(st.pitch_int + pe*sdt, -0.06, 0.06)
                        nrq = n1g + clamp((pe*1.4 + st.pitch_int*0.4)*ve/GRAVITY, -0.8, 0.8)
                        qc = GRAVITY*(nrq - n1g)/ve
                    else:
                        st.hold_valid = False; st.pitch_int = 0.0; nrq = n1g; qc = 0.0
                else:
                    st.hold_valid = False
                    nrq = n1g + st.in_pitch*((n_av - n1g) if st.in_pitch > 0 else (n1g - FM.neg_g))
                    qc = (st.in_pitch*0.62)*(1.0-nzc) + (GRAVITY*(nrq-n1g)/ve + (nrq - st.load_g)*0.06)*nzc
                nrq = clamp(nrq, FM.neg_g, n_av)
                if nrq >= st.active_g - 0.15 and st.in_pitch > 0.12: st.g_lim = True
                if st.load_g > st.active_g - 0.65 and qc > 0.0:
                    qc *= clamp((st.active_g - st.load_g)/0.65, 0.0, 1.0); st.g_lim = True
                elif st.load_g < FM.neg_g + 0.5 and qc < 0.0:
                    qc *= clamp((st.load_g - FM.neg_g)/0.5, 0.0, 1.0)
                ad = st.aoa * RAD2DEG
                if ad > FM.max_aoa - 4.0 and qc > 0.0:
                    qc *= clamp((FM.max_aoa - ad)/4.0, 0.0, 1.0); st.aoa_lim = True
                if ad > FM.max_aoa and qc >= 0.0:
                    qc = -2.2*(st.aoa - FM.max_aoa*DEG2RAD); st.aoa_lim = True
            yr_c = yc_cmd + (st.in_yaw*0.24 - st.beta)*2.2 - st.beta_dot*0.45
            if st.tas > 30.0 and abs(st.in_yaw) < 0.05:
                yr_c += GRAVITY*math.sin(st.bank_rad)*math.cos(st.pitch_rad)/st.tas
            st.q_cmd, st.p_cmd, st.r_cmd = clamp(qc,-1.6,1.6), clamp(rb_cmd,-5.0,5.0), clamp(yr_c,-1.4,1.4)

        # NDI aero surface mixer
        qs_m = max(st.qbar*FM.wing_area, 1200.0)
        cl_am = clamp(compute_lift_slope(st.mach), 2.0, 4.8)
        es = 0.92 - 0.28*smoothstep01(48.0, 68.0, abs(st.aoa)*RAD2DEG)
        ve_t = 0.92*(1.0 - 0.42*smoothstep01(34.0, 58.0, abs(st.aoa)*RAD2DEG))
        m_de = max(qs_m*(11.70/42.7)*cl_am*0.87*es*max(st.cg[2]+4.44, 2.5), 2500.0)
        l_da = max(qs_m*(19.1/42.7)*cl_am*0.50*3.65, 2500.0)
        n_dr = max(qs_m*(8.70/42.7)*cl_am*0.45*ve_t*max(st.cg[2]+4.23, 2.5), 2500.0)
        if mode == 0 and st.tas <= 25.0:
            sc, fd, rc = -st.in_pitch*0.25, st.in_roll*0.28, st.in_yaw*0.35
            st.pitch_int = 0.0
        else:
            kp, kr, ky = (5.0, 5.8, 3.6) if mode == 4 else (7.8, 8.4, 5.2)
            if mode != 3:
                st.pitch_int = clamp(st.pitch_int*(1.0-sdt*0.25) + (st.q_cmd-st.q)*sdt, -0.50, 0.50)
            stab_avg = 0.5*(st.stab_l + st.stab_r)
            m_unk = st.aero_m[1] + st.prop_m[1] + m_de*stab_avg
            if mode == 0 and st.tas > 52.0 and st.in_pitch > 0.05:
                m_unk += st.gear_m[1]*0.72
            m_des = st.iyy*(kp*(st.q_cmd-st.q) + 4.5*st.pitch_int)
            mr = (m_des - st.prop_m[1]*0.65) if mode == 4 else (m_des - m_unk*0.85)
            lr = st.ixx*kr*(st.p_cmd-st.p)
            nr_m = st.izz*ky*(st.r_cmd-st.r)
            bl = 1.0 - 0.35*smoothstep01(45000.0, 95000.0, st.qbar)
            sc = clamp(-mr/m_de, -0.523599*bl, 0.523599*bl)
            fd = clamp(lr/l_da, -0.436332*bl, 0.436332*bl)
            rc = clamp(nr_m/n_dr, -0.523599*bl, 0.523599*bl)
            if mode == 4:
                sc = clamp(sc*0.35 - st.in_pitch*0.523599*0.85, -0.523599, 0.523599)
                rc = clamp(rc*0.45 + st.in_yaw*0.523599*0.70, -0.523599, 0.523599)
        drp = max((0.24*(1-st.gear_anim) if st.gear_anim<0.5 else 0.0), 0.34*st.stovl_blend)
        lft = max(clamp(st.aoa*0.92, 0, 0.471239), 0.38*st.stovl_blend)
        td = clamp(fd*0.45, -0.22, 0.22)
        mr_a = 80.0*DEG2RAD*sdt
        st.stab_l += clamp(clamp(sc+td,-0.523599,0.523599)-st.stab_l, -mr_a, mr_a)
        st.stab_r += clamp(clamp(sc-td,-0.523599,0.523599)-st.stab_r, -mr_a, mr_a)
        st.flap_l += clamp(clamp(drp+fd,-0.436332,0.523599)-st.flap_l, -mr_a, mr_a)
        st.flap_r += clamp(clamp(drp-fd,-0.436332,0.523599)-st.flap_r, -mr_a, mr_a)
        st.rud_l += clamp(rc-st.rud_l, -mr_a, mr_a)
        st.rud_r += clamp(rc-st.rud_r, -mr_a, mr_a)
        st.lef_l += clamp(lft-st.lef_l, -mr_a*0.6, mr_a*0.6)
        st.lef_r += clamp(lft-st.lef_r, -mr_a*0.6, mr_a*0.6)

        # 3-strut oleo-pneumatic gear
        st.wow = False
        gw_f = (0.0, 0.0, 0.0)
        gw_m = (0.0, 0.0, 0.0)
        if st.gear_anim < 0.25:
            for nm, wloc, sh, strk, brk in [
                ("n", (0.0, 0.0, 5.73), 0.16, 0.42, 0.0),
                ("l", (-1.90, 0.0, -0.78), 0.42, 0.48, 1.0 if st.in_brake else 0.0),
                ("r", (1.90, 0.0, -0.78), 0.42, 0.48, 1.0 if st.in_brake else 0.0),
            ]:
                top_y = st.pos[1] + st.right[1]*(wloc[0]) + st.up[1]*(wloc[1]+strk) + st.fwd[1]*(wloc[2])
                bot_y = st.pos[1] + st.right[1]*(wloc[0]) + st.up[1]*(wloc[1]-0.04) + st.fwd[1]*(wloc[2])
                if bot_y <= 0.0 and top_y > 0.0:
                    st.wow = True
                    frac = top_y / (top_y - bot_y)
                    comp = clamp((strk+0.04)*(1.0-frac), 0.0, strk)
                    c01 = comp / strk
                    ms_sh = st.mass * sh
                    k0 = (ms_sh * GRAVITY) / 0.12
                    f_sp = k0 * comp * (1.0 + 1.8*c01*c01)
                    rcb = vsub((wloc[0], wloc[1]+comp, wloc[2]), st.cg)
                    va_w = st.b2w(vadd(st.vel_b, st.rot_vel_b(rcb)))
                    vc = -va_w[1] / max(st.up[1], 0.30)
                    cb = 2.0*0.68*math.sqrt(k0*ms_sh) * (0.55 if vc < 0 else 1.0)
                    fn = clamp(f_sp + min(cb, 0.45*ms_sh/sdt)*vc, 0.0, st.mass*GRAVITY*4.5)
                    vl_w = vdot(va_w, st.fwd)
                    va_lat = vdot(va_w, st.right)
                    sl = math.atan2(va_lat, abs(vl_w)+0.6)
                    lc = 0.92*fn
                    flat = -math.sin(1.45*math.atan(2.8*sl))*lc*0.65 + clamp(-va_lat*ms_sh*0.38/sdt, -lc, lc)*0.35
                    mu = 0.018 + (0.72*brk if brk > 0.01 else 0.0)
                    if brk > 0.05 and math.sqrt(vl_w*vl_w+va_lat*va_lat) < 0.35:
                        fl = clamp(-vl_w*ms_sh*0.45/sdt, -mu*fn, mu*fn)
                        flat = clamp(-va_lat*ms_sh*0.45/sdt, -lc, lc)
                    else:
                        fl = -clamp(vl_w*3.5, -1.0, 1.0)*mu*fn
                    fw = vadd(vadd(vmul(st.up, fn), vmul(st.right, flat)), vmul(st.fwd, fl))
                    gw_f = vadd(gw_f, fw)
                    gw_m = vadd(gw_m, f2m(rcb, st.w2b(fw)))
                    if nm == "n": st.strut_n = c01
                    elif nm == "l": st.strut_l = c01
                    else: st.strut_r = c01
        st.gear_f_w, st.gear_m = gw_f, gw_m

        tf_b = vadd(st.aero_f, st.prop_f)
        tm_b = vadd(vadd(st.aero_m, st.prop_m), st.gear_m)
        tf_w = vadd(st.b2w(tf_b), gw_f)

        # RK2 rotational update
        def r_acc(p, q, r):
            rl = tm_b[0] + (st.iyy-st.izz)*q*r + st.ixz*p*q
            rm = tm_b[1] + (st.izz-st.ixx)*r*p + st.ixz*(r*r-p*p) - st.rotor_h*r
            rn = tm_b[2] + (st.ixx-st.iyy)*p*q - st.ixz*q*r + st.rotor_h*q
            det = max(st.ixx*st.izz - st.ixz*st.ixz, 1.0)
            return (st.izz*rl + st.ixz*rn)/det, rm/st.iyy, (st.ixz*rl + st.ixx*rn)/det

        p0, q0, r0 = st.p, st.q, st.r
        pd1, qd1, rd1 = r_acc(p0, q0, r0)
        pd2, qd2, rd2 = r_acc(p0+pd1*sdt, q0+qd1*sdt, r0+rd1*sdt)
        st.p = clamp(p0 + 0.5*(pd1+pd2)*sdt, -12.0, 12.0)
        st.q = clamp(q0 + 0.5*(qd1+qd2)*sdt, -8.0, 8.0)
        st.r = clamp(r0 + 0.5*(rd1+rd2)*sdt, -8.0, 8.0)

        a_w = (tf_w[0]/st.mass, tf_w[1]/st.mass - GRAVITY, tf_w[2]/st.mass)
        st.vel_w = vadd(st.vel_w, vmul(a_w, sdt))
        st.pos = vadd(st.pos, vmul(st.vel_w, sdt))
        aR = vcross(st.up, st.right)
        aP = vcross(st.fwd, st.up)
        aY = vcross(st.fwd, st.right)
        omega_w = vadd(vadd(vmul(aR, st.p), vmul(aP, st.q)), vmul(aY, st.r))
        ol = vlen(omega_w)
        if ol > 1e-6:
            ang = ol * sdt
            st.right = vnorm(rodrigues(st.right, omega_w, ang))
            st.up = vnorm(rodrigues(st.up, omega_w, ang))
            st.fwd = vnorm(vcross(st.right, st.up))
            st.up = vnorm(vcross(st.fwd, st.right))

        g_inst = vdot(tf_w, st.up) / (st.mass * GRAVITY)
        st.load_g += (g_inst - st.load_g) * clamp(sdt*8.0, 0.0, 1.0)
        if st.wow:
            st.max_pitch_wow = max(st.max_pitch_wow, abs(st.pitch_rad)*RAD2DEG)
        st.max_bank = max(st.max_bank, abs(st.bank_rad)*RAD2DEG)
        st.max_g = max(st.max_g, st.load_g)
        st.max_aoa_deg = max(st.max_aoa_deg, st.aoa*RAD2DEG)
        if abs(st.p) > 0.2:
            st.roll_accum += abs(st.p) * sdt * RAD2DEG

def test1_ground():
    st = State(fuel=3800.0, alt=0.30, speed=0.0)
    st.in_thr = 0.0; st.in_brake = True
    for _ in range(int(6.0/0.033)):
        step_sim(st, 0.033)
    ok = st.wow and abs(st.pitch_rad*RAD2DEG) < 2.0 and vlen(st.vel_w) < 0.05 and st.strut_n > 0.05 and st.strut_l > 0.05
    print(f"[T1 Ground]  {'PASS' if ok else 'FAIL'} | y={st.pos[1]:.3f}m pitch={st.pitch_rad*RAD2DEG:.2f}deg spd={vlen(st.vel_w):.3f}m/s comp(N/L/R)={st.strut_n:.2f}/{st.strut_l:.2f}/{st.strut_r:.2f}")
    return ok

def test2_takeoff():
    st = State(fuel=3500.0, alt=0.10, speed=0.0)
    st.in_thr = 1.10; st.rpm = 0.65
    lifted = False
    lift_cas = 0.0
    for i in range(int(18.0/0.016)):
        cas_k = st.cas * MS_TO_KTS
        if cas_k > 130.0 and not lifted:
            st.in_pitch = 0.85
        elif lifted:
            st.in_pitch = 0.15
        step_sim(st, 0.016)
        if not lifted and not st.wow and st.pos[1] > 1.5:
            lifted = True; lift_cas = st.cas*MS_TO_KTS
    ok = lifted and 115.0 <= lift_cas <= 185.0 and st.max_pitch_wow <= 14.0 and st.gear_anim < 0.01
    print(f"[T2 Takeoff] {'PASS' if ok else 'FAIL'} | lift_cas={lift_cas:.1f}kt maxWowPitch={st.max_pitch_wow:.2f}deg gearAnim={st.gear_anim:.2f} alt={st.pos[1]:.1f}m")
    return ok

def test3_ua_maneuvers():
    # 3a: Level 1g trim at 350 KCAS, 10k ft
    alt = 3048.0
    v = cas_to_tas(350.0/MS_TO_KTS, alt)
    st = State(fuel=3200.0, alt=alt, speed=v, gear_up=True)
    st.in_thr = 0.62
    for _ in range(int(5.0/0.016)):
        step_sim(st, 0.016)
    trim_q = abs(st.q * RAD2DEG)
    ok_trim = trim_q < 2.0 and abs(st.load_g - 1.0) < 0.25

    # 3b: Full aft stick +7g pull at 450 KCAS
    v450 = cas_to_tas(450.0/MS_TO_KTS, alt)
    st2 = State(fuel=3200.0, alt=alt, speed=v450, gear_up=True)
    st2.in_thr = 1.0; st2.rpm = 1.0; st2.in_pitch = 1.0
    for _ in range(int(3.0/0.016)):
        step_sim(st2, 0.016)
    ok_g = 6.2 <= st2.max_g <= 7.65

    # 3c: Low-speed full aft stick 50 deg AoA limiter
    v160 = cas_to_tas(160.0/MS_TO_KTS, alt)
    st3 = State(fuel=2800.0, alt=alt, speed=v160, gear_up=True)
    st3.in_thr = 1.0; st3.rpm = 1.0; st3.in_pitch = 1.0
    for _ in range(int(5.0/0.016)):
        step_sim(st3, 0.016)
    ok_aoa = 45.0 <= st3.max_aoa_deg <= 55.0

    # 3d: Continuous unrestricted 360 deg roll
    st4 = State(fuel=3000.0, alt=alt, speed=v, gear_up=True)
    st4.in_thr = 0.85; st4.rpm = 0.85; st4.in_roll = 1.0
    for _ in range(int(2.6/0.016)):
        step_sim(st4, 0.016)
    ok_roll = st4.roll_accum > 340.0 and st4.max_bank > 150.0

    ok = ok_trim and ok_g and ok_aoa and ok_roll
    print(f"[T3 UA FBW]  {'PASS' if ok else 'FAIL'} | trim_q={trim_q:.2f}deg/s g={st.load_g:.2f} | pullMaxG={st2.max_g:.2f} | aoaMax={st3.max_aoa_deg:.1f}deg | roll={st4.roll_accum:.0f}deg maxBank={st4.max_bank:.0f}deg")
    return ok

def test4_supersonic():
    alt = 10668.0 # 35,000 ft
    v = 1.48 * get_sound(alt)
    st = State(fuel=3000.0, alt=alt, speed=v, gear_up=True)
    st.in_thr = 1.10; st.rpm = 1.10
    for _ in range(int(18.0/0.02)):
        step_sim(st, 0.02)
    ok = 1.54 <= st.mach <= 1.66 and abs(st.pitch_rad*RAD2DEG) < 8.0
    print(f"[T4 M1.60]   {'PASS' if ok else 'FAIL'} | M={st.mach:.3f} cas={st.cas*MS_TO_KTS:.1f}kt pitch={st.pitch_rad*RAD2DEG:.2f}deg q={st.q*RAD2DEG:.2f}deg/s")
    return ok

def test5_stovl():
    # 5a: 16,800 kg balanced hover
    st = State(fuel=2071.0, alt=25.0, speed=0.0, stovl=True)
    st.t_fan = st.t_fan_cmd = 82000.0; st.t_bsm = st.t_bsm_cmd = 76000.0; st.t_rpl = st.t_rpr = 3500.0
    for _ in range(int(6.0/0.016)):
        step_sim(st, 0.016)
    ok_hov = abs(st.pos[1] - 25.0) < 0.8 and abs(st.pitch_rad*RAD2DEG) < 4.0 and st.t_fan > 60000 and st.t_bsm > 55000

    # 5b: Asymmetric GBU-12 on left wing (v_store_02)
    st2 = State(fuel=2071.0, alt=25.0, speed=0.0, stovl=True, stores=[(277.0, 0.009, (-3.50, 1.78, -0.75))])
    st2.t_fan = 82000.0; st2.t_bsm = 76000.0; st2.t_rpl = st2.t_rpr = 3500.0
    for _ in range(int(5.0/0.016)):
        step_sim(st2, 0.016)
    ok_asym = abs(st2.bank_rad*RAD2DEG) < 2.5 and st2.t_rpl > st2.t_rpr + 500.0

    # 5c: Overweight 20,500 kg hover sinks physically
    st3 = State(fuel=5771.0, alt=50.0, speed=0.0, stovl=True)
    st3.in_coll = 1.0
    st3.t_fan = 88000.0; st3.t_bsm = 79000.0; st3.t_rpl = st3.t_rpr = 5000.0
    for _ in range(int(3.0/0.016)):
        step_sim(st3, 0.016)
    ok_ovwt = st3.vel_w[1] < -0.3

    # 5d: SRVL at 62 KCAS supports overweight 20,000 kg jet (full MIL power + wing lift)
    st4 = State(fuel=5271.0, alt=50.0, speed=62.0/MS_TO_KTS, stovl=True)
    st4.in_coll = 1.0
    st4.in_thr = 1.0
    st4.t_fan = 85000.0; st4.t_bsm = 78000.0; st4.t_rpl = st4.t_rpr = 4000.0
    for _ in range(int(3.0/0.016)):
        step_sim(st4, 0.016)
    ok_srvl = st4.vel_w[1] > -1.5 and st4.vel_w[1] > st3.vel_w[1] + 3.0

    ok = ok_hov and ok_asym and ok_ovwt and ok_srvl
    print(f"[T5 STOVL]   {'PASS' if ok else 'FAIL'} | hovY={st.pos[1]:.2f}m p={st.pitch_rad*RAD2DEG:.2f}deg LF/3B={st.t_fan/1000:.1f}/{st.t_bsm/1000:.1f}kN | asymB={st2.bank_rad*RAD2DEG:.2f}deg rp={st2.t_rpl/1000:.2f}/{st2.t_rpr/1000:.2f}kN | ovwtVy={st3.vel_w[1]:.2f} | srvlVy={st4.vel_w[1]:.2f}")
    return ok

def test6_pro_departure():
    alt = 4500.0
    v = cas_to_tas(170.0/MS_TO_KTS, alt)
    st = State(fuel=2800.0, alt=alt, speed=v, gear_up=True)
    st.pro = True; st.in_thr = 1.0; st.rpm = 1.0; st.in_pitch = 1.0; st.in_yaw = 1.0
    for _ in range(int(5.0/0.016)):
        step_sim(st, 0.016)
    no_nan = not any(math.isnan(x) for x in (st.pos[1], st.aoa, st.p, st.q, st.r, st.beta))
    ok = no_nan and st.max_aoa_deg > 52.0 and (abs(st.p) > 0.25 or abs(st.r) > 0.25)
    print(f"[T6 PRO Dep] {'PASS' if ok else 'FAIL'} | maxAoA={st.max_aoa_deg:.1f}deg p={st.p*RAD2DEG:.1f} r={st.r*RAD2DEG:.1f} beta={st.beta*RAD2DEG:.1f}deg")
    return ok

def main():
    results = [
        test1_ground(),
        test2_takeoff(),
        test3_ua_maneuvers(),
        test4_supersonic(),
        test5_stovl(),
        test6_pro_departure(),
    ]
    passed = sum(1 for r in results if r)
    print(f"\nSUMMARY: {passed}/{len(results)} closed-loop 6-DOF tests passed")
    return 0 if all(results) else 1

if __name__ == "__main__":
    sys.exit(main())

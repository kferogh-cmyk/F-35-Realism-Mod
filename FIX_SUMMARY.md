# F-35B Remediation Summary (`HEATBLUR_GAP_AUDIT.md` — M1 to M8)

- **Checkpoint:** `6a37d0b Pre-audit-fix checkpoint` (backup branch `pre-audit-fix-backup`).
- **Execution Mode:** Single-writer sequential execution M1 → M8 via `FIX_TRACKER.md`.
- **Workbench Boundary:** No fabricated `.xob`, `.edds`, or `.rdb` binaries and no invented sequential `.meta` GUIDs. Manual Workbench imports remain documented in `WORKBENCH_TODO.md`.

## Milestones Completed (`FIX_TRACKER.md`: 8/8 `[x]`)
- **M1 — Input, HOTAS Axes & Dead Bindings:** Added `NegativeValue 1` on opposing flight keys (`KC_W`, `KC_A`, `KC_Q`), incremental keyboard throttle (`KC_LSHIFT`/`KC_LCONTROL`), `joystick0` analog axes with `InputFilterDeadzone`, weapon/countermeasure/jettison bindings (`chimeraInputCommon.conf`, `keyBindingMenu.conf`), `System.IsConsoleApp()` guard in `PollPilotInput()`, and wired all 5 previously dead actions (`F35_ToggleDebugTelemetry`, `F35R_CycleDropTanks`, `F35R_JettisonDropTanks`, `F35R_CycleEotsPalette`, `F35R_ToggleSelfLase`).
- **M2 — Weapons, Audio, 23 VFX & Dynamic RCS Bridge:** Verified exact signatures read-only from Driftusy `data.pak`. Registered EFM jets in `COC_F35_FlightComponent.s_aJets` (restoring dynamic RCS). Kept Driftusy physics/HUD/38 prompts disabled on EFM jets while bridging `COC_F35_WeaponsComponent` (cycling, flares, gun/fire respecting Master Arm), `COC_F35_Audio`, `COC_F35_Details` (23 `.ptc` VFX, instantiated in `EOnInit` for zero per-frame allocs), real `efm_liftfan_door` animation, and `m_fVolume01` modulation via `FWS_Volume` + `efm_audio_vol` signal.
- **M3 — Multiplayer Authority, RPC Routing & Server Safety:** Fixed client-originated `RplRcver.Broadcast` in `F35EFM_ReplicationComponent.c` with `RpcAsk_SendSnapshot` server relay, added angular-velocity dead-reckoning (`IntegrateBasisMatrix`) and `owner.Update()` on proxies. Added reliable `RplRcver.Server` RPCs on `F35R_ElectricalBusComponent.c` (`RpcAsk_SetBatteryOn`) and `F35R_SystemsManagerComponent.c` (`RpcAsk_SwitchCmd` covering Battery, IPP, Engine, Canopy, Park Brake, Lights, Master Arm, Bays, Gear, STOVL, HYD B Isol, Fuel Dump).
- **M4 — Flight Dynamics, STOVL, Aero/Propulsion & Gear:** Lowered default spawn fuel to hover-capable `2600 kg` (`F35B_EFM.et`, `F35B_DCS.et`, `F35EFM_ControllerComponent.c`). Updated `F35EFM_Propulsion.c` (`SL_STOVL_TOTAL_N = 185000.0`, 46/46/8 split, M1.6 DSI recovery lapse, forward inlet ram/spillage drag, HGI EGT rise), `F35EFM_Actuators.c` (3BSM `38 deg/s` = 95° in 2.5 s, `SetHydBIsolated()` keeping `Step` at 16 params), `F35EFM_LandingGear.c` (oleo `P0/V0` tuned for ~55–60% static sag, wheel angular velocity, slip ratio, anti-skid modulation, brake heat/fade), 4-mode STOVL IFPC state machine, and wired `SYS_HYD_B_ISOL` + `F35R_DropTankComponent` mass/CD0/jettison `SetStoreAttached`.
- **M5 — Real Damage Model, Structural Limits & 2-Step Ejection:** Added `EvaluateDamageAndExceedances()` in `F35EFM_ControllerComponent.c` mutating all 12 `F35EFM_DamageState` fields from `SCR_DamageManagerComponent` health loss plus sustained G (`+7.2/-3.2G`), overspeed (`qbar > 68 kPa`), EGT overtemp (`> 950 C`), and hard-landing sink (`> 5.5 m/s`), plus `IsAirframeBurning()`. Upgraded `ID_HANDLE_EJECT` to a real 2-step sequence with `RpcAsk_ExecuteEjection()` ejecting the pilot with upward impulse. Added G-slump camera shake and `SOUND_COC_F35_GSUIT`/`GSTRAIN` triggers in `F35R_TactileFeedback.c`.
- **M6 — Avionics, Live PCD/TSD, EOTS, Electrical/ECS & `.emat` Fix:** Fixed `F35R_StandbyDisplay.emat` conflicting GUID `CE9253778DD8FBDE` → `{3DC7C8A918E3F4A5}` (`glass.gamemat`). Fixed `SetBrightnessMode(int)` no-op in `F35R_TouchscreenPCD.c`, wired live RWR level (`GetMaxRwrLevel()`) and EOTS status onto `TSD`. Upgraded `F35R_ElectricalBusComponent.c` with amp loads, 38 Ah battery drain/recharge, gen load %, multi-stage FLCS/avionics BIT (`GetBitStatusLabel()`), dual-half PCD power & SFD fallback. Coupled `GetObogsPct()` to engine N2 bleed air.
- **M7 — Unified Zero-Drift Verification Suite:** Removed stale `Tools/F35_EFM_Verify/verify_physics.py`. Synced `verify_envelope.py` 1:1 with updated `.c` constants (`SL_STOVL_TOTAL_N = 185000.0`, 3BSM `38 deg/s`, oleo `P0/V0`, M1.6 DSI lapse). Expanded `audit_enforce.py` to verify input polarity/`joystick0`, server-relayed RPCs, and `.emat` GUID hygiene.
- **M8 — Final Verification:** All 3 scripts executed and exited with code `0`.

## `git diff --stat`
```text
 .../Cockpit/Materials/F35R_StandbyDisplay.emat     |   2 +-
 .../Configs/System/chimeraInputCommon.conf         | 142 +++-
 .../Configs/System/keyBindingMenu.conf             |  40 ++
 .../Prefabs/Vehicles/Air/F35B/F35B_DCS.et          |   2 +-
 .../Prefabs/Vehicles/Air/F35B/F35B_EFM.et          |   2 +-
 .../Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c   |  11 +
 .../Game/F35R/Cockpit/F35R_TactileFeedback.c       |  13 +
 .../Game/F35R/Cockpit/F35R_TouchscreenPCD.c        |  31 +-
 .../Game/F35R/Power/F35R_ElectricalBusComponent.c  | 114 +++-
 .../F35R/Systems/F35R_SystemsManagerComponent.c    | 248 ++++++-
 .../Game/F35R/Weapons/F35R_DriftusyOverrides.c     |  90 ++-
 .../Game/F35R/Weapons/F35R_DropTankComponent.c     |  28 +
 .../Scripts/Game/F35_EFM/F35EFM_Actuators.c        |  14 +-
 .../Game/F35_EFM/F35EFM_ControllerComponent.c      | 230 ++++++-
 .../Scripts/Game/F35_EFM/F35EFM_LandingGear.c      |  43 +-
 .../Scripts/Game/F35_EFM/F35EFM_Propulsion.c       |  26 +-
 .../Game/F35_EFM/F35EFM_ReplicationComponent.c     |  64 +-
 Tools/F35_EFM_Verify/audit_enforce.py              |  17 +
 Tools/F35_EFM_Verify/verify_envelope.py            |  17 +-
 Tools/F35_EFM_Verify/verify_physics.py             | 734 ---------------------
 20 files changed, 1053 insertions(+), 815 deletions(-)
```

## Verification Results (All Exit Code 0)
- `python3 Tools/F35_EFM_Verify/audit_enforce.py` → **PASS** (13 files, 0 legacy refs, 0 hot-path allocations, 0 syntax bleed, 0 TODO/STUBs, all 480 Hz + M7 invariants verified)
- `python3 Tools/F35_EFM_Verify/audit_cockpit.py` → **PASS** (5/5 cockpit gates, 0 errors)
- `python3 Tools/F35_EFM_Verify/verify_envelope.py` → **PASS (9/9)**:
  - **Benchmarks & ISA:** `empty=14700kg S=42.7m2 MIL=120.1kN AB=182.4kN Hover=185.0kN ISA_err=0.0659%`
  - **Trim 145kt @ 1,000ft (gear dn):** `AoA=13.66deg tail=2.55deg D=27.5kN AB=192.3kN max_dAoA=0.63deg max_|Nz-1|=0.043g`
  - **Trim M0.85 @ 30,000ft:** `AoA=2.85deg tail=0.27deg D=25.8kN AB=120.5kN max_dAoA=0.05deg max_|Nz-1|=0.017g`
  - **Trim M1.60 @ 40,000ft:** `AoA=1.98deg tail=-1.66deg D=61.1kN AB=108.6kN max_dAoA=0.06deg max_|Nz-1|=0.032g`
  - **Step Pulls:** `+7G peak=7.26g steady=6.87g span=0.18g` | `AoA peak=48.2deg steady=46.5deg span=0.5deg`
  - **Asymmetric Wing Pylon Store:** `flapDiff=0.71deg tailDiff=0.40deg rud=-0.99deg roll=0.02deg beta=-0.00deg`
  - **Oleo Drop 4.5 m/s:** `bounces=0 peak_G=3.73g max_stroke=0.490m final_vy=0.0001m/s pitch=-0.00deg roll=-0.00deg`
  - **STOVL Hover & Transition:** `Hover y=20.00m p=0.49° r=0.00° vz=0.48` | `Accel minY=113.6 minVy=-1.06 aoa=9.6° p=10.9° r=0.13° nz=[0.88,1.04] cas=302 noz=0.0°` | `Decel cas=1.1 noz=90.0° door=1.00 minY=112.8 p=8.5° r=0.03° aoa=9.1°`
  - **3×3 Coupling, Rotor & Fuzz:** `Iyz_gyro_x=-21.35kNm rotor_prec_y=-4.23kNm fuzz=2000/2000 clean`

## Deferred Manual Steps
See `WORKBENCH_TODO.md` (import 6 `.fbx` → `.xob`, 14 `.png` → `.edds`, regenerate `.meta` / `resourceDatabase.rdb`, compile `Shift+F7`, and live in-game verification).

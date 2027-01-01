# F-35B DCS Realism Mod — Agent Handoff Document

> **Purpose:** Complete, self-contained onboarding brief for a new AI agent resuming work in a fresh conversation. Everything below is grounded in actual files, verified `.pak` symbols, and static/numerical checks run up to **2026-12-30**.

---

## 1. Project Identity, Paths & Hard Constraints

| Item | Value |
| --- | --- |
| **Target Engine** | Arma Reforger / Enfusion Engine **`1.9.0.42`** |
| **Mod ID / Title** | `F35RealismMod` / `F-35 Realism Mod` |
| **Mod GUID** | `6B3B3C924F396A07` |
| **Project Root** | `/home/goth/Documents/ArmA Reforger F-35 DCS Like/F-35 Realism Mod` |
| **Installed Addons Root** | `/home/goth/ArmaReforgerMods/addons` (all 7 in-scope dependencies are Workshop-packed `data.pak` PAC1 IFF archives — **do not raw-`grep` binaries**; parse `FILE` chunk entries with Python and `zlib.decompress(raw[off:off+csize], 15)`) |
| **Base Aircraft Prefab** | `{6DF6451D806DFCCD}Prefabs/Vehicles/COC_F35B/COC_F35B_Base.et` |
| **DCS Child Prefab** | `{FF3CE595ACCC77A9}Prefabs/Vehicles/Air/F35B/F35B_DCS.et` (ID `6B3B3C924F396A10`) |

### In-Scope Dependencies (`addon.gproj`)

| GUID | Mod Name | Role / Notes |
| --- | --- | --- |
| `58D0FB3206B6F859` | Arma Reforger Base Game | Required base dependency |
| `6F35B2C0C0F35B01` | **Driftusy F-35** (`COC_F35B`) | Base airframe, flight/VTOL controller, weapons, PCD/HMD, PilotFx, cockpit panel assets, Betty `SOUND_COC_F35_VO_*` voice events |
| `6892AB0669DF29AA` | **Radar Development Framework (RDF)** | AN/APG-81 AESA radar, Barracuda RWR, `RDF_RadarNetworkComponent`, `RDF_RadarDatalinkComponent` / `RDF_RadarDatalinkHub` MADL track sharing, scatterer/RCS registry (*Apache-2.0, built on `1.8.0.13`*) |
| `6A48B5AFEAF2488C` | **GTG Thermal Framework** | Live climate/temperature API (`GTG_ThermalClimate`) & FLIR `.emat` materials |
| `6A48B52029EA0F9A` | **SOFLAM Integration Core** | 4-digit buddy/self-lasing registry & shared thermal palette (`GTG_SOFLAM_VisionShared`) |
| `696EABC620F5193C` | **Flight Warning Systems (FWS)** | GPWS/TCAS/stall/system tones — **APL-SA license: strictly reference as a dependency / prefab attributes / `FWS_AircraftState` & `FWS_AudioRouter` subclasses; NEVER copy or derive FWS source files** |
| `8DAB76C8038C74B6` | **TACAN - Tactical Air Nav** | Live beacon navigation (*built on `1.8.0.13`*) |
| `6A3B3046377F6809` | **F-35 Gen III HMDS Helmet** | Integrated with `COC_F35_HMD` helmet detection (`Helmet_GenIII` badge + optional `m_bRequireHmdsHelmet` gate) (*built on `1.8.0.10`*) |

> **Removed unused dependency:** MFD Framework (`64EE818E08AFCF94`) was removed from `addon.gproj` because the touchscreen PCD extends `COC_F35_PCD` directly.

### Out-of-Scope Mods (NEVER Couple Into `.gproj` or Scripts)
- **Kova x ATAK** suite (`Kova x ATAK`, `Plugin Core`, `3D Map`) — APL-ND
- **XRK - JTAC Systems** (`6ACB01C7BA62F94A`) and its dependencies (**Attachment Framework**, **Attachment Framework-Core**, **NV-System**)

### Enfusion / Enforce Script Engineering Rules (Strictly Enforced)
- **No `modded enum`**
- **No `static ref` tables**
- **No `?:` ternary operators** (use `if`/`else` or helper functions such as `SelCol`/`SelStr`)
- **No `Math.Exp`** (undefined in Enfusion `1.9.0.42` Game script module — use `Math.Pow(2.718281828459045, x)`)
- **No C-style enum casts** like `(EF35R_PowerState)(intExpr)` (use `if`/`else` returning enum literals)
- **Stay well below 64 local variables + parameters per function** (Enfusion Enforce Script hard cap)
- **No dynamic `new vector[n]`** for `MeshObject.UpdateVerts` (use fixed-size local arrays)
- **Do NOT re-declare `[RplRpc(...)]`** on `override` RPC methods (verified pattern in `RHS-StatusQuo` / `NV-System`)
- **Use `%%` inside `string.Format(...)`** to emit a literal `%` (verified standard across `FWS`, `C-130J`, `IPSK`)
- **Use `ScriptInvokerInt2`** when invoking with 2 `int` arguments (`ScriptInvokerInt` takes 1)
- **Keep `Simulate()` 100% deterministic** across server and pilot client (no RNG/local-only forces) so multiplayer prediction stays synchronized
- **Strict vanilla isolation:** every `modded class` override gates on `F35R_*` components so vanilla Driftusy `COC_F35B_CAS.et` jets remain completely unaffected
- **Dedicated-server hygiene:** guard local-only UI, overlays, 3D cockpit meshes, and drop-tank meshes with `!System.IsConsoleApp()`

---

## 2. Complete File & Architecture Inventory (22 Source/Config Files + `resourceDatabase.rdb`, +​ `tools/` & `docs/`)

| File | Lines / Size | Primary Classes / Role |
| --- | ---: | --- |
| `addon.gproj` | 22 lines | Project descriptor; base + 8 in-scope dependencies; PC/Console/HEADLESS configs |
| `resourceDatabase.rdb` | 1,701 bytes | **Stale** (missing 4 newer scripts; Workbench `1.9.0.42` auto-regenerates on open) |
| `Prefabs/Vehicles/Air/F35B/F35B_DCS.et` | 604 lines | Inherited child prefab overriding `COC_F35_FlightComponent`, `COC_F35_WeaponsComponent` (`m_iGunMax 220`, 8 real-world loadouts), `ActionsManagerComponent` (`F35R_PcdTouchAction`, `F35R_RightPanelSwitchAction`), attaching all `F35R_*` and FWS components |
| `Scripts/Game/F35R/Power/F35R_ElectricalBusComponent.c` | 293 lines | `EF35R_PowerState`, `F35R_ElectricalBusComponent` — replicated `OFF -> BATT -> IPP -> MAIN_GEN`, cold-and-dark spawn, Master Arm WoW interlock, friendly-fire flag, event invokers |
| `Scripts/Game/F35R/Flight/F35R_Atmosphere.c` | 228 lines | `F35R_Atmosphere` — non-standard thermodynamic & hypsometric atmosphere (0–20,000 m), live world diurnal temp & thermal QNH, PA/DA inversions, live world wind with BL shear + aloft growth + Ekman veer |
| `Scripts/Game/F35R/Flight/F35R_FlightModelComponent.c` | 873 lines | `F35R_FlightModelComponent` — DCS 6-DOF aero (Polhamus vortex lift `Kv=1.15`, Sears-Haack wave drag, Wieselsberger ground effect, `CY_beta`, vortex-burst & sideslip drag, Mach tuck), dynamic mass/wing-store inertia, F135-PW-600 propulsion & non-linear spool, weight-limited STOVL, non-FFB HOTAS tuning attributes/curves/detent, weight-adaptive On-Speed AoA, live telemetry |
| `Scripts/Game/F35R/Flight/F35R_NonFfbFeedback.c` | 136 lines | `modded class COC_F35_PilotFx` — suppresses legacy `speed/340` buffet; runs 0.09 s DCS non-FFB buffet engine (AoA ladder, true-Mach shock, G-LIM/AoA-LIM micro-bumps, virtual MIL detent click + AB kick, speedbrake/bay `qBar` rumble, high-G tremor, runway/gun recoil) |
| `Scripts/Game/F35R/Systems/F35R_SystemsManagerComponent.c` | 734 lines | `F35R_SystemsManagerComponent` — 10 Hz backend simulation replicated via 2 ints (`m_iSysFlags` defaulting to `SYS_GEN_AUTO`, `m_iAvionicsPacked`): 270 V / 28 V bus, Dual Hyd A/B (`4000 PSI`), ECS/PTMS/OBOGS, OAT-coupled PAO/EGT, Oil, Nozzle, Lift-Fan SHP, Fuel Dump (`18 kg/s`), Total-Fuel Bingo, Laser Code (`1688`), TACAN (`44X`), Steerpoint, BIT, ICAS Master Caution + local chime, auto-start/shutdown sync |
| `Scripts/Game/F35R/Cockpit/F35R_RightCockpitPanel.c` | 555 lines | `F35R_RightCockpitPanel` — 3D right-console clickable switch panel (`RP_O = "0.365 2.622 6.617"`) with 8 animated levers, Fuel Dump flip guard, green/amber LEDs, cyan look-at frame |
| `Scripts/Game/F35R/Cockpit/F35R_TouchscreenPCD.c` | 1,233 lines | `F35R_PcdHotspot`, `modded class COC_F35_PCD` — interactive 4-portal `1600×624` PCD touchscreen with exact two-triangle Möller–Trumbore UV raycast (0.0 px error), 8 pages (`TSD`, `ENG`, `SYS`, `SMS`, `NAV`, `EOTS`, `EFI`, `BIT`), responsive `compact = (y1 - y0) < 320.0` layouts, live RDF plots/RWR spokes/MADL wingmen, live TACAN BRG/DME, live `OAT`/`QNH`/`PA`/`DA`/`Ps`/`WND`, loadout & drop-tank controls |
| `Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c` | 488 lines | `modded class COC_F35_HMD` — SOFLAM laser diamond + off-boresight cue arrow, CCIP fall line/pipper, CCRP TTR, PA On-Speed AoA E-Bracket & Navy/USMC indexer (`^`/`O`/`v`), STOVL VL envelope, telemetry strip (`M`, `CAS`, `AOA`, `G`, `CLAW`, `THR`, `WND`, `PS`), priority `RWR LOCK`/`TRK`, `G-LOC`, `HYPOXIA`, flashing `BINGO FUEL` |
| `Scripts/Game/F35R/Actions/F35R_CockpitActions.c` | 149 lines | `F35R_PcdTouchAction`, `F35R_RightPanelSwitchAction` — first-person local-effect triggers dispatching server-authoritative RPCs |
| `Scripts/Game/F35R/Warnings/F35R_FwsAircraftStateComponent.c` | 88 lines | `F35R_FwsAircraftStateComponent : FWS_AircraftState` — APL-SA compliant FWS bridge suppressing false alarms when cold & dark |
| `Scripts/Game/F35R/Warnings/F35R_PhysiologyComponent.c` | 201 lines | `F35R_PhysiologyComponent` — client-only G-LOC, redout, and OBOGS hypoxia overlay (zero network traffic) |
| `Scripts/Game/F35R/Sensors/F35R_SensorSuiteComponent.c` | 348 lines | `F35R_SensorSuiteComponent` — 4 Hz RDF AN/APG-81 AESA radar, Barracuda RWR, and 3D aspect/elevation/bowtie/configuration/external-store/wavelength stealth RCS; caches `m_Weapons` |
| `Scripts/Game/F35R/Sensors/F35R_DynamicRcsOverride.c` | 46 lines | `modded class RDF_RadarScanner` — injects per-radar viewing-angle & wavelength RCS before every external RDF scan |
| `Scripts/Game/F35R/Weapons/F35R_DriftusyOverrides.c` | 1,512 lines | `modded class COC_F35_FlightComponent` & `modded class COC_F35_WeaponsComponent` — friendly fire, bus/STOVL interlocks, zero-lag HOTAS input (`ReadInput`/`StickSpring`/`Deadzone`/`PackInput`), G-LOC hands-off, `RpcAsk_Ready`/`Shutdown`/`Service` hooks, full `F35R_SimulateDCS` loop (atmosphere, wind, inertia, non-linear spool, aero, CLAW UA/PA/STOVL/PRO + stability-axis roll + bumpless transitions, speed-scheduled NWS, 100%-MIL VL margin telemetry), stores mass/drag/RCS & loadout cycling |
| `Scripts/Game/F35R/Weapons/F35R_LoadoutCatalog.c` | 159 lines | `F35R_LoadoutCatalog` — real-world F-35B store mass, external `CD0`, and X-band RCS penalties (0.0 for internal bays) |
| `Scripts/Game/F35R/Weapons/F35R_DropTankComponent.c` | 469 lines | `F35R_DropTankComponent` — normal (`+3.60 m²`) & faceted stealth (`+0.36 m²`) 460-gal underwing drop tanks, fuel transfer (`12 kg/s`), procedural 3D meshes, ground-service refill, wreck auto-cleanup, local jettison clunk/jolt |
| `Scripts/Game/F35R/Weapons/F35R_EotsLaserComponent.c` | 211 lines | `F35R_EotsLaserComponent` — 4 Hz SOFLAM laser spot polling, GTG thermal palette sync (`WHOT`/`BHOT`/`IRON`/`RAIN`), wind- & density-compensated CCIP solver, closing-speed-gated CCRP solver |
| `Scripts/Game/F35R/Weapons/F35R_LaserGuidanceOverride.c` | 38 lines | `modded class COC_F35_GuidedStore` — GBU-12/32 homing into SOFLAM 4-digit codes with `0.45 s` bay-clearance uncage delay and `Dot > 0.45` forward seeker cone |
| `Configs/System/chimeraInputCommon.conf` | 35 lines | **New (Session 1)** — `F35R_DebugContext` (priority 10) + `F35_ToggleDebugTelemetry` action (keyboard `KC_F10`, gamepad `view`+`thumb_right`). |
| `Configs/System/keyBindingMenu.conf` | 15 lines | **New (Session 1)** — rebindable category `F35R_DCS` ("F-35 DCS Realism") entry for `F35_ToggleDebugTelemetry`. |
| `tools/validate_f35r_static.py` | — | **New (Session 1)** — static validator: brace balance, Enforce banned constructs, locals+params cap, GUID tokens. |
| `docs/SESSION1_FLIGHT_UI_PLAN.md` | — | **New (Session 1)** — Track 1/Track 2 plan, root causes, tuning constants, verification checklist. |
| `Scripts/Game/F35R/Cockpit/F35R_ClickableCockpit.c` | 448 lines | **New (Session 2)** — local-only DCS cursor-mode raycaster: mouse screen-to-world ray, physical switch spheres, PCD UV hit, click/wheel dispatch, auto-disable guards. |
| `Scripts/Game/F35R/Cockpit/F35R_CockpitHotspots.c` | 254 lines | **New (Session 2, auto-generated)** — exact Blender-exported 3D hotspot vectors, radii, action/lookup switches from `docs/cockpit_hotspots.json`. |
| `docs/cockpit_hotspots.json` | — | **New (Session 2)** — Blender `PIVOT_*` Empty coordinate manifest (23 hotspots + 4 PCD corners, Enfusion jet-local). |
| `docs/SESSION2_COCKPIT_PLAN.md` | — | **New (Session 2)** — Phase 0 audit, Blender/Enfusion findings, clickable architecture, Workbench import steps. |
| `docs/F35R_Cockpit_PilotPOV_Day.png`, `..._Night.png` | — | **New (Session 2)** — inspected pilot-eye Blender viewport renders (daylight + NVG night). |
| `Assets/Vehicles/F35B_DCS/Cockpit/Meshes/*.fbx` | 5 files | **Updated/new (Session 2)** — `PCD_Assembly`, `RightPanel`, `LeftPanel`, `GlareShield`, `SeatControls`. |
| `Assets/Vehicles/F35B_DCS/Cockpit/Materials/F35R_{GuardRed,RotaryKnob,EjectHandle}.emat` | 3 files | **New (Session 2)** — MatPBRBasic stubs for new switch guard, knurled rotary, yellow D-loop. |

---

## 3. Summary of Completed Systems & Changes

### Phase 1 — Base Override, Friendly Fire & Electrical Bus
- Inherited `F35B_DCS.et` from Driftusy's `COC_F35B_Base.et`.
- Re-enabled realistic friendly fire (`COC_Side()` returns `null`, `QueryFriendly()` returns `true` when `m_bEnableFriendlyFire` is on).
- Replicated cold-start state machine (`OFF -> BATT -> IPP -> MAIN_GEN`), Master Arm WoW squat-switch interlock, and avionics power gating.

### Phase 2 & Clickable 3D Cockpit
- Replicated backend systems (`F35R_SystemsManagerComponent`) packed into **2 ints** (`m_iSysFlags`, `m_iAvionicsPacked`) at 10 Hz.
- Modeled 3D right-console panel (`F35R_RightCockpitPanel`) with 8 clickable animated levers, Flip Guard on Fuel Dump, LED indicators, and cyan look-at highlight.
- Interactive 4-portal `1600×624` PCD touchscreen (`F35R_TouchscreenPCD`) using exact two-triangle Möller–Trumbore UV raycasting (`0.0 px` error) with responsive compact layouts for half-height portals (`SMS`, `EOTS`, `NAV`) and 8 switchable pages (`TSD`, `ENG`, `SYS`, `SMS`, `NAV`, `EOTS`, `EFI`, `BIT`).

### Phase 3 & 4 — Warnings, Physiology, Sensors & 3D Aspect Stealth RCS
- APL-SA compliant FWS bridge (`F35R_FwsAircraftStateComponent`) wired to `FWS_AudioRouter`, `GPWS_Component`, `TCAS_Component`, `FWS_StallComponent`, and `FWS_SystemTonesComponent` on `F35B_DCS.et`.
- Client-side G-LOC / redout / OBOGS hypoxia overlay (`F35R_PhysiologyComponent`), with unconscious pilot **hands-off control incapacitation** in `PackInput` so Auto-GCAS can recover the jet.
- RDF AN/APG-81 AESA radar, Barracuda RWR spokes, MADL wingman markers (`s_aJets`), and per-radar **3D viewing-angle + elevation + bowtie + bay/STOVL door + external store/drop-tank + wavelength RCS** via `modded class RDF_RadarScanner.Scan`.

### Phase 5 & 6 — EOTS, SOFLAM, Dynamic Loadouts, Drop Tanks & HMDS
- 8 real-world F-35B loadouts configured in `F35B_DCS.et` with accurate mass, drag, and X-band RCS penalties (`F35R_LoadoutCatalog`).
- Normal cylindrical (`+3.60 m²`) and faceted RAM stealth (`+0.36 m²`) 460-gal underwing drop tanks with fuel transfer, procedural 3D meshes, ground-service refill, wreck cleanup, and jettison audio/shake feedback.
- SOFLAM 4-digit buddy-lasing GBU-12/32 homing (`0.45 s` uncage delay, `Dot > 0.45` cone), GTG thermal palette sync, wind/density-compensated CCIP solver, and closing-speed-gated CCRP solver (`closingGs >= 15 m/s`).
- Gen III HMDS overlay with SOFLAM diamond/off-boresight cue, CCIP/CCRP cues, Navy/USMC Power Approach E-Bracket & AoA Indexer (`^`/`O`/`v`), STOVL VL envelope, `CLAW`/`THR`/`WND`/`PS` strip, priority RWR/G-LOC/HYPOXIA banners, and flashing `BINGO FUEL`.

### Non-Standard Atmosphere & Non-FFB HOTAS Flight Model
- **Atmosphere (`F35R_Atmosphere.c`):**
  - Live diurnal sea-level ambient temp from `GTG_ThermalClimate.GetAirMin()` / `GetAirMax()` + `TimeAndWeatherManagerEntity.GetTimeOfTheDay()` (trough 03:00, peak 15:00).
  - Thermal synoptic sea-level pressure (`-45 Pa/K` around 15 °C).
  - Tropospheric lapse (`0.0065 K/m`, 0–11 km) + isothermal stratosphere (11–20 km), exact **hypsometric barometric pressure** coupled to `slTempC`, ideal-gas density `P/(R*T)`, inverted ISA `PA` & `DA` (via `Math.Log`).
  - Live world wind (`GetWindSpeed()`, `GetWindDirection()`) with surface boundary-layer shear (`0.65× → 1.0×` over 0–100 m AGL), aloft growth (up to `1.45×` at 10 km), and Ekman veering (`+12°` over 1 km AGL).
  - Inspector override block `F35R Environment` (`m_bUseWorldEnvironment`, `m_fOverrideSlTempC`, `m_fOverrideSlPressureHpa`).
  - Propulsion & STOVL scale with pressure ratio `delta` and temperature ratio `theta` (hot-day derating, cold-day boost).
- **Non-FFB HOTAS & DCS Flight Model (`F35R_FlightModelComponent.c`, `F35R_DriftusyOverrides.c`, `F35R_NonFfbFeedback.c`):**
  - `ReadInput` detects `EInputDeviceType.JOYSTICK` (PCD mouse clicks do not drop HOTAS mode).
  - `StickSpring` bypasses Driftusy's software spring on HOTAS with a crisp `12 ms` anti-jitter EMA.
  - Smooth rescaled center deadzone (`0.02`, no 6% step cliff) and DCS S-curves (`pitch 0.25`, `roll 0.25`, `yaw 0.30`, `STOVL coll 0.20`).
  - Virtual **MIL detent shelf** (`0.82..0.90` physical lever locks cleanly at `1.000` MIL; `0.90..1.00` maps `AB 1–5`).
  - Dynamic mass & outboard-store inertia scaling (clean 16 t roll `235.2 deg/s` → heavy wing-store 25 t roll `187.0 deg/s`).
  - Non-linear F135-PW-600 spool (`idle→65%` `1.92 s`, `65%→MIL` `0.52 s`, `MIL→AB5` `0.43 s` incl. `0.22 s` AB light-off delay).
  - Authentic F-35B CLAW modes: `GND`, `UA` (1g-trimmed G-command blended into carefree 20°–50° AoA), `PA` (gear down `< 215 KCAS`, weight-adaptive `10.5°–13.0°` On-Speed AoA), `STOVL`, `PRO`; bumpless `PA <-> UA` integrator reset; stability-axis roll (`r = p * tan(AoA)`); speed-scheduled NWS (`38° → 7° @ 35 m/s → 2.5° @ 65 m/s`).
  - Non-FFB buffet & tactile-replacement engine replacing Driftusy's legacy `speed/340` buffet.

### 10-Bug Audit Fixes Already Applied
1. Defaulted `m_iSysFlags = SYS_GEN_AUTO` (fixes false `GEN OFF` / 28 V lock).
2. Fixed `CAUT_BINGO` & fuel-dump cutoff to use `totalFuelKg = internal + external`.
3. Fixed cruise/idle false `VL OVWT` by reporting 100%-MIL `availHoverN`.
4. Replaced hardcoded `15 °C` EGT / `28 °C` PAO baselines with live ambient OAT.
5. Added drop-tank refill in `RpcAsk_Service()` and wreck auto-cleanup in `EOnFrame()`.
6. Added live wind/density compensation to CCIP and `closingGs >= 15 m/s` rejection to CCRP.
7. Added `0.45 s` uncage delay & tightened forward cone (`Dot > 0.45`) on GBU-12/32 homing.
8. Cached `m_Weapons` in `F35R_SensorSuiteComponent.OnPostInit()`.
9. Added responsive `compact` layouts for half-height PCD `SMS`, `EOTS`, and `NAV` portals.
10. Updated `F35B_DCS.et` prefab `Description` string.

---

## 4. Verified APIs & Gotchas (Do Not Re-Guess)

- **`TimeAndWeatherManagerEntity`**: `GetTimeOfTheDay()` (*note `The`*), `GetWindSpeed()` (m/s), `GetWindDirection()` (deg, `0 = North/+Z`, `90 = East/+X`).
- **`GTG_ThermalClimate`**: `GetAirMin()`, `GetAirMax()` (°C, `-40..80`, default `12..28`).
- **`GTG_SOFLAM_VisionShared`**: `SetPalette(int)`, `GetPalette()`.
- **`Math.Log(float x)`**: natural log (base-*e*) in Enforce Script.
- **`RDF_RadarRwr`**: bearing convention is `Atan2(dz, dx)` CCW from `+X` East — plotted as `ux = cos(rad), uy = -sin(rad)`.
- **`RDF_RadarScatterer`**: zero `m_SizeX = m_SizeY = m_SizeZ = 0.0` so RDF passes our exact polar `m_MeanRcsM2` straight through without OBB double-scaling.
- **`Driftusy` material GUID**: `COC_F35_Body.emat` is `{6E394DE981FE6BD3}Assets/Vehicles/COC_F35B/Data/COC_F35_Body.emat`.
- **`Driftusy` overrides confirmed valid**: `override protected void RpcAsk_Ready()`, `RpcAsk_Shutdown()`, `RpcAsk_Service()` (without repeating `[RplRpc]`).
- **`COC_F35_GuidedStore.m_fAge`** is `protected` (accessible directly in `modded class`).
- **`COC_F35_FlightComponent` fields**: `m_bLeverOn`, `m_fLeverPlace`, `m_fThrottleLever` are public; `m_bLeverWaits`, `m_fInertiaRoll/Pitch/Yaw`, `m_fCm*`, `m_fCl*`, `m_fCn*` are `protected`.
- **`COC_F35_PilotFx` fields**: `m_fBuffetT`, `m_bAb`, `m_Sound`, `m_Flight`, `m_Weapons`, `m_fLastVy`, `m_bWasOnWheels` are all `protected`.

---

## 5. Verification Status & Next Steps

### Completed Priority Gaps (2026-12-30)
1. **Live EOTS thermal camera + RenderTarget feed & own-ship self-lasing:** Added chin `ScriptCamera` (`EOTS_CAM_INDEX = 27`), `RenderTargetWidget` cutout in the PCD `EOTS` portal, GTG Thermal `.emat` post-process switching, zoom (`WID`/`MED`/`NAR`), area-stab (`SNW`/`STAB`/`SLAVE`), and `SYS_EOTS_LASE` self-designator registration with `GTG_SOFLAM_LaserTargetManager`.
2. **F-35 Betty voice overrides on FWS:** Added APL-SA compliant `Scripts/Game/F35R/Warnings/F35R_FwsAudioRouter.c` (`F35R_FwsAudioRouter : FWS_AudioRouter`) mapping GPWS/stall/fire/bank/overspeed events to Driftusy's `SOUND_COC_F35_VO_*` Betty events in `COC_F35_Jet.acp`, and replaced `FWS_AudioRouter` on `F35B_DCS.et`.
3. **True MADL track-sharing, RDF-to-weapon lock bridge & HOBS HMDS cueing:** Attached `RDF_RadarNetworkComponent` and `RDF_RadarDatalinkComponent` (`m_InterestRadiusM 80000`) to `F35B_DCS.et`; wired `RDF_RadarNetworkAPI` + `RDF_RadarDatalinkHub` publish/ingest in `F35R_SensorSuiteComponent.c`; drew MADL cyan triangles on TSD; bridged RDF/MADL air tracks into `COC_F35_WeaponsComponent.UpdateSeeker` with 38° lock retention; and added off-boresight HOBS lock cueing + secondary RDF/MADL track symbols in `F35R_HmdsOverlay.c`.
4. **Dependency cleanup & Gen III HMDS Helmet wiring:** Removed unused MFD Framework (`64EE818E08AFCF94`) from `addon.gproj`; wired `F-35 Gen III HMDS Helmet` (`6A3B3046377F6809`) into `COC_F35_HMD.CheckPilotHelmet` (`HMDS III` badge + optional `m_bRequireHmdsHelmet` attribute on `F35R_SystemsManagerComponent`).
5. **Game Master registration & Workbench `1.9.0.42` fixes:** Created `Configs/EntityCatalog/Factionless/Vehicles_EntityCatalog_Factionless.conf` referencing `{FF3CE595ACCC77A9}Prefabs/Vehicles/Air/F35B/F35B_DCS.et`. Inspected the prior Workbench `1.9.0.42` `script.log` (`logs_2026-12-29_20-50-22`) and fixed all 3 real Enforce Script compiler errors it reported:
   - Replaced `Math.Exp(...)` with `Math.Pow(2.718281828459045, ...)` in `F35R_Atmosphere.c` and `F35R_SensorSuiteComponent.c`.
   - Replaced C-style enum cast `(EF35R_PowerState)(...)` in `F35R_ElectricalBusComponent.c:93` with explicit `if`/`else`.
   - Refactored `F35R_SimulateDCS` (`F35R_DriftusyOverrides.c`) and `DrawSymbology` (`F35R_HmdsOverlay.c`) into focused helpers so every function stays well under Enforce Script's 64-local-variable limit.

### Flight-Model Realism Upgrades (2026-12-30)
7 research-backed, 100% deterministic flight-physics upgrades added (flight model only):
1. **Exact compressible Rayleigh-Pitot `TasToCas`** (`F35R_Atmosphere.c`): isentropic subsonic + Rayleigh-Pitot shock supersonic impact-pressure inversion (`35k ft M 1.60`: `922.3 KTAS → 583.9 KCAS`).
2. **STOVL suckdown, fountain lift & wind-coupled Hot Gas Ingestion (HGI)** (`F35R_FlightModelComponent.c`, `F35R_DriftusyOverrides.c`, `F35R_NonFfbFeedback.c`): jet-induced suckdown peaking `-7.5%` near `4 m AGL`, `+3.5%` calm/wings-level fountain lift below `5 m AGL`, tailwind (`-5.5%`) & crosswind (`-3.5%`) HGI below `14 m AGL`, Wieselsberger wing-ground-effect fade in pure hover, and low-AGL STOVL fountain/HGI rumble (`m_fTelStovlGeIntensity`).
3. **LiftFan inlet momentum (ram) drag** (`ComputeStovlRamDragN`): `25.68 kN` at `150 kt` full STOVL conversion/SRVL.
4. **3-axis Euler gyroscopic/inertial coupling** (`F35R_ApplyBodyRatesAndForces`): `(Iy - Iz)qr`, `(Iz - Ix)rp`, `(Ix - Iy)pq` cross-coupling across roll/pitch/yaw axes.
5. **Deterministic high-alpha LEX wing rock** (`ComputeWingRockRollAccel`): `26°..46°` AoA roll oscillation (`85%` damped by CLAW, full in `PRO`).
6. **Asymmetric store roll/yaw moments & trim drag** (`F35R_GetAsymmetricStoreMoment`): signed station mass moments & drag arms (1× GBU-12 on `v_store_02` = `-969.5 kg·m` / `-9.51 kN·m`; `88%` trimmed by CLAW, full in `PRO`) plus asymmetric trim drag.
7. **DSI supersonic pressure-recovery roll-off, external-store wave-drag interference, stabilator trim drag & Mach/temperature TSFC** (`ComputeThrustN`, `ComputeAeroCoeffs`, `ComputeFuelFlowKgS`): DSI roll-off past `M 1.35` (`M 1.60` ×`0.862`), external store wave drag ×`1.85` supersonic, transonic/supersonic stabilator trim drag, speedbrake supersonic taper, and Mach/θ-scaled dry/AB TSFC (`35k ft M 1.60` dry ×`1.206`, AB ×`1.122`).

### Already Verified
- **Static, Enforce Script rule & local-variable-cap audit (all 19 `.c` files + `.et`/`.conf`/`.gproj`):** `0` errors, `0` functions reaching 45 locals+params, `0` `Math.Exp`, `0` C-style enum casts, `0` `modded enum`, `0` `static ref`, `0` `?:`, `0` `[RplRpc]` on overrides.
- **Numerical mirror checks:** Rayleigh-Pitot `TasToCas`, STOVL suckdown/fountain/20 kt tailwind-HGI (`1 m: 172.78/159.67 kN`, `4 m: 167.29/158.31 kN`, `10 m: 172.48/170.09 kN`, `25 m: 180.15 kN`), DSI recovery (`M 1.50: 0.918`, `M 1.60: 0.862`), LiftFan ram drag (`25.68 kN @ 150 kt`), TSFC Mach/temp scaling, and asymmetric GBU-12 torque (`-9.51 kN·m`).
- **Prior Workbench `1.9.0.42` log check:** `0` `F35R` warnings; all 3 prior `F35R` compiler errors fixed.
- **Headless Proton Workbench launch:** `ArmaReforgerWorkbenchSteamDiag.exe` via Proton Experimental does not exit headlessly on `-exitAfterLoad` (stays open waiting in GUI), so an interactive Workbench open/reload is still needed to run the fresh compile and regenerate `resourceDatabase.rdb`.

### Session 1 (Flight/STOVL DCS Grade + Hidden Debug UI) — 2026-12-30
Full details in `docs/SESSION1_FLIGHT_UI_PLAN.md`. Summary:

**Track 2 root causes of unwanted bottom UI (both fixed, default OFF):**
1. **Bottom-right control/coach deck** — Driftusy dependency `COC_F35_HMD` (`BuildDeck`/`DeckDraw`, `m_wDeck`, `m_wDeckCv`) draws a throttle/stick/key-hint deck whenever `F_COACH` is set and `m_iDeckPhase > 0`. Fixed by `modded class COC_F35_HMD` in `Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c`: `override protected void DeckDraw(float dt)` early-returns for DCS jets (hides `m_wDeck`, zeroes `m_fCoachFade`/`m_fDeckTop`) unless the debug toggle is ON. Vanilla Driftusy jets (`F35R_GetFlightModel() == null`) call `super.DeckDraw(dt)` unchanged.
2. **Bottom-left DCS telemetry strip** (`M/CAS/AOA/G/CLAW/THR/WND/PS`, `VL OK/OVWT`) — drawn unconditionally by `F35R_HmdsOverlay.c::DrawDcsTelemetry`. Now gated by `F35R_IsDebugTelemetry()` (default `false`). Real warnings (`BINGO FUEL`, `RWR LOCK/TRK`, `G-LOC`, `HYPOXIA`) stay always-on, and HMDS symbology / PCD / right console panel remain the real readouts.

**Debug Telemetry Overlay — exact hooks:**
- **Action name:** `F35_ToggleDebugTelemetry` in context `F35R_DebugContext` (priority 10).
- **Input configs:** `Configs/System/chimeraInputCommon.conf` (context + action; keyboard `keyboard:KC_F10` click, gamepad `gamepad0:view` + `gamepad0:thumb_right` click) and `Configs/System/keyBindingMenu.conf` (category `F35R_DCS` / "F-35 DCS Realism", rebindable under Settings > Controls).
- **Script hook:** `F35R_HmdsOverlay.c` → `override void Update(float dt)` calls `F35R_PollDebugToggle()` (activates `F35R_DebugContext`, edge-detects `GetActionValue("F35_ToggleDebugTelemetry") > 0.5`, ignores while a menu is open), then `super.Update(dt)`. Runtime state `m_bF35RDebugTelemetry`.
- **Prefab hook:** `F35R_FlightModelComponent` attribute `m_bDebugOverlayByDefault` (Inspector category `F35R Debug`, default `0` = OFF; seeds `m_bF35RDebugTelemetry` once on first HMD update).

**Track 1 flight/STOVL changes:**
- Progressive CTOL → semi-jetborne → hover schedule: new helpers `ComputeNozzleAngleDeg`, `ComputeLiftFanAuthority`, `ComputeForwardThrustFactor` in `F35R_FlightModelComponent.c`; `ComputeThrustN` now returns forward thrust `cos(nozzle) * (1 - 0.30 * liftFanAuth)` instead of hard `(1 - stovlBlend)`; `F35R_StepStovlHover` applies vertical support scaled by `ComputeLiftFanAuthority(blend)`.
- Removed default auto-MIL on STOVL→CTOL in flight: `F35R_DriftusyOverrides.c::ReadInput` saves `m_bPrevStovlFlag`/`m_bWeightOnWheels`/lever state, calls `super.ReadInput(dt)`, then restores the pilot's lever if base forced it to MIL. New attribute `m_bAssistAutoMilStovlExit` (default `0`) restores the old assist. `m_bTransOut` throttle force also gated on it.
- All previously hardcoded tuning is now exposed on `F35R_FlightModelComponent` Inspector attributes (categories `F35R Propulsion Spool`, `F35R STOVL Dynamics`, `F35R Aero`, `F35R CLAW`, `F35R Debug`) and read through clamped getters: spool accel/decel stages & AB light-off delay (`0.26/0.68/0.45`, decel `0.45/0.85`, AB delay `0.22 s`, rundown `0.18`); nozzle `95°` full at blend `0.65`, fan engage `0.05→0.75`; hover `tau 0.60`, vert accel `+5.0/-2.5`, lateral frac `0.60`, lean `0.012`, attitude gain `2.5`, altitude-hold gain `0.80` (max `2.0 m/s`); lift-fan ram drag `0.48` mass-flow share / `260 m/s` exit; suckdown `0.075`, fountain `0.035`, HGI base `0.04` / tailwind `0.055` / crosswind `0.035`; ground effect lift `0.14` / induced `0.25`, gear drag `0.028`, STOVL drag `0.038`; roll rate `218°/s`, AoA roll falloff `18°` over `48°`.
- New telemetry fields `m_fTelNozzleAngleDeg` / `m_fTelLiftFanAuthority` via `UpdateStovlVectorTelemetry(stovlBlend)`; debug strip gains an `NZL … FAN …%` line in STOVL.

**Session 1 files touched:** `Scripts/Game/F35R/Flight/F35R_FlightModelComponent.c`, `Scripts/Game/F35R/Weapons/F35R_DriftusyOverrides.c`, `Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c`, `Configs/System/chimeraInputCommon.conf` (new), `Configs/System/keyBindingMenu.conf` (new), `tools/validate_f35r_static.py` (new), `docs/SESSION1_FLIGHT_UI_PLAN.md` (new), `HANDOFF.md`. Static validation: `python3 tools/validate_f35r_static.py` → **24 files, 0 errors, 0 warnings**.

### Session 2 (Blender MCP Cockpit + DCS Clickable Cockpit) — 2026-12-30
Full execution plan & Workbench steps in `docs/SESSION2_COCKPIT_PLAN.md`.

**Exported Blender cockpit assets (`Assets/Vehicles/F35B_DCS/Cockpit/`):**
- Source `.blend`: `Source/F35R_Cockpit_Assets.blend` (Blender 5.2.3 LTS, EEVEE Next, 88 objects, active `PilotPOV` 28 mm camera, `F35R_Pivots` collection with 29 `PIVOT_*` Plain Axes empties aligned +Y forward: 23 hotspots + 4 PCD corners + 2 guards).
- Exported `.fbx` meshes (5, +Y forward / Z up, FBX 7400, meters): `Meshes/F35R_PCD_Assembly.fbx` (2.5:1 screen/glass/bezel + aux standby display), `F35R_RightPanel.fbx` (base + 8 switches + guard + 3 rotaries), `F35R_LeftPanel.fbx` (mirrored base + 8 switches + STOVL + guard), `F35R_GlareShield.fbx` (shield + 2 rotaries), `F35R_SeatControls.fbx` (sidestick, throttle, yellow ejection D-loop).
- Baked PBR textures (`Textures/`, 12 PNGs, all POT 2048²/1024², 8-bit RGBA): `_BCR` RGB base colour + A roughness; `_NMO` RG DirectX normal (+X, **−Y** green), B metalness, A AO; `_E` NVG backlit legend emissive masks. All existing `_BCR`/`_NMO`/`_E` channel packing preserved; `.emat` files under `Materials/` reference matching `.edds` names. Three new `.emat` stubs: `F35R_GuardRed.emat`, `F35R_RotaryKnob.emat`, `F35R_EjectHandle.emat`.
- UV repairs: `F35R_RightPanel_Base` (was 25/30 zero-area faces), `F35R_PCD_Bezel` (8/18 zero-area, 39× density spread), `F35R_GlareShield` (spilled to u 1.568/v 1.110) → all now 0 collapsed faces, 0..1 bounds, uniform density; PCD screen/glass exact 2.5:1 (0.5425 × 0.217 m) with clean 0..1 UVs matching the 1600×624 PCD UI.
- Pilot-eye viewport self-check renders (inspected): `docs/F35R_Cockpit_PilotPOV_Day.png` and `docs/F35R_Cockpit_PilotPOV_Night.png` — upright PCD title/softkeys, symmetric left/right consoles with red guards, legible NVG backlit legends/LEDs, balanced matte roughness, no clipping.

**Hotspot coordinate manifest & codegen:**
- `docs/cockpit_hotspots.json` — exported directly from Blender `PIVOT_*` empties; 23 interactive controls (8 left Driftusy switches, STOVL, 8 right switches, 5 rotaries, ejection handle) + exact 4 PCD corners, in Enfusion jet-local +X right / +Y up / +Z forward. Blender→Enfusion mapping: `Xe = Xb`, `Ye = Zb + 2.86765`, `Ze = Yb + 6.7721`. Console panel roots and pivots are aligned to Driftusy's live in-game frames (`COC_F35_Cockpit.P_O = "-0.365 2.622 6.617"`, `F35R_RightCockpitPanel.RP_O = "0.365 2.622 6.617"`, panel tilt −10°), so hit spheres coincide with the actual 3D switches in-game (SW_BATT `-0.4100 2.6324 6.6158`, SW_GEN_AUX `0.3200 2.6324 6.6158`; max pivot residual < 1 mm). PCD corners form an exact 2.5:1 quad (`TL -0.2713 2.9753 6.7853`, `TR 0.2713 2.9753 6.7853`, `BR 0.2713 2.76 6.7589`, `BL -0.2713 2.76 6.7589`).
- `tools/gen_hotspot_consts.py` regenerates `Scripts/Game/F35R/Cockpit/F35R_CockpitHotspots.c` (zero-allocation static const vectors + pure lookup switches); run after any Blender manifest update.

**Clickable cockpit architecture (Track 2):**
- Keybind: **`LAlt + C`** toggles DCS mouse-cursor cockpit mode (`F35_ToggleCockpitCursor` in `F35R_DebugContext`, also gamepad `View + LStick click`; rebindable under Settings > Controls > F-35 DCS Realism).
- `Configs/System/chimeraInputCommon.conf`: `F35R_CockpitCursorContext` `Priority 30`, `Flags 0x6 0` (**Overlay 0x2 | CursorVisible 0x4**), actions `F35R_MouseLeft` (`mouse:button0`), `F35R_MouseRight` (`mouse:button1`), `F35R_MouseWheel` (`mouse:wheel`, AnalogRelative). Priority 30 > Driftusy `COC_F35_Context` (20, `0xa`) and vanilla `CharacterLookContext` (1) suspends mouse-look while Overlay keeps all HOTAS/keyboard flight binds alive.
- `Scripts/Game/F35R/Cockpit/F35R_ClickableCockpit.c` (new local-only class created/updated in `F35R_SystemsManagerComponent.EOnFrame`): `WidgetManager.GetMousePos` + `WorkspaceWidget.ProjScreenToWorldNative` → jet-local ray; nearest ray-sphere hit on physical switches (exact manifest positions/hit radii), else two-triangle Möller–Trumbore PCD quad intersection → normalized 0..1 UV → `COC_F35_PCD.SetCursorUV/TriggerTouchAt`. Left-click = ON/up/tap, right-click = OFF/down/secondary, wheel = rotary stepping. Auto-disables on menu open, pilot exit, ejection (`F35R_GetEjectSeat()`), destruction, third-person view.
- Extended APIs: `F35R_RightCockpitPanel.ActivateSwitchDir(idx,wantOn)`, `F35R_SystemsManagerComponent.RequestSetSysFlag` (server-authoritative RPC), `COC_F35_PCD.SetCursorUV/TriggerTouchAt`, `COC_F35_FlightComponent.F35R_GetEjectSeat()`.
- `F35R_HmdsOverlay.c::DrawClickableCockpitHud`: compact `[Control Name] - [State]` hover tooltip only while hovering in cursor mode; debug hotspot crosses + PCD quad wireframe tied to Session 1's **F10** `F35_ToggleDebugTelemetry` flag.

**Workbench manual import (exact steps):**
1. Open `F-35 Realism Mod/addon.gproj` in Workbench 1.9.0.42; confirm 0 script errors and regenerate `resourceDatabase.rdb`.
2. `.png` → `.edds`: right-click each texture under `Assets/.../Cockpit/Textures/` → **Register and Import** (creates `.meta` with Workbench-generated GUID + `.edds` beside source; never fabricate GUIDs). Verify Import Settings: `_BCR` sRGB + `ColorHQCompression`, `_NMO` Linear + `ColorHQCompression`, `_E` sRGB; save then **F5** to reimport.
3. `.fbx` → `.xob`: right-click each of the 5 FBXs under `Assets/.../Cockpit/Meshes/` → **Register and Import** (+Y forward / Z up, meters, normals+tangents, LOD0/LOD1, no collision on interior visuals). Point `.emat` slots to registered `.edds` (or keep existing `.emat` overrides referencing the exact `.edds` paths); assign new `.xob`/`.emat` resources in `F35B_DCS.et` using Workbench Resource Picker GUIDs from `.meta`.
4. Static validation: `python3 tools/validate_f35r_static.py` → **47 files, 0 errors, 0 warnings** (includes `.emat` map refs, POT PNG checks, JSON manifest ↔ generated constants count). Workbench compiler check fixed 4 mod errors in `F35R_SystemsManagerComponent.c` (`d2` scope inside `if (hasCam)`, restored `RpcAsk_ToggleSysFlag` `[RplRpc]`, added interlock-checked `ServerSetSysFlag`); remaining listed errors/warnings are in vanilla base-game scripts (`SCR_ScenarioFrameworkParam`, `SCR_SpinningWidgetAnimation`, `Tuple2`, obsolete API warnings), not our mod. No git repo present, so clean checkpoint commits were not possible (no `git init` performed).

### Clean-Sheet 6-DOF Flight Physics & IFPC Engine (`2026-12-30`)
Replaced the entire Driftusy-derived flight simulation loop (`F35R_SimulateDCS`, `F35R_StepStovlHover`, `F35R_StepClawPitchRoll`, `F35R_ApplyBodyRatesAndForces`, and all calls to Driftusy `WheelForce`, `AutoGear`, `ReplayFix`, `CrashCheck`, `BellySlide`, `m_fCm*`/`m_fCl*`/`m_fCn*`, `m_fInertia*`) with a modular clean-sheet rigid-body 6-DOF flight engine under `Scripts/Game/F35R/Flight/`:
- `F35R_Atmosphere.c` — added inverse compressible `CasToTas` (Newton-Raphson Rayleigh-Pitot inversion) and deterministic 3D spatial `SampleSpatialTurbulence`.
- `F35R_PhysicsState.c` (new) — zero-allocation state container, body/world transforms, explicit right-handed `(L, M, N)` moment & rotational velocity helpers, fixed-size 48-entry MP prediction ring buffer.
- `F35R_MassProperties.c` (new) — empty airframe + 3-zone internal fuel tanks + exact 3D weapon/drop-tank station CG (`%MAC`) and parallel-axis inertia tensor `(Ixx, Iyy, Izz, Ixz)` (`EMPTY_CG_Y = 2.34 m`, `EMPTY_CG_Z = 0.38 m`).
- `F35R_AeroEngine.c` (new) — 9-element 3D panel/strip aerodynamics (360° Viterna-Corrigan + Polhamus LEX vortex lift, transonic AC aft shift Mach tuck, L/R inner wing+LEX, L/R outer wing+LEF+flaperon, L/R 5.85 m² all-moving stabilators with downwash & wake blanketing, L/R 25° outward-canted vertical tails+rudders with toe-in airbrake, chine fuselage body with Sears-Haack wave drag & store wave interference).
- `F35R_PropulsionEngine.c` (new) — dual-spool F135-PW-600 (`N2`/`N1`/5-zone AB, DSI recovery, rotor momentum `H`) & physical 3-post Rolls-Royce LiftSystem (forward LiftFan + dorsal inlet ram drag, aft 3BSM pitch/yaw vectoring, L/R wing Roll Posts).
- `F35R_LandingGearEngine.c` (new) — independent 3-strut oleo-pneumatic gear (progressive gas spring, asymmetric damping with low-FPS impulse cap, Pacejka-lite tire friction ellipse, ABS carbon brakes, differential toe-brakes, speed-scheduled NWS) & 5-point structural hull contact/damage solver.
- `F35R_FlightControlSystem.c` (new) — 5-mode NDI CLAW & IFPC (`GND`, `UA` with `q→Nz` blend / `+7.0g` cushion / `50°` AoA limit / unrestricted 360° stability-axis rolls, `PA` On-Speed AoA, `STOVL` TRC + exact 3-post propulsion allocator + SRVL `~72°` nozzle schedule + roll-trim integral, `PRO` direct/departure law) + HYD-scaled rate-limited hydraulic actuators.
- `F35R_FlightPhysicsEngine.c` (new) — adaptive sub-stepped (`<= 0.010 s`, 1–3 steps) 6-DOF integrator with RK2/Heun coupled Euler + `Ixz` + rotor gyroscopic precession and clean-room MP velocity reconciler.
- `F35R_DriftusyOverrides.c` — slimmed to pure thin bridge (`Simulate` dispatches to `fm.StepPhysics`); added `AutoGear` no-op, `LocalPrefs` suppression of `F_COACH`/`F_AUTOGEAR`, `UpdateParts` live FCS actuator write-back, and `F35R_ComputeStoresInertiaAndCg`.
- `F35R_HmdsOverlay.c` — unconditional `m_wDeck.SetVisible(false)` in `DeckDraw` when debug toggle OFF; added live `LF / 3B / RP` thrust split & `CG %MAC` to F10 debug overlay.

**Verification:**
- `python3 "F-35 Realism Mod/tools/validate_f35r_static.py"` → **54 files, 0 errors, 0 warnings** (all functions well under Enforce Script's 64-local cap).
- `python3 "F-35 Realism Mod/tools/verify_f35r_flight_engine.py"` → **6/6 closed-loop 6-DOF tests passed**:
  - T1 Ground (`dt=0.033 s`): `y=-0.069 m`, `pitch=-0.01°`, `spd=0.004 m/s`, `comp(N/L/R)=0.26/0.23/0.23`
  - T2 Takeoff: `lift_cas=174.6 kt`, `maxWowPitch=9.36°`, `gearAnim=0.00` (no AutoGear)
  - T3 UA FBW: `trim_q=0.67°/s`, `pullMaxG=6.90`, `aoaMax=51.2°`, `roll=368°` (`maxBank=179°`)
  - T4 M1.60 @ 35k ft: `M=1.625`, `cas=592.7 kt`, `pitch=0.66°`, `q=0.05°/s`
  - T5 STOVL: Hover `y=25.00 m`, `p=-0.18°`, `LF/3B=79.0/75.0 kN`; Asym GBU-12 `bank=-0.06°`, `RP=7.15/3.76 kN`; Overweight 20.5 t `Vy=-5.31 m/s`; 62 kt SRVL 20.0 t `Vy=-1.12 m/s`
  - T6 PRO Departure: `maxAoA=81.2°`, `p=47.6°/s`, `r=77.6°/s`

### Immediate Next Steps for the Next Agent / User
1. **Open `addon.gproj` in Enfusion Workbench `1.9.0.42`:** confirm clean script compile (0 `F35R` errors) and let Workbench regenerate `resourceDatabase.rdb` (double-check `F35B_DCS.et`'s GUID matches `{FF3CE595ACCC77A9}` in `Vehicles_EntityCatalog_Factionless.conf`). Confirm `F35_ToggleDebugTelemetry` and `F35_ToggleCockpitCursor` appear under Settings > Controls > F-35 DCS Realism.
1b. **Session 2 in-game check:** press **LAlt + C** → cursor appears, mouse-look stops, HOTAS/keyboard still fly the jet; hover switches for compact `[Control Name] - [State]` tooltip; left/right click BATT/IPP/ENG START/guard/MASTER ARM/GEAR/STOVL and left/right console switches; wheel on rotaries; click PCD 1:1; press **F10** to show debug hotspot crosses/PCD wireframe for instant alignment verification; confirm auto-disable on pause/map/get-out/ejection/third-person; confirm vanilla `COC_F35B_CAS.et` unchanged.
1b. **Session 1 in-game check (Track 2 + Track 1):** verify no bottom-left strip and no bottom-right Driftusy deck by default on the DCS F-35B; press F10 (or gamepad View+RS click) to toggle the debug strip/deck; verify vanilla `COC_F35B_CAS.et` unchanged; fly STOVL conversion (nozzle/fan progress, no auto-MIL jump on STOVL→CTOL) and CTOL spool/AB/roll/G/AoA limits. Detailed checklist in `docs/SESSION1_FLIGHT_UI_PLAN.md` §5.
2. **In-game test checklist:**
   - Spawn `F-35B Lightning II (DCS Realism)` from Game Master / Editor Factionless list.
   - Verify live EOTS RenderTarget feed inside the PCD `EOTS` portal (palette `WHOT`/`BHOT`/`IRON`/`RAIN`, zoom `WID`/`MED`/`NAR`, `STAB`, `LASE:ON` self-lasing GBU-12 homing). *If nested `RenderTargetWidget` inside `RTTextureWidget` has a render-order issue in `1.9.0.42`, move the EOTS feed to a dedicated secondary cockpit screen mesh.*
   - Verify F-35 Betty voice callouts on GPWS/stall/fire/bank warnings and native FWS RA/TCAS callouts.
   - Verify 2-ship MADL track sharing on TSD, RDF/MADL missile lock bridge, HOBS HMDS arrow, and `HMDS III` badge with `Helmet_GenIII.et`.
   - Verify non-FFB HOTAS stick feel, MIL detent crossing, PA On-Speed E-Bracket approach, and STOVL hot/cold VL margin.

---

## 6. Orchestrator Overhaul (4-Phase) — Final Gate Status

All four gates passed. Details in [docs/ORCHESTRATOR_OVERHAUL_PLAN.md](docs/ORCHESTRATOR_OVERHAUL_PLAN.md).

**Verification:** `python3 tools/validate_f35r_static.py` → 60 files, 0 errors, 0 warnings (now also rejects `// TODO` stubs and checks `UI/Textures` PNGs). `python3 tools/verify_f35r_flight_engine.py` → 6/6 PASS.

### Files by track
- **Flight model (clean-sheet 6-DOF + IFPC):** `Scripts/Game/F35R/Flight/F35R_{Atmosphere,PhysicsState,MassProperties,AeroEngine,PropulsionEngine,LandingGearEngine,FlightControlSystem,FlightPhysicsEngine,FlightModelComponent}.c`, `Weapons/F35R_DriftusyOverrides.c` (old Driftusy `F35R_SimulateDCS` removed; coach/autogear suppressed), `Cockpit/F35R_HmdsOverlay.c` (bottom debug deck hidden unless `F35_ToggleDebugTelemetry`, default OFF, F10).
- **Cockpit art (Blender):** `Assets/Vehicles/F35B_DCS/Cockpit/Source/F35R_Cockpit_Assets.blend`; `Meshes/F35R_{PCD_Assembly,LeftPanel,RightPanel,GlareShield,SeatControls,CanopyBow}.fbx` (each mesh has `_LOD0`/`_LOD1`; +Y forward, Z up, meters); `Textures/F35R_{Placards,PCD_Bezel,Standby,RightPanel}_*.png` (POT, 8-bit RGBA; `_BCR` = sRGB color + A roughness, `_NMO` = DirectX normal (−Y green) + B metal + A AO, `_E` = emissive); `Materials/F35R_StandbyDisplay.emat` (new).
- **Clickable cockpit (LAlt + C):** `Cockpit/F35R_ClickableCockpit.c` (normalized mouse ray; all 5 rotaries wired; live tooltips), `Cockpit/F35R_RightCockpitPanel.c` (2-step fuel-dump guard, backlight state), `Actions/F35R_CockpitActions.c` (new `F35R_PcdBrightRotaryAction : SCR_AdjustSignalAction`), `Cockpit/F35R_CockpitHotspots.c` (regenerated, 23 hotspots), `docs/cockpit_hotspots.json` (unchanged — no pivot moved).
- **Avionics:** `Power/F35R_ElectricalBusComponent.c` (`BUS_EMER_PWR_BIT = 16`, `IsEmergencyPowerActive()`, `GetPowerStateLabel()`), `Systems/F35R_SystemsManagerComponent.c` (emergency 28 V bus / HYD A 2600 PSI / radar load-shed, panel backlight state), `Cockpit/F35R_TouchscreenPCD.c` (`StepBrightnessMode`, `SetBrightnessMode`, ENG / FCS and NAV / CNI upgrades).

### Rotary map (mouse in cursor mode)
| Rotary | Wheel / LMB | RMB |
|---|---|---|
| PCD BRT | step DAY/NGT/NVG | step back |
| PANEL BACKLIGHT | step OFF/NVG/DAY | step back |
| INTERCOM VOLUME | `FWS_Volume.Set(Get()±0.1)` (FWS Betty volume) | −0.1 |
| TACAN | channel ±1 | toggle X/Y band |
| LASER CODE | step selected digit | select digit (4→3→2) |
Fuel dump: LMB opens guard, LMB again dumps; RMB closes dump / flips guard.

### Keybinds
`LAlt + C` toggles cockpit cursor (`F35R_CockpitCursorContext`); `F10` toggles debug telemetry (`F35_ToggleDebugTelemetry`, default OFF).

### Manual Workbench steps (Enfusion 1.9.0.42)
1. Register + import each of the 6 FBXs in `Assets/Vehicles/F35B_DCS/Cockpit/Meshes/` (+Y forward / Z up, meters, normals + tangents, LOD0/LOD1 from the `_LOD0`/`_LOD1` objects).
2. Import every PNG in `Cockpit/Textures/` as `.edds` (`_BCR`/`_E` sRGB, `_NMO` linear); this includes the new `F35R_Standby_*` files. Confirm each `.emat` points at the registered `.edds`.
3. Assign the new `.xob`/`.emat` GUIDs in `F35B_DCS.et` via Resource Picker (never type GUIDs by hand). Use `F35R_StandbyDisplay.emat` on the standby screen quad and keep `$rendertarget` on `PCD_Screen_Mat`.
4. Add `F35R_PcdBrightRotaryAction` to the jet's action list (adjust range 0..2, step 1).
5. `Shift + F7` to compile scripts, check the log for errors, then run the live test below.

### Live test checklist
- Debug bottom bar hidden on spawn; F10 shows it; infantry/other vehicles unaffected.
- LAlt + C unlocks the cursor without blocking HOTAS/keyboard flight; auto-disables on exit/eject/menu.
- Hover tooltips show `[Control] — [State]`; each rotary above changes state; PCD taps land 1:1.
- Cold start BATT → IPP → ENG; airborne MAIN GEN loss shows `EMER 28V` on NAV / CNI and sheds radar.
- Flight: takeoff, UA turn, M1.6, STOVL hover/SRVL, PRO departure.

### Known residuals
See "Known residuals" in `docs/ORCHESTRATOR_OVERHAUL_PLAN.md` (right-console perspective overlap of PCD corner, no stab/flap telemetry getter, backlight LED material swap needs Workbench).

---

## 7. `F35_EFM` 480 Hz Coupled 6-DOF Upgrade & STOVL Transition Fix — 2026-12-31

Upgraded the clean-room `Scripts/Game/F35_EFM/` module (quarantined from legacy `F35R` FM code, zero heap allocations inside `EOnSimulate`) from EFM-lite to full 480 Hz coupled 6-DOF fidelity, then fixed unrealistic STOVL transitional flight (`0 ↔ 250 kt`).

### Part A — Full 480 Hz Coupled 6-DOF Upgrades
1. **Dynamic 3×3 Inertia Tensor & Full Euler Coupling (`F35EFM_MassBalance.c`, `F35EFM_ControllerComponent.c`):**
   - Set `EMPTY_MASS_KG = 14700.0`, added `IYZ_EMPTY = -3200.0`, full parallel-axis products of inertia (`m_fIxy`, `m_fIxz`, `m_fIyz`), cached symmetric 3×3 inverse inertia tensor, `MulInertia()`, `SolveInvInertia()`, and store accessors (`GetStoreCount()`, `GetStore()`).
   - Calls `physics.SetInertiaTensorV(Vector(m_Mass.m_fIxx, m_Mass.m_fIyy, m_Mass.m_fIzz))` in `ConfigurePhysics()` and after sub-stepping.
   - Inside the 480 Hz loop, integrates full 3×3 coupled Euler dynamics with gyroscopic cross-terms `-ω × (I·ω)` and F135 rotor precession `-ω × H_rotor` (`GetRotorAngularMomentumBody()`).
2. **True 480 Hz Shadow-Kinematic Sub-Stepping & Raycast Reduction (`F35EFM_Math.c`, `F35EFM_LandingGear.c`, `F35EFM_ControllerComponent.c`):**
   - Added zero-allocation `CopyTransform()` and `IntegrateBasisMatrix()` (Rodrigues + Gram-Schmidt orthonormalization).
   - Split landing gear into `QueryGroundContacts()` (runs **once per 60 Hz frame**, 3 traces total instead of 24, caching `hitPos`, `hitNormal`, `hasHit`) and `StepSubstep()` (zero raycasts; projects updated shadow wheel coordinates onto the cached ground plane with kinematic closure rate and smooth tire-onset oleo damping tuned for `4.5 m/s` sink rate).
   - Integrates shadow rigid-body state `(m_ShadowMat, shadowVelWorld, shadowOmegaBody)` across all 8 substeps, recomputing `velBody`, `alpha`, `beta`, attitude (full `[-π, +π]` roll), airdata, aero, propulsion, and gear forces every substep. Commits net non-gravitational `physics.ApplyImpulse()` (subtracting `gravWorld * dtTotal`) and equivalent `physics.ApplyTorque()` once per 60 Hz frame.
3. **Instantaneous Force-Based Load Factor (`F35EFM_ControllerComponent.c`, `F35EFM_FBW.c`):**
   - Removed `m_vPrevVelWorld` finite-differencing. Computes body load factor every substep as `(F_aero + F_prop + F_gear) / (m * 9.80665)` with a 1st-order anti-aliasing filter (`tau = 0.006 s`) fed into `m_FBW`.
4. **Downwash Lag, Asymmetric Store Moments & Gain-Scheduled Inner-Loop FBW CLAWs (`F35EFM_AeroModel.c`, `F35EFM_Propulsion.c`, `F35EFM_FBW.c`):**
   - Added 1st-order wing-to-tail downwash transport lag (`tau = l_tail / max(V_tas, 15.0)`) driving tailplane local alpha and pitch damping.
   - Added `EvaluateStoreForces()` applying per-station external drag and lift/side interference at physical pylon offsets (`r_station × F_store`), and replaced the inverted `+clTotal * (cgLocal[2] / cBar)` term with exact 3D CG-offset torque `(-cgLocal) × F_aero`.
   - Upgraded `F35EFM_Propulsion.c` with `SL_STOVL_TOTAL_N = 181000.0`, fixed roll-post differential sign, and coupled Lift Fan vertical lift to 3BSM vertical thrust (`mainThrust * sin(nozzleDeg) * nozArm / fanArm`).
   - Upgraded `F35EFM_FBW.c` to gain-scheduled inner-loop CLAWs with gravity-compensated 1G reference (`cos(pitch)/cos(roll)`), high-speed `+7.0 G` command blending into low-speed `~50°` AoA/pitch-rate command, explicit G/AoA protection walls, anti-windup PI integrators (saturation + WoW decay), stability-axis roll-rate command with Mach/q allocation across flaperons/tailerons, filtered `beta-dot` yaw damping, and STOVL UCL allocation.
5. **Verification Harness (`Tools/F35_EFM_Verify/`):**
   - Updated `audit_enforce.py` to cover all new hot-path methods, verify `SetInertiaTensorV`, `ApplyImpulse`, `ApplyTorque`, absence of `m_vPrevVelWorld`, single-pass `QueryGroundContacts` outside `SUBSTEPS`, and zero `TraceMove` in `StepSubstep`.
   - Created `verify_envelope.py` as a 1:1 mirror of the 480 Hz coupled 6-DOF solver, LUTs, downwash lag, store moments, F135-PW-600/STOVL propulsion, gear projection, and FBW CLAWs.

### Part B — STOVL Transitional Flight Fix (`0 ↔ 250 kt`)
Before this fix, slamming the nozzle lever from hover to CTOL dropped the aircraft from `120 m` to below ground level in ~14 s (`vy = -24 m/s`, `AoA = +26°` stall) and snapped to `95°` under `20 kt` (pushing the jet backwards). CTOL and STOVL pitch laws also fought each other mid-transition.

- **`F35EFM_Actuators.c`:** Expanded Lift Fan VAVBN louver range to `-15°..+22°` (`55°/s`).
- **`F35EFM_Propulsion.c`:** Gated Lift Fan engagement on doors open (`SmoothStep(0.55, 0.95, liftFanDoor01)`), returned unloaded Lift Fan shaft power to the 3BSM core as `sin(nozzleDeg) → 0`, scaled pitch-split and roll-post authority smoothly with vertical share, raised Lift Fan intake moment arm (`y = +0.75 m`) for realistic ram-drag pitch-up, and added jet-in-crossflow suckdown (`5.5%` peak).
- **`F35EFM_AeroModel.c`:** Added Lift Fan dorsal door parasitic drag (`+0.042 * door01`) and open-door/crossflow pitch-up moment trim shift.
- **`F35EFM_FBW.c` & `F35EFM_ControllerComponent.c`:** Added `totalMassKg` parameter to `F35EFM_FBW.Step(...)` for wing-lift-protected nozzle scheduling (jet cannot retract nozzle past what wing lift + `vy` feedback can support; envelope-capped to `0°` by `~215 kt`), restricted the `95°` braking angle to forward motion only (`vRelZ > 1.5 m/s`), kept Lift Fan doors open until nozzle is aft, added automatic STOVL flaperon droop, unified STOVL/CTOL pitch/roll/yaw allocation with bumpless `m_fPitchInt` tracking, scheduled transition pitch attitude (`0.5° → 7.5° @ 110 kt → 3.5° @ 185 kt`), and added VAVBN longitudinal vectoring for accel/decel conversion.
- **`verify_envelope.py`:** Mirrored all changes 1:1 and upgraded `test_stovl_hover_and_transition` to enforce strict hover, accelerating transition (`0 → 290 kt`), and decelerating transition (`210 kt → hover`) checks.

### Verification Results (2026-12-31)
- `python3 Tools/F35_EFM_Verify/audit_enforce.py` → **exit 0** (13 files, 0 legacy refs, 0 hot-path allocations, 0 syntax bleed, 0 TODO/STUBs, all 480 Hz Enfusion invariants verified).
- `python3 Tools/F35_EFM_Verify/verify_envelope.py` → **exit 0 (`ALL 9/9 480 Hz 6-DOF ENVELOPE CHECKS PASSED.`)**:
  - **Benchmarks & ISA:** `empty=14700kg`, `S=42.7m2`, `MIL=120.1kN`, `AB=182.4kN`, `Hover=181.0kN`, `ISA_err=0.0659%`
  - **Trim 145 kt @ 1,000 ft (gear dn):** `AoA=13.66deg`, `tail=2.55deg`, `D=27.5kN`, `max_dAoA=0.63deg`, `max_|Nz-1|=0.043g`
  - **Trim M0.85 @ 30,000 ft:** `AoA=2.85deg`, `tail=0.27deg`, `D=25.8kN`, `max_dAoA=0.05deg`, `max_|Nz-1|=0.018g`
  - **Trim M1.60 @ 40,000 ft:** `AoA=1.98deg`, `tail=-1.66deg`, `D=61.1kN`, `max_dAoA=0.07deg`, `max_|Nz-1|=0.038g`
  - **Step Pulls:** Hi-spd `+7G`: `peak=7.26g`, `steady=6.88g`, `span=0.18g` | Lo-spd AoA: `peak=48.2deg`, `steady=46.5deg`, `span=0.5deg`
  - **Asymmetric Wing Pylon Store:** `flapDiff=0.70deg`, `tailDiff=0.40deg`, `rud=-1.00deg`, `roll=0.02deg`, `beta=0.00deg`
  - **Oleo Drop 4.5 m/s:** `bounces=0`, `peak_G=3.59g`, `max_stroke=0.505m`, `final_vy=0.0001m/s`, `pitch=0.18deg`, `roll=0.00deg`
  - **STOVL Hover & Transition:** Hover `y=20.00m`, `p=0.49°`, `r=0.00°`, `vz=0.48` | Accel `0→292 kt`: `minY=109.0m`, `minVy=-1.19m/s`, `aoa=9.6°`, `p=10.9°`, `r=0.14°`, `nz=[0.88,1.04]`, `noz=0.0°` | Decel `210 kt→hover`: `cas=1.1kt`, `noz=90.0°`, `door=1.00`, `minY=112.5m`, `p=8.5°`, `r=0.03°`, `aoa=9.2°`
  - **3×3 Coupling, Rotor & Fuzz:** `Iyz_gyro_x=-21.35kNm`, `rotor_prec_y=-4.23kNm`, `fuzz=2000/2000 clean`

### Follow-Ups / Known Caveats for `F35_EFM`
- **Not yet tested live in Enfusion:** still needs in-game Workbench compile & flight test (`F35B_EFM.et`).
- **Deceleration speedbrake:** speedbrake is not wired into the `verify_envelope.py` deceleration test, so `210 kt → hover` takes ~80 s; scripted pilot inputs (throttle schedule + stick altitude hold) were used to avoid a `5 m/s` climb.


---

## 8. Cockpit Audit, `Alt+C` Fix, Left-Console De-Clipping, Legacy UI Removal & EFM-Native DCS Cockpit Overhaul — 2026-12-31

Full forensic audit documented in `../COCKPIT_AUDIT.md`.

### Root Causes Found & Fixed
1. **Unregistered Resources & Split Aircraft Architecture:**
   - Zero `.meta` sidecar files existed in the mod (`error.log` logged null GUIDs for every `.conf`, `.et`, `.layout`, and `.emat`).
   - Entity catalog sat under lowercase `Configs/EntityCatalog/Factionless/` instead of base-game/Driftusy `FactionLess/`.
   - **Fix:** Added 17 `.meta` sidecar files (`chimeraInputCommon.conf.meta` `{795184CF9AD764DB}`, `keyBindingMenu.conf.meta` `{4EE7794C9A3F11EF}`, `Vehicles_EntityCatalog_Factionless.conf.meta` `{77243A71AF0E5A75}`, `F35B_EFM.et.meta` `{6B3B3C9200F35EF1}`, `F35B_DCS.et.meta` `{6B3B3C9200F35DC2}`, `F35R_PCD_Overlay.layout.meta` `{6B3B3C9200F35CD3}`, `F35R_HMDS_Overlay.layout.meta` `{6B3B3C9200F35AD4}`, and 10 `.emat.meta` files). Moved catalog to `Configs/EntityCatalog/FactionLess/Vehicles_EntityCatalog_Factionless.conf` with GUID-prefixed prefab paths for both `F35B_EFM.et` (cold & dark) and `F35B_DCS.et` (hot start, inheriting `F35B_EFM.et`).
2. **`Alt+C` Clickable Cockpit Toggle Failure (5 Compounding Defects):**
   - Invalid keycode `keyboard:KC_LALT` (`chimeraInputCommon.conf:40`) replaced with **`keyboard:KC_LMENU`** (plus `KC_RMENU` and gamepad combo) and clean `FilterPreset "click"` on `InputSourceCombo` (removed conflicting nested filters).
   - Fixed priority inversion vs. base-game `CharacterFreelookMouseContext` / `PlayerCameraContext` / `ActionMenuContext` (`Priority 40`): moved `F35_ToggleCockpitCursor` into pilot-only `F35_PilotCockpitContext` (`Priority 45, Flags 0x2`) and raised `F35R_CockpitCursorContext` to `Priority 60, Flags 0x6` (`Overlay | CursorVisible`), keeping `F35EFM_FlightContext` (`Priority 25`) active underneath.
   - Switched `F35R_ClickableCockpit.c` from `GetActionValue` polling to `InputManager.AddActionListener("F35_ToggleCockpitCursor", EActionTrigger.DOWN, ...)`, bound only while seated as pilot in first-person and auto-released on exit/death/unconsciousness/3rd-person/menu open.
   - Fixed vector cross product in Möller–Trumbore `RayHitTri()` for 1:1 3D PCD ray-quad UV intersection.
3. **Left-Console Geometry / Clipping (Landing Gear Lever vs. Button Box):**
   - Separated the wheel-shaped Landing Gear Handle off the 2×4 button box onto its own forward-left sub-panel (`P_GEAR_O = "-0.258 2.658 6.648"`, >4.9 cm clear of the 8-switch box at `P_BOX_O = "-0.375 2.612 6.605"`) in both runtime `F35R_LeftCockpitPanel.c` (with 3-Green `NOSE`/`LEFT`/`RIGHT` downlock LEDs + red transit knob lamp) and Blender `F35R_Cockpit_Assets.blend` + re-exported `Meshes/F35R_LeftPanel.fbx`.
   - Verified via headless Blender BVH overlap check: **`0`** intersecting triangles (`GEAR_LEVER` vs `LeftPanel_Base`, `GearSubPanel_Base`, `GEAR_Collar`).
   - Updated `docs/cockpit_hotspots.json` (replaced `SW_LADDER` with `SW_PARKBRAKE`, aligned `SW_STOVL` & separated `SW_GEAR` 1:1) and regenerated `Scripts/Game/F35R/Cockpit/F35R_CockpitHotspots.c` (23 hotspots).
4. **Legacy Base-Mod UI & Action Leak:**
   - Kept `COC_F35_FlightComponent { Enabled 0 }` and `SCR_BaseHUDComponent { Enabled 0 }` on `F35B_EFM.et` / `F35B_DCS.et`.
   - Updated `F35R_DriftusyOverrides.c` so `COC_F35_FlightComponent.EOnSimulate`/`EOnFrame` bypass cleanly on EFM aircraft, `modded class COC_F35_HMD` hides `m_wRoot` and early-returns, and `modded class COC_F35_JetAction` hides/blocks all 38 legacy cockpit prompts. Vanilla `COC_F35B_CAS.et` remains untouched.
   - Added `COC_F35_FlightComponent.F35R_SyncExteriorFromEfm(...)` to drive all 19 exterior skeletal animation channels and weapon interlocks from `F35_EFM` telemetry.

### EFM-Native DCS Cockpit Software & Cleanup
- **Extended `F35_EFM` (clean-room compliant):** Added 5-tank fuel getters, `AddFuelReverse()`, `DrainFuelDump()` (`F35EFM_MassBalance.c`); EGT, AB blend, roll-post, ram drag, dynamic pressure, air density/temp/pressure, tank fuels, world/body velocity, WoW per strut, parking brake, and command flags (`F35EFM_State.c`); and parking brake, starter inhibit, manual speedbrake, trim reset, gear/STOVL/engine getters, drop-tank/dump/store APIs, and `GetPilotEntity()` / `IsLocalPlayerPilot()` (`F35EFM_ControllerComponent.c`).
- **Removed superseded pre-EFM flight scripts:** Deleted `Scripts/Game/F35R/Flight/*` (10 files). Converted tactile buffet feedback to standalone `Scripts/Game/F35R/Cockpit/F35R_TactileFeedback.c` reading `F35_EFM`.
- **Rewired all `F35R` systems to `F35_EFM`:** `F35R_ElectricalBusComponent.c`, `F35R_SystemsManagerComponent.c`, `F35R_LeftCockpitPanel.c` (new), `F35R_RightCockpitPanel.c`, `F35R_ClickableCockpit.c`, `F35R_HmdsOverlay.c`, `F35R_TouchscreenPCD.c`, `F35R_CockpitActions.c`, `F35R_FwsAircraftStateComponent.c`, `F35R_PhysiologyComponent.c`, `F35R_SensorSuiteComponent.c` (now also calls `F35R_LoadoutCatalog.EvaluateStore` for external store RCS), `F35R_EotsLaserComponent.c` (pre-allocated `m_TraceParam` — fixed per-frame `new TraceParam()`), and `F35R_DropTankComponent.c`.
- **Layout-backed, zero-allocation UI:**
  - `UI/layouts/F35R/F35R_HMDS_Overlay.layout` + `F35R_HmdsOverlay.c`: pre-allocated draw command pools, KCAS/Mach, baro/radar alt + VVI, heading tape, roll-stabilized pitch ladder, FPM + PA AoA E-bracket, STOVL hover drift vector & nozzle/lift-fan cues, Master Warning/Caution banner, `ALT+C` badge, hover tooltip.
  - `UI/layouts/F35R/F35R_PCD_Overlay.layout` + `F35R_TouchscreenPCD.c`: removed broken `.edds` ref; pre-allocated Line/Text command pools + 64-slot `F35R_PcdHotspot` pool; dual output on 3D cockpit quad + toggleable `Alt+P` 2D popup; `4P`/`2H` layout toggle; 7 interactive pages (`EFI`, `ENG`, `FUEL` 5-tank/CG/Bingo/Dump, `FCS` surfaces/dual HYD/CLAW/`HYD B`/`SPDBRK`/`TRIM RST`, `TSD`, `SMS` 11-station/Arm/Bays/Drop Tanks/Jettison, `CAS` alerts + clickable Cold-Start/CTOL T/O/STOVL checklists).
- **Prefabs wired:** `F35B_EFM.et` (cold & dark EFM + full DCS suite + all 4 `F35R_*` actions) and `F35B_DCS.et` (hot-start child inheriting `F35B_EFM.et`).

### Automated Verification (`2026-12-31`)
- New script: `../Tools/F35_EFM_Verify/audit_cockpit.py` (5 gates: `.meta` & zero orphans, valid keycodes & actions, `.layout` widget names, legacy UI suppression, Enforce Script syntax & zero per-frame heap allocations).
- `python3 Tools/F35_EFM_Verify/audit_cockpit.py` → **PASS (exit 0)**
- `python3 Tools/F35_EFM_Verify/audit_enforce.py` → **PASS (exit 0)** (13 `F35_EFM` files, 0 legacy refs, 0 hot-path allocs)
- `python3 Tools/F35_EFM_Verify/verify_physics.py` → **PASS (exit 0)** (10/10 physics checks)

### Next Step (Interactive Workbench Test)
1. Open `F-35 Realism Mod/addon.gproj` in Workbench `1.9.0.42`, confirm clean compile and zero null-GUID warnings, and verify both `F35B_EFM.et` and `F35B_DCS.et` appear in Game Master.
2. Verify in 1st-person pilot seat: zero legacy Driftusy HUD/prompts, separated gear lever has zero clipping, `Alt+C` toggles cursor cleanly without freelook conflict, cold-start (`BATT → IPP → ENG guard → ENG → CANOPY`), and clickable 3D / `Alt+P` PCD portals.

---

## 7. Workbench Compile Fixes, EFM Review & Keybind Check (`2026-12-31`)

### `F35_EFM` Enforce Script Compile Errors & Warnings Fixed
- **`Scripts/Game/F35_EFM/F35EFM_Atmosphere.c:76`** — Replaced undefined `Math.Exp(arg)` with `Math.Pow(2.718281828459045, arg)`.
- **`Scripts/Game/F35_EFM/F35EFM_Propulsion.c:227`** — Fixed `air.m_fRelVelBody[2]` → `air.m_vRelVelBody[2]` to match `F35EFM_AirdataState`.
- **`Scripts/Game/F35_EFM/F35EFM_AeroModel.c`** — Resolved `Maximum of 64 local variables exceeded` in `Evaluate()` by extracting `EvaluateControlAndDampingMoments()`, `EvaluatePanelDifferential()`, and `EvaluateBuffetAndOutputs()`, and inlining single-use temporaries (`Evaluate()` is now ~49 total params+locals). Follow-up fix reduced `EvaluateControlAndDampingMoments()` from 20 parameters to **7** (`air, act, ctrlEff, clTotal, cmTotal, clMomentTotal, cnTotal`) to stay within Enforce Script's **16-argument limit** by moving `clBeta`/`cnBeta` lookups and derived terms inside the helper (`~34` total params+locals). *Note: `tailDiff` and `flapDiff` in `Evaluate()` are now unused locals.*
- **`Scripts/Game/F35_EFM/F35EFM_ReplicationComponent.c`** — Packed `RpcDo_ReceiveSnapshot`'s 11 RPC parameters into **7 arguments** (`pos, vel, angVel, qXyz, qw, surfA, tailRDeg`) to stay within Enforce Script's 8-parameter `Rpc()` limit. Removed `protected Physics m_Physics;` member field and fetched `owner.GetPhysics()` locally in `BroadcastOwnerSnapshot()`.
- **`Scripts/Game/F35_EFM/F35EFM_ControllerComponent.c`** — Removed `protected Physics m_Physics;` member field and fetched `owner.GetPhysics()` locally in `ConfigurePhysics()` and `EOnSimulate()` to clear `Pointer type 'Physics' can only be used with local variables`.
- **Vanilla `SCR_*` errors/warnings:** Remaining reported errors in `SCR_ModularButtonComponent.c`, `SCR_InventoryStorageBaseUI.c`, `SCR_FactionManagerSerializer.c`, `SCR_SpawnLogic.c`, `SCR_MapUIElementContainer.c`, `SCR_PlayerArsenalLoadout.c`, `SCR_ScenarioFrameworkGet*`, `SCR_SpinningWidgetComponent.c`, and `SCR_ScenarioUICommon.c` are base-game files, not `F35_EFM` (left untouched).
- **`Scripts/Game/F35_EFM/F35EFM_Propulsion.c:87` — `Maximum arguments count 16 exceeded in method 'Step'`:** `F35EFM_Propulsion.Step` had 17 parameters (Enforce Script hard cap is 16). Removed the redundant `float hasFuel` parameter and folded the fuel check into the caller: `F35EFM_ControllerComponent.c` now computes `allowEngineRun = m_Input.m_bEngineStart && m_Mass.m_fTotalFuelKg > 0.5 && (...)` before calling `m_Propulsion.Step(...)`. `Step` now takes exactly 16 arguments; `F35EFM_Actuators.Step` also has exactly 16 (at the cap, valid).
- **64-local-variable overflows fixed (same Workbench compile pass):**
  - `F35EFM_Propulsion.c::Step` (16 params + ~74 locals) decomposed into `UpdateEngineAndCore`, `ComputeStovlPowerSplit`, `ComputePropulsionForce`, `ComputePropulsionTorque`, `UpdateFuelAndEgt` using protected zero-allocation scratch fields; `Step` now 16 params / 0 locals, every helper ≤44 total. Formulas & call site unchanged.
  - `F35EFM_FBW.c::Step` (8 params + ~96 locals) decomposed into `ComputeSchedulingAndMode`, `ComputePitchClaw`, `ComputeStovlUcl`, `ComputeRollClaw`, `ComputeYawClawAndOutputs` using protected scratch fields; `Step` now 8 params / 0 locals, every helper ≤39 total. Formulas & public outputs unchanged.
  - `Tools/F35_EFM_Verify/audit_enforce.py` now registers all new hot-path helpers and enforces Enforce's ≤16 params and ≤64 params+locals limits on every `F35_EFM` method.
- **`F35R_*` compile errors fixed (same Workbench compile pass):**
  - `F35R_SystemsManagerComponent.c`: added `SYS_EOTS_LASE = 128`, `SetSysFlag`, `RequestToggleSysFlag`, `RequestSetSysFlag`, `RequestAckCaution`, `ToggleEotsLase`, `GetBusVolts` (270 V bus).
  - `F35R_RightCockpitPanel.c`: `SYS_HYD_ISOL` → `SYS_HYD_B_ISOL` (4 sites).
  - `F35R_HmdsOverlay.c`: `GetScreenSize(sw, sh)` arguments changed `int` → `float`.
  - `F35R_SensorSuiteComponent.c`: removed undefined legacy `COC_F35_WeaponsComponent.F35R_GetStoresMassDragAndRcs`; external RCS now `station.m_fExternalCD * m_fExtStoresRcsPerCd0` plus `F35R_DropTankComponent.GetTotalTankRcsM2()`. Deleted superseded orphan `Scripts/Game/F35R/Weapons/F35R_LoadoutCatalog.c`.
- **Status:** Workbench compiler is not available in this environment — recompile in Arma Reforger Workbench `1.9.0.42` to confirm clean `F35_EFM` build. Current verification: `audit_enforce.py` PASS, `audit_cockpit.py` PASS (5/5), `verify_physics.py` 10/10 PASS, `verify_envelope.py` 9/9 PASS (byte-for-byte identical to pre-refactor baseline), `validate_f35r_static.py` 53 files / 0 errors. Remaining compiler errors are vanilla base-game `SCR_*` files only.

### Flight Model Comparison vs. Heatblur DCS EFM (e.g., F-4E)
- Assessed `F35_EFM` as a well-structured **"EFM-lite"** for Arma Reforger (clean layered architecture, zero hot-path allocations, Enfusion workarounds, STOVL/hydraulics/oleo/Rayleigh-Pitot building blocks).
- Key gaps vs. a Heatblur C++ DCS EFM:
  1. `F35EFM_MassBalance` computes `m_fIxx/m_fIyy/m_fIzz/m_fIxz`, but `F35EFM_ControllerComponent` only calls `physics.SetMass(...)` (dynamic inertia tensor is not applied).
  2. `SUBSTEPS = 8` holds `velBody`, `omegaBody`, and `m_MatBuf` constant across substeps (forces/torques are averaged once at 60 Hz rather than integrating full 6-DOF kinematics at 480 Hz); `world.TraceMove` also runs 3 struts × 8 substeps per frame.
  3. Load factor (`nz/ny/nx`) is finite-differenced from `velWorld` across `dtTotal` (1-frame lag into the FBW G-limiter).
  4. External stores add mass/CG/inertia and flat `CD`, without interference pitching/yawing moments or lagged wing downwash on the stabilators.
  5. Aero/propulsion curves are procedural analytic shapes rather than wind-tunnel/NATOPS-validated tables, and no closed-loop envelope validation harness is wired for `F35_EFM` yet.

### Confirmed `Alt+C` Cockpit Cursor Keybind
- Action: **`F35_ToggleCockpitCursor`** ("Toggle mouse cursor cockpit mode (DCS click)") under **F-35 DCS Realism** (`Configs/System/chimeraInputCommon.conf` & `Configs/System/keyBindingMenu.conf`).
- Bindings: **Keyboard `Left Alt + C`** (`KC_LALT` down + `KC_C` click); **Gamepad `View + Left Thumb Click`**.
- Activates `F35R_CockpitCursorContext` (`Flags 0x6`, Priority 30) to show the cursor and block mouse look while keeping `F35R_MouseLeft`, `F35R_MouseRight`, `F35R_MouseWheel`, and flight controls active.

---

## 9. Initial Clean-Room `F35_EFM` Build, Prefab Wiring & Verification Suite — 2026-12-31

Summary of the initial clean-room foundation built before the later upgrades/fixes recorded in Sections 7–8 above. Zero legacy flight-model scripts (`Scripts/Game/F35R/Flight/`, `tools/verify_f35r_flight_engine.py`, `HANDOFF.md`, `EFM_GOAL.md`) were read, imported, or referenced during the build.

### Clean-Room Module Inventory (`F-35 Realism Mod/Scripts/Game/F35_EFM/`)
Built **13 Enforce Script files** with the `F35EFM_` prefix across 5 layers:
- **Layer 1 — Core:**
  - `F35EFM_Math.c` — Enfusion↔aerospace frame/moment transforms (`+X` right, `+Y` up, `+Z` forward; `tau = (-M, +N, -L)`), `ComputeAlphaBeta`, clamped zero-alloc flat-array `F35EFM_LUT1D`/`2D`/`3D`.
  - `F35EFM_Atmosphere.c` — ISA 1976 (0–20 km), compressible Mach/CAS/EAS/`qbar`/`qc` (Rayleigh-Pitot above M 1.0), wind subtraction, deterministic multi-sine Dryden-like gusts.
  - `F35EFM_State.c` — Pre-allocated zero-alloc state containers (`F35EFM_PilotInput`, `F35EFM_AirdataState`, `F35EFM_ActuatorState`, `F35EFM_DamageState`, `F35EFM_SubstepForces`, `F35EFM_TelemetryState`).
- **Layer 2 — Aerodynamics:**
  - `F35EFM_AeroTables.c` — Flat-array 2D/1D LUTs covering `alpha` −30°..+90°, `beta` −30°..+30°, `Mach` 0.0..1.8 (transonic wave-drag rise, Mach tuck / AC shift, RSS subsonic `Cm_alpha > 0`, chine/LERX vortex lift, high-q roll-off, LEF schedule).
  - `F35EFM_AeroModel.c` — 10-panel hybrid multi-station solver (`V_local = V_cm + omega × r`), Wieselsberger ground effect, store/gear/speedbrake/damage drag, separation & transonic buffet torques, wing-flex, vapor, and camera-shake outputs.
- **Layer 3 — Propulsion, Mass/CG/Inertia & Landing Gear:**
  - `F35EFM_Propulsion.c` — F135-PW-600 non-linear N1/N2 spool, altitude/Mach dry (120.1 kN SL) & AB (182.4 kN SL) thrust, 0.65 s AB light-off delay, TSFC, windmill drag, compressor surge; full F-35B STOVL suite (Lift Fan up to 88.96 kN + ram drag, 3BSM 0°–95°, wing roll posts, suckdown/hot-gas ground effect).
  - `F35EFM_MassBalance.c` — 5 fuel tanks (6,123 kg max, CG-preserving burn sequence), 11 store stations (`v_store_01`..`v_store_11`), dynamic mass, 3D CG, inertia tensor `(Ixx, Iyy, Izz, Ixz)`, explicit gravity-offset torque `tau_cg = (r_cg - r_body) × (m * g_body)`.
  - `F35EFM_LandingGear.c` — 3 polytropic gas-spring oleo struts, asymmetric compression/rebound damping, pre-allocated `TraceParam` raycast ground contact, tire cornering stiffness, anti-skid slip-ratio braking, speed-scheduled NWS.
- **Layer 4 — Actuators & FBW CLAWs:**
  - `F35EFM_Actuators.c` — Finite-rate EHA/hydraulic actuators (9 aero surfaces + 3BSM + Lift Fan door/vane), dual Hyd A/B pressure, hinge-moment blowback, damage/jamming.
  - `F35EFM_FBW.c` — CTOL G-command (`+7.0g / −3.0g`) ↔ low-speed AoA/q-command, auto 1G trim, tactical 50° AoA limiter, stability-axis roll with adverse-yaw suppression, yaw/beta-dot damping, direct-law degradation, STOVL UCL 0–250 kt blend.
- **Layer 5 — Integration:**
  - `F35EFM_ControllerComponent.c` — 60 Hz `EOnSimulate` × 8 sub-steps (480 Hz effective), `SetDamping(0.0, 0.0)`, `EnableCCD(0.5, 0.25)`, CG-offset `ApplyForceAt(force, pos)` + `ApplyTorque(torque)`, zero runtime allocations.
  - `F35EFM_AnimationBridgeComponent.c` — `EOnFrame` signal bridge pre-caching `SignalsManagerComponent` IDs (surfaces, gear, STOVL hardware, N1/N2/AB, wing-flex, vapor, buffet).
  - `F35EFM_ReplicationComponent.c` — Owner-authoritative unreliable broadcast snapshot sync with velocity dead-reckoning extrapolation & smoothing on remote clients.

### Prefab & Config Wiring (Initial Setup)
- Created swap-in prefab `F-35 Realism Mod/Prefabs/Vehicles/Air/F35B/F35B_EFM.et` (inheriting `COC_F35B_Base.et`, `COC_F35_FlightComponent { Enabled 0 }`, attaching all three `F35EFM_*` components).
- Added `F35EFM_FlightContext` bindings (`W/S`, `A/D`, `Q/E`, `LShift`, `B`, `X`, `N`, `T`, gamepad stick/trigger) to `F-35 Realism Mod/Configs/System/chimeraInputCommon.conf`.
- Registered `F35B_EFM.et` in `Vehicles_EntityCatalog_Factionless.conf` (later moved to `FactionLess/` with `.meta` sidecars per Section 8).

### Verification Suite Created & Initial Fixes Applied
- `Tools/F35_EFM_Verify/audit_enforce.py` — **PASS** (13/13 files, 0 legacy refs, 0 hot-path allocations across `EOnSimulate` and 18 reachable methods, 0 C#/C++/Unity syntax bleed, 0 `TODO`/`FIXME`/`STUB`, all Enfusion invariants confirmed).
- `Tools/F35_EFM_Verify/verify_physics.py` — **10/10 PASS** after two tuning/sign fixes:
  1. **Pitch CLAW sign alignment (`F35EFM_FBW.c`):** Corrected `qDamp`/`aoaProt` signs for positive taileron = TE down (nose-down) and removed un-trimmed static `alphaStab` bias fighting the 1G auto-trim integrator.
  2. **Oleo main gear tuning (`F35EFM_LandingGear.c`):** Tuned main strut precharge (`4.2 MPa`, `0.022 m³`) and damping (`48 / 92 kN·s/m`) from `8.19 G` peak down to `3.41 G` peak / `0.500 m` stroke (out of `0.55 m`) at `4.5 m/s` sink rate.
- **Measured `verify_physics.py` results (10/10 PASS):**
  - ISA Atmosphere (0–18 km): max rel error `0.0659%` (`< 1.0%`)
  - Approach 140 kt @ 1,000 ft (gear down): AoA `15.03°`, tail `+2.05°`, D `29.8 kN`, MIL `114.0 kN`, AB `191.9 kN`, 60 s `max_dAoA = 0.00°`
  - Cruise M0.85 @ 30,000 ft: AoA `2.85°`, tail `+0.12°`, D `25.8 kN`, MIL `54.8 kN`, AB `120.5 kN`, 60 s `max_dAoA = 0.00°`
  - Supersonic Dash M1.60 @ 40,000 ft: AoA `1.98°`, tail `−1.73°`, D `61.1 kN`, MIL `46.1 kN`, AB `108.6 kN`, 60 s `max_dAoA = 0.00°`
  - High-AoA Pull & Stab-Roll: peak `51.5°` (target ~50°), `tau_z = 130.9 kN·m`
  - Asymmetric Store CG (`v_store_09`): `cg_x = −0.0608 m`, `tau_z = +11.53 kN·m`
  - F135-PW-600 Spool & AB: idle→95% N1 `2.40 s`, AB light-off `2.93 s` (`0.63 s` delay)
  - Oleo Drop (4.5 m/s): peak `3.41 G`, max stroke `0.500 m / 0.55 m`, final `vy = 0.0011 m/s`
  - STOVL Hover (30 s) & 0→250 kt Transition: hover `y = 20.00 m` (`vy = 0.0000 m/s`), final nozzle `0.00°`
  - Extreme Fuzz Test (2,000 samples): `0` NaN/Inf

### Artifacts Written Earlier in This Conversation
- `~/.gemini/antigravity/brain/075546eb-108f-4357-a86b-c004f0a5f9a9/implementation_plan.md` — Initial clean-room architecture & 13-file plan.
- `~/.gemini/antigravity/brain/075546eb-108f-4357-a86b-c004f0a5f9a9/walkthrough.md` — Initial file inventory, verification numbers, fixes made, and Workbench flight-test checklist.

---

## 10. Autonomous Remediation (M1–M8) & Workbench Asset Import — 2026-12-31

### A. Completed `HEATBLUR_GAP_AUDIT.md` Remediation (M1–M8 All `[x]`)
- **Checkpoint:** `6a37d0b Pre-audit-fix checkpoint` (backup branch `pre-audit-fix-backup`). Full details in `../FIX_TRACKER.md` and `../FIX_SUMMARY.md`.
- **M1 (Inputs/HOTAS):** Fixed `NegativeValue 1` on `KC_W`/`KC_A`/`KC_Q`, switched keyboard throttle to incremental `KC_LSHIFT`/`KC_LCONTROL`, added `joystick0` analog axes with `InputFilterDeadzone`, added weapon fire/cycle/countermeasure/jettison bindings (`chimeraInputCommon.conf`, `keyBindingMenu.conf`), added `System.IsConsoleApp()` guard in `PollPilotInput()`, and wired all 5 previously dead actions (`F35_ToggleDebugTelemetry`, `F35R_CycleDropTanks`, `F35R_JettisonDropTanks`, `F35R_CycleEotsPalette`, `F35R_ToggleSelfLase`).
- **M2 (Weapons/Audio/VFX/RCS):** Verified Driftusy `data.pak` read-only in memory. Registered EFM jets in `COC_F35_FlightComponent.s_aJets` (restoring dynamic RCS), bridged `COC_F35_WeaponsComponent`, `COC_F35_Audio`, `COC_F35_Details` (23 `.ptc` VFX, instantiated in `EOnInit` for zero per-frame allocs), real `efm_liftfan_door` animation, and `m_fVolume01` modulation via `FWS_Volume` + `efm_audio_vol` signal.
- **M3 (MP & Server Safety):** Replaced client-originated `RplRcver.Broadcast` in `F35EFM_ReplicationComponent.c` with `RpcAsk_SendSnapshot` server relay, added angular-velocity dead-reckoning (`IntegrateBasisMatrix`) + `owner.Update()` on proxies, and added reliable `RplRcver.Server` RPCs on `F35R_ElectricalBusComponent.c` (`RpcAsk_SetBatteryOn`) and `F35R_SystemsManagerComponent.c` (`RpcAsk_SwitchCmd`).
- **M4 (Flight/STOVL/Gear):** Lowered default spawn fuel to hover-capable `2600 kg` (`F35B_EFM.et`, `F35B_DCS.et`, `F35EFM_ControllerComponent.c`). Updated `F35EFM_Propulsion.c` (`SL_STOVL_TOTAL_N = 185000.0`, 46/46/8 split, M1.6 DSI recovery lapse, forward inlet ram/spillage drag, HGI EGT rise), `F35EFM_Actuators.c` (3BSM `38°/s`, `SetHydBIsolated()` keeping `Step` at 16 params), `F35EFM_LandingGear.c` (oleo `P0/V0` tuned for ~55–60% static sag, wheel omega, slip ratio, anti-skid modulation, brake heat/fade), 4-mode STOVL IFPC state machine, and wired `SYS_HYD_B_ISOL` + `F35R_DropTankComponent` mass/CD0/jettison `SetStoreAttached`.
- **M5 (Damage & 2-Step Ejection):** Added `EvaluateDamageAndExceedances()` in `F35EFM_ControllerComponent.c` mutating all 12 `F35EFM_DamageState` fields from `SCR_DamageManagerComponent` health loss plus G (`+7.2/-3.2G`), overspeed (`qbar > 68 kPa`), EGT overtemp (`> 950°C`), and hard-landing sink (`> 5.5 m/s`), plus `IsAirframeBurning()`. Upgraded `ID_HANDLE_EJECT` to a 2-step sequence with `RpcAsk_ExecuteEjection()` and added G-slump + `SOUND_COC_F35_GSUIT`/`GSTRAIN` triggers in `F35R_TactileFeedback.c`.
- **M6 (Avionics & `.emat` Fix):** Fixed `F35R_StandbyDisplay.emat` GUID clash (`CE9253778DD8FBDE` → `{3DC7C8A918E3F4A5}` `glass.gamemat`), fixed `SetBrightnessMode(int)` no-op, wired live RWR (`GetMaxRwrLevel()`) and EOTS status onto `TSD`, upgraded `F35R_ElectricalBusComponent.c` (amp loads, 38 Ah battery, gen load %, multi-stage FLCS/avionics BIT, dual-half PCD/SFD fallback), and tied `GetObogsPct()` to N2 bleed air.
- **M7–M8 (Verification — All Exit Code 0):** Deleted stale `Tools/F35_EFM_Verify/verify_physics.py`, synced `verify_envelope.py` 1:1, and expanded `audit_enforce.py`:
  - `python3 Tools/F35_EFM_Verify/audit_enforce.py` → **PASS** (13 files, 0 legacy refs, 0 hot-path allocs, 0 syntax bleed, 0 TODO/STUBs, M7 checks green)
  - `python3 Tools/F35_EFM_Verify/audit_cockpit.py` → **PASS** (5/5 gates, 0 errors)
  - `python3 Tools/F35_EFM_Verify/verify_envelope.py` → **PASS** (9/9 — Hover `185.0 kN`, Oleo `3.73G` / `0.490 m` / `0` bounces, `+7G` peak `7.26G`, AoA peak `48.2°`, M1.6 trim `1.98°`, `2000/2000` fuzz clean)

### B. Completed Workbench 1.9.0.42 Asset Imports
- **14 Textures (`.png` → `.edds`) imported** with Workbench-generated `.edds.meta` GUIDs under `Assets/Vehicles/F35B_DCS/Cockpit/Textures/`:
  - Wired all 14 real `{GUID}` prefixes into the 6 textured `.emat` files in `Cockpit/Materials/` (`F35R_Cockpit_Composite`, `F35R_PCD_Bezel`, `F35R_PCD_Glass`, `F35R_Placards`, `F35R_RightPanel`, `F35R_StandbyDisplay`).
  - Rebuilt stale `resourceDatabase.rdb` (previously had 0 `.edds` entries and null-GUID `.png` entries), fixing the `File not found` texture error.
- **6 Cockpit Meshes (`.fbx` → `.xob`) built successfully** under `Assets/Vehicles/F35B_DCS/Cockpit/Meshes/`:
  - `F35R_CanopyBow.xob` → `{C4220DF631159049}`
  - `F35R_GlareShield.xob` → `{192A9E23879C482A}`
  - `F35R_LeftPanel.xob` → `{F51972988CBA49C5}`
  - `F35R_PCD_Assembly.xob` → `{DFEDF3B2B9F57F8F}`
  - `F35R_RightPanel.xob` → `{7392FB44CC0F60CD}`
  - `F35R_SeatControls.xob` → `{21507293364951A7}`
  - Overwrote the 10 empty 15-byte placeholder `.emat` files generated in `Cockpit/Meshes/Data/` with our real textured `.emat` files from `Cockpit/Materials/` (preserving Workbench's valid `Meshes/Data/*.emat.meta` files).

### C. Remaining Manual Workbench / In-Game Steps
1. Optional cleanup: remove the 10 unreferenced 3-line stub `.emat.meta` files in `Cockpit/Materials/` (`{6B3B3C9200E00001..000A}`) to silence the orange `Could not load metafile` warnings.
2. Refresh Resource Browser (`F5`) and compile scripts (`Shift + F7`) to confirm zero `F35EFM_*`/`F35R_*` errors.
3. Attach/verify the 6 imported `.xob` meshes on `F35B_EFM.et` (keeping `COC_F35_FlightComponent` and `SCR_BaseHUDComponent` disabled).
4. Run live in-game test (`F5` Play): 3D PCD/SFD, `Alt+C` clickable cockpit + `F10` hotspot markers, cold start (`BATT → IPP → ENG → CANOPY` + `BIT PASS`), audio/VFX, `Alt+P` PCD popup, `TSD` RWR/EOTS, STOVL hover/transition, and 2-step ejection.

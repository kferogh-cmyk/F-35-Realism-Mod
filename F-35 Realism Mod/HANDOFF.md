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

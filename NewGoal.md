MISSION: Autonomous Remediation of `HEATBLUR_GAP_AUDIT.md` — F-35B Arma Reforger Mod (Enforce Script)

Read `HEATBLUR_GAP_AUDIT.md` in full, then autonomously fix every code, config, prefab, material-GUID, physics, avionics, multiplayer, and verification gap listed under P0, P1, and P2 that can be solved on disk—without stopping until all milestones in `FIX_TRACKER.md` are `[x]` and all verification scripts exit 0.

================================================================
HARD EXECUTION & SAFETY RULES
================================================================
1. GIT SAFETY FIRST: Before editing anything, check `git status`. If inside a git repo, create a backup branch or checkpoint commit (`git add -A && git commit -m "Pre-audit-fix checkpoint"` if dirty) so all changes are cleanly diffable.
2. SINGLE-WRITER SEQUENTIAL EDITS: Do NOT spawn parallel editing subagents (to avoid overwriting shared files). You may inspect `/home/goth/ArmaReforgerMods/addons/DriftusyF-35_6F35B2C0C0F35B01/data.pak` READ-ONLY in memory via Python to verify exact `COC_F35_*` field/method signatures before editing any `modded class` or bridge code—NEVER guess Driftusy field names or visibility.
3. RESPECT THE WORKBENCH BOUNDARY:
   - NEVER fabricate fake binary `.xob`, `.edds`, or `.rdb` files, and NEVER invent more hand-written sequential `.meta` GUIDs for unimported assets.
   - DO fix text-level asset bugs (e.g., the `CE9253778DD8FBDE` glass-vs-metal `.gamemat` contradiction in `F35R_StandbyDisplay.emat`).
   - Log every genuinely manual Workbench step (importing the 6 `.fbx` -> `.xob`, 14 `.png` -> `.edds`, regenerating `.meta` / `resourceDatabase.rdb`, and verifying in-game compilation) into `WORKBENCH_TODO.md`.
4. ZERO SHORTCUTS / ZERO CHEATING:
   - No `// TODO`, no stub handlers, no unused getters, no `new`/heap allocations inside `EOnSimulate` or per-frame UI ticks.
   - Enforce Script ONLY (no C#/C++/Unity syntax bleed). Always call `super` cleanly in `modded class` hooks except where intentionally suppressing Driftusy's physics/legacy HUD on EFM jets.
   - NEVER weaken assertions, disable fuel burn, or hardcode artificially light fuel in `verify_envelope.py` just to make a test pass.
5. RETRY CAP & DISK STATE: Maintain `FIX_TRACKER.md` in the repo root and check off each milestone immediately after completing it. Cap automated debug retries at **4 attempts per failing test**—if still failing after 4 tries, log the exact failure trace in `FIX_TRACKER.md` and proceed to the next unblocked milestone rather than looping endlessly.

================================================================
MILESTONES (CREATE `FIX_TRACKER.md` AND EXECUTE M1 -> M8 IN ORDER)
================================================================

- [ ] M1 — Input, HOTAS Axes & Dead Bindings (`Configs/System/chimeraInputCommon.conf`, `keyBindingMenu.conf`, `F35EFM_ControllerComponent.c`):
  - Fix the unsigned opposing-key polarity bug in `InputSourceSum` for `F35EFM_Pitch`, `F35EFM_Roll`, and `F35EFM_Yaw` so `KC_W`/`KC_A`/`KC_Q` command negative deflection (use proper negative scale/invert filter) and convert throttle from binary `KC_LSHIFT` to smooth incremental/analog control.
  - Add `joystick0` analog axis bindings (pitch, roll, yaw, throttle, STOVL nozzle) with `InputFilterDeadzone` and curve/saturation settings.
  - Add weapon fire, weapon cycle, countermeasure dispense, and store jettison bindings.
  - Wire the 5 currently dead actions (`F35_ToggleDebugTelemetry`, `F35R_CycleDropTanks`, `F35R_JettisonDropTanks`, `F35R_CycleEotsPalette`, `F35R_ToggleSelfLase`) to real handlers in `Scripts/`.

- [ ] M2 — Restore Weapons, Continuous Audio, 23 VFX & Dynamic RCS Bridge (`F35R_DriftusyOverrides.c`, `F35R_SystemsManagerComponent.c`, `F35R_DynamicRcsOverride.c`, `F35EFM_AnimationBridgeComponent.c`):
  - Inspect Driftusy's `data.pak` read-only (`COC_F35_FlightComponent.c`, `COC_F35_WeaponsComponent.c`, `COC_F35_Audio.c`, `COC_F35_PilotFx.c`) to verify exact signatures.
  - Keep Driftusy's flight physics and legacy HUD/38 prompts disabled on EFM jets, while cleanly bridging from `F35_EFM` into:
    1) **Weapons & Countermeasures:** Pump `COC_F35_WeaponsComponent` (or implement server-authoritative `[RplRpc(RplRcver.Server)]` bridge) so gun, missiles, bombs, flares/chaff, and weapon cycling actually fire/release—respecting replicated Master Arm and Weapon Bay interlocks.
    2) **Continuous Jet Audio & Pilot FX:** Re-instantiate and drive `COC_F35_Audio` (14 `COC_F35_Aud*` signals for F135 spool, AB, lift fan, wind, stall tone, touchdown, canopy inside-muffling `m_fInside`) and `COC_F35_PilotFx` (`SOUND_COC_F35_GSUIT`, `GSTRAIN`, buffet) directly from `F35_EFM` state. Make `m_fVolume01` actually modulate audio output/signals instead of being ignored by `PlaySoundRaw`.
    3) **23 Particle VFX:** Drive Driftusy's existing `.ptc` effects (afterburner, mil glow, LEX/tip/wing vapors, sonic boom, STOVL downwash, gun muzzle, flares) from live `F35_EFM` telemetry (`efm_vapor`, AB blend, nozzle, WoW, Mach).
    4) **Dynamic RCS Registration:** Ensure EFM jets register properly in `COC_F35_FlightComponent.s_aJets` (or update `F35R_DynamicRcsOverride.c` to scan active EFM jets directly) so aspect/bay/STOVL/store RCS actually applies during radar scans.
    5) **Exterior Animations:** Drive lift-fan door from real `efm_liftfan_door` state (not `nozzleDeg / 95.0`) and sync bays/ladder properly.

- [ ] M3 — Multiplayer Authority, RPC Routing & Dedicated Server Safety (`F35EFM_ReplicationComponent.c`, `F35EFM_ControllerComponent.c`, `F35R_SystemsManagerComponent.c`, `F35R_ElectricalBusComponent.c`):
  - Fix the broken client-owner `RplRcver.Broadcast` bug in `F35EFM_ReplicationComponent.c`: route client-pilot state/inputs via `[RplRpc(..., RplRcver.Server)]` and let the server validate/relay to proxies (or run server-authoritative physics with replicated pilot inputs).
  - Add angular-velocity dead-reckoning using `m_vNetAngVel` and call `owner.Update()` after `SetWorldTransform()` on proxies.
  - Add `System.IsConsoleApp()` guards before any `GetInputManager()` / client-only HUD/camera/audio calls in `F35_EFM` and `F35R`.
  - Add real `[RplRpc(RplChannel.Reliable, RplRcver.Server)]` endpoints on `F35R_SystemsManagerComponent` and `F35R_ElectricalBusComponent` for Battery, IPP, Engine Start, Canopy, Master Arm, Weapon Bays, Gear, STOVL, Park Brake, HYD B Isol, and Fuel Dump, plus replicate `F35EFM_DamageState` and active system flags cleanly.

- [ ] M4 — Flight Dynamics, Hover Weight, Aero/Propulsion, 4-Mode STOVL IFPC & Ground Handling (`Scripts/Game/F35_EFM/`, `F35R_DropTankComponent.c`, `F35B_EFM.et`):
  - **Hover Weight & STOVL Thrust Split:** Resolve the 191.3 kN default spawn weight vs 181.0 kN hover thrust deficit (adjust default spawn fuel in `F35B_EFM.et` / `F35B_DCS.et` to realistic VTOL-capable combat fuel AND calibrate F135-PW-600 STOVL split to published ~46% LiftFan / ~46% 3BSM / ~8% roll posts, ~181–191 kN class, 3BSM 95° in 2.5 s, realistic high-mass-flow LiftFan ram drag).
  - **True 4-Mode STOVL IFPC State Machine:** Replace the single scalar `m_fStovlBlend01` with Mode 1 (Wingborne) -> Mode 2 (Doors & Clutch Pre-position) -> Mode 3 (FADEC Clutch Clamp, LiftFan spool with IGV closed -> open + 3BSM pitch balance) -> Mode 4 (Jetborne Lock), plus thermal Hot-Gas Ingestion (HGI) EGT rise & thrust loss near ground.
  - **Supersonic Drag & Dead EFM Wires:** Add forward-speed inlet ram/spillage drag and tune M1.6/40kft AB lapse so max level speed tops out realistically near Mach 1.6 (eliminating the +47.5 kN excess). Wire `ComputeGravityOffsetTorque()`, weapon-bay drag/moment/RCS, `F35R_DropTankComponent` mass & `CD0` getters, `SetStoreAttached` on jettison, speedbrake drag + pitching moment (eliminating the 80 s deceleration lag), and `SYS_HYD_B_ISOL` directly into `F35EFM_Actuators.c` pressure/rate limits.
  - **Landing Gear & Brakes:** Tune oleo `P0`/`V0` so static compression at normal takeoff weight sits at ~55–60% stroke (not 71.6–75.7%). Implement wheel angular velocity, longitudinal slip ratio, anti-skid modulation, and brake temperature/fade in `F35EFM_LandingGear.c`.

- [ ] M5 — Real Damage Model, Structural Limits & 2-Step Ejection (`F35EFM_State.c`, `F35EFM_ControllerComponent.c`, `F35EFM_Actuators.c`, `F35R_SystemsManagerComponent.c`, `F35R_FwsAircraftStateComponent.c`, `F35R_PhysiologyComponent.c`):
  - Hook real Enfusion damage events (`SCR_DamageManagerComponent` / `HitZone` / `OnDamage` on aircraft owner) AND flight-envelope exceedances (sustained G > +7.0/-3.0G, structural overspeed `Vne`/dynamic pressure, EGT overtemp > 950°C sustained, hard-landing sink rate > 5.5 m/s) to mutate all 12 `F35EFM_DamageState` fields—making actuator `m_bJammed`, hydraulic leaks, engine surge/flameout, fuel leaks (`m_fFuelLeakRateKgS`), fire (`IsAirframeBurning()`), and `CLAW_DEGRADED_DIRECT` genuinely reachable.
  - Upgrade ejection (`ID_HANDLE_EJECT`) from a single sound call to a real 2-step sequence (arm/pull -> canopy jettison -> eject pilot out of compartment with upward velocity impulse + parachute/survival hook + server RPC).
  - Add camera/head G-slump inertia and buffet/G-strain audio triggers to `F35R_PhysiologyComponent.c` and `F35R_TactileFeedback.c`.

- [ ] M6 — Avionics, Live PCD/TSD, EOTS, Core Systems Depth & `.emat` Fix (`F35R_TouchscreenPCD.c`, `F35R_HmdsOverlay.c`, `F35R_SensorSuiteComponent.c`, `F35R_EotsLaserComponent.c`, `F35R_ElectricalBusComponent.c`, `F35R_SystemsManagerComponent.c`, `F35R_StandbyDisplay.emat`):
  - **PCD & TSD:** Raise RTT cap to 30 FPS where safe, wire `F35R_SensorSuiteComponent` radar tracks/plots and `m_iMaxRwrLevel` / RWR threat vectors onto the live PCD `TSD` page and HMDS, fix the `SetBrightnessMode(int)` no-op, add independent Left/Right PCD half power/failure simulation (battery-backed Left half), and add an emergency SFD backup mode.
  - **EOTS & CCIP/CCRP:** Wire `F35R_EotsLaserComponent` (`CycleThermalPalette`, `CycleZoom`, `ToggleAreaStab`, `SYS_EOTS_LASE`, `ComputeBombCcip`, `ComputeCcrpCue`) into a live PCD `EOTS` portal/controls and HMDS cueing.
  - **Electrical, BIT & ECS:** Replace hardcoded 3-bool voltages in `F35R_ElectricalBusComponent.c` with per-subsystem amp loads, battery Ah drain/recharge curve, and generator load/bus-tie fault cascading. Upgrade cold-start BIT from a 1.4 s timer to a real multi-stage FLCS/avionics BIT check with pass/fail readout, and tie ECS/OBOGS cabin altitude & bleed air to engine N2 and hypoxia.
  - **Material GUID Fix:** Resolve the `CE9253778DD8FBDE` conflict in `Assets/Vehicles/F35B_DCS/Cockpit/Materials/F35R_StandbyDisplay.emat` so it uses the valid `glass.gamemat` GUID (`{3DC7C8A918E3F4A5}` matching `F35R_PCD_Glass.emat`), and write exact Workbench import instructions for the 6 `.fbx` and 14 `.png` assets into `WORKBENCH_TODO.md`.

- [ ] M7 — Unify & Rebuild Honest Zero-Drift Verification Suite (`Tools/F35_EFM_Verify/`):
  - Remove or archive the stale drifted `verify_physics.py` so only one source of truth exists (`verify_envelope.py`), and sync `verify_envelope.py` 1:1 with every updated `.c` constant and formula (including damage, speedbrake, inlet ram drag, Mode 1–4 STOVL, oleo/brakes, and real default prefab hover fuel—NO softened tolerances).
  - Update `audit_enforce.py` and `audit_cockpit.py` to also assert: (a) opposing keyboard keys have negative inversion + `joystick0` axes exist, (b) zero client-originated `RplRcver.Broadcast` RPCs, (c) zero dead/uncalled getters in `DropTank`, `SensorSuite`, `EotsLaser`, `MassBalance`, and `DamageState`, (d) zero `.emat` GUID-to-path contradictions, (e) zero hot-path `new` allocations or syntax bleed.

- [ ] M8 — Execute All Audits & Deliver Final Handoff:
  - Run `audit_enforce.py`, `audit_cockpit.py`, and `verify_envelope.py` via shell. Fix any failures (up to 4 iterations per failure) until all three exit 0.
  - Write `FIX_SUMMARY.md` (with `git diff --stat`, every audit gap resolved vs deferred to `WORKBENCH_TODO.md`, and exact verified physics/envelope metrics) and reply with a concise mobile-readable summary.

# Session 1 — Flight Model, STOVL Physics & Debug UI Plan / Completion Report

**Project:** F-35B Lightning II (DCS Realism) — Arma Reforger / Enfusion **1.9.0.42**
**Mod root:** `F-35 Realism Mod/` (GUID `6B3B3C924F396A07`)
**Scope:** Track 1 (DCS-grade flight/STOVL physics) + Track 2 (hide bottom debug/control UI by default behind a dev toggle).
All edits are non-destructive and confined to the mod directory. No dependency source was copied or modified; all `modded class` overrides remain gated on `F35R_FlightModelComponent` so vanilla Driftusy `COC_F35B_CAS.et` jets are untouched.

---

## 1. Root-Cause Audit (Track 2)

| Observed bottom UI | Source | Root cause | Fix |
| --- | --- | --- | --- |
| Bottom-right control / coach deck (throttle, stick, key hints) | Dependency `COC_F35_HMD` (`BuildDeck`, `DeckDraw`, `m_wDeck`, `m_wDeckCv`) | Deck fades in when `F_COACH` flag is on and `m_iDeckPhase > 0`, drawn in `Update()` for every F-35B (including our DCS child prefab). | `modded class COC_F35_HMD.DeckDraw` now early-returns and forces `m_wDeck` hidden + `m_fCoachFade = 0`, `m_fDeckTop = 0` on DCS jets unless developer debug telemetry is enabled. Vanilla jets bypass the gate. |
| Bottom-left DCS telemetry strip (`M`, `CAS`, `AOA`, `G`, `CLAW`, `THR`, `WND`, `PS`, VL margin) | `F35R_HmdsOverlay.c::DrawDcsTelemetry` | Always drawn every frame for every DCS F-35B; this was a developer readout, not a cockpit instrument. | Wrapped the entire strip (including `VL OK/OVWT`) behind `F35R_IsDebugTelemetry()`; default is `false`. |
| Operational warnings (`BINGO FUEL`, `RWR LOCK/TRK`, `G-LOC`, `HYPOXIA`) | `F35R_HmdsOverlay.c::DrawDcsTelemetry` | Mixed into the same function as the debug strip. | Kept always-on; only the diagnostic strip is gated. Genuine flight symbology (PA E-Bracket, CCIP/CCRP, SOFLAM cue, MADL/RDF tracks, STOVL VL envelope) remains active. |

The real cockpit readouts remain available on the 3D HMDS symbology, the physical right console panel (`F35R_RightCockpitPanel`), and the clickable PCD (`F35R_TouchscreenPCD` pages `ENG`, `SYS`, `NAV`, etc.).

---

## 2. Track 1 — Flight Model & STOVL Physics

### 2.1 Existing DCS 6-DOF architecture (retained, deterministic server + client)
- `F35R_DriftusyOverrides.c` replaces Driftusy's `Simulate` with `F35R_SimulateDCS` when `F35R_FlightModelComponent` is present. Reuses Driftusy replication, input packing, gear contact (`WheelForce`), ground trace, crash/belly handling, and Auto-GCAS scaffolding.
- `F35R_FlightModelComponent.c`: Polhamus vortex lift, Sears-Haack wave drag, compressibility lift-slope/wave-drag/Mach tuck, `CY_beta` side force, dynamic mass & wing-store inertia scaling, asymmetric store moments/trim drag, 3-axis Euler gyroscopic coupling, deterministic LEX wing rock, DSI supersonic pressure recovery, Mach/θ TSFC, non-standard atmosphere/wind (`F35R_Atmosphere`), weight-limited STOVL with suckdown/fountain/HGI/ram drag, wheel contact, CLAW modes `GND/UA/PA/STOVL/PRO`.

### 2.2 New Session 1 physics hardening
1. **Progressive CTOL → semi-jetborne → hover schedule**
   - New pure helpers in `F35R_FlightModelComponent`:
     - `ComputeNozzleAngleDeg(stovlBlend)` — main nozzle rotates 0° → `m_fNozzleMaxAngleDeg` (default 95°) by `m_fNozzleFullBlend` (0.65).
     - `ComputeLiftFanAuthority(stovlBlend)` — lift-fan clutch authority smoothsteps from `m_fLiftFanEngageStart` (0.05) to `m_fLiftFanEngageEnd` (0.75).
     - `ComputeForwardThrustFactor(stovlBlend)` — forward component of F135 thrust now follows `cos(nozzle) * (1 - 0.30 * liftFanAuth)` instead of a hard linear `(1 - blend)` cut.
   - `ComputeThrustN` uses the forward thrust factor; `F35R_StepStovlHover` applies vertical lift with `ComputeLiftFanAuthority(blend)` so semi-jetborne lift grows smoothly instead of snapping.
   - Telemetry updated via `UpdateStovlVectorTelemetry` (nozzle angle + lift-fan authority exposed; shown in debug strip as `NZL ... FAN ...%`).
2. **Removed arcade STOVL→CTOL auto-MIL assist by default**
   - Driftusy's `ReadInput` previously forced `m_fThrottleLever` to MIL when leaving STOVL in flight; our `F35R_SimulateDCS` also forced `throttle = max(throttle, 1.0)` during transition-out.
   - Now gated behind `m_bAssistAutoMilStovlExit` (default **off**). Our `ReadInput` override saves/restores lever state unless the assist is enabled, so the pilot must advance the throttle like DCS when the nozzle rotates up.
3. **Exposed remaining hardcoded tuning as prefab attributes**
   - `F35R Propulsion Spool`: `m_fSpoolAccelLow 0.26`, `m_fSpoolAccelMid 0.68`, `m_fSpoolAccelAb 0.45`, `m_fSpoolDecelDry 0.45`, `m_fSpoolDecelAb 0.85`, `m_fAbLightDelayS 0.22`, `m_fSpoolRunDown 0.18`.
   - `F35R STOVL Dynamics`: `m_fNozzleMaxAngleDeg 95`, `m_fNozzleFullBlend 0.65`, `m_fLiftFanEngageStart 0.05`, `m_fLiftFanEngageEnd 0.75`, `m_fHoverResponseTau 0.60`, `m_fHoverVertAccelUp 5.0`, `m_fHoverVertAccelDown 2.5`, `m_fHoverLateralFrac 0.60`, `m_fHoverLeanGain 0.012`, `m_fHoverAttitudeGain 2.5`, `m_fHoverHoldGain 0.80`, `m_fHoverHoldMaxClimb 2.0`, `m_bAssistAutoMilStovlExit 0`, `m_fLiftFanMassFlowFrac 0.48`, `m_fLiftFanExitVelocityMs 260`, `m_fHoverSuckdownPeak 0.075`, `m_fHoverFountainGain 0.035`, `m_fHoverHgiBase 0.04`, `m_fHoverHgiTailwind 0.055`, `m_fHoverHgiCrosswind 0.035`.
   - `F35R Aero`: `m_fGroundEffectLiftGain 0.14`, `m_fGroundEffectInducedReduction 0.25`, `m_fGearDragCD0 0.028`, `m_fStovlDragCD0 0.038`.
   - `F35R CLAW`: `m_fMaxRollRateDegS 218`, `m_fRollFalloffAoADeg 18`, `m_fRollFalloffSpanDeg 48`.
   - `F35R Debug`: `m_bDebugOverlayByDefault 0`.
   - All values are read through pure getters/helpers used by the simulation; none introduce RNG, network calls, or nondeterminism.
4. **Hover inertia / ground effect / gear response**
   - `F35R_StepStovlHover` now uses `GetHoverResponseTau()`, `GetHoverVertAccelUp/Down()`, `GetHoverLateralFrac()` (bounded by `maxVertHover / grossMass`), `GetHoverHoldGain()`, `GetHoverHoldMaxClimb()`.
   - `F35R_ApplyBodyRatesAndForces` uses `GetHoverLeanGain()` and `GetHoverAttitudeGain()`.
   - `ComputeAeroCoeffs` uses exposed ground-effect lift/induced-drag gains plus exposed gear and STOVL drag increments.
   - `ComputeMaxHoverThrustN` uses exposed suckdown/fountain/HGI gains; `ComputeStovlRamDragN` uses exposed lift-fan mass-flow fraction and exit velocity.
   - Wheel contact, brake μ, suspension travel/damping remain the Driftusy prefab attributes already exposed and overridden on `F35B_DCS.et`.

---

## 3. Track 2 — Developer Debug Toggle Implementation

- **Action name:** `F35_ToggleDebugTelemetry`
- **Default binds:**
  - Keyboard: `KC_F10` (click)
  - Gamepad: `View` + `Thumb Right` combo
- **Config files added:**
  - `Configs/System/chimeraInputCommon.conf` → `ActionContext F35R_DebugContext` (Priority 10, Flags `0x2 0`) containing `F35_ToggleDebugTelemetry`.
  - `Configs/System/keyBindingMenu.conf` → category `F35R_DCS` ("F-35 DCS Realism"), entry "Toggle debug telemetry strip & control deck" (rebindable in Settings > Controls).
- **Script hook:** `Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c` (`modded class COC_F35_HMD`)
  - `override void Update(float dt)` calls `F35R_PollDebugToggle()` before `super.Update(dt)`.
  - `F35R_PollDebugToggle()` activates `F35R_DebugContext`, reads `GetActionValue("F35_ToggleDebugTelemetry")` (rising-edge), skips while any menu is open, and flips `m_bF35RDebugTelemetry`.
  - Initial value is read once from `F35R_FlightModelComponent.DebugOverlayByDefault()` (`m_bDebugOverlayByDefault`, default `0` = OFF).
  - `override protected void DeckDraw(float dt)` suppresses the Driftusy control deck when debug is OFF.
  - `DrawDcsTelemetry` draws the bottom-left strip (and `VL OK/OVWT`) only when debug is ON; warnings remain always visible.
- **Prefab attribute alternative:** set `m_bDebugOverlayByDefault 1` on `F35R_FlightModelComponent` in a test prefab (e.g. `F35B_DCS.et`) to boot with telemetry visible.
- **Vanilla isolation:** all gates first check `m_Flight.F35R_GetFlightModel()`; vanilla Driftusy jets behave exactly as before.

---

## 4. Static Validation

Run from mod root:

```bash
python3 tools/validate_f35r_static.py
```

Latest result: **24 files validated, 0 errors, 0 warnings**.

Checks performed:
- Balanced `{}`, `()`, `[]` across all `.c`, `.conf`, `.et`, `.layout` files (string/comment-stripped).
- Forbidden constructs: `Math.Exp(`, `modded enum`, `static ref`, `new vector[...]`, C-style enum casts `(EF35R_*) (`, `[RplRpc]` repeated on `override`, unescaped `%` in `string.Format` literals, ternary heuristic.
- Local + parameter counts per function: max `F35R_SimulateDCS` ~40, `F35R_ApplyBodyRatesAndForces` ~38, `F35R_StepClawPitchRoll` ~31, `ComputeAeroCoeffs` ~36 — all well under the Enfusion 64 cap.
- Config GUID tokens are 16-hex format; mod-local GUIDs use the `6B3B3C92F35A0xxx` namespace, no dependency GUIDs fabricated.
- Zero new per-frame heap allocations: polling is scalar; debug strip skipped by default; `DeckDraw` early-return skips base deck work. Null checks on `m_Flight`, `m_wDeck`, `GetGame().GetInputManager()`, `GetGame().GetMenuManager()`.

**Not run:** interactive Enfusion Workbench compile (requires GUI session; headless Wine/Proton attempts previously stalled). Session 2 must open `addon.gproj` in Workbench 1.9.0.42 once to regenerate `resourceDatabase.rdb` and upload `.c`/conf changes to the game script module.

---

## 5. Manual Verification Checklist (Workbench / In-Game)

1. Open `F-35 Realism Mod/addon.gproj` in **Enfusion Workbench 1.9.0.42**; confirm 0 script errors and let `resourceDatabase.rdb` regenerate.
2. Load a map in Game Master, spawn `F-35B Lightning II (DCS Realism)`, enter cockpit.
3. **Track 2 (default UI):** confirm no bottom-left `M/CAS/AOA/G/CLAW/THR/WND/PS` strip, no `VL OK/OVWT` line, and no bottom-right Driftusy control/coach deck during cold start, taxi, flight, and landing. Confirm HMDS ladder/FPM/readout boxes, PCD, right console LEDs, and PCD `ENG/SYS` pages still work.
4. Press **F10** (or **View + Right Stick Click** gamepad, or rebind in Settings > Controls > F-35 DCS Realism): bottom-left strip (and `NZL/FAN` line in STOVL) appears; press again to hide. Toggle while paused should do nothing.
5. **Track 1 (flight):**
   - CTOL: F135 spool timing idle→MIL with AB light-off delay; virtual MIL detent shelf; AB stages; G limit/AoA limit CLAW; roll-rate falloff at high AoA and low qBar; wing rock at 26–46° AoA; ground roll/brake and rotation; wing ground effect on flare.
   - STOVL: enter hover below 250 KCAS; observe nozzle `NZL` progressing to 95° and lift-fan `FAN` to 100%; verify smooth semi-jetborne vertical support (no snap/sink), hover inertia, altitude hold, suckdown/fountain/HGI near ground, crosswind/tailwind VL margin.
   - Convert STOVL→CTOL in flight with throttle at idle: jet should NOT auto-jump to MIL (unless `m_bAssistAutoMilStovlExit` enabled); pilot advances throttle; nozzle rotates back to 0°.
   - Check vanilla Driftusy F-35B (`COC_F35B_CAS.et`) still shows its original control deck and flies with stock Driftusy behavior unchanged.
6. **Session 2 handoff:** next is Blender MCP cockpit modeling + DCS clickable cockpit pass; use the PCD/right-console interaction patterns already established.

---

## 6. Files Modified / Created (Session 1)

| File | Change |
| --- | --- |
| `Scripts/Game/F35R/Flight/F35R_FlightModelComponent.c` | Added exposed spool/STOVL dynamics/aero/CLAW/debug attributes; nozzle/lift-fan/forward-thrust schedules; telemetry for nozzle/fan; parameterized hover response/accel/hold/attitude, ground effect, gear/STOVL drag, HGI/suckdown/fountain, ram drag, roll falloff; debug default getter. |
| `Scripts/Game/F35R/Weapons/F35R_DriftusyOverrides.c` | Removed default auto-MIL on STOVL→CTOL (restore lever in `ReadInput`, gate `m_bTransOut` assist); parameterized hover law (tau, vert/lateral accel, altitude hold, lean, attitude gain); lift-fan schedule for vertical support; STOVL vector telemetry update. |
| `Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c` | Added debug toggle state/polling via `F35_ToggleDebugTelemetry`; `Update` override; `DeckDraw` suppression for DCS jets; split always-on warnings from debug wall-strip; added `NZL/FAN` debug line. |
| `Configs/System/chimeraInputCommon.conf` | **New** — `F35R_DebugContext` + `F35_ToggleDebugTelemetry` action bindings. |
| `Configs/System/keyBindingMenu.conf` | **New** — key binding menu category/entry. |
| `tools/validate_f35r_static.py` | **New** — static validator for Enforce rules, braces, locals cap, GUID tokens. |
| `docs/SESSION1_FLIGHT_UI_PLAN.md` | **New** — this plan/completion report. |
| `HANDOFF.md` | Updated with Session 1 root causes, changed files, tuning attributes, toggle keybind/hook, and Session 2 Workbench steps. |

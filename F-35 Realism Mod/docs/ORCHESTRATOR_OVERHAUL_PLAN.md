# F-35B Lightning II DCS-Like Overhaul Plan (Enfusion 1.9.0.42)

**Addon:** `F35RealismMod` (`6B3B3C924F396A07`)  
**Workspace:** `/home/goth/Documents/ArmA Reforger F-35 DCS Like/F-35 Realism Mod`  
**Base Dependency:** Driftusy F-35 (`6F35B2C0C0F35B01`)  
**Installed Frameworks:** `Radar Development Framework` (`6892AB0669DF29AA`), `GTG Thermal Framework` (`6A48B5AFEAF2488C`), `SOFLAM Integration Core` (`6A48B52029EA0F9A`), `Flight Warning Systems` (`696EABC620F5193C`, APL-SA — prefab attribute overrides & public API only), `TACAN - Tactical Air Nav` (`8DAB76C8038C74B6`).

---

## Phase 0: Context Bootstrap & Root-Cause Findings

### 1. Flight Model Artifacts Replaced
- **Legacy Driftusy Arcade Flight Loop:** Previously used simplified helicopter-like auto-leveling, instant angular rates, zero F135 spool lag, abrupt CTOL↔STOVL snaps, and missing induced drag / turn energy bleed.
- **Root-Cause Resolution (Clean-Sheet 6-DOF Engine):** Replaced `F35R_SimulateDCS` with a modular 6-DOF flight physics & IFPC engine (`F35R_Atmosphere`, `F35R_PhysicsState`, `F35R_MassProperties`, `F35R_AeroEngine`, `F35R_PropulsionEngine`, `F35R_LandingGearEngine`, `F35R_FlightControlSystem`, `F35R_FlightPhysicsEngine`) featuring 9-element 3D panel/strip aero, 360° Viterna-Corrigan + Polhamus LEX vortex lift, transonic Mach tuck, dual-spool F135-PW-600 + 3-post Rolls-Royce LiftSystem, polytropic oleo-pneumatic gear, and 5-mode incremental-NDI CLAW (`GND`, `UA`, `PA`, `STOVL`, `PRO`).

### 2. Immersion-Breaking Bottom HUD / Coach Deck
- **Root Cause:** Driftusy's `COC_F35_HUD.DeckDraw()` rendered the arcade bottom keybind/coach bar (`m_wDeck`), and `LocalPrefs` could re-enable `F_COACH` / `F_AUTOGEAR`.
- **Resolution:** Suppressed strictly on our F-35B (`F35R_GetFlightModel() != null`) via `F35R_HmdsOverlay.c` (`m_wDeck.SetVisible(false)` when debug telemetry is OFF) and `F35R_DriftusyOverrides.c` (`LocalPrefs` forces `F_COACH = false`, `F_AUTOGEAR = false`; `AutoGear` no-op). Retained behind `F35_ToggleDebugTelemetry` (default `OFF`, `F10`) for flight tuning and cockpit hitbox calibration.

### 3. Enfusion 1.9.0.42 Verified APIs & Architecture
- **PCD RTT Wiring (`COC_F35_PCD`):** `COC_F35_PCD` already owns `RTTextureWidget.SetRenderTarget(m_Screen)` wired to `$rendertarget` (`F35R_PCD_Screen.emat`). `MFD Framework` (`64EE818E08AFCF94`) is intentionally kept out of `addon.gproj` to avoid duplicate RTT screens and conflicts.
- **Cockpit Cursor (`chimeraInputCommon.conf`):** Uses `F35R_CockpitCursorContext` with `CursorVisible` + `Overlay` flags at priority so `LAlt + C` (`F35R_ToggleCockpitCursor`) unlocks the cursor and suspends mouse-look without blocking HOTAS or keyboard flight controls.
- **3D Raycasting:** Uses `WorkspaceWidget.ProjScreenToWorld(mouseX, mouseY, outDir, world)` with explicit cockpit-local ray-sphere/ray-OBB and ray-plane (`PCD` quad → normalized `0..1` UV) math against `F35R_CockpitHotspots.c` (generated from Blender `PIVOT_*` empties). Does **not** rely on `DoIntersectCheck`.
- **Verified External Framework Hooks:**
  - `Flight Warning Systems`: `FWS_Volume.Get()` / `FWS_Volume.Set(float)` for live Betty audio volume rotary.
  - `SOFLAM Integration Core`: `SCR_AdjustSignalAction` pattern (`OnActionStart`, `HandleAction`, `OnSaveActionData`, `OnLoadActionData`, `OnRplSave`, `OnRplLoad`, `SCR_GetCurrentValue`, `SetSignalValue`).
- **Enfusion `.emat` PBR Channel Convention:**
  - `_BCR`: sRGB Base Color (RGB) + Roughness (A)
  - `_NMO`: Linear Normal RG (DirectX `+X`, **`-Y`** green), Metalness (B), Ambient Occlusion (A)
  - `_E`: sRGB NVG-green backlit emissive mask

### 4. Cockpit 3D & Texture Defects Identified (Pilot-Eye Renders)
1. `F35R_PCD_Bezel` had emissive text bleed stretched onto inner/top/side bezel walls.
2. Auxiliary standby display cloned the 4-portal PCD texture instead of a dedicated backup ADI/IAS/ALT/HDG display (`F35R_StandbyDisplay.emat`).
3. Left placard showed `MAX VL GW: 18500 KG` instead of real F-35B `17622 KG (38850 LB)`.
4. Right console angled rail overlapped the PCD lower-right edge with legend bleed.
5. Missing pilot-facing silhouettes: **Canopy Bow & CFS arch** (`F35R_CanopyBow.fbx`), **US16E Ejection Seat silhouette** (`F35R_SeatControls.fbx`), and **physical wheel-shaped Landing Gear Handle** (`PIVOT_SW_GEAR` on `F35R_LeftPanel.fbx`), plus `_LOD0`/`_LOD1` meshes.

---

## Phase Gates & Checkpoints

- [x] **Gate 0 (Bootstrap & Plan):** Context verified, APIs locked, `ORCHESTRATOR_OVERHAUL_PLAN.md` authored.
- [x] **Gate 1 (PASSED) (Flight Model & Static Validator):** `validate_f35r_static.py` hardened (`// TODO` + `UI/Textures/` POT checks), `0 errors / 0 warnings`, and `verify_f35r_flight_engine.py` `6/6 PASS`.
- [x] **Gate 2 (PASSED) (Cockpit 3D & PBR Visual Review):** POT textures regenerated, `F35R_StandbyDisplay.emat` created, Blender `.blend` upgraded with `_LOD0`/`_LOD1` + canopy bow + US16E seat + gear handle, 6 `.fbx` + `docs/cockpit_hotspots.json` + `F35R_CockpitHotspots.c` exported, Day & Night pilot-eye renders visually inspected and approved.
- [x] **Gate 3 (PASSED) (Clickable Cockpit & Rotaries):** Ray normalized, all 5 rotaries wired (PCD brt, panel backlight, FWS Betty volume, TACAN, SOFLAM laser), 2-step Fuel Dump guard lift, live hover tooltips, `F35R_PcdBrightRotaryAction : SCR_AdjustSignalAction` added.
- [x] **Gate 4 (PASSED) (Avionics Bus, PCD Portals & Final Validation):** `BUS_EMER_PWR_BIT = 16` wired across electrical/systems, PCD `ENG / FCS` & `NAV / CNI` portals upgraded, final `validate_f35r_static.py` (`0 errors / 0 warnings`) & `verify_f35r_flight_engine.py` (`6/6 PASS`), `HANDOFF.md` updated with Workbench `1.9.0.42` import & test checklist.

---

## Gate Results (final)
- Static: `validate_f35r_static.py` -> 60 files, 0 errors, 0 warnings.
- Flight: `verify_f35r_flight_engine.py` -> 6/6 closed-loop 6-DOF tests PASS (Ground, Takeoff, UA FBW, M1.60, STOVL/Asym/Overweight/SRVL, PRO departure).
- Cockpit renders (`docs/F35R_Cockpit_PilotPOV_Day.png` / `_Night.png`) re-rendered after fixes and inspected.
- Verified dependency APIs (read from the dependency `data.pak` script entries): `FWS_Volume.Get()/Set(float)` (FlightWarningSystems), `SCR_AdjustSignalAction` 4-hook pattern (SOFLAMIntegrationCore).

## Known residuals
- Right console panel still perspective-occludes the PCD lower-right corner (nearer to the pilot camera); moving it needs hotspot recalibration in Enfusion space.
- Canopy bow sits above the 1920x1080 pilot frame (visible only when looking up).
- No stabilator/flap deflection telemetry getter exists in `F35R_FlightModelComponent`; ENG / FCS shows CLAW mode, CG %MAC, G-limit and STOVL LF/3B/RP instead.
- Panel backlight rotary stores state (`OFF/NVG/DAY`) and is shown in the tooltip; the LED/legend material swap needs the Workbench-imported materials.
- `F35R_PcdBrightRotaryAction` must be added to the jet prefab action list in Workbench (range 0..2, step 1).

# F-35B Input & Keybind Diagnosis Report

**Date:** 2026-12-31
**Safety Checkpoint:** Git branch `backup/pre-input-fix` (created prior to edits; working tree left intact)

---

## 1. Log & Desktop Shortcut Audit

- **KDE Global Shortcuts (`~/.config/kglobalshortcutsrc`):** Checked — **no `Alt+C` binding** exists in KDE/Wayland global shortcuts.
- **Arma Reforger / Enfusion Logs:** No local `error.log`, `console.log`, or `script.log` files were found under standard Linux/Steam/Proton paths (`~/.local/share/Steam`, `~/Documents`, `~/.config`, `~/.var`).
- **Config `.meta` Registrations:**
  - `Configs/System/chimeraInputCommon.conf.meta` → `{795184CF9AD764DB}` (present)
  - `Configs/System/keyBindingMenu.conf.meta` → `{4EE7794C9A3F11EF}` (present)
- **Opposing-Key Polarity & Joystick Axes (`chimeraInputCommon.conf`):** Verified already configured:
  - `F35EFM_Pitch`: `KC_S` (+) / `KC_W` (`NegativeValue 1`) / `gamepad0:left_stick_vertical` / `joystick0:axis_y`
  - `F35EFM_Roll`: `KC_D` (+) / `KC_A` (`NegativeValue 1`) / `gamepad0:left_stick_horizontal` / `joystick0:axis_x`
  - `F35EFM_Yaw`: `KC_E` (+) / `KC_Q` (`NegativeValue 1`) / `joystick0:axis_rz`
  - `F35EFM_Throttle`: `gamepad0:right_trigger` / `joystick0:axis_z` (plus `KC_LSHIFT`/`KC_LCONTROL` via `F35EFM_ThrottleInc`/`F35EFM_ThrottleDec`)
  - `F35EFM_StovlNozzle`: `KC_N` / `joystick0:axis_slider0`

---

## 2. Root Causes Identified

### A. Why `Alt+C` (and `WeaponFire`) Appeared Blank in the Keybind UI
1. **Preset mismatch in `keyBindingMenu.conf`:**
   - `F35_ToggleCockpitCursor` declared `m_sPreset "click"`, while `chimeraInputCommon.conf` uses `Filter InputFilterDown` on the `KC_LMENU + KC_C` and `KC_RMENU + KC_C` combos (no `FilterPreset "click"`).
   - `F35EFM_WeaponFire` declared `m_sPreset "hold"`, while `chimeraInputCommon.conf` defines raw `Digital` sources without a matching `FilterPreset "hold"`.
   - Enfusion's `SCR_KeyBindingMenuConfig` filters displayed bindings by matching `m_sPreset`; a mismatch forces the UI entry to render blank.
2. **Duplicate action declaration (fixed in prior pass):**
   - `F35_ToggleCockpitCursor` was previously duplicated in both `F35_PilotCockpitContext` and `F35R_CockpitCursorContext` (`Overlay` active simultaneously), causing `ActionManager` collision.

### B. Why ALL F-35 Controls Were Dead
1. **Broken pilot detection (`F35EFM_ControllerComponent.GetPilotEntity()`):**
   - Called `m_CompartmentMgr.FindCompartment(0)`, which looks up a slot by `CompartmentID` rather than compartment type/index. Whenever the pilot compartment ID is not `0`, `GetPilotEntity()` returned `null`, forcing `IsLocalPlayerPilot()` to `false` across **all** systems (`F35EFM_ControllerComponent`, `F35R_ClickableCockpit`, `F35R_HmdsOverlay`, `F35R_SystemsManagerComponent`, `F35R_TactileFeedback`, cockpit actions).
2. **No per-frame `EOnFrame` context activation in `F35EFM_ControllerComponent`:**
   - `OnPostInit` registered only `EntityEvent.INIT | EntityEvent.SIMULATE` (missing `EntityEvent.FRAME`).
   - Enfusion `InputManager.ActivateContext(...)` must run every render frame; calling it only inside `EOnSimulate` breaks input responsiveness and stops completely when the rigidbody sleeps on the ground.
3. **Pilot hotkey context ordering (`F35R_SystemsManagerComponent.PollPilotHotkeys()`):**
   - Polled `F35R_CycleDropTanks`, `F35R_JettisonDropTanks`, `F35R_CycleEotsPalette`, and `F35R_ToggleSelfLase` before `F35R_ClickableCockpit.Update()` activated `F35_PilotCockpitContext`, and `F35R_ClickableCockpit` skipped activating it while in third-person view.

---

## 3. Exact Fixes Applied

| File | Change |
|---|---|
| `F-35 Realism Mod/Configs/System/chimeraInputCommon.conf` | Removed duplicate `Action F35_ToggleCockpitCursor` from `F35R_CockpitCursorContext`; changed `KC_LMENU + KC_C` and `KC_RMENU + KC_C` combos in `F35_PilotCockpitContext` to `Filter InputFilterDown`. |
| `F-35 Realism Mod/Configs/System/keyBindingMenu.conf` | Removed mismatched `m_sPreset "click"` from `F35_ToggleCockpitCursor` and `m_sPreset "hold"` from `F35EFM_WeaponFire`. |
| `F-35 Realism Mod/Scripts/Game/F35_EFM/F35EFM_ControllerComponent.c` | Added pre-allocated `m_aCompartments` array (zero hot-path allocations); updated `GetPilotEntity()` to iterate `GetCompartments(...)` matching `ECompartmentType.PILOT` / `PilotCompartmentSlot` (with first-occupant fallback); added `PlayerController.GetControlledEntity()` fallback in `IsLocalPlayerPilot()`; registered `EntityEvent.FRAME` in `OnPostInit`; moved `PollPilotInput()` into `EOnFrame` (removed duplicate call from `EOnSimulate`). |
| `F-35 Realism Mod/Scripts/Game/F35R/Systems/F35R_SystemsManagerComponent.c` | Activated `F35_PilotCockpitContext` in `PollPilotHotkeys()` alongside `F35R_DebugContext`. |
| `F-35 Realism Mod/Scripts/Game/F35R/Cockpit/F35R_ClickableCockpit.c` | Added `IsHoveringInteractable()` and `WidgetManager.SetCursor(0);` while cursor mode is active. |
| `F-35 Realism Mod/Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c` | Added a software cockpit cursor reticle on `m_wCanvas` (`C_CYAN` idle, `C_GREEN` over interactable) at `WidgetManager.GetMousePos(mx, my)`. |

---

## 4. Verification Results

- `python3 "F-35 Realism Mod/tools/validate_f35r_static.py"` → **0 errors, 0 warnings**
- `python3 Tools/F35_EFM_Verify/audit_cockpit.py` → **PASS: All 5 cockpit verification gates passed (0 errors)**
- `python3 Tools/F35_EFM_Verify/audit_enforce.py` → **PASS: 0 legacy references, 0 hot-path allocations, 0 syntax bleed, 0 TODO/STUBs**
- `python3 Tools/F35_EFM_Verify/verify_envelope.py` → **PASS: ALL 9/9 480 Hz 6-DOF ENVELOPE CHECKS PASSED**

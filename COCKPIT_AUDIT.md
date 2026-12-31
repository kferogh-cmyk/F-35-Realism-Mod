# F-35B Cockpit, Input, Geometry & Legacy UI Audit Report

**Date:** 2026-12-31
**Addon:** `F-35 Realism Mod` (`addon.gproj`, ID `F35RealismMod`, GUID `6B3B3C924F396A07`)
**Target Engine:** Enfusion / Arma Reforger `1.9.0.42`
**Reference Base Addon:** `DriftusyF-35_6F35B2C0C0F35B01` (read-only dependency, non-FM assets/hooks only)

---

## 1. Clickable Cockpit & Custom Software Inventory

| File / Component | Lines | Status | Root Cause / Notes |
|---|---|---|---|
| `F-35 Realism Mod/Scripts/Game/F35_EFM/*.c` (13 files) | full | **WIRED & ACTIVE** (on `F35B_EFM.et`) | Clean-room 6-DOF External Flight Model (`F35EFM_ControllerComponent`, `F35EFM_AnimationBridgeComponent`, `F35EFM_ReplicationComponent`, etc.). Previously had **no** cockpit, HMDS, PCD, electrical, or systems components attached to `F35B_EFM.et`. |
| `F-35 Realism Mod/Prefabs/Vehicles/Air/F35B/F35B_EFM.et` | 1–30 | **BROKEN** | Sets `COC_F35_FlightComponent { Enabled 0 }` and attaches only the 3 `F35EFM_*` components. Zero cockpit/PCD/HMDS/electrical/systems/clickable components attached. Missing `F35B_EFM.et.meta` (Workbench assigns null GUID, `error.log:23`). |
| `F-35 Realism Mod/Prefabs/Vehicles/Air/F35B/F35B_DCS.et` | 1–641 | **BROKEN** | Legacy pre-EFM track using `COC_F35_FlightComponent` + `F35R_FlightModelComponent` instead of `F35_EFM`. Missing `F35B_DCS.et.meta` (`error.log:22`). |
| `F-35 Realism Mod/Configs/EntityCatalog/Factionless/Vehicles_EntityCatalog_Factionless.conf` | 1–18 | **BROKEN** | Wrong folder casing (`Factionless/` vs. base-game/Driftusy `FactionLess/`), missing `.conf.meta` (`{77243A71AF0E5A75}`), and bare un-GUIDed path reference preventing custom F-35 prefabs from appearing in Game Master (`script.log:106`). |
| `F-35 Realism Mod/Configs/System/chimeraInputCommon.conf` | 1–116 | **BROKEN** | Missing `.conf.meta` (`{795184CF9AD764DB}`) -> null GUID (`error.log:19`). Uses invalid keycode `keyboard:KC_LALT` (line 40). Context priority inversion (`F35R_DebugContext` Pri 10, `F35R_CockpitCursorContext` Pri 30 < vanilla camera/freelook Pri 40). |
| `F-35 Realism Mod/Configs/System/keyBindingMenu.conf` | 1–68 | **BROKEN** | Missing `.conf.meta` (`{4EE7794C9A3F11EF}`) -> Workbench fails to merge keybinding category menu. |
| `F-35 Realism Mod/UI/layouts/F35R/F35R_PCD_Overlay.layout` | 1–37 | **ORPHANED/UNUSED & BROKEN** | Zero scripts call `CreateWidgets` or `FindAnyWidget` on it. Missing `.layout.meta`. Line 28 references non-existent `.edds` (`F35R_PCD_OverlayFrame_1024.edds`). |
| `F-35 Realism Mod/Scripts/Game/F35R/Cockpit/F35R_ClickableCockpit.c` | full | **BROKEN** | Hard-coupled to `COC_F35_FlightComponent` and `F35R_SystemsManagerComponent`; inactive on `F35B_EFM.et`. Polls `GetActionValue("F35_ToggleCockpitCursor")` instead of `InputManager.AddActionListener(...)`. |
| `F-35 Realism Mod/Scripts/Game/F35R/Cockpit/F35R_CockpitHotspots.c` | full | **BROKEN** | Generated hotspot coordinates diverge 20–72 cm from `F35R_Cockpit_Assets.blend` (`POS_SW_STOVL`, `POS_ROT_PCD_BRT`, `POS_ROT_PANEL_BRT`, `POS_ROT_VOLUME/TACAN/LASER`). Gear hotspot sits inside the cramped 2×4 left button box. |
| `F-35 Realism Mod/Scripts/Game/F35R/Cockpit/F35R_RightCockpitPanel.c` | full | **BROKEN** | Hard-coupled to `COC_F35_FlightComponent` / `F35R_SystemsManagerComponent`; inactive on `F35B_EFM.et`. |
| `F-35 Realism Mod/Scripts/Game/F35R/Cockpit/F35R_TouchscreenPCD.c` | full | **BROKEN** | Hard-coupled to `COC_F35_FlightComponent` & `F35R_FlightModelComponent`; inactive on `F35B_EFM.et`. Allocates `new F35R_PcdHotspot` and `new *DrawCommand` objects inside per-frame `Update` / `Button` loops. |
| `F-35 Realism Mod/Scripts/Game/F35R/Cockpit/F35R_HmdsOverlay.c` | full | **BROKEN** | `modded class COC_F35_HMD` still calls `super.Update(dt)` (line 68) and `super.DrawSymbology()` (line 507), leaking Driftusy's legacy HUD text and gauges. Inactive on `F35B_EFM.et`. |
| `F-35 Realism Mod/Scripts/Game/F35R/Systems/F35R_SystemsManagerComponent.c` | full | **BROKEN** | Hard-coupled to `COC_F35_FlightComponent` and `F35R_FlightModelComponent`; inactive on `F35B_EFM.et`. |
| `F-35 Realism Mod/Scripts/Game/F35R/Power/F35R_ElectricalBusComponent.c` | full | **BROKEN** | Hard-coupled to `COC_F35_FlightComponent`; inactive on `F35B_EFM.et`. |
| `F-35 Realism Mod/Scripts/Game/F35R/Actions/F35R_CockpitActions.c` | full | **BROKEN / PARTIAL ORPHAN** | `F35R_PcdBrightRotaryAction` (lines 255–326) is **ORPHANED/UNUSED** (never attached in any `.et`). Remaining actions couple to `COC_F35_FlightComponent`. |
| `F-35 Realism Mod/Scripts/Game/F35R/Flight/*.c` (10 files) | full | **ORPHANED/SUPERSEDED** | Pre-EFM flight model superseded by clean-room `Scripts/Game/F35_EFM/*.c`. (`F35R_NonFfbFeedback.c` to be converted to standalone `F35R_TactileFeedback.c` reading `F35_EFM`.) |
| `F-35 Realism Mod/Scripts/Game/F35R/Weapons/F35R_EotsLaserComponent.c` | line 82 | **BROKEN** | Allocates `new TraceParam()` inside `TraceEotsAimPoint()` called from `EOnFrame`; hard-coupled to `COC_F35_FlightComponent` / `F35R_FlightModelComponent`. |
| `F-35 Realism Mod/Assets/Vehicles/F35B_DCS/Cockpit/{Meshes/*.fbx, Materials/*.emat, Textures/*.png}` | all | **ORPHANED/UNIMPORTED** | Source FBX/PNG files have no `.xob`/`.edds` imports. All 10 `.emat` files lack `.emat.meta` files (null GUID warnings in Workbench `error.log`). |
| `F-35 Realism Mod/UI/Textures/F35R/PCD/*.png` | 3 files | **ORPHANED/UNIMPORTED** | No `.edds` imports or `.meta` files; unreferenced at runtime. |

---

## 2. `Alt+C` Toggle Failure Root Cause (5 Compounding Defects)

1. **Invalid Enfusion Keycode (`Configs/System/chimeraInputCommon.conf:40`):**
   Uses `Input "keyboard:KC_LALT"`. Base-game `data007.pak/Configs/System/chimeraInputCommon.conf` uses DirectInput scan-code names where Left Alt is **`keyboard:KC_LMENU`** (Right Alt is `KC_RMENU`). `KC_LALT` never resolves to a physical key.
2. **Unregistered Input Config (`error.log:19`):**
   `Configs/System/chimeraInputCommon.conf` lacks `chimeraInputCommon.conf.meta` (`{795184CF9AD764DB}`), so Workbench loads it with a null GUID instead of merging `Contexts +` into the base-game `ActionManager`.
3. **Context Priority Inversion & Alt-Freelook Conflict (`Configs/System/chimeraInputCommon.conf:3-5, 72-74`):**
   `F35R_DebugContext` (hosting `F35_ToggleCockpitCursor`) sits at `Priority 10`, and `F35R_CockpitCursorContext` (`Flags 0x6 0` = `Overlay | CursorVisible`) sits at `Priority 30`.
   Base-game contexts sit **above** them at `Priority 40`:
   - `CharacterFreelookMouseContext` (`Priority 40, Flags 0xa 0`) — triggered specifically by holding `KC_LMENU`!
   - `PlayerCameraContext` (`Priority 40, Flags 0x2 0`)
   - `ActionMenuContext` (`Priority 40, Flags 0xa 0`)
   - `CharacterWeaponAimContext` (`Priority 40, Flags 0xa 0`)
   Result: holding Alt activates freelook above our context, swallowing `Alt+C`, mouse clicks, and cursor focus. Fix: host `F35_ToggleCockpitCursor` in a dedicated pilot-only context `F35_PilotCockpitContext` at **`Priority 45, Flags 0x2 0`** (`Overlay`), and raise `F35R_CockpitCursorContext` to **`Priority 60, Flags 0x6 0`** (`Overlay | CursorVisible`), keeping `F35EFM_FlightContext` at `Priority 25, Flags 0x2 0` alive underneath.
4. **Conflicting Sub-Filters & Polling (`chimeraInputCommon.conf:36-50`, `F35R_ClickableCockpit.c:248`):**
   Child `InputSourceValue` nodes inside `InputSourceCombo` specify nested `InputFilterDown` + `InputFilterClick` conflicting with parent `FilterPreset "click"`. Furthermore, `F35R_ClickableCockpit` polls `GetActionValue("F35_ToggleCockpitCursor")` in `EOnFrame` instead of binding `InputManager.AddActionListener("F35_ToggleCockpitCursor", EActionTrigger.DOWN, ...)` while the local pilot is seated in first-person.
5. **Missing Prefab Attachment:**
   `F35R_ClickableCockpit` is never attached or instantiated on `F35B_EFM.et`.

---

## 3. Left-Console Geometry / Clipping Root Cause (Landing Gear Lever vs. Button Box)

Two compounding defects cause the landing gear lever to clip into / protrude through the left-console button box:

1. **Base Runtime `COC_F35_Cockpit.c` (`lines 35, 144-195, 237-252`):**
   - `COC_F35_SwPanel.et` (local bbox `X: -0.064..+0.064, Y: -0.084..+0.046, Z: -0.005..+0.070`) is spawned at `P_O = "-0.365 2.622 6.617"` (shifted +7 cm up / +6 cm nearer in `v18b`).
   - `SW_GEAR = 7` (`COC_F35_GearHandle.et`, local bbox `X: -0.0112..+0.0112, Y: -0.0047..+0.0047, Z: -0.0372..-0.0020`) is crammed directly into the bottom-right cell of the 2×4 button grid (`SwitchX(7) = +0.045, SwitchY(7) = -0.052, PIVOT_Z = -0.003`), **2 mm inside** the panel's front face (`Z = -0.0050`), swinging `±24°` across its own procedural LED box at `ly = -0.0685`.
2. **Repo Blender / FBX Asset (`Assets/Vehicles/F35B_DCS/Cockpit/Source/F35R_Cockpit_Assets.blend` & `Meshes/F35R_LeftPanel.fbx`):**
   - BVH triangle intersection check proved:
     - `F35R_SW_Lever_GEAR_LOD0` (`Z = 6.5834..6.6122`) intersects `F35R_LeftPanel_Base_LOD0` (`Z = 6.6015..6.6313`) with **24 intersecting triangle pairs**.
     - `F35R_SW_Lever_GEAR_LOD0` intersects `F35R_SW_Collar_GEAR_LOD0` with **75 intersecting triangle pairs**.
     - `F35R_SW_GearWheel_LOD0` intersects `F35R_SW_GearWheelHub_LOD0` with **104 intersecting triangle pairs**.
   - **Authentic F-35B Fix:** Separate the Landing Gear Handle onto its own dedicated forward-left vertical sub-panel (`P_GEAR_O = "-0.258 2.658 6.648"`) under the lower-left PCD glare-shield with its own vertical track and 3-green `NOSE / LEFT / RIGHT` downlock LEDs, clear (> 4.9 cm in X) of the 8-switch left utility/start button box (`P_BOX_O = "-0.375 2.612 6.605"`, holding `BATT`, `IPP`, `ENG START`, `CANOPY`, `PARK BRK`, `LIGHTS`, `MASTER ARM`, `STOVL`).

---

## 4. Legacy / Original Mod UI Leak Root Cause

1. **`COC_F35B_Base.et:620-622`:** `SCR_BaseHUDComponent "{37C2676694790BC7}"` already has `Enabled 0` (vanilla Reforger vehicle HUD is disabled).
2. **`COC_F35_FlightComponent.c:1518-1522` + `COC_F35_HMD.c:179-259`:** Whenever `COC_F35_FlightComponent` is enabled, it instantiates `COC_F35_HMD` directly onto `GetGame().GetWorkspace()` at z-order 50 (bypassing `SCR_HUDManagerComponent`), rendering legacy `KM/H` speed, `M AGL` altitude, `vel/340` Mach, caution banners, 3rd-person rails (`m_wFrame`), look-at switch tags (`DrawSwitchTag`), and arcade coach deck (`m_wDeck`).
3. **`F35R_HmdsOverlay.c:68, 507`:** `modded class COC_F35_HMD` calls `super.Update(dt)` and `super.DrawSymbology()`, keeping Driftusy's default widgets visible on screen.
4. **`COC_F35B_Base.et:677-1105` (`ActionsManagerComponent`):** Registers **38 legacy `COC_F35_JetAction` entries** (`"Ready to fly"`, `"Coach hints"`, `"Auto-gear"`, `"Assisted/Pro"`, `"Auto-land"`, `"Switch: BATT"`, etc.) on `"f35_cockpit"`, leaking arcade action prompts in the cockpit.
5. **Fix:** Keep `COC_F35_FlightComponent { Enabled 0 }` and `SCR_BaseHUDComponent { Enabled 0 }` on `F35B_EFM.et` / `F35B_DCS.et`, suppress `COC_F35_HMD.Update` and `COC_F35_JetAction.CanBeShownScript` / `CanBePerformedScript` whenever `F35EFM_ControllerComponent` or `F35R_SystemsManagerComponent` is present on the owner (leaving vanilla `COC_F35B_CAS.et` completely untouched).

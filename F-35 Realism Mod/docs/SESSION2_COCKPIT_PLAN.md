# Session 2 — Reference-Accurate Blender MCP Cockpit & DCS Clickable Cockpit

**Project:** F-35B Lightning II (DCS Realism) — Arma Reforger / Enfusion **1.9.0.42**
**Mod root:** `F-35 Realism Mod/` (GUID `6B3B3C924F396A07`)
**Execution mode:** Fully autonomous, strictly sequential (no parallel subagents, serialized Blender MCP access), non-destructive outside mod root, no fabricated GUIDs, clean checkpoints after Track 1 and Track 2.

---

## Phase 0 — Audit & Research Findings

### 0.1 Existing mod cockpit assets (`Assets/Vehicles/F35B_DCS/Cockpit/`)
- `Source/F35R_Cockpit_Assets.blend` (+ `.blend1`), `Meshes/F35R_PCD_Assembly.fbx`, `Meshes/F35R_RightPanel.fbx`.
- **Materials (6 `.emat`, all `MatPBRBasic` / `MatPBRBasicGlass` matching Driftusy's `COC_F35_*.emat` convention):**
  - `F35R_Cockpit_Composite` → `_BCR.edds` + `_NMO.edds`, `metal.gamemat`.
  - `F35R_PCD_Bezel` → `_BCR` + `_NMO` + `_E` (`Emissive 0.22 0.95 0.42 1`, `EmissiveLV 1.8`).
  - `F35R_PCD_Glass` → `MatPBRBasicGlass`, `_BCR`, `AlphaMul 0.18`, `BlendMode AlphaBlend`, `RoughnessScale 0.08`, `ZWrite 0`.
  - `F35R_PCD_Screen` → `$rendertarget` BCR+Emissive, `EmissiveLV 2.8`.
  - `F35R_Placards` → `_BCR` + `_NMO` + `_E` (`EmissiveLV 1.6`, `CastShadow 0`).
  - `F35R_RightPanel` → `_BCR` + `_NMO` + `_E` (`Emissive 0.25 0.98 0.45 1`, `EmissiveLV 2.2`).
- **Baked `.png` textures (12, all power-of-two, 8-bit RGBA):**
  - `2048²`: `Cockpit_Composite_BCR/NMO`, `PCD_Bezel_BCR/NMO/E`, `RightPanel_BCR/NMO/E`.
  - `1024²`: `PCD_Glass_BCR`, `Placards_BCR/NMO/E`.
  - Verified channel packing against Enfusion 1.9.x convention (`Mavericktfius/arma-reforger-modding`, `gamers.wiki` BCR/NMO guide):
    - `_BCR`: RGB = Base Color (sRGB, matte dark grey ~15–45/255), A = Roughness (~0.61–0.71 on composite, 0.08 on glass).
    - `_NMO`: RG = DirectX normal (+X, **−Y** green, flat 127.5/127.5), B = Metalness (~0.12–0.20), A = AO (~0.87–0.95).
    - `_E`: emissive mask for NVG-compatible backlit legend / switch indicators.
  - Reference: Driftusy `COC_F35_Cockpit.emat`, `COC_F35_SwPanel.emat`, `COC_F35_HelmetVisor.emat`, `COC_F35_Cockpit_BCR/NMO.edds`.

### 0.2 Real F-35B cockpit references (visual + technical web research)
- **PCD:** full-panel-width 20 × 8 in (50 × 20 cm) = **2.5:1** panoramic touchscreen ( FAA / EASA device reports; Lockheed Martin / SLDinfo / Realsimulator). No traditional HUD glass; flight symbology is projected on the Gen III HMDS.
- **Layout:** throttle on the **left**, sidestick on the **right**, US16E ejection seat, wide glare shield with standby/front auxiliary bezel; primary left-console switches (Battery, IPP, Engine Start/Gen, Canopy, Ladder, Lights, Master Arm, Landing Gear) and right-console switches (Generator/Aux, Hyd B Isolate, ECS/OBOGS, Fuel Dump, Radar AESA, EOTS FLIR, RWR/EW, Master Caution Ack). STOVL conversion and ejection safe/arm complete the pilot-facing controls.
- **Finishes:** matte dark-grey anti-reflective composite (roughness ~0.65–0.75), anodized switch metal with edge wear, knurled rotaries, NVG-compatible low-glare green/white backlit legends, low-glare PCD cover glass.

### 0.3 Enfusion `1.9.x` clickable-cockpit pattern (verified from BIKI / base-game configs)
- `Configs/System/chimeraInputCommon.conf` context flag bits (verified from base-game `InventoryContext 0x4`, `CharacterMovementContext 0x2`, `CharacterFreelookMouseContext 0xa`):
  - `0x2` = **Overlay** (lets lower-priority overlay-capable contexts keep running).
  - `0x4` = **CursorVisible** (shows the game mouse cursor; blocks mouse-look contexts below priority).
  - `0x8` = **Exclusive** (used by Driftusy `COC_F35_Context` `Priority 20 Flags 0xa 0`).
- **Design:** `F35R_CockpitCursorContext` with `Priority 30`, `Flags 0x6 0` (`Overlay | CursorVisible`), containing only cockpit mouse actions (`F35R_MouseLeft`, `F35R_MouseRight`, `F35R_MouseWheelUp`, `F35R_MouseWheelDown`). Priority 30 > Driftusy 20 blocks the vanilla `CharacterLookContext` (mouse look), while `Overlay` keeps Driftusy's `COC_F35_Context` (`0xa`) active so **HOTAS and keyboard flight controls are never blocked**. The toggle action (`F35_ToggleCockpitCursor`, default `LAlt + C`) lives in an always-active low-priority context with `Overlay` so it can turn cursor mode on and off.
- **Verified APIs** (from unpacked `_BaseGameFull/scripts`):
  - `WidgetManager.GetMousePos(out int x, out int y)` → native pixels.
  - `WorkspaceWidget.ProjScreenToWorldNative(float x, float y, out vector outDir, BaseWorld world, int cam = -1)` → world-space ray origin + direction; transform to jet-local with `owner.CoordToLocal()` / `owner.VectorToLocal()`.
  - `WidgetManager.GetReferenceScreenSize`, `WorkspaceWidget.DPIUnscale`, `GetGame().GetMenuManager().IsAnyMenuOpen()`.
- **Existing clickable framework (reuse, don't replace):**
  - `F35R_TouchscreenPCD.c` (`modded COC_F35_PCD`): 4-portal 1600×624 PCD, 8 pages, exact two-triangle Möller–Trumbore UV raycast against `P_TL/P_TR/P_BR/P_BL`, `TriggerHoveredTouch()`, `m_bCursorValid`, `m_fCursorX/Y`, `m_aHotspots`.
  - `F35R_RightCockpitPanel.c`: 8 right-console switches with `ActivateSwitch(idx)`, `GetSwitchLabel(idx)`, `RP_O/RP_X/RP_Y/RP_Z` plane frame.
  - Driftusy `COC_F35_Cockpit.c`: 8 left-console switches (`SW_BATT..SW_GEAR`) and `COC_F35_FlightComponent.RequestToggle(flag)` / `RequestEject()` / `RequestToggleSysFlag`.
  - `F35R_CockpitActions.c`: `F35R_PcdTouchAction`, `F35R_RightPanelSwitchAction`, `F35R_PcdModeAction`, `F35R_PcdBrightAction`.

---

## Track 1 — Geometry & PBR via Blender MCP (in execution)
**Live scene audit findings (`F35R_Cockpit_Assets.blend`, Blender 5.2.3 LTS, EEVEE Next, 33 objects, `PilotPOV` 28 mm camera):**
- PCD screen `F35R_PCD_Screen` + `F35R_PCD_Glass`: 0.556 × 0.217 m = 2.562:1 (2.5% wide vs 20×8" 2.5:1), clean 0..1 UVs (zero stretching), rotated X −7° to match Driftusy's measured quad.
- `F35R_PCD_Bezel` 24v/18f (0.62 × 0.06 × 0.291 m); `F35R_GlareShield` 18v/6f; `F35R_Placard_Plate` clean 0..1 UVs.
- `F35R_RightPanel_Base` + 24 child meshes (8 × collar/lever/LED for GEN_AUX, HYD_ISOL, ECS_OBOGS, FUEL_DUMP, RADAR, EOTS, RWR, CAUT_ACK).
- **UV defects found:** RightPanel_Base 25/30 zero-area faces; PCD_Bezel 8/18 zero-area + 39× density spread; GlareShield u 0..1.568 / v 0.028..1.110 spill.
- **Missing pilot-facing functional geometry:** left console, guards, rotaries, STOVL lever, front standby bezel, sidestick/throttle silhouettes, and ALL `Plain Axes` pivot empties (0 existed).
- **FBX axis mapping verified by headless FBX import roundtrip:** Blender local → Enfusion jet-local `Xe = Xb`, `Ye = Zb + 2.86765`, `Ze = Yb + 6.7721` (PCD center at Blender origin ↔ in-game PCD center).
- Track 1 pass repairs the UVs, refines PCD to exact 2.5:1, adds left console/guards/rotaries/STOVL/front bezel/sidestick-throttle silhouettes, creates named `PIVOT_*` Plain Axes empties, exports `docs/cockpit_hotspots.json` from those pivots, updates PBR `_BCR`/`_NMO`/`_E` maps (POT, DirectX −Y green normals), exports `.fbx`, and self-checks daylight + night `PilotPOV` renders.

## Track 2 Plan — DCS Mouse-Clickable Cockpit
1. **Done:** `F35_ToggleCockpitCursor` (LAlt+C, gamepad View+LStick click) added to `F35R_DebugContext`; `F35R_CockpitCursorContext` (`Priority 30`, `Flags 0x6 0` = Overlay|CursorVisible) with `F35R_MouseLeft` (`mouse:button0`), `F35R_MouseRight` (`mouse:button1`), `F35R_MouseWheel` (`mouse:wheel`, AnalogRelative) in `Configs/System/chimeraInputCommon.conf`; rebindable entry in `Configs/System/keyBindingMenu.conf`.
2. **Done:** New local-only `Scripts/Game/F35R/Cockpit/F35R_ClickableCockpit.c`, created/destroyed/updated alongside `F35R_RightCockpitPanel` inside `F35R_SystemsManagerComponent.EOnFrame`:
   - Tracks cursor mode; auto-disables on menu open, pilot exit, ejection (`F35R_GetEjectSeat()`), destruction, or third-person view.
   - Reads exact 3D hotspot positions from `F35R_CockpitHotspots.c`, generated from Blender's `docs/cockpit_hotspots.json` by `tools/gen_hotspot_consts.py`.
   - Screen-to-world mouse ray from `WidgetManager.GetMousePos` + `WorkspaceWidget.ProjScreenToWorldNative` → `owner.CoordToLocal`/`VectorToLocal`; nearest ray-sphere hit for physical switches, else two-triangle Möller–Trumbore PCD quad intersection → normalized 0..1 UV → `COC_F35_PCD.SetCursorUV/TriggerTouchAt`.
   - Left-click = toggle ON / switch up / PCD tap; right-click = toggle OFF / switch down / PCD secondary; wheel = rotary stepping (PCD brightness, backlight, volume, TACAN, laser, bingo, steerpoint).
   - Minimal hover tooltip `[Control Name] - [Current State]` only while hovering in cursor mode; debug hitbox crosses + PCD quad wireframe tied to Session 1 `F35_ToggleDebugTelemetry` in `F35R_HmdsOverlay.c::DrawClickableCockpitHud`.
3. **Done:** `F35R_TouchscreenPCD.c` extended with `SetCursorUV(u,v)` and `TriggerTouchAt(u,v,secondary)`; `F35R_RightCockpitPanel.c` extended with `ActivateSwitchDir(idx,wantOn)`; `F35R_SystemsManagerComponent.c` extended with server-authoritative `RequestSetSysFlag` RPC.

---

## Workbench Manual Import & Verification Steps (for Session 2 / User)
1. **Open `F-35 Realism Mod/addon.gproj` in Enfusion Workbench 1.9.0.42**; confirm clean script compile (0 `F35R` errors) and let `resourceDatabase.rdb` regenerate.
2. **Register textures (`.png` → `.edds`):** in Resource Browser, right-click each updated PNG under `Assets/Vehicles/F35B_DCS/Cockpit/Textures/` → **Register and Import** (creates `.meta` with a Workbench-generated GUID — never hand-fabricate GUIDs — and `.edds` alongside source). Verify Import Settings: `_BCR` = sRGB / `ColorHQCompression` (RGB base color, A roughness); `_NMO` = Linear / `ColorHQCompression` (RG DirectX normal +X/−Y green, B metalness, A AO); `_E` = sRGB / `ColorHQCompression`. Save settings then **F5** if reimporting.
3. **Import meshes (`.fbx` → `.xob`):** right-click each `.fbx` under `Assets/Vehicles/F35B_DCS/Cockpit/Meshes/` → **Register and Import** with +Y forward / Z up, meters, normals + tangents, LOD0/LOD1 (`_LOD0`/`_LOD1` naming), collision off for interior visual meshes. Confirm generated `.xob` + `.emat` stubs; then point `.emat` slots to the registered `.edds` textures (or keep our existing `.emat` override files, which reference the exact `.edds` paths).
4. **GUID registration / prefab hooks:** assign the newly registered `.xob`/`.emat` resources to the `F35B_DCS.et` cockpit mesh slots via Workbench Resource Picker (GUIDs come from `.meta`); do not paste guessed GUIDs. Our `.c`/`.conf` code uses only existing verified dependency GUIDs plus the new local `6B3B3C92F35A0xxx` config GUIDs.
5. **In-game verification checklist:**
   - Spawn `F-35B Lightning II (DCS Realism)`, enter cockpit; confirm no bottom debug strip/deck by default; PCD 2.5:1 unstretched with all 8 pages, glare shield and left/right console clean.
   - Press **LAlt + C** (or rebind Settings > Controls > F-35 DCS Realism > "Toggle mouse cursor cockpit mode"): cursor appears, mouse-look stops, **HOTAS/keyboard flying still works**. Toggle off with LAlt+C; confirm auto-disable on pause/map, get-out, ejection, and third-person view.
   - Hover switches → compact `[Control Name] - [State]` tooltip only while hovering; left-click toggles ON / right-click OFF (test BATT, IPP, ENG START + guard, MASTER ARM, GEAR, STOVL, left/right console switches); mouse wheel on rotaries steps brightness/TACAN/laser.
   - Click PCD 1:1 (exact UV, no offset/clipping); press **F10** to enable debug telemetry → confirm hotspot crosses + PCD quad wireframe align with the 3D switches for instant alignment tweaks.
   - Vanilla Driftusy `COC_F35B_CAS.et` remains unchanged.

## Verification Checklist
- [x] Blender pilot-eye viewport renders (`docs/F35R_Cockpit_PilotPOV_Day.png`, `..._Night.png`) inspected: upright PCD title/softkeys, 2.5:1 UVs unstretched, symmetric consoles, red guards, legible NVG backlit legends/LEDs, balanced matte roughness, no clipping.
- [x] `docs/cockpit_hotspots.json` exported from 29 Blender `PIVOT_*` Plain Axes empties (+Y forward); 23 interactive controls + 4 PCD corners + 2 guard pivots; console switch pivots aligned to Driftusy's in-game `P_O`/`RP_O` frames.
- [x] All 12 textures POT (2048²/1024²); `_BCR`/`_NMO`/`_E` channel packing and DirectX −Y green normal handedness validated; 3 new `.emat` stubs added.
- [x] Static validation of all `.c`, `.conf`, `.emat`, `.layout`, `.et`, `.png`, and hotspot JSON (`python3 tools/validate_f35r_static.py` → 47 files, 0 errors, 0 warnings).
- [x] Workbench manual `.fbx` → `.xob` / `.png` → `.edds` import steps and in-game checklist documented in `HANDOFF.md` and above.

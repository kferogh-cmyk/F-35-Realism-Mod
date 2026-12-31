# F-35B Cockpit PBR Texture Overhaul & PCD Touchscreen UI Plan

> **Target Engine:** Arma Reforger / Enfusion Engine `1.9.0.42`  
> **Mod Root:** `F-35 Realism Mod/` (strictly non-destructive — zero edits to Driftusy F-35 or any installed addon)  
> **Status:** Complete (ready for Workbench `.fbx`→`.xob` and `.png`→`.edds` import)

---

## 1. Verified Enfusion Material & PBR Channel Conventions

Verified directly against Driftusy F-35 (`DriftusyF-35_6F35B2C0C0F35B01/data.pak`) and Enfusion `MatPBRBasic` / `MatPBRBasicGlass` shader specifications:

| Asset Type | Suffix / Shader | Channel Packing | Notes |
| --- | --- | --- | --- |
| **BaseColor + Roughness** | `*_BCR.png` → `_BCR.edds` | `R/G/B` = Albedo (sRGB), `A` = Roughness (linear, `0` = glossy, `1` = matte) | Imported by Workbench as `BCRMap` |
| **Normal + Metalness + AO** | `*_NMO.png` → `_NMO.edds` | `R` = Normal X, `G` = Normal Y (**DirectX Y-down**), `B` = Metalness, `A` = Ambient Occlusion | Imported by Workbench as `NMOMap` |
| **Emissive Backlight Mask** | `*_E.png` → `_E.edds` | `R/G/B` = Backlit legend emission color (NVG green) | Used with `EmissiveMap`, `Emissive`, `EmissiveLV` |
| **Display Glass** | `MatPBRBasicGlass` | `BlendMode AlphaBlend`, `ZWrite 0`, `CastShadow 0`, `RoughnessScale 0.08`, `AlphaMul 0.18` | Subtle anti-glare AR coating over live screen |
| **Live PCD RenderTarget** | `MatPBRBasic` | `BCRMap "$rendertarget"`, `EmissiveMap "$rendertarget"`, `EmissiveLV 2.8`, `ApplyAlbedoToEmissive 1` | Matches Driftusy `COC_F35_PCD.emat` |

All exported textures strictly use **power-of-two** dimensions (`2048×2048`, `1024×1024`, `1024×512`, `512×512`).

---

## 2. Track A — Blender MCP Cockpit Assets, UVs & PBR Textures

- [x] **Meshes & Calibrated UVs** (`Assets/Vehicles/F35B_DCS/Cockpit/Meshes/` & `Source/`):
  - `F35R_PCD_Assembly.fbx` (`33,116 B`): `F35R_PCD_Screen` (`0.556 m × 0.217 m`, exact 2.56:1 matching `1600×624` PCD with distortion-free `0–1` UV), `F35R_PCD_Bezel` (chamfered composite frame, glare hood, hex screws, lower rocker trim), `F35R_PCD_Glass` (1.2 mm offset anti-glare AR overlay).
  - `F35R_RightPanel.fbx` (`96,636 B`): `F35R_RightPanel_Base` (`0.140 m × 0.115 m × 0.010 m`) matching `F35R_RightCockpitPanel.c` exact 8-switch grid (`GEN/AUX`, `HYD ISOL`, `ECS/OBOGS`, `FUEL DUMP`, `RADAR`, `EOTS`, `RWR`, `CAUT ACK`).
  - `F35R_Cockpit_Assets.blend` (`159,522 B`): Complete source scene including `F35R_GlareShield` and `F35R_Placard_Plate` reference geometry for pilot-POV look-dev.
- [x] **Baked Enfusion PBR Textures** (`Assets/Vehicles/F35B_DCS/Cockpit/Textures/`):
  - `F35R_PCD_Bezel_BCR.png`, `F35R_PCD_Bezel_NMO.png`, `F35R_PCD_Bezel_E.png` (`2048×2048`)
  - `F35R_RightPanel_BCR.png`, `F35R_RightPanel_NMO.png`, `F35R_RightPanel_E.png` (`2048×2048`)
  - `F35R_Cockpit_Composite_BCR.png`, `F35R_Cockpit_Composite_NMO.png` (`2048×2048`)
  - `F35R_Placards_BCR.png`, `F35R_Placards_NMO.png`, `F35R_Placards_E.png` (`1024×1024`)
  - `F35R_PCD_Glass_BCR.png` (`1024×1024`, RGB AR tint + Alpha micro-roughness/fingerprint map)
- [x] **Visual Self-Verification:**
  - Blender MCP daylight seated-pilot render verified (fixed right-console slab clipping & edge UV sampling, re-exported `F35R_RightPanel.fbx`).
  - Blender MCP night/backlit seated-pilot render verified (crisp NVG-green bezel/panel legends, amber warning placards, clean LED contrast).
- [x] **Enfusion `.emat` Materials** (`Assets/Vehicles/F35B_DCS/Cockpit/Materials/`):
  - `F35R_PCD_Bezel.emat`, `F35R_PCD_Glass.emat`, `F35R_PCD_Screen.emat`, `F35R_RightPanel.emat`, `F35R_Cockpit_Composite.emat`, `F35R_Placards.emat`

---

## 3. Track B — 2D UI Symbology & PCD Touchscreen Overhaul

> **Architecture Note:** `F35R_TouchscreenPCD.c` extends `modded class COC_F35_PCD` directly (`1600×624` `RTTextureWidget` + `CanvasWidget`, zero `MFD Framework` dependency). Vanilla Driftusy jets bypass cleanly when `F35R_GetSystems() == null`.

- [x] **2D UI Symbology Assets** (`UI/Textures/F35R/PCD/` & `UI/layouts/F35R/`):
  - `F35R_PCD_Icons_512.png` (`512×512` RGBA, 4×4 mil-spec icon atlas)
  - `F35R_PCD_Reticle_512.png` (`512×512` RGBA, EOTS/TSD compass ring & reticle)
  - `F35R_PCD_OverlayFrame_1024.png` (`1024×512` RGBA, panoramic bezel inner shadow & corner ticks)
  - `F35R_PCD_Overlay.layout` (flat Enfusion FrameWidget/CanvasWidget template)
- [x] **Interactive PCD Script Upgrades** (`Scripts/Game/F35R/Cockpit/F35R_TouchscreenPCD.c`):
  - Modular panoramic layout modes: `4P` (Quad), `2H` (Dual Half Split), `WIDE` (65% TSD + 2 Right Tiles) with live `ComputeEotsVideoRect` alignment across all 3 modes.
  - Brightness / lighting theme modes: `DAY`, `NGT`, `NVG` (cached palette ints, zero per-frame allocations).
  - Authentic power bus gating: `OFF` (dark glass), `BATT`/`IPP` (boot splash + bus readiness badge), `MAIN_GEN` (full operational PCD).
  - Upgraded Top Status & Function Access Bar (FAB) with generous touch targets, hover highlight, and pressed-state flash feedback.
  - Vector **EFI Artificial Horizon / Pitch Ladder / Bank Indicator**, **ENG Bar Gauges**, **SMS Planform Bay/Pylon Schematic**, and combined **CNI (NAV/TACAN/LSR/MADL)** portal.
  - High-G keyboard/action fallbacks (`CycleLayoutMode`, `CycleBrightnessMode`, `QuickAckOrBigView`).
- [x] **Cockpit Fallback Actions** (`Scripts/Game/F35R/Actions/F35R_CockpitActions.c` & `Prefabs/Vehicles/Air/F35B/F35B_DCS.et`):
  - `F35R_PcdModeAction` (cycles `4P -> 2H -> WIDE`)
  - `F35R_PcdBrightAction` (cycles `DAY -> NGT -> NVG`)

---

## 4. Verification Results

- [x] Enforce Script static validation across all **19 `.c` files**: `0` errors, `0` warnings, max locals+params = `43` (`DrawPortalTsd`, well under Enforce Script's 64 cap).
- [x] `.emat` / `.et` / `.layout` / `.conf` / `.gproj` validation across **10 files**: `0` errors, `0` warnings, balanced braces, all relative texture paths resolve to generated `.png` source files.
- [x] Exported PNG texture verification across **15 files**: `0` issues — all power-of-two, all 4-channel RGBA, all non-empty variance.
- [x] Exported FBX & `.blend` verification: non-empty valid files.
- [x] Zero fabricated GUIDs; zero edits outside `F-35 Realism Mod/`.

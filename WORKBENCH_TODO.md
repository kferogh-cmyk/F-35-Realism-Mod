# Manual Enfusion Workbench 1.9.0.42 Steps (Cannot Be Automated On Disk)

No binary `.xob`, `.edds`, or `.rdb` will be fabricated by the automated remediation. Perform the following in Workbench after the scripted fixes land:

1. Open `F-35 Realism Mod/addon.gproj` and compile scripts (`Shift + F7`); resolve any remaining compile errors.
2. Register + import each of the 6 cockpit `.fbx` under `Assets/Vehicles/F35B_DCS/Cockpit/Meshes/` → `.xob` (+Y forward / Z up, meters, normals + tangents, LOD0/LOD1, no collision on interior visuals):
   - `F35R_CanopyBow.fbx`
   - `F35R_GlareShield.fbx`
   - `F35R_LeftPanel.fbx`
   - `F35R_PCD_Assembly.fbx`
   - `F35R_RightPanel.fbx`
   - `F35R_SeatControls.fbx`
3. Register + import all 14 cockpit `.png` under `Assets/Vehicles/F35B_DCS/Cockpit/Textures/` → `.edds` (`_BCR`/`_E` sRGB, `_NMO` linear, `ColorHQCompression`).
4. Generate Workbench-managed `.meta` GUIDs for every imported `.xob`/`.edds` and re-point the 10 `.emat` texture maps to the newly registered `.edds` GUIDs (never hand-type GUIDs).
5. Assign the imported `.xob` + custom `.emat` resources in `F35B_EFM.et` / `F35B_DCS.et` via Resource Picker (replace procedural box panels).
6. Allow Workbench to regenerate `resourceDatabase.rdb` and remove stale entries (e.g. deleted `F35R_LoadoutCatalog.c`).
7. Verify in-game: live 3D PCD, SFD, all 23 hotspot alignments, audio `.acp`/`.sig` signal wiring, and 0 null-GUID warnings in `script.log`.

*(Milestone-specific additions appended below as work progresses.)*

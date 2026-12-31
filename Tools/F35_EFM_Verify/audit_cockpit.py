#!/usr/bin/env python3
"""Static verification suite for F-35B DCS Cockpit, Input, Layout, Legacy UI & Enforce Script."""

from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
MOD = ROOT / "F-35 Realism Mod"
SCRIPTS = MOD / "Scripts" / "Game"
LAYOUTS = MOD / "UI" / "layouts"
PREFAB_EFM = MOD / "Prefabs" / "Vehicles" / "Air" / "F35B" / "F35B_EFM.et"
PREFAB_DCS = MOD / "Prefabs" / "Vehicles" / "Air" / "F35B" / "F35B_DCS.et"
INPUT_CONF = MOD / "Configs" / "System" / "chimeraInputCommon.conf"
KEYBIND_CONF = MOD / "Configs" / "System" / "keyBindingMenu.conf"
CATALOG_CONF = MOD / "Configs" / "EntityCatalog" / "FactionLess" / "Vehicles_EntityCatalog_Factionless.conf"

ERRORS: list[str] = []


def err(msg: str) -> None:
    ERRORS.append(msg)


def strip_comments(text: str) -> str:
    text = re.sub(r"//.*", "", text)
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return text


def check_meta_and_orphans() -> None:
    print("[1/5] Checking .meta registrations & zero orphaned cockpit scripts/layouts...")
    required_metas = [
        INPUT_CONF,
        KEYBIND_CONF,
        CATALOG_CONF,
        PREFAB_EFM,
        PREFAB_DCS,
        LAYOUTS / "F35R" / "F35R_PCD_Overlay.layout",
        LAYOUTS / "F35R" / "F35R_HMDS_Overlay.layout",
    ]
    for p in required_metas:
        if not p.exists():
            err(f"Missing required file: {p.relative_to(ROOT)}")
            continue
        mp = p.with_name(p.name + ".meta")
        if not mp.exists():
            err(f"Missing .meta sidecar: {mp.relative_to(ROOT)}")
        else:
            mtxt = mp.read_text(encoding="utf-8", errors="replace")
            if "MetaFileClass" not in mtxt or not re.search(r'Name\s+"\{[0-9A-Fa-f]{16}\}', mtxt):
                err(f"Invalid .meta header/GUID in {mp.relative_to(ROOT)}")

    # Gather all text across prefabs & scripts for reference checking
    all_c = sorted(SCRIPTS.rglob("*.c"))
    all_corpus = (PREFAB_EFM.read_text(encoding="utf-8") + "\n" + PREFAB_DCS.read_text(encoding="utf-8"))
    file_texts: dict[pathlib.Path, str] = {}
    for c in all_c:
        t = c.read_text(encoding="utf-8", errors="replace")
        file_texts[c] = t
        all_corpus += "\n" + t

    # Check every .layout file is referenced in scripts
    for lay in sorted(LAYOUTS.rglob("*.layout")):
        if lay.name not in all_corpus:
            err(f"Orphaned .layout (never referenced in scripts): {lay.relative_to(ROOT)}")

    # Check every custom F35R file's primary class is referenced outside its own file
    for c in sorted((SCRIPTS / "F35R").rglob("*.c")):
        txt = strip_comments(file_texts[c])
        if re.search(r"\bmodded\s+class\b", txt):
            continue
        classes = [
            m.group(1)
            for m in re.finditer(r"\bclass\s+(F35R_\w+)\b", txt)
            if not m.group(1).endswith("Class")
        ]
        if not classes:
            continue
        others = PREFAB_EFM.read_text(encoding="utf-8") + "\n" + PREFAB_DCS.read_text(encoding="utf-8")
        for oc, ot in file_texts.items():
            if oc != c:
                others += "\n" + strip_comments(ot)
        if not any(re.search(rf"\b{re.escape(cls)}\b", others) for cls in classes):
            err(f"Orphaned script {c.relative_to(ROOT)} (classes {classes} never referenced in prefabs or other scripts)")

    # Ensure zero deleted F35R_FlightModelComponent / F35R_Atmosphere references remain
    for c, raw in file_texts.items():
        clean = strip_comments(raw)
        for dead in ("F35R_FlightModelComponent", "F35R_Atmosphere"):
            if dead in clean:
                err(f"Dead pre-EFM reference '{dead}' in {c.relative_to(ROOT)}")


def check_input_actions() -> None:
    print("[2/5] Checking chimeraInputCommon.conf keycodes & action name integrity...")
    itxt = INPUT_CONF.read_text(encoding="utf-8")
    for bad_key in ("KC_LALT", "KC_RALT"):
        if bad_key in itxt:
            err(f"Invalid Enfusion keycode '{bad_key}' in {INPUT_CONF.relative_to(ROOT)} (use KC_LMENU / KC_RMENU)")

    if "keyboard:KC_LMENU" not in itxt:
        err("Missing valid keyboard:KC_LMENU binding for Alt+C in chimeraInputCommon.conf")

    # Verify priorities: F35_PilotCockpitContext > 40, F35R_CockpitCursorContext > 40 & Flags 0x6
    m_pilot = re.search(r"ActionContext\s+F35_PilotCockpitContext\s*\{[^}]*Priority\s+(\d+)", itxt)
    if not m_pilot or int(m_pilot.group(1)) <= 40:
        err("F35_PilotCockpitContext Priority must be > 40 (above CharacterFreelookMouseContext)")
    m_cur = re.search(r"ActionContext\s+F35R_CockpitCursorContext\s*\{[^}]*Priority\s+(\d+)\s*Flags\s+(0x[0-9a-fA-F]+)", itxt)
    if not m_cur or int(m_cur.group(1)) <= 40 or m_cur.group(2).lower() != "0x6":
        err("F35R_CockpitCursorContext must have Priority > 40 and Flags 0x6 (Overlay | CursorVisible)")

    defined_actions = set(re.findall(r"\bAction\s+(\w+)\s*\{", itxt))
    referenced: set[tuple[str, str]] = set()
    for c in sorted(SCRIPTS.rglob("*.c")):
        clean = strip_comments(c.read_text(encoding="utf-8", errors="replace"))
        for fn in ("GetActionValue", "AddActionListener", "RemoveActionListener"):
            for m in re.finditer(rf'\b{fn}\s*\(\s*"([^"]+)"', clean):
                referenced.add((m.group(1), str(c.relative_to(ROOT))))
    ktxt = KEYBIND_CONF.read_text(encoding="utf-8")
    for m in re.finditer(r'm_sActionName\s+"([^"]+)"', ktxt):
        referenced.add((m.group(1), str(KEYBIND_CONF.relative_to(ROOT))))

    for act, src in sorted(referenced):
        if act not in defined_actions:
            err(f"Action '{act}' referenced in {src} is NOT defined in chimeraInputCommon.conf")


def check_layout_widgets() -> None:
    print("[3/5] Checking .layout widget names against FindAnyWidget() calls...")
    layout_widgets: dict[str, set[str]] = {}
    for lay in sorted(LAYOUTS.rglob("*.layout")):
        txt = lay.read_text(encoding="utf-8")
        layout_widgets[lay.name] = set(re.findall(r'Name\s+"([^"]+)"', txt))
        # Ensure zero broken .edds references inside layouts
        for m in re.finditer(r'"(\{[0-9A-Fa-f]{16}\})?([^"]+\.edds)"', txt):
            rel = m.group(2)
            if rel.startswith("UI/") and not (MOD / rel).exists():
                err(f"Missing texture '{rel}' referenced in {lay.relative_to(ROOT)}")

    all_widget_names: set[str] = set()
    for names in layout_widgets.values():
        all_widget_names |= names

    for c in sorted((SCRIPTS / "F35R" / "Cockpit").rglob("*.c")):
        clean = strip_comments(c.read_text(encoding="utf-8", errors="replace"))
        for m in re.finditer(r'\bFind(?:Any)?Widget\s*\(\s*"([^"]+)"\s*\)', clean):
            wname = m.group(1)
            if wname not in all_widget_names:
                err(f"Widget '{wname}' queried in {c.relative_to(ROOT)} does NOT exist in any .layout file")


def check_legacy_ui_suppression() -> None:
    print("[4/5] Checking legacy Driftusy HUD/action suppression...")
    for pf in (PREFAB_EFM, PREFAB_DCS):
        txt = pf.read_text(encoding="utf-8")
        if pf == PREFAB_EFM:
            if not re.search(r"COC_F35_FlightComponent\s+\"\{[^\"]+\}\"\s*\{\s*Enabled\s+0\s*\}", txt):
                err(f"{pf.relative_to(ROOT)} must disable COC_F35_FlightComponent (Enabled 0)")
            if not re.search(r"SCR_BaseHUDComponent\s+\"\{[^\"]+\}\"\s*\{\s*Enabled\s+0\s*\}", txt):
                err(f"{pf.relative_to(ROOT)} must disable SCR_BaseHUDComponent (Enabled 0)")

    ovr = (SCRIPTS / "F35R" / "Weapons" / "F35R_DriftusyOverrides.c").read_text(encoding="utf-8")
    for required in ("modded class COC_F35_HMD", "modded class COC_F35_JetAction", "SetVisible(false)"):
        if required not in ovr:
            err(f"Missing '{required}' suppression guard in F35R_DriftusyOverrides.c")

    for c in sorted((SCRIPTS / "F35R" / "Cockpit").rglob("*.c")):
        clean = strip_comments(c.read_text(encoding="utf-8", errors="replace"))
        if "super.DrawSymbology" in clean:
            err(f"Legacy super.DrawSymbology() leak in {c.relative_to(ROOT)}")


def extract_method_body(text: str, name: str) -> str:
    m = re.search(rf"\b(?:void|bool|int|float|string|vector)\s+{re.escape(name)}\s*\([^)]*\)\s*\{{", text)
    if not m:
        return ""
    start = m.end() - 1
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start : i + 1]
    return ""


def check_syntax_and_hot_allocs() -> None:
    print("[5/5] Checking Enforce Script syntax & zero per-frame heap allocations...")
    hot_methods = ["EOnFrame", "Update", "DrawSymbology", "DrawPortal", "DrawPageEFI", "DrawPageENG", "DrawPageFUEL", "DrawPageFCS", "DrawPageTSD", "DrawPageSMS", "DrawPageCAS", "TraceEotsAimPoint"]
    for c in sorted((SCRIPTS / "F35R").rglob("*.c")):
        raw = c.read_text(encoding="utf-8", errors="replace")
        clean = strip_comments(raw)
        # Strip string literals for brace/ternary checks
        nostr = re.sub(r'"(?:\\.|[^"\\])*"', '""', clean)

        if nostr.count("{") != nostr.count("}"):
            err(f"Unbalanced braces {{}} in {c.relative_to(ROOT)}")
        if nostr.count("(") != nostr.count(")"):
            err(f"Unbalanced parens () in {c.relative_to(ROOT)}")
        if re.search(r"\bMath\.Exp\s*\(", nostr):
            err(f"Forbidden Math.Exp() in {c.relative_to(ROOT)}")
        if re.search(r"\bMath\.Atan\s*\(", nostr):
            err(f"Forbidden Math.Atan() in {c.relative_to(ROOT)}")
        if re.search(r"\bmodded\s+enum\b", nostr):
            err(f"Forbidden modded enum in {c.relative_to(ROOT)}")
        if re.search(r"\bstatic\s+ref\b", nostr):
            err(f"Forbidden static ref in {c.relative_to(ROOT)}")
        # Enforce Script forbids ternary operator ?:
        if re.search(r"[^=!<>]\s*\?\s*[^:?]+\s*:\s*", nostr):
            err(f"Forbidden ternary '?:' operator in {c.relative_to(ROOT)}")

        for hm in hot_methods:
            body = extract_method_body(nostr, hm)
            if not body:
                continue
            for pat, label in (
                (r"\bnew\s+", "heap alloc 'new'"),
                (r"\.Insert\s*\(", "dynamic array Insert()"),
                (r"\.Resize\s*\(", "dynamic array Resize()"),
                (r"\.Copy\s*\(", "dynamic array Copy()"),
            ):
                if re.search(pat, body):
                    err(f"Per-frame {label} inside {c.name}:{hm}()")


def main() -> int:
    check_meta_and_orphans()
    check_input_actions()
    check_layout_widgets()
    check_legacy_ui_suppression()
    check_syntax_and_hot_allocs()

    if ERRORS:
        print(f"\nFAIL: {len(ERRORS)} cockpit audit error(s):")
        for e in ERRORS:
            print(f"  - {e}")
        return 1

    print("\nPASS: All 5 cockpit verification gates passed (0 errors).")
    return 0


if __name__ == "__main__":
    sys.exit(main())

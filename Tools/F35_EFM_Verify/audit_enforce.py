#!/usr/bin/env python3
"""Static analyzer & clean-room auditor for F-35B EFM Enforce Script modules."""

from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
EFM_DIR = ROOT / "F-35 Realism Mod" / "Scripts" / "Game" / "F35_EFM"

LEGACY_PATTERNS = [
    r"F35R_Flight",
    r"COC_F35_Flight",
    r"Scripts/Game/F35R/Flight",
    r"OldFM_",
]

BLEED_PATTERNS = [
    (r"\bList\s*<", "C# List<T> bleed"),
    (r"\bMathf\.", "Unity Mathf bleed"),
    (r"\bstd::", "C++ std:: bleed"),
    (r"\bvar\s+\w+", "C#/JS var keyword bleed"),
    (r"\bDictionary\s*<", "C# Dictionary<K,V> bleed"),
    (r"\bVector3\b", "Unity Vector3 bleed"),
    (r"\bQuaternion\b", "Unity Quaternion bleed"),
]

HOT_ALLOC_PATTERNS = [
    (r"\bnew\s+", "heap allocation 'new'"),
    (r"\.Insert\s*\(", "dynamic array Insert()"),
    (r"\.Resize\s*\(", "dynamic array Resize()"),
    (r"\.Copy\s*\(", "dynamic array Copy()"),
    (r"string\.Format\s*\(", "string.Format() allocation"),
]

PHYSICS_APPLY_PATTERNS = [
    r"\bApplyForceAt\s*\(",
    r"\bApplyForce\s*\(",
    r"\bApplyTorque\s*\(",
    r"\bApplyImpulse\s*\(",
    r"\bApplyImpulseAt\s*\(",
]

SIM_REACHABLE_METHODS = [
    ("F35EFM_ControllerComponent.c", "EOnSimulate"),
    ("F35EFM_ControllerComponent.c", "PollPilotInput"),
    ("F35EFM_ControllerComponent.c", "UpdateTelemetry"),
    ("F35EFM_Atmosphere.c", "Sample"),
    ("F35EFM_Atmosphere.c", "ComputeWindWorld"),
    ("F35EFM_Atmosphere.c", "ComputeAirspeedMetrics"),
    ("F35EFM_Math.c", "Sample"),
    ("F35EFM_AeroModel.c", "Evaluate"),
    ("F35EFM_AeroModel.c", "ApplyDamageState"),
    ("F35EFM_Propulsion.c", "Step"),
    ("F35EFM_MassBalance.c", "BurnFuel"),
    ("F35EFM_MassBalance.c", "Recompute"),
    ("F35EFM_MassBalance.c", "ComputeGravityOffsetTorque"),
    ("F35EFM_LandingGear.c", "Step"),
    ("F35EFM_LandingGear.c", "EvaluateOleoForce"),
    ("F35EFM_Actuators.c", "Step"),
    ("F35EFM_FBW.c", "Step"),
    ("F35EFM_FBW.c", "ResetTrim"),
]


def strip_comments(text: str) -> str:
    text = re.sub(r"//.*", "", text)
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.DOTALL)
    return text


def extract_methods(code: str) -> list[tuple[str, str]]:
    """Extract (method_name, body_text) pairs via brace matching."""
    methods: list[tuple[str, str]] = []
    pattern = re.compile(
        r"\b(?:override\s+|protected\s+|static\s+)*[\w\[\]]+\s+([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\{",
        re.MULTILINE,
    )
    for m in pattern.finditer(code):
        name = m.group(1)
        if name in {"if", "for", "while", "switch", "else"}:
            continue
        start = m.end()
        depth = 1
        pos = start
        while pos < len(code) and depth > 0:
            ch = code[pos]
            if ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
            pos += 1
        methods.append((name, code[start : pos - 1]))
    return methods


def main() -> int:
    if not EFM_DIR.is_dir():
        print(f"FAIL: Missing EFM directory: {EFM_DIR}")
        return 1

    files = sorted(EFM_DIR.glob("*.c"))
    if not files:
        print("FAIL: No .c files found in F35_EFM/")
        return 1

    errors: list[str] = []
    file_texts: dict[str, str] = {}
    file_methods: dict[str, list[tuple[str, str]]] = {}

    for path in files:
        raw = path.read_text(encoding="utf-8")
        cleaned = strip_comments(raw)
        file_texts[path.name] = cleaned
        file_methods[path.name] = extract_methods(cleaned)

        # 1. Clean-room legacy quarantine
        for pat in LEGACY_PATTERNS:
            if re.search(pat, raw):
                errors.append(f"{path.name}: Legacy FM reference matched '{pat}'")

        # 2. Zero TODO/FIXME/STUB
        if re.search(r"\b(?:TODO|FIXME|STUB)\b", raw):
            errors.append(f"{path.name}: Contains TODO/FIXME/STUB marker")

        # 3. Enforce Script syntax / no C#/C++/Unity bleed
        for pat, desc in BLEED_PATTERNS:
            if re.search(pat, cleaned):
                errors.append(f"{path.name}: {desc}")

        # 4. Class prefix check
        for cm in re.finditer(r"\bclass\s+([A-Za-z_]\w*)", cleaned):
            cls_name = cm.group(1)
            if not cls_name.startswith("F35EFM_"):
                errors.append(f"{path.name}: Class '{cls_name}' missing F35EFM_ prefix")

        # 5. Balanced braces
        if cleaned.count("{") != cleaned.count("}"):
            errors.append(f"{path.name}: Unbalanced braces {{ vs }}")

        # 6. No physics force calls inside EOnFrame or EOnFixedFrame
        for mname, mbody in file_methods[path.name]:
            if mname in {"EOnFrame", "EOnFixedFrame"}:
                for ppat in PHYSICS_APPLY_PATTERNS:
                    if re.search(ppat, mbody):
                        errors.append(f"{path.name}::{mname}: Physics force call '{ppat}' forbidden outside EOnSimulate")

    # 7. Zero heap allocations in EOnSimulate and all reachable hot-path methods
    for fname, target_method in SIM_REACHABLE_METHODS:
        if fname not in file_methods:
            errors.append(f"Missing expected file {fname}")
            continue
        matched = [body for name, body in file_methods[fname] if name == target_method]
        if not matched:
            errors.append(f"Missing expected method {fname}::{target_method}")
            continue
        for body in matched:
            for pat, desc in HOT_ALLOC_PATTERNS:
                if re.search(pat, body):
                    errors.append(f"{fname}::{target_method}: Hot-path violation ({desc})")

    # 8. Mandatory Enfusion physics invariants check
    ctrl = file_texts.get("F35EFM_ControllerComponent.c", "")
    if "SetDamping(0.0, 0.0)" not in ctrl and "SetDamping(0, 0)" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing SetDamping(0.0, 0.0)")
    if "EnableCCD(" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing EnableCCD()")
    if "ApplyForceAt(" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing ApplyForceAt()")
    if "EntityEvent.SIMULATE" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing EntityEvent.SIMULATE mask")

    print(f"Audited {len(files)} Enforce Script files in {EFM_DIR.relative_to(ROOT)}")
    if errors:
        print(f"FAIL: {len(errors)} issue(s) found:")
        for e in errors:
            print(f"  - {e}")
        return 1

    print("PASS: 0 legacy references, 0 hot-path allocations, 0 syntax bleed, 0 TODO/STUBs.")
    print("PASS: All Enfusion Physics API invariants (SetDamping(0,0), EnableCCD, EOnSimulate, ApplyForceAt) verified.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

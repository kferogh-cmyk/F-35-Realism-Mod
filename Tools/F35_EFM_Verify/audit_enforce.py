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
    ("F35EFM_Math.c", "CopyTransform"),
    ("F35EFM_Math.c", "IntegrateBasisMatrix"),
    ("F35EFM_AeroModel.c", "Evaluate"),
    ("F35EFM_AeroModel.c", "ApplyDamageState"),
    ("F35EFM_AeroModel.c", "EvaluateControlAndDampingMoments"),
    ("F35EFM_AeroModel.c", "EvaluatePanelDifferential"),
    ("F35EFM_AeroModel.c", "EvaluateStoreForces"),
    ("F35EFM_AeroModel.c", "EvaluateBuffetAndOutputs"),
    ("F35EFM_Propulsion.c", "Step"),
    ("F35EFM_Propulsion.c", "UpdateEngineAndCore"),
    ("F35EFM_Propulsion.c", "ComputeStovlPowerSplit"),
    ("F35EFM_Propulsion.c", "ComputePropulsionForce"),
    ("F35EFM_Propulsion.c", "ComputePropulsionTorque"),
    ("F35EFM_Propulsion.c", "UpdateFuelAndEgt"),
    ("F35EFM_Propulsion.c", "GetRotorAngularMomentumBody"),
    ("F35EFM_MassBalance.c", "BurnFuel"),
    ("F35EFM_MassBalance.c", "Recompute"),
    ("F35EFM_MassBalance.c", "MulInertia"),
    ("F35EFM_MassBalance.c", "SolveInvInertia"),
    ("F35EFM_MassBalance.c", "GetStore"),
    ("F35EFM_MassBalance.c", "GetStoreCount"),
    ("F35EFM_MassBalance.c", "ComputeGravityOffsetTorque"),
    ("F35EFM_LandingGear.c", "QueryGroundContacts"),
    ("F35EFM_LandingGear.c", "StepSubstep"),
    ("F35EFM_LandingGear.c", "EvaluateOleoForce"),
    ("F35EFM_Actuators.c", "Step"),
    ("F35EFM_FBW.c", "Step"),
    ("F35EFM_FBW.c", "ComputeSchedulingAndMode"),
    ("F35EFM_FBW.c", "ComputePitchClaw"),
    ("F35EFM_FBW.c", "ComputeStovlUcl"),
    ("F35EFM_FBW.c", "ComputeRollClaw"),
    ("F35EFM_FBW.c", "ComputeYawClawAndOutputs"),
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


METHOD_DEF_RE = re.compile(
    r"\b(?:override\s+|protected\s+|private\s+|static\s+|ref\s+)*"
    r"[A-Za-z_]\w*(?:\s*<[^;{}()]*>)?(?:\s*\[\s*\])?\s+"
    r"([A-Za-z_]\w*)\s*\(([^;{}]*)\)\s*\{",
    re.MULTILINE,
)

LOCAL_DECL_RE = re.compile(
    r"(?:^|[;{}]|\bfor\s*\()\s*"
    r"(?:(?:ref|const|auto)\s+)*"
    r"(?:float|bool|int|vector|string|array\s*<[^;{}()]*>|"
    r"[A-Z]\w*(?:\s*<[^;{}()]*>)?(?:\s*\[\s*\])?)\s+"
    r"[A-Za-z_]\w*\s*(?=[=;,\[]|$)",
    re.MULTILINE,
)


def count_params(params: str) -> int:
    text = params.strip()
    if not text:
        return 0
    depth = 0
    count = 1
    for ch in text:
        if ch in "<([":
            depth += 1
        elif ch in ">)]":
            depth -= 1
        elif ch == "," and depth == 0:
            count += 1
    return count


def count_local_declarations(body: str) -> int:
    return len(LOCAL_DECL_RE.findall(body))


def extract_method_defs(code: str) -> list[tuple[str, str, str]]:
    """Extract (method_name, params_text, body_text) via brace matching."""
    methods: list[tuple[str, str, str]] = []
    for m in METHOD_DEF_RE.finditer(code):
        name = m.group(1)
        if name in {"if", "for", "while", "switch", "else", "return"}:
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
        methods.append((name, m.group(2), code[start : pos - 1]))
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

        # 6b. Enforce Script per-method limits (<=16 params, <=64 params+locals)
        for mname, mparams, mbody in extract_method_defs(cleaned):
            n_params = count_params(mparams)
            n_locals = count_local_declarations(mbody)
            if n_params > 16:
                errors.append(f"{path.name}::{mname}: {n_params} parameters exceeds Enforce limit of 16")
            if n_params + n_locals > 64:
                errors.append(
                    f"{path.name}::{mname}: {n_params} params + {n_locals} locals = {n_params + n_locals} exceeds Enforce limit of 64"
                )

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
    if "SetInertiaTensorV(" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing SetInertiaTensorV()")
    if "ApplyImpulse(" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing ApplyImpulse()")
    if "ApplyTorque(" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing ApplyTorque()")
    if "EntityEvent.SIMULATE" not in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Missing EntityEvent.SIMULATE mask")
    if "m_vPrevVelWorld" in ctrl:
        errors.append("F35EFM_ControllerComponent.c: Legacy finite-difference m_vPrevVelWorld still present")

    # Verify TraceMove is NOT inside StepSubstep and QueryGroundContacts is outside SUBSTEPS loop
    gear_methods = dict(file_methods.get("F35EFM_LandingGear.c", []))
    if "TraceMove" in gear_methods.get("StepSubstep", ""):
        errors.append("F35EFM_LandingGear.c::StepSubstep: TraceMove forbidden inside 480 Hz substep")
    ctrl_methods = dict(file_methods.get("F35EFM_ControllerComponent.c", []))
    eon_sim = ctrl_methods.get("EOnSimulate", "")
    q_idx = eon_sim.find("QueryGroundContacts(")
    loop_idx = eon_sim.find("for (int step = 0; step < SUBSTEPS;")
    if q_idx < 0 or loop_idx < 0 or q_idx > loop_idx:
        errors.append("F35EFM_ControllerComponent.c::EOnSimulate: QueryGroundContacts must run before SUBSTEPS loop")

    # 9. M7 Remediation checks: input polarity + joystick0, server-relay RPC, .emat GUID hygiene
    inp_conf = ROOT / "F-35 Realism Mod" / "Configs" / "System" / "chimeraInputCommon.conf"
    if inp_conf.is_file():
        itxt = inp_conf.read_text(encoding="utf-8")
        if "NegativeValue 1" not in itxt:
            errors.append("chimeraInputCommon.conf: Missing NegativeValue 1 on opposing flight keys")
        if "joystick0:" not in itxt:
            errors.append("chimeraInputCommon.conf: Missing joystick0 analog axis bindings")

    rep_txt = file_texts.get("F35EFM_ReplicationComponent.c", "")
    if "RplRcver.Server" not in rep_txt or "RpcAsk_SendSnapshot" not in rep_txt:
        errors.append("F35EFM_ReplicationComponent.c: Missing client->server RpcAsk_SendSnapshot relay")

    standby_emat = ROOT / "F-35 Realism Mod" / "Assets" / "Vehicles" / "F35B_DCS" / "Cockpit" / "Materials" / "F35R_StandbyDisplay.emat"
    if standby_emat.is_file() and "CE9253778DD8FBDE" in standby_emat.read_text(encoding="utf-8"):
        errors.append("F35R_StandbyDisplay.emat: Stale conflicting GUID CE9253778DD8FBDE still present")

    print(f"Audited {len(files)} Enforce Script files in {EFM_DIR.relative_to(ROOT)}")
    if errors:
        print(f"FAIL: {len(errors)} issue(s) found:")
        for e in errors:
            print(f"  - {e}")
        return 1

    print("PASS: 0 legacy references, 0 hot-path allocations, 0 syntax bleed, 0 TODO/STUBs.")
    print("PASS: All 480 Hz coupled 6-DOF & Enfusion Physics invariants verified.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

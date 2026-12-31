#!/usr/bin/env python3
"""Static validation for the F-35 DCS Realism mod (Enforce Script / Reforger configs).

Checks:
  * balanced {}, (), [] across .c/.conf/.et/.layout (strings & comments stripped)
  * forbidden Enforce Script constructs for this project
  * approximate local variable + parameter count per function (Enfusion hard cap 64)
  * config GUID token format in Configs/System/*.conf
Usage: python3 tools/validate_f35r_static.py
"""
import glob
import json
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
errors = []
warnings = []


def strip_code(s):
    # strip // comments, /* */ comments, string literals, char literals
    out = []
    i = 0
    n = len(s)
    while i < n:
        c = s[i]
        nxt = s[i + 1] if i + 1 < n else ''
        if c == '/' and nxt == '/':
            j = s.find('\n', i)
            if j < 0:
                break
            out.append('\n')
            i = j + 1
        elif c == '/' and nxt == '*':
            j = s.find('*/', i + 2)
            i = n if j < 0 else j + 2
        elif c == '"':
            i += 1
            while i < n:
                if s[i] == '\\':
                    i += 2
                    continue
                if s[i] == '"':
                    i += 1
                    break
                i += 1
            out.append('""')
        elif c == "'":
            i += 1
            while i < n:
                if s[i] == '\\':
                    i += 2
                    continue
                if s[i] == "'":
                    i += 1
                    break
                i += 1
            out.append("''")
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def check_balance(path, text):
    t = strip_code(text)
    pairs = {'{': '}', '(': ')', '[': ']'}
    stack = []
    line = 1
    for ch in t:
        if ch == '\n':
            line += 1
        elif ch in pairs:
            stack.append((ch, line))
        elif ch in pairs.values():
            if not stack or pairs[stack[-1][0]] != ch:
                errors.append(f"{path}:{line}: unbalanced '{ch}'")
                return
            stack.pop()
    for ch, ln in stack:
        errors.append(f"{path}:{ln}: unclosed '{ch}'")


FORBIDDEN = [
    (r'\bMath\.Exp\s*\(', 'Math.Exp is undefined in 1.9.0.42; use Math.Pow(2.718281828459045, x)'),
    (r'\bMath\.Atan\s*\(', 'Math.Atan is undefined in 1.9.0.42; use Math.Atan2(x, 1.0)'),
    (r'\bmodded\s+enum\b', 'modded enum is forbidden'),
    (r'\bstatic\s+ref\b', 'static ref table is forbidden'),
    (r'\bnew\s+vector\s*\[', 'dynamic new vector[n] is forbidden'),
]

TYPE_RE = r'(?:float|int|bool|string|vector|void)'


def check_enforce(path, text):
    code = strip_code(text)
    for pat, msg in FORBIDDEN:
        for m in re.finditer(pat, code):
            line = code[:m.start()].count('\n') + 1
            errors.append(f"{path}:{line}: {msg}")
    # raw (not stripped) check for C-style enum casts like (EF35R_PowerState)(
    raw = text
    for m in re.finditer(r'\((EF35R_[A-Za-z0-9_]+)\)\s*\(', raw):
        line = raw[:m.start()].count('\n') + 1
        errors.append(f"{path}:{line}: C-style enum cast ({m.group(1)})(...)")
    # [RplRpc] directly before override (allow attributes before non-override)
    for m in re.finditer(r'\[RplRpc[^\]]*\][ \t\r\n]*(?:protected\s+|private\s+|public\s+)?override\b', raw):
        line = raw[:m.start()].count('\n') + 1
        errors.append(f"{path}:{line}: do not repeat [RplRpc] on override methods")
    # ternary heuristic on stripped code (exclude ?. / ??)
    for m in re.finditer(r'[^?\s]\s+\?\s+[^?:]+\s+:\s+[^:]', code):
        line = code[:m.start()].count('\n') + 1
        warnings.append(f"{path}:{line}: possible ternary operator (?:)")
    # string.Format literal '%' not doubled: scan raw string literals passed to string.Format
    for m in re.finditer(r'string\.Format\(\s*"((?:\\.|[^"\\])*)"', raw):
        lit = m.group(1)
        # remove %% pairs; any leftover % not followed by digit% style placeholder like %1 is suspicious
        tmp = lit.replace('%%', '')
        for pm in re.finditer(r'%(?!\d)', tmp):
            line = raw[:m.start()].count('\n') + 1
            errors.append(f"{path}:{line}: unescaped '%' in string.Format literal (use %%)")
    # disallow placeholder // TODO stubs in shipped scripts
    for m in re.finditer(r'//\s*TODO\b', raw, re.IGNORECASE):
        line = raw[:m.start()].count('\n') + 1
        errors.append(f"{path}:{line}: placeholder // TODO stub is forbidden")


LOCAL_DECL_RE = re.compile(
    r'\b(?:float|int|bool|string|vector|out\s+float|out\s+int|out\s+bool|out\s+string|out\s+vector|inout\s+float|inout\s+int|inout\s+vector)\s+([A-Za-z_][A-Za-z0-9_]*)\b'
)
CLASS_TYPES = ('.c',)


def check_locals(path, text):
    code = strip_code(text)
    # iterate lines, track brace depth of function bodies by finding signatures ending with '{'
    lines = code.split('\n')
    depth = 0
    in_func = False
    func_name = ''
    func_start = 0
    base_depth = 0
    locals_set = set()
    sig_re = re.compile(r'([A-Za-z_][A-Za-z0-9_]*)\s*\(([^()]*)\)\s*(?:const\s*)?$')
    decl_re = re.compile(
        r'^\s*(?:(?:protected|private|public|static|const|override|out|inout|ref)\s+)*'
        r'(?:float|int|bool|string|vector|array<[^>]+>|ref\s+\w+(?:<[^>]+>)?|'
        r'[A-Z][A-Za-z0-9_]*)\s+'
        r'([A-Za-z_][A-Za-z0-9_]*)\s*(?:=|;|,|\))'
    )
    saved_locals = {}
    for ln, line in enumerate(lines, 1):
        # detect function signature accumulating when at class depth 1
        stripped = line.strip()
        if not in_func:
            if depth == 1 and stripped.endswith('{') and '(' in stripped and not stripped.startswith('['):
                # candidate function
                m = sig_re.search(stripped[:-1].strip())
                if m and m.group(1) not in ('if', 'for', 'while', 'switch', 'else'):
                    func_name = m.group(1)
                    func_start = ln
                    in_func = True
                    base_depth = depth
                    locals_set = set()
                    params = m.group(2)
                    # count params
                    pcount = 0
                    if params.strip():
                        pcount = len([p for p in params.split(',') if p.strip()])
                    saved_locals['_params'] = pcount
            depth += line.count('{') - line.count('}')
            continue
        # inside function
        if depth == base_depth + 1 and '(' not in stripped.split('=')[0] and not stripped.startswith('//'):
            for dm in decl_re.finditer(line):
                locals_set.add(dm.group(1))
        depth += line.count('{') - line.count('}')
        if depth <= base_depth:
            total = len(locals_set) + saved_locals.get('_params', 0)
            if total > 64:
                errors.append(f"{path}:{func_start}: {func_name} uses ~{total} locals+params (>64 hard cap)")
            elif total > 48:
                warnings.append(f"{path}:{func_start}: {func_name} uses ~{total} locals+params (near 64 cap)")
            in_func = False


def check_configs(path, text):
    for m in re.finditer(r'"\{([0-9A-Fa-f]+)\}"', text):
        g = m.group(1)
        if len(g) != 16:
            line = text[:m.start()].count('\n') + 1
            errors.append(f"{path}:{line}: GUID token {{{g}}} is not 16 hex chars")


EMAT_MAP_KEYS = ('BCRMap', 'NMOMap', 'EmissiveMap', 'OpacityMap', 'CavityMap')


def check_emat(path, text):
    for key in EMAT_MAP_KEYS:
        for m in re.finditer(r'\b' + key + r'\s+"([^"]+)"', text):
            val = m.group(1)
            if val.startswith('$'):
                continue
            # either GUID-prefixed path or plain path
            res = re.sub(r'^\{[0-9A-Fa-f]{16}\}', '', val).strip()
            if not res.endswith('.edds'):
                line = text[:m.start()].count('\n') + 1
                errors.append(f"{path}:{line}: {key} must reference .edds ('{val}')")
            else:
                # check matching baked source .png exists with power-of-two dimensions
                png = os.path.join(ROOT, res[:-5] + '.png')
                if os.path.isfile(png):
                    check_png_pot(os.path.relpath(png, ROOT))
    if 'NMOMap' in text and not re.search(r'\bSurfaceProperties\b', text):
        warnings.append(f"{path}: NMOMap without SurfaceProperties gamemat")


def check_hotspot_manifest():
    src = os.path.join(ROOT, 'docs', 'cockpit_hotspots.json')
    gen = os.path.join(ROOT, 'Scripts', 'Game', 'F35R', 'Cockpit', 'F35R_CockpitHotspots.c')
    if not os.path.isfile(src):
        errors.append('docs/cockpit_hotspots.json: missing')
        return
    try:
        data = json.load(open(src, encoding='utf-8'))
    except Exception as e:
        errors.append(f'docs/cockpit_hotspots.json: invalid JSON ({e})')
        return
    corners = data.get('pcd_corners', {})
    for k in ('TL', 'TR', 'BR', 'BL'):
        if k not in corners or len(corners[k]) != 3:
            errors.append(f'docs/cockpit_hotspots.json: missing pcd_corners.{k}')
    spots = data.get('hotspots', [])
    if not spots:
        errors.append('docs/cockpit_hotspots.json: empty hotspots array')
    seen = set()
    for s in spots:
        for k in ('id', 'label', 'pos', 'action'):
            if k not in s:
                errors.append(f'cockpit_hotspots.json: hotspot {s.get("id", "?")} missing {k}')
        if len(s.get('pos', [])) != 3:
            errors.append(f'cockpit_hotspots.json: hotspot {s.get("id", "?")} pos must be [x,y,z]')
        if s['id'] in seen:
            errors.append(f'cockpit_hotspots.json: duplicate hotspot id {s["id"]}')
        seen.add(s['id'])
        r = float(s.get('radius_m', 0.019))
        if r < 0.005 or r > 0.08:
            warnings.append(f'cockpit_hotspots.json: hotspot {s["id"]} radius {r} m out of typical range')
    if os.path.isfile(gen):
        gtext = open(gen, encoding='utf-8').read()
        m = re.search(r'static const int COUNT = (\d+);', gtext)
        if not m or int(m.group(1)) != len(spots):
            errors.append('F35R_CockpitHotspots.c: COUNT does not match docs/cockpit_hotspots.json; re-run tools/gen_hotspot_consts.py')
    else:
        errors.append('F35R_CockpitHotspots.c: missing (run tools/gen_hotspot_consts.py)')


def check_png_pot(path):
    with open(os.path.join(ROOT, path), 'rb') as f:
        hdr = f.read(26)
    if len(hdr) < 26 or hdr[:8] != b'\x89PNG\r\n\x1a\n':
        errors.append(f"{path}: invalid PNG header")
        return
    w, h, bd, ct = struct.unpack('>IIBB', hdr[16:26])
    if (w & (w - 1)) or (h & (h - 1)):
        errors.append(f"{path}: {w}x{h} is not power-of-two")
    if ct not in (2, 6) or bd != 8:
        errors.append(f"{path}: expected 8-bit RGB/RGBA PNG (ctype 2 or 6), got bd={bd} ct={ct}")


def main():
    patterns = ['Scripts/Game/F35R/**/*.c', 'Configs/**/*.conf', 'Prefabs/**/*.et',
                'UI/**/*.layout', 'Assets/**/*.emat']
    files = []
    for p in patterns:
        files += glob.glob(os.path.join(ROOT, p), recursive=True)
    files += glob.glob(os.path.join(ROOT, 'Assets/**/*.png'), recursive=True)
    files += glob.glob(os.path.join(ROOT, 'UI/Textures/**/*.png'), recursive=True)
    files = sorted(set(files))
    for f in files:
        rel = os.path.relpath(f, ROOT)
        if f.endswith('.png'):
            check_png_pot(rel)
            continue
        try:
            text = open(f, encoding='utf-8').read()
        except UnicodeDecodeError:
            text = open(f, encoding='utf-8', errors='replace').read()
        check_balance(rel, text)
        if f.endswith('.c'):
            check_enforce(rel, text)
            check_locals(rel, text)
        if f.endswith('.conf'):
            check_configs(rel, text)
        if f.endswith('.emat'):
            check_emat(rel, text)
    check_hotspot_manifest()
    print(f"Validated {len(files)} files under {ROOT}")
    for w in warnings:
        print("WARN ", w)
    for e in errors:
        print("ERROR", e)
    print(f"RESULT: {len(errors)} errors, {len(warnings)} warnings")
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())

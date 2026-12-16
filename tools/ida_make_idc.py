#!/usr/bin/env python3
"""Rebuild an IDA database from the Hex-Rays export, as IDC scripts.

    python3 tools/ida_make_idc.py [decomp/ida/sntrm.c] [build/ida]

The old .idb no longer opens. Load sntrm.exe into a new database, let the
auto analysis finish, then run (File > Script file...):

  1. build/ida/sntrm_names.idc   functions and names: 710 functions, and
                                 the globals whose address the export gives
  2. build/ida/sntrm_types.idc   types: placeholder and checked structs,
                                 then every function prototype it can parse

The second script reports how many prototypes IDA refused; the names are in
place either way. The scripts are made from decomp/, so they stay in build/
and are never committed.

Where the types come from:
  - Actor_t, Object_t, ActionArea_t, Polygon_t: the layouts checked against
    the scene files and the machine code (src/scene.h, src/polygon.h).
  - MousePos_t, MOUSE_POINT: two 16 bit values (mousePos at 0x45742A, and
    cursorHotspotY, an __int16, at 0x457430 right after the x).
  - Enums and ids (ActorStatus, ResourceId, ...): int.
  - Other types the prototypes use: opaque structs, so a declaration that
    needs their size is refused rather than given a wrong one.
"""

import os
import re
import sys

MARK = re.compile(r"^//----- \(([0-9A-F]{8})\) -+$")
SIGNATURE = re.compile(r"([A-Za-z_][A-Za-z0-9_@?]*)\s*(?:<[a-z:]+>)?\s*\(")
GUESSED = re.compile(r"^// ([0-9A-F]{6,8}): using guessed type (.+?);\s*$")
NOT_NAMES = {"int", "void", "char", "DWORD", "_DWORD", "__int64", "signed", "unsigned",
             "__cdecl", "__stdcall", "__thiscall", "__fastcall", "__usercall"}

# Types IDA knows from its Windows type library or its own builtins.
KNOWN = {
    "POINT", "RECT", "LPRECT", "DWORD", "HRESULT", "LPCSTR", "LPSTR", "LONG", "FILE",
    "BYTE", "HDC", "BOOL", "HWND", "UINT", "HINSTANCE", "HKEY", "LCID", "WORD", "WPARAM",
    "LPARAM", "LRESULT", "HANDLE", "LPVOID", "IDirectDrawSurface", "LPDIRECTDRAWSURFACE",
    "IDirectDraw", "IDirectDrawPalette", "LPDIRECTDRAWPALETTE", "MCIERROR", "HMODULE",
    "LPDWORD", "LPCVOID", "SIZE_T", "PALETTEENTRY", "LPPALETTEENTRY", "DDSURFACEDESC",
    "IDirectSoundBuffer", "LPDIRECTSOUNDBUFFER", "IDirectSound", "LPDIRECTSOUND",
    "WAVEFORMATEX", "LPWAVEFORMATEX", "HGLOBAL", "FARPROC", "LPCRITICAL_SECTION",
    "CRITICAL_SECTION", "MSG", "LPMSG", "WNDPROC", "ATOM", "HMENU", "HICON", "HCURSOR",
    "HBRUSH", "LPSECURITY_ATTRIBUTES", "SECURITY_ATTRIBUTES", "LPTHREAD_START_ROUTINE",
    "VOID", "CHAR", "SHORT", "USHORT", "ULONG", "BOOLEAN", "LPBYTE", "LPWORD",
    "LPLONG", "PVOID", "LPCWSTR", "LPWSTR", "WCHAR", "UINT_PTR", "INT_PTR",
    "LONG_PTR", "ULONG_PTR", "DWORD_PTR", "SIZE", "LPSIZE", "LPPOINT",
    "tagRECT", "tagPOINT", "tagPALETTEENTRY", "LPDDSURFACEDESC",
}

# Checked layouts. Each is (name, size, [(offset, C declaration), ...]).
STRUCTS = [
    ("Object_t", 0x6A8, [
        (0x00, "int id"), (0x04, "int resourceId"), (0x08, "int x"), (0x0C, "int y"),
        (0x10, "RECT boundingRect"), (0x24, "int frameIndex"), (0x28, "int frameCount"),
        (0x38, "int flags"), (0x40, "char name[52]"), (0x8C, "int gameFlags[10]"),
        (0xC4, "int priority"), (0x67C, "int field_67C"),
    ]),
    ("Actor_t", 0x9A4, [
        (0x00, "int x"), (0x04, "int y"), (0x08, "int resourceId"), (0x0C, "int objectIndex"),
        (0x10, "int frameIndex"), (0x14, "int frameCount"), (0x18, "int x1"),
        (0x1C, "int y1"), (0x20, "int x2"), (0x24, "int y2"), (0x28, "RECT boundingRect"),
        (0x38, "int direction"), (0x40, "int status"), (0x48, "int priority"),
        (0x4C, "int flags"), (0x64, "int actionIdx3"), (0x654, "int graphicResourceIds[55]"),
        (0x730, "char name[256]"), (0x830, "int distancesNS[20]"),
        (0x880, "int distancesNSEO[20]"), (0x8D0, "int distancesEO[20]"),
        (0x920, "int actionIdx2"), (0x928, "int lastScreenUpdate"), (0x93C, "int soundResourceId"),
        (0x944, "int field_944"), (0x948, "int field_948"), (0x94C, "int field_94C"),
        (0x96C, "int transTableNum"), (0x970, "int field_970"),
    ]),
    ("ActionArea_t", 180, [
        (0x00, "char name[52]"), (0x34, "int id"), (0x48, "int flags"),
        (0x4C, "int scriptIndex"), (0x50, "int actionListIndex02"), (0x54, "int actionType"),
        (0x58, "int flagNums[10]"), (0x84, "int polyIndex"), (0x98, "int paletteResourceId"),
        (0x9C, "int array[5]"),
    ]),
    ("Polygon_t", 1620, [
        (0x000, "int count"), (0x004, "POINT points[200]"), (0x644, "RECT boundingRect"),
    ]),
]

# Used by value and known to be enums or ids (from how the code uses them).
ENUMS = {"ActorDirection", "ActorStatus", "DirectionFrom", "HitType", "ResourceId"}

# The scene state, g_scene: the WorldStats block of SCN.xxx, loaded as is.
# Array sizes: 400 objects and 400 action areas fill their space exactly;
# 50 actors is enough for every scene (at most 41) and fits before the
# action areas; the rest is left as padding.
STRUCTS.append(("ActorData_t", 1448, [
    (0, "int count"), (4, "int current"), (8, "POINT points[120]"), (968, "int directions[120]"),
]))
STRUCTS.append(("WorldStats_t", 0xE8678, [
    (0x00, "int chapter"), (0x04, "int xLeft"), (0x08, "int yTop"),
    (0x0C, "RECT boundingRect"), (0x1C, "int backgroundImage"),
    (0x20, "int cursorResources[16]"), (0x60, "int palette"),
    (0x64, "int cellShadeMask[3]"),
    (0x80, "int width"), (0x84, "int height"), (0x88, "int motionStatus"),
    (0x90, "int numActions"), (0x94, "int numObjects"),
    (0x98, "int coordinates[3]"),
    (0xB4, "int numActors"), (0xBC, "RECT sceneRects[6]"), (0x11C, "int sceneRectIndex"),
    (0x6EC, "Object_t objects[400]"),
    (0xA6D6C, "Actor_t actors[50]"), (0xC4F74, "ActorData_t actorData[50]"),
    (0xD6B4C, "ActionArea_t actions[400]"),
]))

# Globals the export names but gives no address for, found in the machine
# code (llvm-objdump):
#   g_scene       0x45AB20  Scene_enter compares numActors (+0xB4) at
#                           0x45ABD4 and passes &boundingRect (+0x0C) as
#                           0x45AB2C; actors land at 0x50188C, the export's
#                           2468 * g_playerIndex + 5249164
#   g_playerIndex 0x543508  the actor index Scene_enter scales by 0x9A4
#   gameFlags     0x5431A0  Game_setGameFlag (0x407C90)
#   g_drawStruct  0x56DA00  pushed for Screen_clearGraphicsInQueue
RECOVERED = [
    (0x45AB20, "g_scene", "WorldStats_t g_scene"),
    (0x543508, "g_playerIndex", "int g_playerIndex"),
    (0x5431A0, "gameFlags", "unsigned int gameFlags[378]"),
    (0x56DA00, "g_drawStruct", None),
]

SIZES = {"int": 4, "char": 1, "RECT": 16, "POINT": 8, "Object_t": 0x6A8, "Actor_t": 0x9A4,
         "ActionArea_t": 180, "ActorData_t": 1448}


def field_size(decl):
    m = re.match(r"(\w+)\s+\w+(?:\[(\d+)\])?$", decl)
    if m is None:
        raise ValueError(decl)
    return SIZES[m.group(1)] * int(m.group(2) or 1)


def struct_decl(name, size, fields):
    out, at, pad = ["struct %s {" % name], 0, 0
    for offset, decl in fields:
        if offset > at:
            out.append("  char _pad%d[%d];" % (pad, offset - at))
            pad += 1
        out.append("  %s;" % decl)
        at = offset + field_size(decl)
    if size > at:
        out.append("  char _pad%d[%d];" % (pad, size - at))
    out.append("};")
    out.append("typedef struct %s %s;" % (name, name))
    return "\n".join(out)


def idc_string(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def fix_usercall(proto):
    """The old export writes Name<eax>(int a<ecx>); IDA 7 and later want @<eax>."""
    return re.sub(r"(\w)<([a-z:0-9]+)>", r"\1@<\2>", proto)


def parse(source):
    with open(source, encoding="latin-1") as f:
        lines = f.read().split("\n")
    funcs, guessed = [], {}
    for i, line in enumerate(lines):
        g = GUESSED.match(line)
        if g:
            guessed[int(g.group(1), 16)] = g.group(2)
        m = MARK.match(line)
        if not m:
            continue
        j = i + 1
        while j < len(lines) and (lines[j].startswith("//") or not lines[j].strip()):
            j += 1
        sig = []
        while j < len(lines) and lines[j].strip() != "{" and not MARK.match(lines[j]):
            sig.append(lines[j].strip())
            j += 1
        proto = " ".join(sig)
        name = "sub_" + m.group(1)
        for s in SIGNATURE.finditer(proto):
            if s.group(1) not in NOT_NAMES:
                name = s.group(1)
                break
        funcs.append((int(m.group(1), 16), name, proto))
    return funcs, guessed


def custom_types(protos, defined, func_names):
    """Capitalised identifiers used as types, split into pointer only and
    by value. In each parameter, and in the return part, the last
    identifier is a name; the ones before it are types."""
    pointer, value = set(), set()

    def take(part):
        part = re.sub(r"@?<[a-z:0-9]+>", "", part)
        words = re.findall(r"[A-Za-z_][A-Za-z0-9_]*|\*", part)
        idents = [w for w in words if w != "*"]
        for k, w in enumerate(words):
            if w == "*" or w == idents[-1] and words[-1] != "*" or w in KNOWN or w in defined \
                    or w in func_names or not w[0].isupper():
                continue
            starred = k + 1 < len(words) and words[k + 1] == "*"
            (pointer if starred else value).add(w)

    for p in protos:
        m = re.match(r"(.*?)\b([A-Za-z_][A-Za-z0-9_]*)\s*(?:@?<[a-z:0-9]+>)?\s*\((.*)\)\s*$", p)
        if not m:
            take(p)
            continue
        take(m.group(1) + " _ret")
        for param in m.group(3).split(","):
            if param.strip() not in ("", "void", "..."):
                take(param)
    return pointer - value, value


def main():
    source = sys.argv[1] if len(sys.argv) > 1 else "decomp/ida/sntrm.c"
    out = sys.argv[2] if len(sys.argv) > 2 else "build/ida"
    os.makedirs(out, exist_ok=True)
    funcs, guessed = parse(source)
    func_addrs = {a for a, _, _ in funcs}

    # Globals: guessed types at addresses that are not functions. The name
    # is the last identifier before an optional [n].
    globals_ = []
    for addr, decl in sorted(guessed.items()):
        if addr in func_addrs:
            continue
        m = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*(\[[0-9]*\])?\s*$", decl)
        if m and addr not in {r[0] for r in RECOVERED} and not re.match(r"^(dword|word|byte|unk|off|stru|flt|dbl|qword|asc)_[0-9A-F]+$", m.group(1)):
            globals_.append((addr, m.group(1), decl))

    with open(os.path.join(out, "sntrm_names.idc"), "w") as f:
        f.write("// Made by tools/ida_make_idc.py from the Hex-Rays export. Do not commit.\n")
        f.write("#include <idc.idc>\n\nstatic main()\n{\n    auto n = 0;\n")
        for addr, name, _ in funcs:
            f.write("    add_func(0x%X, BADADDR);\n" % addr)
            f.write("    if (set_name(0x%X, %s, SN_NOWARN | SN_NOCHECK | SN_FORCE)) n++;\n"
                    % (addr, idc_string(name)))
        for addr, name, _ in globals_ + [(a, n, d) for a, n, d in RECOVERED]:
            f.write("    if (set_name(0x%X, %s, SN_NOWARN | SN_NOCHECK | SN_FORCE)) n++;\n"
                    % (addr, idc_string(name)))
        f.write('    msg("sntrm_names: %%d of %d names set\\n", n);\n}\n'
                % (len(funcs) + len(globals_) + len(RECOVERED)))

    defined = {s[0] for s in STRUCTS} | {"MousePos_t", "MOUSE_POINT"}
    pointer, value = custom_types([p for _, _, p in funcs] + [d for _, _, d in globals_], defined,
                                  {n for _, n, _ in funcs})
    types = [
        "struct MousePos_t { __int16 x; __int16 y; };",
        "typedef struct MousePos_t MousePos_t;",
        "struct MOUSE_POINT { __int16 x; __int16 y; };",
        "typedef struct MOUSE_POINT MOUSE_POINT;",
    ]
    types += [struct_decl(*s) for s in STRUCTS]
    # Enums and ids are ints; any other unknown type is an opaque struct, so
    # a global or prototype that uses one by value is refused, not given a
    # wrong size.
    enums = {t for t in value if t in ENUMS}
    opaque = (value - enums) | pointer
    types += ["typedef int %s;" % t for t in sorted(enums)]
    types += ["struct %s;\ntypedef struct %s %s;" % (t, t, t) for t in sorted(opaque)]
    value, pointer = enums, opaque

    with open(os.path.join(out, "sntrm_types.idc"), "w") as f:
        f.write("// Made by tools/ida_make_idc.py from the Hex-Rays export. Do not commit.\n")
        f.write("// Placeholder types (refine them in Local Types as they are learned):\n")
        f.write("//   typedef int: %s\n" % ", ".join(sorted(value)))
        f.write("//   opaque structs: %s\n" % ", ".join(sorted(pointer)))
        f.write("// SetType is in idc.idc; if an IDA version lacks it, use\n")
        f.write("// apply_type(ea, parse_decl(decl, PT_SILENT), TINFO_DEFINITE).\n")
        f.write("#include <idc.idc>\n\nstatic main()\n{\n    auto ok = 0, bad = 0;\n")
        f.write("    parse_decls(%s, 0);\n" % idc_string("\n".join(types)))
        for addr, name, proto in funcs:
            decl = fix_usercall(proto) + ";"
            f.write("    if (SetType(0x%X, %s)) ok++; else { bad++; msg(\"refused: %s\\n\"); }\n"
                    % (addr, idc_string(decl), name))
        for addr, name, decl in globals_ + [r for r in RECOVERED if r[2]]:
            f.write("    if (SetType(0x%X, %s)) ok++; else { bad++; msg(\"refused: %s\\n\"); }\n"
                    % (addr, idc_string(fix_usercall(decl) + ";"), name))
        f.write('    msg("sntrm_types: %d types applied, %d refused\\n", ok, bad);\n}\n')

    print("%d functions, %d globals, %d placeholder types -> %s/sntrm_names.idc, sntrm_types.idc"
          % (len(funcs), len(globals_), len(pointer) + len(value), out))
    print("typedef int:", ", ".join(sorted(value)))
    print("opaque structs:", ", ".join(sorted(pointer)))


if __name__ == "__main__":
    main()

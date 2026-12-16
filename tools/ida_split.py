#!/usr/bin/env python3
"""Split the Hex-Rays export decomp/ida/sntrm.c into one file per function.

    python3 tools/ida_split.py [decomp/ida/sntrm.c] [build/ida]

Writes <out>/<Name>_<ADDR>.c for every function and <out>/index.txt with
"ADDR Name" lines, so a routine can be read by name:

    cat build/ida/Resource_getData_*.c
    grep Scene_ build/ida/index.txt
"""

import os
import re
import sys

MARK = re.compile(r"^//----- \(([0-9A-F]{8})\) -+$")
# A name followed by '(' or, for __usercall, by its <register> return.
SIGNATURE = re.compile(r"([A-Za-z_][A-Za-z0-9_@?]*)\s*(?:<[a-z:]+>)?\s*\(")
# Types and conventions that can come before the name, as in
# "int (*__cdecl Game_reset())(void)".
NOT_NAMES = {"int", "void", "char", "DWORD", "_DWORD", "__int64", "signed", "unsigned",
             "__cdecl", "__stdcall", "__thiscall", "__fastcall", "__usercall"}


def main():
    source = sys.argv[1] if len(sys.argv) > 1 else "decomp/ida/sntrm.c"
    out = sys.argv[2] if len(sys.argv) > 2 else "build/ida"
    os.makedirs(out, exist_ok=True)

    with open(source, encoding="latin-1") as f:
        lines = f.readlines()

    functions = []  # (addr, first line index, end line index)
    for i, line in enumerate(lines):
        m = MARK.match(line.rstrip("\n"))
        if m:
            if functions:
                functions[-1][2] = i
            functions.append([m.group(1), i, len(lines)])

    index = []
    for addr, start, end in functions:
        body = lines[start:end]
        name = "sub_" + addr
        # The signature is the first line after the marker that is not a
        # comment; the name is the identifier before its first '('.
        for line in body[1:]:
            if line.startswith("//") or not line.strip():
                continue
            for m in SIGNATURE.finditer(line):
                if m.group(1) not in NOT_NAMES:
                    name = m.group(1)
                    break
            break
        index.append("%s %s" % (addr, name))
        with open(os.path.join(out, "%s_%s.c" % (name, addr)), "w", encoding="latin-1") as f:
            f.writelines(body)

    with open(os.path.join(out, "index.txt"), "w") as f:
        f.write("\n".join(index) + "\n")
    print("%d functions in %s" % (len(index), out))


if __name__ == "__main__":
    main()

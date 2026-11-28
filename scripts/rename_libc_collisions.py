#!/usr/bin/env python3
"""Rename functions.json entries that would shadow host libc symbols.

Why this exists
---------------
A title built with MSVC's /MT links the CRT *statically*, so the recompiler
lifts CRT internals -- `close`, `read`, `write`, `lseek`, `tzset`, ... -- as
ordinary guest functions and emits them under those exact names.

On Windows that is harmless: the MSVC CRT spells them `_close`, `_read`, and so
on, so nothing collides. On a POSIX host the names are bare, and a strong
definition in the executable wins over the shared libc at link time -- silently,
with no linker diagnostic, because shared-library symbols never conflict with
executable definitions. The result is host runtime code calling the *guest's*
CRT: `xbox_path_init()` calls `close()`, gets the lifted guest function, and
that function reads its arguments from the emulated Xbox registers instead of
the host ABI. It faults, and the backtrace looks like a memory-layout bug
rather than a name collision:

    #4 sub_00142DA3  #5 close  #6 xbox_path_init  #7 WinMain

Renaming the guest side is the correct direction. The guest does not own the
host's C library namespace; the host does. The suffix convention matches
tools/ghidra_naming/merge_names.py, which already does this for C-reserved names.

The reserved set is read from the host's own libc/libm so it tracks the actual
platform rather than a hand-maintained list.

Usage
-----
    .venv/bin/python scripts/rename_libc_collisions.py \
        --functions third_party/xboxrecomp/tools/disasm/output/functions.json

Re-run the recompiler afterwards; the generated code takes names from here.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys

# Symbols the guest may legitimately define but the host must keep. Data symbols
# are excluded on purpose: a lifted `stdout` global is a 32-bit guest pointer and
# renaming it would break the CRT's own initialisation table, which the
# recompiler emits by address.
IGNORE = {
    # Not real collisions: versioned references the linker resolves to libc.
    "__libc_start_main",
    "_init",
    "_fini",
}


def host_libc_names():
    """Exported symbol names of the host libc and libm, version suffix stripped."""
    candidates = [
        "/usr/lib64/libc.so.6", "/usr/lib/libc.so.6", "/lib64/libc.so.6",
        "/usr/lib64/libm.so.6", "/usr/lib/libm.so.6", "/lib64/libm.so.6",
    ]
    names = set()
    for path in candidates:
        if not os.path.exists(path):
            continue
        out = subprocess.run(
            ["nm", "-D", "--defined-only", path],
            capture_output=True, text=True,
        ).stdout
        for line in out.splitlines():
            parts = line.split()
            if not parts:
                continue
            # glibc exports carry a version: "close@@GLIBC_2.2.5".
            names.add(parts[-1].split("@")[0])
    if len(names) < 500:
        sys.exit(
            "could not read host libc exports (found %d symbols); "
            "is binutils' nm available?" % len(names)
        )
    return names


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--functions", required=True)
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    with open(args.functions) as fh:
        doc = json.load(fh)
    funcs = doc["functions"] if isinstance(doc, dict) else doc

    reserved = host_libc_names() - IGNORE
    renamed = []
    for fn in funcs:
        name = fn.get("name")
        if not name or name not in reserved:
            continue
        addr = fn.get("address") or fn.get("start")
        if isinstance(addr, str):
            addr = int(addr, 16)
        # Same convention as merge_names.py: name + '_' + 8 hex digits.
        new = "%s_%08X" % (name, addr)
        renamed.append((name, new, "%08X" % addr))
        if not args.dry_run:
            fn["name"] = new

    if args.dry_run:
        for old, new, addr in sorted(renamed):
            print("  %s @ %s -> %s" % (old, addr, new))
        print("%d collision(s) (dry run, nothing written)" % len(renamed))
        return

    if not renamed:
        print("no libc collisions; %s unchanged" % args.functions)
        return

    shutil.copyfile(args.functions, args.functions + ".libc-bak")
    with open(args.functions, "w") as fh:
        json.dump(doc, fh, indent=2)
        fh.write("\n")

    for old, new, addr in sorted(renamed):
        print("  %s @ %s -> %s" % (old, addr, new))
    print("renamed %d function(s); backup at %s.libc-bak"
          % (len(renamed), args.functions))


if __name__ == "__main__":
    main()

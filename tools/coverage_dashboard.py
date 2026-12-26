#!/usr/bin/env python3
"""Build the public routine-coverage dashboard from committed repository data.

Usage:
    .venv/bin/python tools/coverage_dashboard.py --out build/coverage

The output is a self-contained static site.  In particular, this generator does
not read game_files/default.xbe, local run logs, references/, or any dev-build
name table.  Those are deliberately unavailable in a GitHub Actions checkout.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import shutil
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# Allow this script to be run directly as well as through the workflow.
sys.path.insert(0, str(ROOT / "tools"))
import routine_status as RS  # noqa: E402

STATIC = ROOT / "docs" / "coverage"
MANIFEST = ROOT / "src" / "readable" / "manifest.json"
GHIDRA_NAMES = ROOT / "analysis" / "ghidra_names_xbe.json"
XBE_ANALYSIS = ROOT / "game_files" / "dah_analysis.json"


def read_json(path: Path):
    with path.open(encoding="utf-8") as handle:
        return json.load(handle)


def number(value) -> int:
    """Read the integer representations used by the analysis JSON files."""
    if isinstance(value, str):
        return int(value, 16) if value.lower().startswith("0x") else int(value)
    return int(value)


def committed_sections():
    """Return (start, end, name) ranges without needing the retail XBE."""
    payload = read_json(XBE_ANALYSIS)
    result = []
    for section in payload["sections"]:
        start = number(section["virtual_addr"])
        result.append((start, start + number(section["virtual_size"]), section["name"]))
    return result


def public_evidence(evidence) -> dict:
    """Keep useful run metadata, but not local paths or owner information."""
    if not isinstance(evidence, dict):
        return {}
    keys = ("calls", "mismatches", "skipped", "route", "window_s", "date")
    return {key: evidence[key] for key in keys if key in evidence}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default="build/coverage", help="static site output directory")
    args = parser.parse_args()

    out = Path(args.out)
    if not out.is_absolute():
        out = ROOT / out
    out.mkdir(parents=True, exist_ok=True)

    sections = committed_sections()
    ghidra = {int(key, 16): value for key, value in read_json(GHIDRA_NAMES).items()}
    manifest = {
        int(entry["va"], 16): entry
        for entry in read_json(MANIFEST)["routines"]
    }

    rows = []
    for function in RS.load_functions():
        va = function["va"]
        entry = manifest.get(va)
        ghidra_name = ghidra.get(va, "")
        symbol = function.get("sym") or f"sub_{va:08X}"
        section = RS.section_of(va, sections)
        verified = entry.get("verified") if entry and isinstance(entry.get("verified"), dict) else None
        mismatch = entry.get("mismatch_run") if entry and isinstance(entry.get("mismatch_run"), dict) else None
        manifest_state = entry.get("state", "") if entry else ""

        if manifest_state == "claimed":
            state = "claimed"
        elif manifest_state == "mismatch" or (mismatch and not verified and mismatch.get("mismatches", 0)):
            state = "mismatch"
        elif manifest_state == "verified" and verified and verified.get("calls", 0) and not verified.get("mismatches", 0):
            state = "shadow-verified"
        elif entry:
            state = "readable"
        else:
            state = "lifted"

        # A negative-control run is useful detail, but must not override a
        # successful verification recorded on the same routine.
        evidence = verified or mismatch or {}
        if state == "mismatch" and mismatch:
            evidence = mismatch
        negative_control = public_evidence(mismatch) if mismatch and verified else None

        rows.append({
            "address": va,
            "va": f"{va:08X}",
            "end": function["end"],
            "bytes": function["bytes"],
            "insns": function["insns"],
            "name": (entry or {}).get("name") or ghidra_name or symbol,
            "symbol": symbol,
            "ghidra": ghidra_name,
            "library": RS.library(va, section, "", ghidra_name),
            "section": section,
            "category": function.get("cat", ""),
            "convention": (entry or {}).get("convention") or function.get("cc", ""),
            "state": state,
            "manifest_state": manifest_state,
            "readable": bool(entry),
            "grade": (entry or {}).get("grade", ""),
            "summary": (entry or {}).get("summary", ""),
            "calls": int(evidence.get("calls", 0) or 0),
            "mismatches": int(evidence.get("mismatches", 0) or 0),
            "evidence": public_evidence(evidence),
            "negative_control": negative_control,
            "readable_file": (entry or {}).get("file", ""),
            "source": f"src/recomp/gen/{function['file']}:{function['line']}",
        })

    rows.sort(key=lambda row: row["address"])
    states = Counter(row["state"] for row in rows)
    manifest_states = Counter(row["manifest_state"] for row in rows if row["readable"])
    meta = {
        "generated": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "commit": os.environ.get("GITHUB_SHA", ""),
        "total": len(rows),
        "readable": sum(1 for row in rows if row["readable"]),
        "verified": states["shadow-verified"],
        "written": manifest_states["written"],
        "claimed": manifest_states["claimed"],
        "mismatch": states["mismatch"],
        "calls": sum(row["calls"] for row in rows),
        "mismatches": sum(row["mismatches"] for row in rows),
        "totalBytes": sum(row["bytes"] for row in rows),
    }
    payload = {"meta": meta, "functions": rows}
    (out / "data.js").write_text(
        "window.DAH_COVERAGE = " + json.dumps(payload, separators=(",", ":"), ensure_ascii=True) + ";\n",
        encoding="utf-8",
    )

    # Copy the UI only when generating somewhere other than its source folder.
    if out.resolve() != STATIC.resolve():
        for name in ("index.html", "app.js", "styles.css"):
            shutil.copyfile(STATIC / name, out / name)
    (out / ".nojekyll").write_text("", encoding="utf-8")
    print(
        f"wrote {out}: {meta['total']} routines, {meta['readable']} readable, "
        f"{meta['verified']} shadow-verified, {meta['calls']} calls compared"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

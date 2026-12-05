#!/usr/bin/env python3
"""Validate a directory of saved Coffee Console brews (standard library only)."""
import argparse
import json
import math
import re
from pathlib import Path

def require(condition, message):
    if not condition:
        raise ValueError(message)

def numeric(v):
    return type(v) in (int, float) and math.isfinite(v)

def validate(path):
    data = json.loads(path.read_text(encoding="utf-8"))
    m, stages, trace = data["meta"], data["stages"], data["trace"]
    require(m["schema"] == 1, "unsupported schema")
    require(re.fullmatch(r"[0-9a-f]{32}", m["id"]) and path.stem == m["id"], "ID mismatch")
    for name in ("dose_g","target_water_g","duration_ms","temperature_c"):
        require(numeric(m[name]), f"invalid {name}")
    require(m["water_g"] is None or numeric(m["water_g"]), "invalid final water")
    require(1 <= m["dose_g"] <= 100 and m["duration_ms"] >= 0, "invalid dose or duration")
    for name in ("overall","sweetness","acidity","body"):
        require(type(m["ratings"][name]) is int and 0 <= m["ratings"][name] <= 5, f"invalid rating {name}")
    require(m["trace_columns"] == "elapsed_ms,water_g,flow_gps", "invalid trace columns")
    require(1 <= len(stages) <= 16 and 0 <= len(trace) <= 4096, "invalid stage or sample count")
    require(trace or m["water_g"] is None, "measured water without trace")
    last = -1
    for row in trace:
        require(len(row) == 3 and all(numeric(x) for x in row), "invalid trace sample")
        require(type(row[0]) is int and last < row[0] <= m["duration_ms"], "invalid sample time")
        last = row[0]
    last = 0
    for st in stages:
        start, end = st["actual_start_ms"], st["actual_end_ms"]
        require(type(start) is int and type(end) is int and last <= start <= end <= m["duration_ms"], "invalid stage timing")
        last = end
    return m["id"]

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("folder", type=Path)
    args = p.parse_args()
    paths = sorted(args.folder.glob("*.json"))
    if not paths:
        p.error("no completed JSON brew records found")
    errors = 0
    ids = set()
    for path in paths:
        try:
            id_ = validate(path)
            require(id_ not in ids, "duplicate ID")
            ids.add(id_)
            print(f"OK {path.name}")
        except (ValueError, TypeError, KeyError, OSError) as exc:
            print(f"FAIL {path.name}: {exc}")
            errors += 1
    print(f"{len(paths)-errors}/{len(paths)} valid records")
    return bool(errors)

if __name__ == "__main__":
    raise SystemExit(main())

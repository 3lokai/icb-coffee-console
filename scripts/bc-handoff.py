#!/usr/bin/env python3
"""Build a Beanconqueror ADD_BREW handoff URL for a sample pour-over brew.

Sprint 1 spike tool: mirrors the format in Beanconqueror's
src/services/intentHandler/brew-handoff.decoder.ts (gzip JSON -> unpadded
base64url -> shareBrewN chunks of <=400 chars). Prints the URL; with
--qr FILE also writes a QR PNG via `qrencode`.

  scripts/bc-handoff.py [--no-flow] [--qr out.png]
"""
import argparse, base64, gzip, json, subprocess
from datetime import datetime, timezone


def sample(with_flow):
    env = {
        "v": 1,
        "app": {"name": "Coffee Console", "version": "spike"},
        "brew": {
            "date": datetime.now(timezone.utc).isoformat(timespec="seconds"),
            "doseIn": {"value": 15, "unit": "g"},
            "waterIn": {"value": 250, "unit": "ml"},
            "beverageOut": {"value": 250, "unit": "g"},
            "brewTime": 180,
            "temperature": 93,
            "ratio": 16.7,
            "grindSize": "20",
            "preparationMethod": "V60",
            "bloomTime": 40,
            "rating": 4,
            "note": "Coffee Console handoff spike sample",
        },
        "bean": {"name": "Spike test bean"},
        "imported": {"source": "coffee-console", "sourceName": "Coffee Console", "schema": 1},
    }
    if with_flow:
        # ponytail: synthetic 1 Hz trace; real brews come from the scale
        grams = [min(250.0, 40.0 * min(t, 40) / 40 + max(0, t - 40) * 1.5) for t in range(181)]
        dg = [round(g * 10) for g in grams]
        env["flow"] = {
            "fidelity": "downsampled",
            "t": [0] + [1000] * 180,
            "waterDispensed": [0] * 181,
            "weight": [dg[0]] + [b - a for a, b in zip(dg, dg[1:])],
        }
    return env


def handoff_url(env):
    raw = json.dumps(env, separators=(",", ":")).encode()
    payload = base64.urlsafe_b64encode(gzip.compress(raw, mtime=0)).rstrip(b"=").decode()
    chunks = [payload[i:i + 400] for i in range(0, len(payload), 400)]
    return "beanconqueror://ADD_BREW?" + "&".join(
        [f"len={len(payload)}"] + [f"shareBrew{i}={c}" for i, c in enumerate(chunks)])


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-flow", action="store_true")
    ap.add_argument("--qr")
    a = ap.parse_args()
    url = handoff_url(sample(not a.no_flow))
    print(url)
    if a.qr:
        subprocess.run(["qrencode", "-l", "L", "-s", "8", "-o", a.qr, url], check=True)

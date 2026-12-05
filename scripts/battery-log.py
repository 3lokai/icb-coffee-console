#!/usr/bin/env python3
"""Capture a discharge run from a fully charged, USB-disconnected Console.
Stop manually before the cell becomes deeply discharged. Uses existing push credentials.
"""
import argparse
import csv
import datetime as dt
import os
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--host", default=os.environ.get("COFFEE_CONSOLE_HOST"))
p.add_argument("--interval", type=int, default=30)
p.add_argument("--out", type=Path, required=True)
p.add_argument("--stop-mv", type=int, default=3500)
a = p.parse_args()
if a.interval < 30 or not 3500 <= a.stop_mv <= 4200:
    p.error("interval must be >=30s and stop voltage 3500-4200mV")
host = a.host or (ROOT / "secrets/push_host").read_text().strip()
token = (ROOT / "secrets/push_token").read_text().strip()
start = time.monotonic()
errors = 0
low = 0
with a.out.open("x", newline="") as f:
    w = csv.writer(f)
    w.writerow(["utc", "elapsed_s", "battery_mv", "version", "status"])
    try:
        while True:
            now = dt.datetime.now(dt.timezone.utc).isoformat()
            elapsed = round(time.monotonic() - start)
            try:
                req = urllib.request.Request(f"http://{host}/info", headers={"X-Console-Token": token})
                with urllib.request.urlopen(req, timeout=8) as resp:
                    fields = dict(line.split(" ",1) for line in resp.read().decode().splitlines() if " " in line)
                mv = int(fields["battery_mv"])
                if not 2500 <= mv <= 4300:
                    raise ValueError("ADC reading missing/invalid")
                errors = 0
                low = low + 1 if mv <= a.stop_mv else 0
                w.writerow([now,elapsed,mv,fields.get("version",""),"ok"])
                print(f"{elapsed}s: {mv} mV", flush=True)
            except (OSError, ValueError, KeyError) as e:
                errors += 1
                w.writerow([now,elapsed,"","","unavailable"])
                print(f"Sample unavailable: {e}", flush=True)
            f.flush()
            if low >= 2 or errors >= 3:
                print("End of capture. Switch off the Console and recharge; logger cannot shut it down.")
                break
            time.sleep(a.interval)
    except KeyboardInterrupt:
        print("Stopped; CSV retained.")

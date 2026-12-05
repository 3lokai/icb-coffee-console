#!/usr/bin/env python3
"""Send firmware or SD card files to the Coffee Console over Wi-Fi (docs/ota.md).

    scripts/push.py info                      version and running slot
    scripts/push.py firmware [build/coffee_console.bin]
    scripts/push.py files [build-sd/coffee]   every file, to /sdcard/coffee/<same path>
    scripts/push.py delete recipes/old.json   remove one file from /sdcard/coffee (assets or brews/)
    scripts/push.py ls [brews/]               list a folder under /sdcard/coffee
    scripts/push.py get battery.csv           download a file from /sdcard/coffee into the current folder
    scripts/push.py restart                   pick up new pictures and recipes
    scripts/push.py tap 200 260 [ms]          touch the screen at x, y; ms=1500 for "Hold to ..." buttons
    scripts/push.py screenshot home           what is on screen now, to screenshots/home.png

The Console's address comes from --host, $COFFEE_CONSOLE_HOST or secrets/push_host, else
coffee-console.local (mDNS, announced by dev builds); the password
from secrets/push_token (the same file the firmware was built with). Standard library only.
"""
import argparse
import struct
import zlib
import os
import socket
import sys
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SECRETS = ROOT / "secrets"


def png(rgb565, w=800, h=480):
    """800x480 little-endian RGB565 from /screenshot -> PNG bytes."""
    assert len(rgb565) == w * h * 2, f"expected {w * h * 2} bytes, got {len(rgb565)}"
    px = struct.unpack(f"<{w * h}H", rgb565)
    raw = bytearray()
    for y in range(h):
        raw.append(0)  # PNG filter: none
        for v in px[y * w:(y + 1) * w]:
            r, g, b = v >> 11, (v >> 5) & 0x3F, v & 0x1F
            raw += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def request(host, token, method, path, body=None, timeout=30, binary=False):
    req = urllib.request.Request(f"http://{host}{path}", data=body, method=method,
                                 headers={"X-Console-Token": token})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            data = r.read()
            return data if binary else data.decode(errors="replace").strip()
    except urllib.error.HTTPError as e:
        sys.exit(f"{method} {path}: {e.code} {e.read().decode(errors='replace').strip()}")
    except OSError as e:
        sys.exit(f"{method} {path}: cannot reach {host} ({e})")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--host")
    p.add_argument("command", choices=["info", "firmware", "files", "delete", "restart", "screenshot", "tap", "ls", "get"])
    p.add_argument("path", nargs="?")
    p.add_argument("y", nargs="?")
    p.add_argument("ms", nargs="?", default="120")
    a = p.parse_args()
    host = a.host or os.environ.get("COFFEE_CONSOLE_HOST")
    if not host and (SECRETS / "push_host").exists():
        host = (SECRETS / "push_host").read_text().strip()
    host = host or "coffee-console.local"  # mDNS: survives the router handing out a new IP
    try:  # IPv4 only, once: the board has no IPv6, and asking for it stalls each .local lookup ~5 s
        host = socket.getaddrinfo(host, 80, socket.AF_INET)[0][4][0]
    except OSError as e:
        sys.exit(f"cannot find {host} ({e}); pass --host <IP> (Settings > Diagnostics shows it)")
    token = (SECRETS / "push_token").read_text().strip()

    if a.command == "info":
        print(request(host, token, "GET", "/info"))
    elif a.command == "restart":
        print(request(host, token, "POST", "/restart"))
    elif a.command == "ls":
        print(request(host, token, "GET", f"/files/{a.path or ''}"))
    elif a.command == "get":
        if not a.path:
            sys.exit("get needs a path under /sdcard/coffee, e.g. battery.csv")
        out = Path(Path(a.path).name)
        out.write_bytes(request(host, token, "GET", f"/files/{a.path}", binary=True, timeout=120))
        print(out)
    elif a.command == "tap":
        print(request(host, token, "POST", f"/tap?x={int(a.path)}&y={int(a.y)}&ms={int(a.ms)}", timeout=10))
    elif a.command == "screenshot":
        out = ROOT / "screenshots" / f"{a.path or 'screen'}.png"
        out.parent.mkdir(exist_ok=True)
        out.write_bytes(png(request(host, token, "GET", "/screenshot", binary=True)))
        print(out)
    elif a.command == "delete":
        if not a.path:
            sys.exit("delete needs a path under /sdcard/coffee, e.g. recipes/old.json")
        print(request(host, token, "DELETE", f"/files/{a.path}"))
    elif a.command == "firmware":
        image = Path(a.path or ROOT / "build" / "coffee_console.bin")
        data = image.read_bytes()
        print(f"Sending {image} ({len(data)} bytes); the Console installs it and restarts")
        print(request(host, token, "POST", "/firmware", data, timeout=300))
    else:
        top = Path(a.path or ROOT / "build-sd" / "coffee")
        files = sorted(f for f in top.rglob("*") if f.is_file())
        if not files:
            sys.exit(f"No files under {top}")
        for f in files:
            rel = f.relative_to(top).as_posix()
            print(f"{rel}: {request(host, token, 'PUT', f'/files/{rel}', f.read_bytes(), timeout=120)}")
        print("Restart the Console (scripts/push.py restart) to load new pictures and recipes")


if __name__ == "__main__":
    main()

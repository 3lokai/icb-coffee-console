#!/usr/bin/env python3
"""Walk every Coffee Console screen over Wi-Fi and save a PNG of each to screenshots/ (docs/ota.md).

Drives the device with push.py tap/screenshot. Runs a no-scale Hario Neo / Two-pour brew and
discards it at the end, so nothing is saved. `screenshot_tour.py settings` redoes only
the Settings screens, starting from Home. Tap positions match the layout as of 2026-12-16;
if a screen moves, fix its coordinates here. Needs Pillow (to spot the Done button).
"""
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SHOTS = ROOT / "screenshots"
KEYS = {c: (x, 298) for c, x in zip("qwertyuiop", (41, 121, 200, 279, 359, 438, 517, 597, 676, 756))}
KEYS |= {c: (x, 349) for c, x in zip("asdfghjkl", (47, 135, 222, 310, 398, 487, 575, 663, 751))}
KEYS |= {c: (x, 400) for c, x in zip("zxcvbnm", (179, 253, 326, 399, 473, 545, 619))}
KEYS[" "] = (400, 451)


def push(*args):
    return subprocess.run([sys.executable, str(ROOT / "scripts" / "push.py"), *map(str, args)],
                          check=True, capture_output=True, text=True).stdout


def tap(x, y, ms=120):
    push("tap", x, y, ms)


def shot(name):
    push("screenshot", name)
    print(name)


def wait(seconds):
    time.sleep(seconds)


def type_text(text):
    for c in text:
        tap(*KEYS[c], 80)


def primary_showing():
    """The cream bottom-right button (Done / Rate brew) is on screen."""
    push("screenshot", "_probe")
    probe = SHOTS / "_probe.png"
    lit = Image.open(probe).getpixel((700, 455))[0] > 200
    probe.unlink()
    return lit


def until_primary(timeout=90):
    end = time.time() + timeout
    while not primary_showing():
        if time.time() > end:
            sys.exit("Done button never appeared")
        wait(2)


def main():
    SHOTS.mkdir(exist_ok=True)
    back = (90, 48)
    shot("00-home")
    # Guided brew, no scale: every stage, then rating and notes, then discard.
    tap(200, 262); shot("01-brewers")
    tap(380, 200); shot("02-recipe")        # Hario Neo, second in the default order
    tap(515, 160); shot("03-setup")
    tap(400, 432); shot("04-prepare")
    tap(710, 63); wait(4); shot("04b-bag-picker"); tap(88, 63)
    tap(400, 432); wait(3); shot("05-brew-bloom")
    tap(685, 432); wait(3); shot("06-brew-wait")
    until_primary(); shot("07-brew-pour")
    tap(685, 432); wait(3); shot("08-brew-settle")
    until_primary(); tap(685, 432)          # second pour
    until_primary(); wait(5); shot("09-brew-drawdown")
    tap(685, 432); wait(2); shot("10-brew-complete")
    tap(685, 432); shot("11-rate-empty")
    for x, y in ((646, 142), (560, 202), (646, 262), (560, 322)):
        tap(x, y)
    shot("12-rate")
    tap(106, 430); type_text("jammy and bright"); shot("13-notes")
    tap(708, 66)                             # notes Done
    tap(400, 430, 1500)                      # Hold to discard
    # Coffees
    tap(200, 334); wait(4); shot("14-coffees-shelf")
    tap(304, 127); wait(4); shot("14b-coffees-freezer")
    tap(508, 127); type_text("ethiopia"); shot("15-coffee-search")
    tap(697, 63); wait(4); shot("16-coffee-results")
    tap(88, 63)
    settings()
    wait(315); shot("26-screensaver")        # Display > Screensaver default: 5 min


def settings():
    back = (90, 48)
    tap(200, 412); shot("17-settings")
    tap(681, 56); shot("18-recent-brews"); tap(*back)  # Recent brews' Back goes Home
    tap(200, 412)
    tap(209, 362); shot("19-display"); tap(*back)
    tap(589, 362); shot("20-my-brewers"); tap(*back)
    tap(209, 436); shot("21-connections")
    tap(665, 132); wait(5); shot("22-wifi-networks")
    tap(390, 156); shot("23-wifi-password"); tap(*back); tap(*back)
    tap(665, 436); wait(2); shot("24-icb-account"); tap(*back); tap(*back)
    tap(589, 436); wait(2); shot("25-diagnostics"); tap(*back); tap(*back)


if __name__ == "__main__":
    settings() if sys.argv[1:] == ["settings"] else main()  # "settings": redo only that part, from Home

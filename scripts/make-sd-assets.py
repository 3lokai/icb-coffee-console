#!/usr/bin/env python3
"""Convert the images in assets/source/ (brewers: PNG with transparency; saver: PNG or JPEG) into the SD card pictures the firmware reads.

    /usr/bin/python3 scripts/make-sd-assets.py [OUT]      (needs Pillow; OUT defaults to build-sd/)

Writes OUT/coffee/brewers/<name>.bin (176 x 176 RGB565A8, transparent edges),
OUT/coffee/saver/<name>.bin (800 x 480 RGB565, darkened behind the clock) and copies
assets/recipes/*.json to OUT/coffee/recipes/. Copy OUT/coffee to the card root, or send it with
`scripts/push.py files`. Layout = LVGL's .bin image: 12-byte header, then pixels; main/assets.c reads it.
"""
import shutil
import struct
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "assets" / "source"
BREWER = 176
SAVER = (800, 480)
MAGIC, RGB565, RGB565A8 = 0x19, 0x12, 0x14
# 4x4 ordered dither: dark gradients band badly at 5/6 bits per channel without it.
BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]


def rgb565(img):
    w, h = img.size
    px = img.load()
    out = bytearray()
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y][:3]
            d = BAYER[(y % 4) * 4 + x % 4] / 16 - 0.5
            r = min(31, max(0, int(r / 255 * 31 + 0.5 + d)))
            g = min(63, max(0, int(g / 255 * 63 + 0.5 + d)))
            b = min(31, max(0, int(b / 255 * 31 + 0.5 + d)))
            out += struct.pack("<H", r << 11 | g << 5 | b)
    return bytes(out)


def write(path, cf, img):
    w, h = img.size
    data = rgb565(img)
    if cf == RGB565A8:
        data += img.getchannel("A").tobytes()
    header = struct.pack("<BBHHHHH", MAGIC, cf, 0, w, h, w * 2, 0)
    assert len(header) == 12 and len(data) == w * h * (3 if cf == RGB565A8 else 2)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(header + data)
    print(f"{path.relative_to(path.parents[2])}: {w}x{h}, {len(header) + len(data)} bytes")


def brewer(src):
    img = Image.open(src).convert("RGBA")
    img = img.crop(img.getchannel("A").point(lambda a: 255 if a > 8 else 0).getbbox())
    side = max(img.size)
    square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    square.paste(img, ((side - img.width) // 2, (side - img.height) // 2))
    return square.resize((BREWER, BREWER), Image.LANCZOS)


def saver(src):
    img = Image.open(src).convert("RGB")
    w, h = img.size
    ch = round(w * SAVER[1] / SAVER[0])
    img = img.crop((0, h - ch, w, h)) if ch <= h else img  # keep the bottom: scenes sit on a surface
    img = img.resize(SAVER, Image.LANCZOS)
    # Darken an oval behind the clock and date so cream text stays readable at any brightness.
    shade = Image.new("L", SAVER, 0)
    px = shade.load()
    for y in range(SAVER[1]):
        for x in range(SAVER[0]):
            dx, dy = (x - 400) / 360, (y - 230) / 200
            px[x, y] = int(255 * max(0.0, 1 - (dx * dx + dy * dy)) * 0.55)
    ground = Image.new("RGB", SAVER, (0x1E, 0x15, 0x10))
    return Image.composite(ground, img, shade)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build-sd"
    for src in sorted((SRC / "brewers").glob("*.png")):
        write(out / "coffee" / "brewers" / f"{src.stem}.bin", RGB565A8, brewer(src))
    for src in sorted((SRC / "saver").glob("*.[jp][pn]g")):
        write(out / "coffee" / "saver" / f"{src.stem}.bin", RGB565, saver(src))
    (out / "coffee" / "recipes").mkdir(parents=True, exist_ok=True)
    for src in sorted((ROOT / "assets" / "recipes").glob("*.json")):
        shutil.copy(src, out / "coffee" / "recipes" / src.name)
        print(f"coffee/recipes/{src.name}")


if __name__ == "__main__":
    main()

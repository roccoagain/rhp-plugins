#!/usr/bin/env python3
"""Dither a picture into black, white and one accent color.

  ./dither.py photo.jpg                    saved in Previews/Dither
  ./dither.py photo.jpg -w 240             240 dots across
  ./dither.py photo.jpg --cut              drop a plain white background first
  ./dither.py photo.jpg --accent ff4fd8    pink instead of cyan

Uses Atkinson dithering, the high-contrast look of early Macs. Needs only Python 3 and ImageMagick.
"""
import argparse, shutil, struct, subprocess, sys, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
# Where each dot passes its rounding error, an eighth each. The missing quarter is what keeps the contrast high.
SPREAD = ((1, 0), (2, 0), (-1, 1), (0, 1), (1, 1), (0, 2))


def load(path, width, cut):
    """Returns width, height and the picture as RGB bytes, shrunk to one pixel per dot."""
    cmd = ["magick", f"{path}[0]", "-auto-orient", "-background", "white" if cut else "black", "-alpha", "remove", "-colorspace", "sRGB", "-resize", f"{width}x", "-depth", "8", "ppm:-"]
    run = subprocess.run(cmd, capture_output=True)
    if run.returncode:
        sys.exit(f"Couldn't read {path}: {run.stderr.decode(errors='replace').strip()}")
    _, size, _, px = run.stdout.split(b"\n", 3)   # P6, "width height", 255, pixels
    w, h = map(int, size.split())
    return w, h, px


def levels(px, n, cut, contrast, gamma):
    """How lit each dot is, 0..1, and whether it is grey (drawn white) or colored (drawn in the accent color)."""
    def curve(v):
        return min(1.0, max(0.0, (v ** gamma - 0.5) * contrast + 0.5))
    table = [curve(v / 255) if v else 0.0 for v in range(256)]
    lit, white = [0.0] * n, [True] * n
    for i in range(n):
        r, g, b = px[3 * i:3 * i + 3]
        if cut and min(r, g, b) > 225:
            continue
        lit[i], white[i] = table[max(r, g, b)], 2 * min(r, g, b) > max(r, g, b)
    return lit, white


def atkinson(v, w, h):
    v, on = list(v), [False] * (w * h)
    for y in range(h):
        step = -1 if y & 1 else 1   # alternate direction each row, so no diagonal worms
        for x in range(w)[::step]:
            i = y * w + x
            on[i] = v[i] > 0.5
            e = (v[i] - on[i]) / 8
            for dx, dy in SPREAD:
                a, b = x + dx * step, y + dy
                if 0 <= a < w and b < h:
                    v[b * w + a] += e
    return on


def paint(lit, white, w, h, size, accent):
    """Square dots with a thin gap between them."""
    gap = 1 if size > 2 else 0
    ink = {0: bytes(3), 1: bytes(accent), 2: b"\xff" * 3}
    rows = []
    for y in range(h):
        row = b"".join(ink[(2 if white[i] else 1) if lit[i] else 0] * (size - gap) + bytes(3 * gap) for i in range(y * w, y * w + w))
        rows += [row] * (size - gap) + [bytes(len(row))] * gap
    return w * size, h * size, rows


def save(path, w, h, rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    raw = zlib.compress(b"".join(b"\0" + r for r in rows), 9)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", raw) + chunk(b"IEND", b""))


def color(s):
    s = s.lstrip("#")
    if len(s) != 6:
        raise argparse.ArgumentTypeError("use six hex digits, like 22d3ee")
    try:
        return tuple(bytes.fromhex(s))
    except ValueError:
        raise argparse.ArgumentTypeError("use six hex digits, like 22d3ee")


def count(s):
    n = int(s)
    if n < 1:
        raise argparse.ArgumentTypeError("must be 1 or more")
    return n


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("image", type=Path)
    a.add_argument("-w", "--width", type=count, default=200, help="dots across (default 200)")
    a.add_argument("-d", "--dot", type=count, default=5, help="pixels per dot in the saved picture (default 5)")
    a.add_argument("-c", "--contrast", type=float, default=1.0, help="above 1 is punchier (default 1)")
    a.add_argument("-g", "--gamma", type=float, default=1.0, help="below 1 brings up dark areas (default 1)")
    a.add_argument("--accent", type=color, default=color("22d3ee"), help="hex color for anything that isn't grey (default 22d3ee, cyan)")
    a.add_argument("--cut", action="store_true", help="drop a plain white background")
    a.add_argument("-o", "--out", type=Path, default=HERE / "Previews" / "Dither", help="folder to save in")
    o = a.parse_args()
    if not o.image.is_file():
        sys.exit(f"No picture at {o.image}")
    if not shutil.which("magick"):
        sys.exit("Needs ImageMagick: brew install imagemagick")
    w, h, px = load(o.image, o.width, o.cut)
    lit, white = levels(px, w * h, o.cut, o.contrast, o.gamma)
    o.out.mkdir(parents=True, exist_ok=True)
    path = o.out / f"{o.image.stem} - dithered.png"
    save(path, *paint(atkinson(lit, w, h), white, w, h, o.dot, o.accent))
    print(path)


if __name__ == "__main__":
    main()

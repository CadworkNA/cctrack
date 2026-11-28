"""Draws res/cctrack.ico, or res/cctrack.icns for macOS: a dark rounded tile with amber usage steps and an
orange projection. The macOS icon keeps the margin of the system's icon grid (an 824 tile on 1024).

Run from the repository root: uv run --with pillow python tools/make-icon.py res/cctrack.ico|res/cctrack.icns [preview.png]
"""
import sys
from PIL import Image, ImageDraw

TILE = (23, 24, 31, 255)
BORDER = (58, 61, 74, 255)
AMBER = (230, 180, 40, 255)
FILL_TOP = (230, 180, 40, 170)
FILL_BOTTOM = (230, 180, 40, 60)
ORANGE = (240, 120, 40, 255)

def draw(size: int) -> Image.Image:
    k = 8  # supersampling
    n = size * k
    im = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(im, "RGBA")
    r = n * 0.22
    d.rounded_rectangle((0, 0, n - 1, n - 1), radius=r, fill=TILE)
    if size >= 32:
        d.rounded_rectangle((k / 2, k / 2, n - 1 - k / 2, n - 1 - k / 2), radius=r, outline=BORDER, width=max(k, n // 96))
    small = size < 32
    pad = n * (0.15 if small else 0.16)
    left, right, top, bottom = pad, n - pad, pad, n - pad
    w, h = right - left, bottom - top
    # Usage steps: (x share where the step starts, level share).
    steps = [(0.0, 0.24), (0.21, 0.42), (0.42, 0.60)] if small else [(0.0, 0.18), (0.15, 0.30), (0.30, 0.40), (0.45, 0.54)]
    now = 0.62 if small else 0.60
    line = max(k, round(n * (0.085 if small else 0.06)))
    # Fill with a vertical gradient, clipped to the step shape.
    grad = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grad)
    for y in range(int(top), int(bottom) + 1):
        t = (y - top) / h
        c = tuple(round(FILL_TOP[i] + (FILL_BOTTOM[i] - FILL_TOP[i]) * t) for i in range(4))
        gd.line((0, y, n, y), fill=c)
    mask = Image.new("L", (n, n), 0)
    md = ImageDraw.Draw(mask)
    pts = []
    for i, (xs, lv) in enumerate(steps):
        x0 = left + w * xs
        x1 = left + w * (steps[i + 1][0] if i + 1 < len(steps) else now)
        y = bottom - h * lv
        md.rectangle((x0, y, x1, bottom), fill=255)
        pts += [(x0, y), (x1, y)]
    grad.putalpha(Image.composite(grad.getchannel('A'), Image.new('L', (n, n), 0), mask))
    im = Image.alpha_composite(im, grad)
    d = ImageDraw.Draw(im, "RGBA")
    d.line(pts, fill=AMBER, width=line, joint="curve")
    # Projection from the last point up to the top right corner.
    x0, y0 = pts[-1]
    x1, y1 = right, top + h * 0.04
    if small:
        d.line((x0, y0, x1, y1), fill=ORANGE, width=line)
    else:
        dashes, share = 3, 0.62  # dash length as a share of dash + gap
        for i in range(dashes):
            a = (i + (1 - share)) / dashes
            b = (i + 1) / dashes
            d.line((x0 + (x1 - x0) * a, y0 + (y1 - y0) * a, x0 + (x1 - x0) * b, y0 + (y1 - y0) * b), fill=ORANGE, width=line)
        for (cx, cy) in ((x1, y1),):
            rr = line * 0.5
            d.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), fill=ORANGE)
    return im.resize((size, size), Image.LANCZOS)

def draw_mac(size: int) -> Image.Image:
    tile = round(size * 824 / 1024)
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    im.paste(draw(tile), ((size - tile) // 2,) * 2)
    return im

if sys.argv[1].endswith(".icns"):
    sizes = [16, 32, 64, 128, 256, 512, 1024]
    images = [draw_mac(s) for s in sizes]
    images[-1].save(sys.argv[1], format="ICNS", append_images=images[:-1])
else:
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    images = [draw(s) for s in sizes]
    images[-1].save(sys.argv[1], format="ICO", sizes=[(s, s) for s in sizes], append_images=images[:-1])
if len(sys.argv) > 2:
    # A preview sheet on a mid-grey and a dark background.
    sheet = Image.new("RGBA", (1100, 300), (60, 60, 66, 255))
    ImageDraw.Draw(sheet).rectangle((0, 150, 1100, 300), fill=(238, 238, 240, 255))
    x = 10
    for im in images[::-1]:
        big = im if im.width >= 128 else im.resize((im.width * (2 if im.width >= 40 else 4),) * 2, Image.NEAREST)
        big = big if big.width <= 128 else big.resize((128, 128), Image.LANCZOS)
        for y0 in (10, 160):
            sheet.paste(big, (x, y0), big)
        x += big.width + 10
    sheet.save(sys.argv[2])

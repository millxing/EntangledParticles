#!/usr/bin/env python3
"""Copies the Rack screenshots to docs/screenshots and makes the pictures with more than one module.

usage: compose_screenshots.py <folder with the Rack screenshots> <docs/screenshots>

The Rack screenshots are at two times the panel size (760 px high, 30 px for each HP).
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

source, target = Path(sys.argv[1]), Path(sys.argv[2])

# File of the Rack screenshot (the module slug) -> file in the manual.
SINGLE = {
    "Hosking": "Hosking", "HoskingCV": "HoskingCV", "HoskingMidi": "HoskingMidi",
    "SplineLab": "SplineLab", "Impulse": "Impulse", "Bounce": "Bounce", "BounceView": "BounceView",
    "Quantizz": "Quantizz", "Fourier": "Fourier", "Ripple": "Ripple", "Growl": "Growl",
    "Haas": "Haas", "Nob": "Nob", "Loupe": "Loupe", "Spin": "Spin",
}
# The picture with all modules: two rack rows of almost the same width (97 HP and 108 HP).
ROWS = [
    ["Hosking", "HoskingCV", "HoskingMidi", "SplineLab", "Impulse", "QuantizzWithConvert", "QuantizzConvert", "Loupe"],
    ["Bounce", "BounceView", "Fourier", "Ripple", "Growl", "Haas", "Nob", "Spin"],
]
BACKGROUND = (24, 25, 27)
RAIL = (52, 54, 58)


def load(name):
    return Image.open(source / f"{name}.png").convert("RGB")


def side_by_side(names):
    images = [load(name) for name in names]
    row = Image.new("RGB", (sum(i.width for i in images), max(i.height for i in images)), BACKGROUND)
    x = 0
    for image in images:
        row.paste(image, (x, 0))
        x += image.width
    return row


target.mkdir(parents=True, exist_ok=True)
for slug, name in SINGLE.items():
    load(slug).save(target / f"{name}.png", optimize=True)

# Quantizz Convert is shown with Quantizz at its left side, as you use it.
side_by_side(["QuantizzWithConvert", "QuantizzConvert"]).save(target / "QuantizzConvert.png", optimize=True)

# All modules, as two rows of a rack.
rows = [side_by_side(names) for names in ROWS]
margin, rail = 36, 14
width = max(row.width for row in rows) + 2 * margin
height = sum(row.height for row in rows) + (len(rows) + 1) * rail + 2 * margin
sheet = Image.new("RGB", (width, height), BACKGROUND)
draw = ImageDraw.Draw(sheet)
y = margin
for row in rows:
    # A rail above each row, and one below the last row.
    draw.rectangle([margin, y, width - margin - 1, y + rail - 1], fill=RAIL)
    y += rail
    sheet.paste(row, ((width - row.width) // 2, y))
    y += row.height
draw.rectangle([margin, y, width - margin - 1, y + rail - 1], fill=RAIL)
sheet = sheet.resize((sheet.width * 2 // 3, sheet.height * 2 // 3), Image.LANCZOS)
sheet.save(target / "EntangledParticles.png", optimize=True)
print(f"wrote {len(SINGLE) + 2} pictures to {target}")

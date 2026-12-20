#!/usr/bin/env python3
"""Copies the Rack screenshots to docs/screenshots and makes the pictures with more than one module.

usage: compose_screenshots.py <default panels> <cyan panels> <docs/screenshots>

The Rack screenshots are at two times the panel size (760 px high, 30 px for each HP).
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

source, cyan, target = map(Path, sys.argv[1:])

# File of the Rack screenshot (the module slug) -> file in the manual.
SINGLE = {
    "Hosking": "Hosking", "HoskingCV": "HoskingCV", "HoskingMidi": "HoskingMidi", "HoskingSnap": "HoskingSnap",
    "SplineLab": "SplineLab", "SplineLab2": "SplineLab2", "Impulse": "Impulse", "Orbitz": "Orbitz", "Bounce": "Bounce", "BounceView": "BounceView",
    "Quantizz": "Quantizz", "Growl": "Growl",
    "OndeSpectrale": "OndeSpectrale", "OndeFormantique": "OndeFormantique",
    "Squish": "Squish", "Haas": "Haas", "Nob": "Nob", "Loupe": "Loupe", "Spin": "Spin",
    "Songz": "Songz", "Spool": "Spool",
}
# Keep each expander next to its host in the two-row overview.
ROWS = [
    ["Hosking", "HoskingCV", "HoskingMidi", "HoskingSnap", "Songz", "QuantizzWithConvert", "QuantizzConvert", "Spin"],
    ["SplineLab2", "Impulse", "Orbitz", "Bounce", "BounceView", "Spool", "OndeSpectrale", "OndeFormantique", "Growl", "Haas", "Squish", "Nob", "Loupe"],
]
BACKGROUND = (24, 25, 27)
RAIL = (52, 54, 58)


def load(name, folder=source):
    return Image.open(folder / f"{name}.png").convert("RGB")


def side_by_side(names, folder=source):
    images = [load(name, folder) for name in names]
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
def save_gallery(folder, filename):
    rows = [side_by_side(names, folder) for names in ROWS]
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
    sheet.save(target / filename, optimize=True)


save_gallery(source, "EntangledParticles.png")
save_gallery(cyan, "DarkPanels.png")
# Only the graph is needed to identify the three node shapes (Rack renders at 2x).
load("SplineLab", cyan).crop((20, 68, 460, 360)).save(target / "SplineLabNodes.png", optimize=True)
side_by_side(["Squish", "SquishLight"]).save(target / "PanelThemes.png", optimize=True)

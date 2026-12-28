"""Cuts the mask into tables for the firmware: include/face/MaskShape.h.

    python3 scripts/make_mask.py

The chip does not work the shape out, it adds it up: the calm mask plus shares of what a raised
brow, a smile or an open mouth change in it. Run this after a change to scripts/mask.py.
"""
import sys
from pathlib import Path

import numpy as np
from scipy import ndimage

sys.path.insert(0, str(Path(__file__).parent))
import mask

COLUMNS, ROWS = 72, 96
HALF_WIDTH, HALF_HEIGHT = 0.87, 1.10
FINE = 5  # the shape is worked out finer than the tables and averaged

CHANGES = [
    ("Brows", {"brow_left": 1.0, "brow_right": 1.0}),
    ("Frown", {"frown": 1.0}),
    ("Sorrow", {"frown": -1.0}),
    ("Smile", {"smile": 1.0}),
    ("Pout", {"smile": -1.0}),
    ("Ajar", {"open": 0.5}),
    ("Open", {"open": 1.0}),
    ("Round", {"open": 1.0, "width": 0.55}),
]


def sample(pose):
    u = ((np.arange(COLUMNS * FINE) + 0.5) / (COLUMNS * FINE) * 2 - 1) * HALF_WIDTH
    v = ((np.arange(ROWS * FINE) + 0.5) / (ROWS * FINE) * 2 - 1) * HALF_HEIGHT
    grid_u, grid_v = np.meshgrid(u, v)
    z, base = mask.height(grid_u, grid_v, pose)
    # The light gets worse into what lies lower than everything around it.
    around = 0.07 / (2 * HALF_WIDTH / (COLUMNS * FINE))
    hollow = np.clip(1 + (z - ndimage.gaussian_filter(z, around)) * 11, 0.18, 1.3)
    seen = mask.smooth(0.12, 0.34, base)

    def coarse(field):
        return field.reshape(ROWS, FINE, COLUMNS, FINE).mean((1, 3))

    return coarse(z), coarse(hollow), coarse(seen)


def table(name, kind, values, per_line=24):
    flat = [str(int(value)) for value in values.ravel()]
    lines = [", ".join(flat[start:start + per_line]) for start in range(0, len(flat), per_line)]
    return f"constexpr {kind} {name}[{len(flat)}] = {{\n    " + ",\n    ".join(lines) + "};\n"


def main():
    calm_z, calm_hollow, seen = sample({})
    parts = [
        "// Made by scripts/make_mask.py out of scripts/mask.py, not by hand.\n#pragma once\n\n#include <stdint.h>\n\n"
        "namespace igortret::face::shape {\n\n"
        f"constexpr int kMaskColumns = {COLUMNS};\nconstexpr int kMaskRows = {ROWS};\n"
        f"constexpr float kMaskHalfWidth = {HALF_WIDTH}f;\nconstexpr float kMaskHalfHeight = {HALF_HEIGHT}f;\n\n"
        "// Heights are in 1/32768, shares of light in 1/190, covers in 1/255.\n",
        table("kCalmHeight", "int16_t", np.round(calm_z * 32768)),
        table("kCalmLight", "uint8_t", np.round(calm_hollow * 190)),
        table("kCover", "uint8_t", np.round(seen * 255)),
    ]
    entries = []
    for name, pose in CHANGES:
        z, hollow, _seen = sample(pose)
        heights, lights = z - calm_z, hollow - calm_hollow
        step = max(np.abs(heights).max() / 127, 1e-6)
        light_step = max(np.abs(lights).max() * 190 / 127, 1e-6)
        steps = np.round(heights / step)
        light_steps = np.round(lights * 190 / light_step)
        # A smile does not reach the forehead: only the rows where something changes are kept.
        busy = np.flatnonzero((np.abs(steps).max(1) > 0) | (np.abs(light_steps).max(1) > 0))
        first, last = busy[0], busy[-1] + 1
        parts.append(table(f"k{name}Height", "int8_t", steps[first:last]))
        parts.append(table(f"k{name}Light", "int8_t", light_steps[first:last]))
        entries.append(
            f"    {{k{name}Height, k{name}Light, {step * 32768:.4f}f, {light_step:.4f}f, {first}, {last}}},\n")
    names = ", ".join(f"k{name}" for name, _pose in CHANGES)
    parts.append(
        "// What one feeling does to the mask, and how much one step of its tables is.\n"
        "struct Change {\n  const int8_t* height;\n  const int8_t* light;\n  float heightStep;\n  float lightStep;\n"
        "  uint8_t firstRow;\n  uint8_t endRow;\n};\n\n"
        f"enum ChangeName : uint8_t {{ {names}, kChangeCount }};\n\n"
        "constexpr Change kChanges[kChangeCount] = {\n" + "".join(entries) + "};\n\n"
        "}  // namespace igortret::face::shape\n")
    target = Path(__file__).parent.parent / "include" / "face" / "MaskShape.h"
    target.write_text("\n".join(parts), encoding="utf-8")
    print(target, target.stat().st_size)


if __name__ == "__main__":
    main()

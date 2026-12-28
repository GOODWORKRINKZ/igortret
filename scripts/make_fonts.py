"""Makes include/display/GlyphTables.h out of the X11 misc-fixed fonts.

    python scripts/make_fonts.py [folder with 10x20.pcf.gz, 8x13B.pcf.gz and 6x10.pcf.gz]

The folder is /usr/share/fonts/X11/misc by default (the package xfonts-base of Debian and Ubuntu).
The fonts are in the public domain. Pillow reads them.
"""

import gzip
import io
import sys
from pathlib import Path

from PIL import PcfFontFile

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "include" / "display" / "GlyphTables.h"

# The largest first: the frame takes the largest with which a text goes on one screen.
SIZES = [("10x20", "Large"), ("8x13B", "Medium"), ("6x10", "Small")]

CODES = sorted(set(
    list(range(0x20, 0x7F))
    + [0xAB, 0xBB, 0xB0, 0xB7, 0x401, 0x451]
    + list(range(0x410, 0x450))
    + [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x201E, 0x2026, 0x2116,
       0x2190, 0x2191, 0x2192, 0x2193, 0x2665, 0x263A]
))


def read_font(path):
    """Cells of the wanted letters: rows of pixels, the leftmost first."""
    data = path.read_bytes()
    if path.suffix == ".gz":
        data = gzip.decompress(data)
    font = PcfFontFile.PcfFontFile(io.BytesIO(data), "iso8859-1")
    metrics = font._load_metrics()
    bitmaps = font._load_bitmaps(metrics)
    stream, _, i16, _ = font._getformat(PcfFontFile.PCF_BDF_ENCODINGS)
    first_column, last_column = i16(stream.read(2)), i16(stream.read(2))
    first_row, last_row = i16(stream.read(2)), i16(stream.read(2))
    i16(stream.read(2))
    columns = last_column - first_column + 1
    offsets = [i16(stream.read(2)) for _ in range(columns * (last_row - first_row + 1))]
    found = {}
    for code in CODES:
        row, column = divmod(code, 256)
        if first_row <= row <= last_row and first_column <= column <= last_column:
            index = offsets[(row - first_row) * columns + (column - first_column)]
            if index != 0xFFFF:
                found[code] = index
    ascent = max(metrics[index][5] for index in found.values())
    descent = max(metrics[index][6] for index in found.values())
    cells = {}
    for code, index in found.items():
        _, _, left, _, width, glyph_ascent, _, _ = metrics[index]
        bitmap = bitmaps[index]
        cell = [[0] * width for _ in range(ascent + descent)]
        for y in range(bitmap.size[1]):
            for x in range(bitmap.size[0]):
                if bitmap.getpixel((x, y)):
                    cell[ascent - glyph_ascent + y][left + x] = 1
        cells[code] = cell
    return cells


def main():
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("/usr/share/fonts/X11/misc")
    lines = [
        "// Unicode subset of the X.Org misc-fixed public domain fonts. See docs/fonts.md.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "namespace igortret::display::font {",
        "constexpr uint16_t kCodes[] = {",
    ]
    for start in range(0, len(CODES), 12):
        lines.append("    " + ", ".join(f"0x{code:04x}" for code in CODES[start:start + 12]) + ",")
    lines.append("};")
    for file_name, table in SIZES:
        path = next((folder / f"{file_name}{suffix}" for suffix in (".pcf.gz", ".pcf")
                     if (folder / f"{file_name}{suffix}").exists()), None)
        if path is None:
            sys.exit(f"no {file_name}.pcf.gz in {folder}")
        cells = read_font(path)
        lines.append(f"constexpr uint16_t k{table}[] = {{")
        for code in CODES:
            cell = cells.get(code, cells[ord("?")])
            values = [sum(bit << x for x, bit in enumerate(row)) for row in cell]
            lines.append("    " + ", ".join(f"0x{value:x}" for value in values) + ",")
        lines.append("};")
    lines.append("}  // namespace igortret::display::font\n")
    OUTPUT.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"{OUTPUT.relative_to(ROOT)}: {len(CODES)} letters in {len(SIZES)} sizes")


if __name__ == "__main__":
    main()

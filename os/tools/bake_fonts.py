"""Bake Folio's variable TTFs into Ink OS bitmap font packs.

A pack holds every type role at one interface scale and one bit depth, so a
board never rasterises outlines at run time. Sizes and weights come from
design/tokens.json. Requires Pillow built with FreeType.

    python os/tools/bake_fonts.py            regenerate every pack
    python os/tools/bake_fonts.py --check    exit nonzero if a pack is stale
"""
import argparse
import json
import struct
from pathlib import Path

from PIL import ImageFont

ROOT = Path(__file__).resolve().parents[2]
FONTS = ROOT / "app/src/main/assets/fonts"
OUT = ROOT / "os/core/fonts"

# (scale percent, bits per pixel). One-bit packs suit two-tone SPI panels and
# small flash; two-bit packs give smoothed text on 16-grey panels.
PACKS = [(75, 1), (100, 1), (150, 1), (150, 2), (200, 2)]

# Role order is the face id in ink/font.h. (token prefix, font file)
UI_ROLES = ["display", "titleLg", "titleMd", "titleSm", "bodyLg", "body", "meta", "label"]
READING_SIZES = [16, 19, 22, 26]

CODEPOINTS = sorted(set(
    list(range(0x20, 0x7F)) + list(range(0xA0, 0x180)) +
    [0x2010, 0x2011, 0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E,
     0x2020, 0x2022, 0x2026, 0x2032, 0x2033, 0x2039, 0x203A, 0x20AC, 0x2122,
     0x2190, 0x2191, 0x2192, 0x2193, 0x2212, 0xFFFD]))


def faces(tokens):
    t = tokens["type"]
    for role in UI_ROLES:
        yield "FolioSans.ttf", t[role + "Size"], t[role + "Line"], [t[role + "WeightEink"]]
    for size in READING_SIZES:
        line = round(size * t["readingLineMultiplier"])
        # Literata's axes are optical size, then weight.
        yield "Literata.ttf", size, line, [min(72, max(7, size)), t["readingWeight"]]


def bake_face(file, px, line_px, axes, bpp):
    font = ImageFont.truetype(str(FONTS / file), px, layout_engine=ImageFont.Layout.BASIC)
    font.set_variation_by_axes(axes)
    ascent, descent = font.getmetrics()
    records, bitmap = [], bytearray()
    for cp in CODEPOINTS:
        ch = chr(cp)
        advance = min(255, max(0, round(font.getlength(ch))))
        # FreeType's hinted monochrome mode distorts these unhinted variable
        # fonts at small sizes; thresholding the smooth render keeps the shapes.
        mask, (xoff, yoff) = font.getmask2(ch, mode="L")
        w, h = mask.size
        if w > 255 or h > 255:
            raise ValueError(f"glyph U+{cp:04X} too large at {px}px")
        offset = len(bitmap)
        if w and h:
            pixels = bytes(mask)
            row_bytes = (w * bpp + 7) // 8
            for y in range(h):
                row = bytearray(row_bytes)
                for x in range(w):
                    v = pixels[y * w + x]
                    level = (1 if v >= 104 else 0) if bpp == 1 else (v * 3 + 127) // 255
                    bit = x * bpp
                    row[bit >> 3] |= level << (8 - bpp - (bit & 7))
                bitmap += row
        else:
            w = h = 0
        records.append(struct.pack("<IBBbbB3x", offset, w, h, max(-128, min(127, xoff)),
                                   max(-128, min(127, yoff - ascent)), advance))
    while len(bitmap) % 4:
        bitmap.append(0)
    return ascent, descent, line_px, b"".join(records), bytes(bitmap)


def bake(tokens, scale, bpp):
    baked = []
    for file, size, line, axes in faces(tokens):
        # Below 11 pixels one-bit glyphs such as % lose their strokes.
        baked.append(bake_face(file, max(11, round(size * scale / 100)),
                               round(line * scale / 100), axes, bpp))
    n = len(CODEPOINTS)
    cps = struct.pack(f"<{n}H", *CODEPOINTS)
    cps += b"\0" * (-len(cps) % 4)
    header_size = 16 + 16 * len(baked)
    offset = header_size + len(cps)
    table, body = bytearray(), bytearray()
    for ascent, descent, line, records, bitmap in baked:
        table += struct.pack("<hhhHII", ascent, descent, line, 0, offset, offset + len(records))
        offset += len(records) + len(bitmap)
        body += records + bitmap
    header = b"INKF" + struct.pack("<HHBBHI", 1, scale, bpp, len(baked), n, header_size)
    return header + bytes(table) + cps + bytes(body)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    tokens = json.loads((ROOT / "design/tokens.json").read_text(encoding="utf-8"))
    stale = False
    for scale, bpp in PACKS:
        path = OUT / f"folio-{scale}-{bpp}.inkfont"
        data = bake(tokens, scale, bpp)
        if args.check:
            stale |= not path.exists() or path.read_bytes() != data
        else:
            OUT.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            print(f"{path.relative_to(ROOT)}  {len(data):>8} bytes")
    if stale:
        parser.exit(1, "Regenerate font packs with python os/tools/bake_fonts.py\n")


if __name__ == "__main__":
    main()

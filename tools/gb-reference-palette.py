#!/usr/bin/env python3
"""Extract a GB palette from a color port or franchise reference. Requires Pillow."""

import argparse
import tempfile
import zlib
from pathlib import Path
from PIL import Image


def extract(path):
    with Image.open(path) as source:
        image = source.convert("RGBA")
    image.thumbnail((512, 512), Image.Resampling.NEAREST)
    pixels = image.get_flattened_data() if hasattr(image, "get_flattened_data") else image.getdata()
    opaque = [p[:3] for p in pixels if p[3] >= 128]
    if not opaque:
        raise ValueError(f"{path} has no visible pixels")
    samples = Image.new("RGB", (len(opaque), 1))
    samples.putdata(opaque)
    quantized = samples.quantize(colors=4)
    palette = quantized.getpalette()
    shades = [palette[i*3:i*3+3] for _, i in quantized.getcolors()]
    shades.sort(key=lambda c: (2126*c[0] + 7152*c[1] + 722*c[2], c), reverse=True)
    if len(shades) < 2:
        raise ValueError(f"{path} needs at least two distinct colors")
    # Interpolate only if a sparse reference has fewer than four shades.
    ramp = []
    for i in range(4):
        j, t = divmod(i * (len(shades) - 1), 3)
        a, b = shades[j], shades[min(j + 1, len(shades) - 1)]
        ramp.extend((x * (3 - t) + y * t + 1) // 3 for x, y in zip(a, b))
    return bytes(ramp)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path, help="uncompressed monochrome GB cartridge")
    parser.add_argument("reference", type=Path, help="reference image or background crop")
    parser.add_argument("--obj0", type=Path, help="optional reference crop for the first sprite palette")
    parser.add_argument("--obj1", type=Path, help="optional reference crop for the second sprite palette")
    parser.add_argument("--system-dir", type=Path, required=True, help="mGBA frontend system/BIOS folder")
    args = parser.parse_args()
    data = args.rom.read_bytes()
    if len(data) < 0x4000 or data[0x143] & 0x80 or (sum(data[0x134:0x14e]) + 25) % 256:
        parser.error("expected an uncompressed monochrome GB cartridge")
    try:
        bg = extract(args.reference)
        rgb = bg + (extract(args.obj0) if args.obj0 else bg) + (extract(args.obj1) if args.obj1 else bg)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    folder = args.system_dir / "azeezos" / "gb-palettes"
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / f"{zlib.crc32(data):08x}.rgb"
    with tempfile.NamedTemporaryFile(dir=folder, delete=False) as temp:
        temp.write(rgb)
    Path(temp.name).replace(target)
    print(target)


if __name__ == "__main__":
    main()

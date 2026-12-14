#!/usr/bin/env python3
"""Per-ROM drawing-area observations, not forced video modes."""
import argparse
import json
from pathlib import Path
import zipfile

# Right/bottom are exclusive. Record the reference region's position, not just
# its dimensions: odd sizes need not be recentered to a half pixel.
PROFILES = {
    ("NWRE", 1, "492F4B61", "04E5146A"): {
        "name": "Wave Race 64 (USA, Rev A)",
        "framebuffer": (320, 240),
        "areas": {
            "title_attract_single_player": (8, 20, 311, 219),
            "two_player_frame": (8, 12, 311, 229),
        },
        "opengl_area": "title_attract_single_player",
        "evidence": "External renderer trace; two_player_frame is the combined frame, not each view.",
        "sources": [
            "https://github.com/elliotttate/wave-race-64-recomp#rom",
            "https://github.com/elliotttate/wave-race-64-recomp/blob/main/docs/BUILDING.md#the-games-own-black-borders",
        ],
    },
    ("NSME", 0, "635A2BFF", "8B022326"): {
        "name": "Super Mario 64 (USA)",
        "framebuffer": (320, 240),
        "areas": {"main_gameplay_scissor": (0, 8, 320, 232)},
        "opengl_area": "main_gameplay_scissor",
        "evidence": "Source-derived gameplay scissor; not an on-device capture or a claim about every scene.",
        "sources": [
            "https://github.com/mroach/rom64/releases",
            "https://github.com/n64decomp/sm64/blob/master/include/config.h",
            "https://github.com/n64decomp/sm64/blob/master/src/game/game_init.c",
        ],
    },
}
ORDERS = {b"\x80\x37\x12\x40": 0, b"\x37\x80\x40\x12": 1, b"\x40\x12\x37\x80": 3}
SUFFIXES = {".n64", ".z64", ".v64"}
MAX_ROM_BYTES = 64 * 1024 * 1024


def identify(header):
    if len(header) != 64 or header[:4] not in ORDERS:
        raise ValueError("not a standard N64 ROM header")
    mask = ORDERS[header[:4]]
    data = bytes(header[i ^ mask] for i in range(64))
    return (data[0x3b:0x3f].decode("ascii", errors="replace"), data[0x3f],
            data[0x10:0x14].hex().upper(), data[0x14:0x18].hex().upper())


def reference(header):
    rom_id, revision, crc1, crc2 = key = identify(header)
    result = dict(id=rom_id, revision=revision, crc1=crc1, crc2=crc2, status="unknown")
    profile = PROFILES.get(key)
    if profile is None:
        return result
    width, height = profile["framebuffer"]
    result.update(status="reference_match", name=profile["name"], framebuffer=(width, height),
                  evidence=profile["evidence"], sources=profile["sources"],
                  opengl_area=profile["opengl_area"], areas={})
    for mode, (x0, y0, x1, y1) in profile["areas"].items():
        result["areas"][mode] = dict(rect=(x0, y0, x1, y1),
                                    content_size=(x1-x0, y1-y0),
                                    margins_ltrb=(x0, y0, width-x1, height-y1))
    return result


def file_header(path):
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            members = [i for i in archive.infolist() if not i.is_dir()
                       and Path(i.filename).suffix.lower() in SUFFIXES]
            if len(members) != 1 or not 64 <= members[0].file_size <= MAX_ROM_BYTES:
                raise ValueError("ZIP must contain exactly one supported N64 ROM")
            with archive.open(members[0]) as stream:
                return stream.read(64)
    with path.open("rb") as stream:
        return stream.read(64)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("roms", nargs="+", type=Path)
    args = parser.parse_args()
    failed = False
    for path in args.roms:
        try:
            data = reference(file_header(path))
        except (OSError, ValueError, RuntimeError, zipfile.BadZipFile) as exc:
            data = {"status": "error", "error": str(exc)}
            failed = True
        print(json.dumps({"path": str(path), **data}))
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())

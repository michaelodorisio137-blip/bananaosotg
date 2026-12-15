#!/usr/bin/env python3
"""Per-ROM drawing-area observations, not forced video modes."""
import argparse
import json
import os
import tempfile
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


def record_scanouts(index, trace, data):
    """Merge bounded, exact rectangles measured at scanout for one header."""
    if data.get("status") not in ("unknown", "reference_match"):
        return
    key = data["id"].encode("utf-8").hex() + "-%02x-%s-%s" % (
        data["revision"], data["crc1"], data["crc2"])
    if not trace.is_file():
        return
    entries = set()
    with trace.open("r", encoding="ascii", errors="replace") as stream:
        for _ in range(32):
            line = stream.readline(80)
            if not line:
                break
            fields = line.strip().split(",")
            if len(fields) != 4 or any(not n.isascii() or not n.isdigit() for n in fields):
                continue
            l,t,r,b = map(int, fields)
            if 0 <= l < r <= 320 and 0 <= t < b <= 240:
                entries.add((l,t,r,b))
    if not entries:
        return
    index.mkdir(exist_ok=True)
    profile = index / (key + ".json")
    if profile.is_file() and profile.stat().st_size <= 16384:
        try:
            previous = json.loads(profile.read_text()).get("scanout_rectangles", [])
        except (ValueError, AttributeError):
            previous = []
        if isinstance(previous, list):
            for r in previous[:64]:
                if (isinstance(r, list) and len(r) == 4 and all(type(n) is int for n in r)
                    and 0 <= r[0] < r[2] <= 320 and 0 <= r[1] < r[3] <= 240):
                    entries.add(tuple(r))
    doc = {key: data[key] for key in ("id", "revision", "crc1", "crc2")}
    doc.update(framebuffer=[320,240], scanout_rectangles=sorted(entries)[:64])
    with tempfile.NamedTemporaryFile(mode="w", dir=index, delete=False) as stream:
        written = Path(stream.name)
        try:
            json.dump(doc, stream, sort_keys=True)
            stream.write("\n")
            stream.flush()
            os.replace(written, profile)
        finally:
            written.unlink(missing_ok=True)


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

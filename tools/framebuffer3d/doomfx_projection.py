#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Projection formulas from Randal Linden's Reality Engine (DOOM-FX/mkray.c).
# Modified and independently tested 2026-12-25 for the MikeOS host viewport.
# GPL text: https://github.com/RandalLinden/DOOM-FX/blob/master/LICENSE
"""Asset-free Reality Engine projection table candidate.

Based on the author's GPL mkray.c/mkrlpixscale.c numerical formulas; this
is a host-side projection component, NOT an integrated retail ROM patch.
Never enlarge the original guest's VRAM/GSU arrays: use external strips.
"""
import argparse
import math

PI_DEGREE = 0.017453293
FOCAL_X = 108.0
QUIESCENT = 128.0
NATIVE_W, NATIVE_H = 216, 144

def projection(width, height):
    assert width % 4 == 0 and height % 2 == 0
    assert width >= NATIVE_W and height >= NATIVE_H
    # Keep original focal length, not original FOV. Translation is by
    # integral physical pixels, including the renderer's paired columns.
    angle = []
    for x in range(width // 2, -width // 2, -2):
        degrees = math.atan(x / FOCAL_X) / PI_DEGREE
        fixed = max(-32767, min(32767, int(degrees * 65536.0 / 360.0)))
        angle.append(fixed & 0xffff)
    slope = [min(32767, int(QUIESCENT / y * 512.0))
             for y in (*range(height // 2, 0, -1), *range(1, height // 2 + 1))]
    sight = []
    for n in range(1024):
        rad = (n * 360.0 / 1024) * PI_DEGREE
        c, s = math.cos(rad), math.sin(rad)
        a = (width / 2 * 320.0 / 256.0) / (QUIESCENT / FOCAL_X)
        # Preserve asymmetric conservative traversal rays in the public
        # source. Any real integration must rerun guest BSP with these.
        left_x = (c * FOCAL_X - s * a) * 16384.0 / (FOCAL_X * 2)
        left_y = (s * FOCAL_X + c * a) * 16384.0 / (FOCAL_X * 2)
        right_x = (c * FOCAL_X + s * 2 * a) * 16384.0 / (FOCAL_X * 2)
        right_y = (s * FOCAL_X - c * 2 * a) * 16384.0 / (FOCAL_X * 2)
        values = list(map(int, (left_x, left_y, right_x, right_y)))
        if max(map(abs, values)) > 32767:
            raise ValueError("frustum ray representation overflows signed 16-bit")
        sight.append(tuple(x & 0xffff for x in values))
    return angle, slope, sight

def guest_vram_words(w, h):
    if w % 24 or h % 8:
        return None
    # Port source rle.i, preserving all original set sizes, map dimensions,
    # baseline status/sprite widths and original RLPixY=RLViewPixY+32.
    chars, view_rows = w // 8, h // 8
    full_rows = view_rows + 4
    return (5 * (chars // 3) * view_rows * 32
            + chars * 4 * 16 + (16 * 4) * 16
            + (full_rows + full_rows - 4) * 32 + (128 - (3+8+12+3+3+3)) * 16)

def fixture_pixel(angle_word, slope_word, above, eye_xyz):
    # Deterministic original synthetic world: a fixed-point projected
    # checker-textured floor / ceiling. Uses the generated slopes/angles
    # and native focal basis, independent of the output size.
    ax = angle_word if angle_word < 32768 else angle_word - 65536
    ang = ax * (math.pi * 2 / 65536)
    dist = slope_word / 512.0
    wx = math.floor(eye_xyz[0] + math.cos(ang) * dist)
    wy = math.floor(eye_xyz[1] + math.sin(ang) * dist)
    return ((wx // 5) ^ (wy // 5)) & 1 | (2 if above else 0)

def selftest():
    base = projection(NATIVE_W, NATIVE_H)
    ext = projection(320, 240)
    aoff = (320-NATIVE_W)//4
    yoff = (240-NATIVE_H)//2
    assert ext[0][aoff:aoff+len(base[0])] == base[0]
    assert ext[1][yoff:yoff+len(base[1])] == base[1]
    assert len(ext[2]) == 1024
    tested = 0
    for position in ((0,0,0), (11,-8,1), (80,39,-13)):
        for y in range(NATIVE_H):
            for x in range(NATIVE_W):
                p0 = fixture_pixel(base[0][x//2], base[1][y], y<NATIVE_H//2, position)
                p1 = fixture_pixel(ext[0][aoff+x//2], ext[1][yoff+y], y+yoff<120, position)
                assert p0 == p1
                tested += 1
    assert guest_vram_words(216,144)==31488
    assert guest_vram_words(240,144)>32768
    assert guest_vram_words(320,240) is None
    assert guest_vram_words(336,240)>32768
    print(f"PASS: {tested} unchanged projected native-center pixels; 320×240 16-bit frustum, no guest VRAM writes")

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--width", type=int, default=320)
    ap.add_argument("--height", type=int, default=240)
    args = ap.parse_args()
    if args.selftest:
        selftest()
    else:
        a, y, sight = projection(args.width,args.height)
        print("SightRayTable")
        for v in sight:
            print("\tdc.w\t"+",".join(f"${x:04x}" for x in v[:2]))
            print("\tdc.w\t"+",".join(f"${x:04x}" for x in v[2:]))
        for label, seq in (("SlopeYInvTable",y), ("ScreenXAngleTable",a)):
            print(label)
            for v in seq: print(f"\tdc.w\t${v:04x}")

#!/usr/bin/env python3
"""Reverse-widescreen authoring helpers; never auto-apply an unreviewed ROM edit."""
from dataclasses import dataclass
from hashlib import sha256
import unittest

@dataclass(frozen=True)
class View:
    width: int
    height: int
    def __post_init__(self):
        if self.width <= 0 or self.height <= 0:
            raise ValueError("invalid viewport")

TARGET = View(320, 240)

def margins(source, target=TARGET):
    dx, dy = target.width-source.width, target.height-source.height
    if dx < 0 or dy < 0:
        raise ValueError("expansion only; choose native integer sampling first")
    return dx//2, dy//2, dx-dx//2, dy-dy//2

def anchor(pos, old_extent, new_extent, edge):
    """Position in target-space; caller selects the semantic anchor per HUD element."""
    if edge == "start": return pos
    if edge == "end": return pos+new_extent-old_extent
    if edge == "center": return pos+(new_extent-old_extent)//2
    raise ValueError("unknown HUD anchor")

def world_bounds(source, camera_x, camera_y, target=TARGET, guard=0):
    """Half-open authored world rectangle, before game-specific map validation."""
    if guard < 0: raise ValueError("invalid guard")
    l,t,r,b=margins(source,target)
    return (camera_x-l-guard,camera_y-t-guard,
            camera_x+source.width+r+guard,camera_y+source.height+b+guard)

def tile_bounds(rect, tile_width=8, tile_height=8):
    x0,y0,x1,y1=rect
    if tile_width<=0 or tile_height<=0 or x1<=x0 or y1<=y0:
        raise ValueError("invalid bounds")
    return x0//tile_width,y0//tile_height,-(-x1//tile_width),-(-y1//tile_height)

def adapt_literals(rom, expected_sha256, edits):
    """Build a separate ROM image from reviewed, revision-specific equal-length edits.
    Each edit is (offset, expected bytes, replacement bytes). Never mutate the input.
    """
    if sha256(rom).hexdigest()!=expected_sha256:
        raise ValueError("ROM revision mismatch")
    checked=[]
    for offset, before, after in edits:
        if offset<0 or not before or len(before)!=len(after) or offset+len(before)>len(rom):
            raise ValueError("invalid edit")
        if rom[offset:offset+len(before)]!=before:
            raise ValueError("original bytes mismatch")
        checked.append((offset,before,after))
    checked.sort(key=lambda e:e[0])
    for a,b in zip(checked,checked[1:]):
        if a[0]+len(a[1])>b[0]: raise ValueError("overlapping edits")
    out=bytearray(rom)
    for offset,before,after in checked:
        out[offset:offset+len(before)]=after
    return bytes(out)

class Test(unittest.TestCase):
    def test_native_margins(self):
        for src, expected in [(View(240,160),(40,40,40,40)),(View(160,144),(80,48,80,48)),(View(256,224),(32,8,32,8)),(View(256,240),(32,0,32,0)),(View(320,224),(0,8,0,8)),(View(320,240),(0,0,0,0))]:
            self.assertEqual(margins(src),expected)
    def test_hud_anchors(self):
        self.assertEqual(anchor(8,240,320,"start"),8)
        self.assertEqual(anchor(216,240,320,"end"),296)
        self.assertEqual(anchor(120,240,320,"center"),160)
        self.assertEqual(anchor(144,160,240,"end"),224)
    def test_tile_stream(self):
        self.assertEqual(world_bounds(View(240,160),0,0),(-40,-40,280,200))
        self.assertEqual(tile_bounds((-41,-41,281,201)),(-6,-6,36,26))
        self.assertEqual(world_bounds(View(240,160),0,0,guard=8),(-48,-48,288,208))
    def test_patch_guard(self):
        rom=b"123456"; digest=sha256(rom).hexdigest()
        self.assertEqual(adapt_literals(rom,digest,[(1,b"23",b"AB")]),b"1AB456")
        self.assertEqual(rom,b"123456")
        for ed in [[(1,b"xx",b"AB")],[(1,b"23",b"A")],[(1,b"23",b"AB"),(2,b"34",b"CD")]]:
            with self.assertRaises(ValueError): adapt_literals(rom,digest,ed)
        with self.assertRaises(ValueError): adapt_literals(rom,"0"*64,[])
    def test_no_crop(self):
        with self.assertRaises(ValueError): margins(View(321,240))

if __name__=="__main__":
    unittest.main()

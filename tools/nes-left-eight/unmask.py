#!/usr/bin/env python3
"""Expose both independently clipped NES PPU left-eight layers in extended presentation.
Never change PPUMASK, sprite-zero hit, mapper fetches, light-gun scanline data, or native raster."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def edit(path,pairs):
    p=root/path;s=p.read_text()
    for a,b in pairs:
        assert s.count(a)==1,(str(p),a,s.count(a))
        s=s.replace(a,b,1)
    p.write_text(s)
edit("src/ppu.c",[
("static void ResetRL(uint8_t *target) {", """/* Host-only presentation data: reset before any real tile is fetched. */
uint8_t mikeos_nes_left8[240][8];
uint8_t mikeos_nes_left8_valid[240];
static void ResetRL(uint8_t *target) {
    if (target==XBuf) memset(mikeos_nes_left8_valid,0,sizeof(mikeos_nes_left8_valid));
    else if (scanline>=0 && scanline<240) mikeos_nes_left8_valid[scanline]=0;"""),
("if (firsttile <= 2 && 2 < lasttile && !(PPU[1] & 2)) {\n\t\tuint32_t tem;", """if (firsttile <= 2 && 2 < lasttile && !(PPU[1] & 2)) {
        /* This is the exact real fetched group, including mapper-specific palette,
         * fine X, and priority bits, before hardware clipping. */
        if (scanline>=0 && scanline<240 && ScreenON &&
            !(rendis&2) && M_NES_BG==2 && getenv("AZEEZ_EXPANDED_VIEWPORT")) {
            memcpy(mikeos_nes_left8[scanline],Plinef,8);
            mikeos_nes_left8_valid[scanline]=1;
        }
        uint32_t tem;"""),
("\tif (SpriteON)\n\t\tCopySprites(target);", """    /* Do not write the restored pixels to target. Hardware sprite priority,
     * hit detection, input sampling and native gameplay continue to see the
     * original masked raster. Only the expanded video callback can see these. */
    if (scanline>=0 && scanline<240) {
        uint8_t *edge=mikeos_nes_left8[scanline];
        const int restore_bg=mikeos_nes_left8_valid[scanline] &&
            !(rendis&2) && M_NES_BG==2;
        const int restore_obj=SpriteON && spork && !(rendis&1) &&
            M_NES_OBJ==2 && !(PPU[1]&4) && getenv("AZEEZ_EXPANDED_VIEWPORT");
        mikeos_nes_left8_valid[scanline]=restore_bg || restore_obj;
        if (restore_bg || restore_obj) {
            /* Sprite-only clipping uses the actual pre-sprite background;
             * no BG repair is performed when that layer is Native or Off. */
            if (!restore_bg) memcpy(edge,target,8);
            if (SpriteON && spork && !(rendis&1) && M_NES_OBJ!=0 &&
                ((PPU[1]&4) || M_NES_OBJ==2)) {
                for (x=0;x<8;x++) {
                    unsigned pix=sprlinebuf[x];
                    if (!(pix&0x80) && (!(pix&0x40) || (edge[x]&0x40)))
                        edge[x]=pix;
                }
            }
            for (x=0;x<8;x++) {
                unsigned pix=edge[x];
                if (ScreenON || SpriteON) if (PPU[1]&1) pix&=0x30;
                if ((PPU[1]>>5)==7) pix=(pix&0x3f)|0xc0;
                else if (PPU[1]&0xe0) pix|=0x40;
                else pix=(pix&0x3f)|0x80;
                edge[x]=pix;
            }
        }
    }
    if (SpriteON)
        CopySprites(target);""")
])
edit("src/drivers/libretro/libretro.c",[
("extern uint8_t azeez_nes_emphasis[240];","extern uint8_t azeez_nes_emphasis[240];\nextern uint8_t mikeos_nes_left8[240][8];\nextern uint8_t mikeos_nes_left8_valid[240];"),
("unsigned n=gfx[y*256+x-32];","unsigned n=(x<40 && mikeos_nes_left8_valid[y]) ? mikeos_nes_left8[y][x-32] : gfx[y*256+x-32];")
])

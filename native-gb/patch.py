#!/usr/bin/env python3
from pathlib import Path
import sys
p = Path(sys.argv[1]) / "Core/display.c"
s = p.read_text()
anchor = "        mode_3_start:\n"
if s.count(anchor) != 1:
    raise SystemExit("SameBoy PPU hook mismatch")
s = "/* AzeezOS read-only render observer */\n#include \"gb.h\"\nextern void azgb_capture_line(GB_gameboy_t *, unsigned);\n" + s.replace(anchor, anchor + "            azgb_capture_line(gb, gb->current_line);\n", 1)
p.write_text(s)

# Route physical sensor tile output directly to the emulated cart's image RAM.
p = Path(sys.argv[1]) / "Core/camera.c"
s = p.read_text()
anchor = "uint8_t GB_camera_read_image(GB_gameboy_t *gb, uint16_t addr)\n{"
if s.count(anchor) != 1:
    raise SystemExit("SameBoy camera hook mismatch")
s = s.replace(anchor, "extern bool azgb_camera_tile(GB_gameboy_t *, uint16_t, uint8_t *);\n"+anchor+"\n    uint8_t physical;\n    if (azgb_camera_tile(gb, addr, &physical)) return physical;", 1)
p.write_text(s)


# Presentation layer switches only; keep all guest PPU IO, fetches, and clocks
# intact. BG FIFO priority is unused for BG, so tag window samples without
# changing the serialized item size or any guest state layout.
p = Path(sys.argv[1]) / "Core/display.c"
s = p.read_text()
def once(a,b):
    global s
    assert s.count(a)==1, (a,s.count(a))
    s=s.replace(a,b,1)
once('extern void azgb_capture_line(GB_gameboy_t *, unsigned);',
     'extern void azgb_capture_line(GB_gameboy_t *, unsigned);\nextern unsigned azgb_hide_flags;')
once('bool bg_priority, bool flip_x)\n{\n    assert(fifo->size == 0);',
     'bool bg_priority, bool flip_x, bool window)\n{\n    assert(fifo->size == 0);')
assert s.count('                0,\n                bg_priority,')==2
s=s.replace('                0,\n                bg_priority,','                window,\n                bg_priority,')
once('gb->current_tile_attributes & 7, gb->current_tile_attributes & 0x80, gb->current_tile_attributes & 0x20);',
     'gb->current_tile_attributes & 7, gb->current_tile_attributes & 0x80, gb->current_tile_attributes & 0x20, gb->wx_triggered);')
once('fifo_push_bg_row(&gb->bg_fifo, 0, 0, 0, false, false);',
     'fifo_push_bg_row(&gb->bg_fifo, 0, 0, 0, false, false, false);')
# BG behind a hidden window is a read-only VRAM sample; never disable LCDC.
once('static void render_pixel_if_possible(GB_gameboy_t *gb)',
'''static GB_fifo_item_t azgb_bg_under_window(GB_gameboy_t *gb, unsigned sx)
{
    uint8_t x=sx+gb->io_registers[GB_IO_SCX], y=gb->current_line+gb->io_registers[GB_IO_SCY];
    uint16_t map=(gb->io_registers[GB_IO_LCDC]&GB_LCDC_BG_MAP)?0x1c00:0x1800;
    unsigned i=map+(y>>3)*32+(x>>3);
    uint8_t tile=gb->vram[i],attr=GB_is_cgb(gb)?gb->vram[0x2000+i]:0;
    unsigned addr=(gb->io_registers[GB_IO_LCDC]&GB_LCDC_TILE_SEL)?tile*16:0x1000+(int8_t)tile*16;
    if(attr&8)addr+=0x2000;
    addr+=2*((y&7)^((attr&0x40)?7:0));
    unsigned bit=(x&7)^((attr&0x20)?0:7);
    return (GB_fifo_item_t){((gb->vram[addr]>>bit)&1)|(((gb->vram[addr+1]>>bit)&1)<<1),attr&7,0,!!(attr&0x80)};
}

static void render_pixel_if_possible(GB_gameboy_t *gb)''')
once('unlikely(!gb->objects_disabled)) {','unlikely(!gb->objects_disabled) && unlikely(!(azgb_hide_flags&4))) {')
once('    uint8_t icd_pixel = 0;','''    GB_fifo_item_t azgb_bg_override;
    if (unlikely(azgb_hide_flags&3)) {
        bool hidden = fifo_item->priority ? (azgb_hide_flags&2) : (azgb_hide_flags&1);
        if (hidden) {
            if (fifo_item->priority && !(azgb_hide_flags&1) && bg_enabled) {
                azgb_bg_override=azgb_bg_under_window(gb,gb->lcd_x);
            } else azgb_bg_override=(GB_fifo_item_t){0};
            fifo_item=&azgb_bg_override;
            bg_priority=(draw_oam&&oam_fifo_item->bg_priority)||fifo_item->bg_priority;
            if (!(gb->io_registers[GB_IO_LCDC]&GB_LCDC_BG_EN) && gb->cgb_mode) bg_priority=false;
        }
    }
    uint8_t icd_pixel = 0;''')
# Preserve upstream batched path clocks and window counter; modify only mixer.
start=s.index('static void render_line(GB_gameboy_t *gb)')
end=s.index('static void render_line_sgb',start)
a=s[start:end]
assert a.count('if (unlikely(object_buffer_pointer->pixel))')==1
a=a.replace('if (unlikely(object_buffer_pointer->pixel))','if (unlikely(object_buffer_pointer->pixel) && !(azgb_hide_flags&4))')
assert a.count('uint8_t data0, data1;')==1
a=a.replace('uint8_t data0, data1;','uint8_t data0, data1;\n    bool azgb_window=false;')
anchor='data0 <<= 1;\\\ndata1 <<= 1;\\\n\\\nif (unlikely(object_buffer_pointer->pixel)'
rep='''data0 <<= 1;\\
data1 <<= 1;\\
uint8_t az_attr=attributes;\\
if(unlikely(azgb_hide_flags&3) && (azgb_window ? (azgb_hide_flags&2) : (azgb_hide_flags&1))) {\\
    if(azgb_window && !(azgb_hide_flags&1)) {\\
        GB_fifo_item_t q=azgb_bg_under_window(gb,pixels);\\
        pixel=q.pixel;az_attr=q.palette|(q.bg_priority?0x80:0);\\
    } else {pixel=0;az_attr=0;}\\
}\\
if (unlikely(object_buffer_pointer->pixel) && !(azgb_hide_flags&4)'''
assert a.count(anchor)==1
a=a.replace(anchor,rep).replace('(attributes & 0x80)','(az_attr & 0x80)').replace('(attributes & 7) * 4','(az_attr & 7) * 4')
assert a.count('activate_window:\n            check_window = false;')==1
a=a.replace('activate_window:\n            check_window = false;','activate_window:\n            azgb_window = true;\n            check_window = false;')
s=s[:start]+a+s[end:]
p.write_text(s)

# Hidden only from production; exercise actual core renderer functions in CI.
p=Path(sys.argv[1])/"Core/display.c"
with p.open("a") as f:f.write("""
#ifdef AZGB_LAYER_TEST
void azgb_test_line(GB_gameboy_t *gb) { render_line(gb); }
void azgb_test_pixel(GB_gameboy_t *gb,bool window) {
    fifo_clear(&gb->bg_fifo);
    fifo_clear(&gb->oam_fifo);
    fifo_push_bg_row(&gb->bg_fifo, 255, window?255:0,0,false,false,window);
    fifo_overlay_object_row(&gb->oam_fifo,0,255,0,false,0,false);
    gb->position_in_line=gb->lcd_x=0;
    render_pixel_if_possible(gb);
}
#endif
""")

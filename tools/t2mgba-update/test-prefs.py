#!/usr/bin/env python3
"""Compile the real preference parser/writer and run it on isolated fixtures."""
from pathlib import Path
import subprocess
import sys
import tempfile

src = Path(sys.argv[1]).read_text()
prefs = src[src.index("static unsigned hidden_layers;"):src.index("static void layers_apply(struct mCore*")]
test = r'''
static void unset_runtime(void){
    hidden_layers=prefs_flags=0;
    slot=1;azGbaExtendedLayers=15;azGbaAffineFilter=0;fast_forward=0;control_preset=0;raster_scale=1;
}
int main(int argc,char** argv){
    assert(argc==3);
    setenv("T2MGBA_PREFS_FILE",argv[1],1);
    prefs_load();
    assert(slot==3&&raster_scale==2&&control_preset==2&&hidden_layers==8&&!azGbaAffineFilter);
    azGbaAffineFilter=1;
    assert(azGbaExtendedLayers==31); /* Legacy Extend Sprites ON. */
    azGbaExtendedLayers=17;
    assert(prefs_save(PREF_AFFINE|PREF_EXTEND));
    unset_runtime();
    prefs_load();
    assert(slot==3&&raster_scale==2&&control_preset==2&&hidden_layers==8&&azGbaAffineFilter==1&&azGbaExtendedLayers==17);
    unset_runtime();
    setenv("T2MGBA_PREFS_FILE",argv[2],1);
    prefs_load();
    assert(slot==1&&raster_scale==1&&!control_preset&&!hidden_layers&&!azGbaAffineFilter&&azGbaExtendedLayers==15);
    assert(prefs_save(PREF_PRESET));
    /* Run the actual five tile state machines without changing the prefs fixture. */
    hidden_layers=azGbaExtendedLayers=0;
    for(unsigned i=0;i<5;++i){
        assert(layer_state(i)==LAYER_ON);
        layer_cycle(i);assert(layer_state(i)==LAYER_EXTEND);
        layer_cycle(i);assert(layer_state(i)==LAYER_OFF);
        layer_cycle(i);assert(layer_state(i)==LAYER_ON);
        assert(hidden_layers==0 && azGbaExtendedLayers==0);
    }
    puts("PASS: T2mGBA ROM-local preferences, preservation, and independent defaults");
}
'''
includes = '''#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
unsigned azGbaExtendedLayers=15;
static int azGbaAffineFilter,fast_forward,control_preset,raster_scale;
'''
with tempfile.TemporaryDirectory() as t:
    path = Path(t)
    game1, game2 = path/"game1.conf", path/"game2.conf"
    game1.write_text("resolution = 480\nslot = 3\ncontrol_preset = 2\nhidden_layers = 8\nextend_sprites = 1\naffine = 17\nfuture_key = saved without newline")
    file = path/"test.c"
    file.write_text(includes + prefs + test)
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror",str(file),"-o",str(path/"test")],check=True)
    subprocess.run([str(path/"test"),str(game1),str(game2)],check=True)
    assert "future_key = saved without newline\n" in game1.read_text()
    assert "extend_sprites" not in game1.read_text()
    assert "extended_layers = 17\n" in game1.read_text()
    assert "control_preset = 0\n" == game2.read_text()

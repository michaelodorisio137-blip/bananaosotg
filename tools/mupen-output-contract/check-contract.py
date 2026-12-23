#!/usr/bin/env python3
"""Compile the actual renderer selection block and exhaustively test its scope."""
import os, pathlib, subprocess, sys, tempfile
source=(pathlib.Path(sys.argv[1])/'libretro/libretro.c').read_text()
start=source.index('       const char* mikeos_mode = getenv("AZEEZ_N64_MODE");')
end=source.index('       // If we use Angrylion',start)
snippet=source[start:end]
with tempfile.TemporaryDirectory() as directory:
 p=pathlib.Path(directory)
 (p/'contract.c').write_text('''#define _GNU_SOURCE
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
enum {RDP_PLUGIN_GLIDEN64, RDP_PLUGIN_ANGRYLION, RDP_PLUGIN_PARALLEL};
static int current_rdp_type;
static uint32_t retro_screen_width,retro_screen_height,AspectRatio;
static float retro_screen_aspect;
static void actual(void) {
'''+snippet+'''
}
int main(void) {
 const char* modes[]={NULL,"","240p","480p","240p "};
 const char* enables[]={NULL,"","0","1","10"};
 unsigned tests=0;
 for(unsigned mode=0;mode<5;mode++)for(unsigned opt=0;opt<5;opt++)for(unsigned backend=0;backend<3;backend++) {
   if(modes[mode]) setenv("AZEEZ_N64_MODE",modes[mode],1); else unsetenv("AZEEZ_N64_MODE");
   if(enables[opt]) setenv("AZEEZ_EXPANDED_VIEWPORT",enables[opt],1); else unsetenv("AZEEZ_EXPANDED_VIEWPORT");
   for(unsigned profile=0;profile<2;profile++) {
      retro_screen_width=profile?640:320;retro_screen_height=profile?360:240;
      retro_screen_aspect=profile?16.0f/9.0f:4.0f/3.0f;AspectRatio=profile?3:1;
      current_rdp_type=backend;actual();
      if(backend==RDP_PLUGIN_GLIDEN64&&mode==2&&opt==3) {
         assert(retro_screen_width==640&&retro_screen_height==480&&retro_screen_aspect==4.0f/3.0f&&AspectRatio==1);
      } else {
         assert(retro_screen_width==(profile?640:320)&&retro_screen_height==(profile?360:240));
         assert(retro_screen_aspect==(profile?16.0f/9.0f:4.0f/3.0f)&&AspectRatio==(profile?3:1));
      }
      tests++;
   }
 }
 printf("PASS %u real block scope combinations; explicit 480p and external/unselected backend preserved\\n",tests);
}
''')
 subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror',str(p/'contract.c'),'-o',str(p/'contract')],check=True)
 subprocess.run([str(p/'contract')],check=True)

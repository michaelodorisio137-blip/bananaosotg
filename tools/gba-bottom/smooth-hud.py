import sys
from pathlib import Path
p=Path(sys.argv[1])/'tools/t2mgba.c';s=p.read_text()
def rep(a,b):
 global s
 assert s.count(a)==1,(a,s.count(a))
 s=s.replace(a,b,1)
a=s.index('static void rect(');b=s.index('static void glyph_rect(',a)
s=s[:a]+Path(__file__).with_name('smooth-hud.h').read_text()+'''
static void rect(int x,int y,int w,int h,unsigned rgb){
 unsigned alpha=(rgb==0x163f73||rgb==0x2468ac)?168:rgb==0x05060d?122:rgb==0x0b1020?245:255;
 gr(x,y,w,h,rgb,alpha);
}
'''+s[b:]
rep('    for(int phase=0;phase<3;phase++)label_pass(x,y,scale,str,rgb,phase);','    if(!gt(x,y,scale,str))for(int phase=0;phase<3;phase++)label_pass(x,y,scale,str,rgb,phase);')
rep('glScissor(0,0,640,480);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);','memset(ghud,0,sizeof ghud);')
rep('    glDisable(GL_SCISSOR_TEST);\n    panel_dirty=0;\n}', '''    glDisable(GL_SCISSOR_TEST);
    if(!control_fbo){
      glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glEnable(GL_SCISSOR_TEST);
      for(int y=0;y<480;y++)for(int x=0;x<640;){
        unsigned char *p=ghud[y][x];int end=x+1;while(end<640&&!memcmp(p,ghud[y][end],4))end++;
        if(p[3]){glScissor(x,y,end-x,1);glClearColor(p[0]*p[3]/65025.f,p[1]*p[3]/65025.f,p[2]*p[3]/65025.f,1);glClear(GL_COLOR_BUFFER_BIT);}x=end;
      }
      glDisable(GL_SCISSOR_TEST);
    }
    panel_dirty=0;
}''')
rep('if(o.a>.99){float ph=gl_FragCoord.x*.014;o.rgb=.70+.30*cos(ph+vec3(0.,2.0944,4.1888));}','')
rep('static unsigned water_serial,water_hud_generation=1;','static unsigned water_serial,water_hud_generation=1,water_raster_generation;')
rep('''            control_draw();slot->hud_generation=water_hud_generation;''','''            if(water_raster_generation!=water_hud_generation){control_draw();water_raster_generation=water_hud_generation;}
            glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,slot->hud);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,640,480,GL_RGBA,GL_UNSIGNED_BYTE,ghud);
            glActiveTexture(GL_TEXTURE0);slot->hud_generation=water_hud_generation;''')
# Keep the known-good GBA water fade and all gameplay paths byte-identical.
p.write_text(s)
p=p.with_name('t2mgba-integrate.py')
s=p.read_text();a='    target_link_libraries(t2mgba @{OS_LIB} @{AZ_GLES_LIBRARY} @{AZ_SDL_LIBRARY})';assert s.count(a)==1
p.write_text(s.replace(a,'    find_package(Freetype REQUIRED)\n'+a[:-1]+' Freetype::Freetype)'))

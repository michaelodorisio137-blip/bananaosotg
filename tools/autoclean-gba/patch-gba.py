#!/usr/bin/env python3
"""Preserve genuine adjacent GBA window state in exterior compositing only."""
from pathlib import Path
import sys,ast
p=Path(sys.argv[1])
s=p.read_text()
def rep(a,b):
 global s
 assert s.count(a)==1,(a,s.count(a))
 s=s.replace(a,b,1)
rep('uniform usampler2D objRows;\n','uniform usampler2D objRows;\nuniform isampler2D azWindow;\nuniform int azUseWindow;\n')
rep('    if(disp.z!=0){color=vec4(1.0);return;}\n    vec3 top=', '''    if(disp.z!=0){color=vec4(1.0);return;}
    // Use real native window/OBJ-window mask at the adjoining LCD edge.
    // Never copy color pixels or change native composition. A full-screen
    // hardware window extends its own visible scene; no-window is free.
    int layerWindow=63;
    if(azUseWindow!=0) {
        ivec2 sz=textureSize(azWindow,0);
        ivec2 coord=clamp(ivec2(floor(p*vec2(sz)/vec2(240.0,160.0))),ivec2(0),sz-1);
        layerWindow=texelFetch(azWindow,coord,0).r&63;
    }
    vec3 top=''')
rep('if(objFlags>=0 && q.y>=0 && q.y<240)', 'if(objFlags>=0 && (layerWindow&16)!=0 && q.y>=0 && q.y<240)')
rep('if(!sampleBg(i,p,y,c))continue;', 'if((layerWindow&(1<<i))==0 || !sampleBg(i,p,y,c))continue;')
rep('''    if((flags&1)!=0) {
        if((blend.x==1||(flags&4)!=0) && (flags2&2)!=0)top=min(vec3(1),top*float(min(blend.y,16))/16.0+second*float(min(blend.z,16))/16.0);
        else if(blend.x==2)top=mix(top,vec3(1),float(min(blend.w,16))/16.0);
        else if(blend.x==3)top=mix(top,vec3(0),float(min(blend.w,16))/16.0);
    }''','''    bool semi=(flags&4)!=0, effects=(layerWindow&32)!=0;
    if(semi || ((flags&1)!=0 && effects)) {
        if((semi || blend.x==1) && (flags2&2)!=0)top=min(vec3(1),top*float(min(blend.y,16))/16.0+second*float(min(blend.z,16))/16.0);
        // Semi-transparent OBJ does not fall through to normal brightness.
        else if(!semi && blend.x==2)top=mix(top,vec3(1),float(min(blend.w,16))/16.0);
        else if(!semi && blend.x==3)top=mix(top,vec3(0),float(min(blend.w,16))/16.0);
    }''')
rep('static GLint azExtObjFlags;', 'static GLint azExtObjFlags,azUseWindowLoc;')
rep('glUniform1i(glGetUniformLocation(azExtProgram,"objRows"),3);','''glUniform1i(glGetUniformLocation(azExtProgram,"objRows"),3);
    glUniform1i(glGetUniformLocation(azExtProgram,"azWindow"),4);
    azUseWindowLoc=glGetUniformLocation(azExtProgram,"azUseWindow");''')
rep('''    glUniform1i(azExtObjFlags,objFlags);
    glDrawArrays''','''    glUniform1i(azExtObjFlags,objFlags);
    const int useWindow=(r->dispcnt&0xE000)!=0;
    glUniform1i(azUseWindowLoc,useWindow);
    // Avoid an additional texture access for ordinary, unmasked gameplay.
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D,r->layers[GBA_GL_TEX_WINDOW]);
    glDrawArrays''')
ast.parse(s)
p.write_text(s)

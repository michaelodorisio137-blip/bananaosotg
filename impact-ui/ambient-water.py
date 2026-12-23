#!/usr/bin/env python3
"""Reintroduce one very small continuous wave in each existing bottom GPU pass.

Patch prepared generated sources after font/orientation recipes. No added draw,
snapshot, readback, menu raster, frame loop, sync, or texture upload. The phase
is monotonic-clock driven with exact modulo wrap; wave crests move left to right.
"""
import sys
from pathlib import Path

mode,path=sys.argv[1:3]
p=Path(path)
def edit(p,pairs):
    s=p.read_text()
    for a,b in pairs:
        if s.count(a)!=1: raise RuntimeError(f"{p}: {a!r} occurs {s.count(a)} times")
        s=s.replace(a,b,1)
    p.write_text(s)
# Smooth triangle-to-sine approximation (value AND first derivative continuous
# at the period boundary and crest), avoids ambient per-pixel trig; 1.28px peak.
# Horizontal displacement tapers to zero at either side of the viewport.
wave="float wv=abs(fract(uv.x*1.5+uv.y*2.25-ambient_phase)*2.-1.);p.x+=(wv*wv*(3.-2.*wv)*2.-1.)*.002*min(1.,min(uv.x,1.-uv.x)*40.);"
if mode=="shared":
    edit(p/"water.frag", [
        ("uniform bool show_hud;", "uniform bool show_hud;\nuniform float ambient_phase;"),
        ("// No ambient animation. Only the newest real touch can disturb the water.", "// Real touch ripples are additive to the inexpensive ambient wave."),
        ("vec2 p=vec2(uv.x,1.0-uv.y);", "vec2 p=vec2(uv.x,1.0-uv.y);\n    "+wave)
    ])
    edit(p/"native-session.c",[
        ('    glUniform3f(glGetUniformLocation(s->program,"ripple"),s->ripple_x,s->ripple_y,age);',
         '    glUniform3f(glGetUniformLocation(s->program,"ripple"),s->ripple_x,s->ripple_y,age);\n'
         '    glUniform1f(glGetUniformLocation(s->program,"ambient_phase"),(float)(ms%4000u)/4000.f);')
    ])
elif mode=="gba":
    edit(p,[
        ("uniform vec3 ripple;out vec4 color;void main(){vec2 uv=gl_FragCoord.xy/vec2(640.,480.);vec2 p=vec2(uv.x,1.-uv.y);", 
         "uniform vec3 ripple;uniform float ambient_phase;out vec4 color;void main(){vec2 uv=gl_FragCoord.xy/vec2(640.,480.);vec2 p=vec2(uv.x,1.-uv.y);"+wave),
        ('        glUniform1i(u_overlay,slot->overlay);glUniform3fv(u_ripple,1,slot->ripple);',
         '        glUniform1i(u_overlay,slot->overlay);glUniform3fv(u_ripple,1,slot->ripple);\n'
         '        glUniform1f(glGetUniformLocation(program,"ambient_phase"),(float)(SDL_GetTicks64()%4000u)/4000.f);')
    ])
elif mode=="gb":
    edit(p,[
        ("/* One filtered reflection sample, static depth gradient, one touch-only wave. */", "/* One filtered sample, static depth gradient, ambient wave plus touch ripple. */"),
        ("uniform vec3 ripple;out vec4 color;", "uniform vec3 ripple;uniform float ambient_phase;out vec4 color;"),
        ("vec2 p=vec2(uv.x,1.-uv.y);", "vec2 p=vec2(uv.x,1.-uv.y);"+wave),
        ('glUniform3fv(glGetUniformLocation(program,"ripple"),1,slot->ripple);glDrawArrays(GL_TRIANGLES,0,3);',
         'glUniform3fv(glGetUniformLocation(program,"ripple"),1,slot->ripple);\n'
         ' glUniform1f(glGetUniformLocation(program,"ambient_phase"),(float)(SDL_GetTicks64()%4000u)/4000.f);glDrawArrays(GL_TRIANGLES,0,3);')
    ])
else:
    raise RuntimeError(f"Unknown water source mode: {mode}")

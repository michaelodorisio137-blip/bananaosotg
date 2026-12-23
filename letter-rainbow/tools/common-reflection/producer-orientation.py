from pathlib import Path
import sys

def edit(path,pairs):
    s=path.read_text()
    for a,b in pairs:
        assert s.count(a)==1,(a,s.count(a))
        s=s.replace(a,b,1)
    path.write_text(s)
mode,where=sys.argv[1:]
p=Path(where)
if mode=='--native':
    edit(p,[
      ('uniform sampler2D game;out vec4 color;', 'uniform sampler2D game;uniform bool source_bottom_up;out vec4 color;'),
      ('void main(){color=texture(game,gl_FragCoord.xy/vec2(160.,120.));}', 'void main(){vec2 uv=gl_FragCoord.xy/vec2(160.,120.);if(source_bottom_up)uv.y=1.-uv.y;color=texture(game,uv);}'),
      ('glUniform1i(glGetUniformLocation(s->snapshot_program,"game"),0);', 'glUniform1i(glGetUniformLocation(s->snapshot_program,"game"),0);\n    /* RF_FRAME is RA lower-left; RF_FRAME_READY is completed BananaFront DRM scanout upper-left. Normalize exactly once. */\n    glUniform1i(glGetUniformLocation(s->snapshot_program,"source_bottom_up"),s->loan.kind==RF_FRAME);')])
elif mode=='--ui':
    edit(p/'main.cpp',[
      ('int mirrorFd)', 'int mirrorFd, bool nesStartupGrace)'),
      ('t-lastMirrorStart>1000', 't-lastMirrorStart>(nesStartupGrace?10000:1000)'),
      ('mirrorLink.takeOwner());', 'mirrorLink.takeOwner(),sd.id=="nes");')])
else: raise ValueError(mode)

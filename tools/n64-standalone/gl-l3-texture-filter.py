#!/usr/bin/env python3
"""Runtime texture filtering for RG DS GLES3 normal texture draws."""
import sys
from pathlib import Path
src=Path(sys.argv[1])/"src"
def edit(path,old,new):
    p=src/path
    s=p.read_text()
    assert s.count(old)==1,(path,old)
    p.write_text(s.replace(old,new))
g=Path("Graphics/OpenGLContext/GLSL")
for name,arg,nearest in [
 ("Fast","texCoord","texture(tex, texCoord)"),
 ("Accurate","tcData","texelFetch(tex, ivec2(tcData[0]), 0)"),
]:
    f=src/g/f"glsl_CombinerProgramBuilder{name}.cpp"
    s=f.read_text()
    a=s.index("switch (config.texture.bilinearMode + config.texture.enableHalosRemoval * 2)")
    # Only the first switch is the normal GLES3 texture path.
    end=s.index("\n\t\t\t\t}",a)
    stock=s[a:end]
    extra=[]
    for enum,tag in [("BILINEAR_3POINT","MIKE_THREE"),("BILINEAR_STANDARD","MIKE_BILINEAR")]:
        begin=stock.index(f"case {enum}:")
        add=stock.index("shaderPart +=",begin)
        stop=stock.index("\n\t\t\t\tbreak;",add)
        lines=stock[add:stop].splitlines()
        extra.append("\n".join(l.replace("TEX_FILTER(",tag+"(") for l in lines if "#define TEX_OFFSET" not in l))
    old=s[a:end+len("\n\t\t\t\t}")]
    dispatch=[
      "uniform lowp int uMikeFilter;",
      f"#define TEX_FILTER(name, tex, {arg}) \\",
      f"{{ if(uMikeFilter==1) {{ name = {nearest}; }} \\",
      f"else if(uMikeFilter==2) {{ MIKE_BILINEAR(name, tex, {arg}); }} \\",
      f"else if(uMikeFilter==3) {{ MIKE_THREE(name, tex, {arg}); }} \\",
      f"else {{ MIKE_DEFAULT(name, tex, {arg}); }} }}",
    ]
    new=old.replace("#define TEX_FILTER(","#define MIKE_DEFAULT(")
    new+="\n\t\t\t\t"+"\n\t\t\t\t".join(extra)
    new+='\n\t\t\t\tshaderPart += R"mike('+"\n"+"\n".join(dispatch)+'\n)mike";'
    f.write_text(s[:a]+new+s[end+len("\n\t\t\t\t}"):])
(src/"MikeFilter.h").write_text("""#pragma once
#include <dlfcn.h>
#include "gDP.h"
namespace mikeFilter {
inline int mode=0;
inline void refresh(){
    using Fn=int(*)();
    static const auto fn=reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT,"michael64_texture_filter"));
    if(!fn)return;
    const int next=fn();
    if(next>=0 && next<=3 && next!=mode) {
        mode=next;
        gDP.changed |= CHANGED_COMBINE;
    }
}
}
""")
for pair in [("RSP.cpp","RSP_ProcessDList"),("RDP.cpp","RDP_ProcessRDPList")]:
    path,fn=pair
    (src/path).write_text('#include "MikeFilter.h"\n'+(src/path).read_text())
    edit(path,f"void {fn}()\n{{",f"void {fn}()\n{{\n\tmikeFilter::refresh();")
f=g/"glsl_CombinerProgramUniformFactoryCommon.cpp"
edit(f,'#include "glsl_CombinerProgramUniformFactoryCommon.h"','#include "glsl_CombinerProgramUniformFactoryCommon.h"\n#include "MikeFilter.h"')
edit(f,'\t\tLocateUniform(uTextureFilterMode);','\t\tLocateUniform(uTextureFilterMode);\n\t\tLocateUniform(uMikeFilter);')
edit(f,'\t\tuTextureFilterMode.set(textureFilter, _force);','\t\tuTextureFilterMode.set(textureFilter, _force);\n\t\tuMikeFilter.set(mikeFilter::mode, _force);')
edit(f,'\tiUniform uTextureFilterMode;','\tiUniform uTextureFilterMode;\n\tiUniform uMikeFilter;')
edit(g/"glsl_ShaderStorage.h","m_formatVersion = 0x3CU","m_formatVersion = 0x3DU")

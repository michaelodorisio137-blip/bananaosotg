#!/usr/bin/env python3
"""Compile the actual expanded DS raster shaders to SPIR-V; generate a Vulkan
version of the existing guest polygon adapter, without modifying the GLES binary."""
import sys, re, struct, subprocess
from pathlib import Path
tools=Path(__file__).resolve().parents[1]
out=Path(sys.argv[1]); source=Path(sys.argv[2]); out.mkdir(parents=True,exist_ok=True)
ids=[0,1,3,4,*range(5,21),*range(25,33)]
arrays=[]
for scale in (1,2):
    w,h=320*scale,240*scale
    for i in ids:
        name=('native-' if i>=25 else '')+f'{w}x{h}-{i}.comp'
        s=(source/name).read_text()
        s=s.replace('layout (std140, binding = 0) uniform MetaUniform','layout (std140, binding = 8) uniform MetaUniform')
        # The live adapter rejects bitmap clear, and decoded texture atlas
        # replaces the three sampler paths. No dummy image descriptors needed.
        s=re.sub(r'layout\s*\(binding\s*=\s*\d+\)\s*uniform\s+(?:u?sampler2D(?:Array)?)\s+\w+\s*;', '',s)
        s=s.replace('texture(ClearBitmapColor, pos).r','0u').replace('texture(ClearBitmapDepth, pos).r','0u')
        s=re.sub(r'layout\s*\(location\s*=\s*\d+\)\s*uniform\s+\w+\s+\w+\s*;', '',s)
        # Fixed 16-byte ABI; CurVariant and AzFilter mirror existing GLES uniforms.
        pos=s.index('\n')
        s=s[:pos+1]+'''precision highp int;
layout(push_constant) uniform AzPush { uint CurVariant; uint AzFilter; uint pad0; uint pad1; };
'''+s[pos+1:]
        # Unused texture capture code is excluded by NoTexture or replaced by atlas.
        p=out/f'{scale}-{i}.comp';p.write_text(s)
        binary=p.with_suffix('.spv')
        subprocess.run(['glslangValidator','-V','--target-env','vulkan1.1','-S','comp',str(p),'-o',str(binary)],check=True)
        subprocess.run(['spirv-val','--target-env','vulkan1.1',str(binary)],check=True)
        raw=binary.read_bytes(); words=struct.unpack('<'+'I'*(len(raw)//4),raw)
        arrays.append(f'inline constexpr uint32_t s{scale}_{i}[]={{'+','.join(hex(x) for x in words)+'};')
header='#pragma once\n#include <cstdint>\n#include <cstddef>\nnamespace azds_spv {\n'+'\n'.join(arrays)+'\n'
header+='struct Shader {const uint32_t* p;size_t n;};\ninline Shader get(int w,unsigned i){switch((w==640?100:0)+i){\n'
for scale in (1,2):
    for i in ids: header+=f'case {(scale-1)*100+i}:return {{s{scale}_{i},sizeof(s{scale}_{i})}};\n'
header+='default:return {nullptr,0};}}}\n'
(out/'azeez-ds-vulkan-spv.h').write_text(header)
s=(tools/'azeez-ds-gpu-live.h').read_text()
s=s.replace('#include "azeez-ds-gles-shaders.h"','#include "compute.h"\n#include "azeez-ds-vulkan-spv.h"')
start=s.index('    // A surfaceless context');end=s.index('    struct Prepared {',start)
s=s[:start]+'''    azvk::Compute vk;
    bool initialized=false,dead=false;
    I W=0,H=0;
    bool pending=false;
    const char* reason="none";
    double submitMs=0,readMs=0;
    unsigned textured=0;
    bool reject(const char* why){reason=why;return false;}
    enum Buf { POLY,XS,YS,INDICES,COL,DEP,ATTR,RESULT,BIN,WORK,OUTPUT,META,ATLAS,BUFS };
    bool fail(const char* why) {std::fprintf(stderr,"[az-ds-vulkan] disabled: %s\\n",why);dead=true;return reject(why);}
    bool load(){
        if(dead)return false;
        if(!initialized){
#ifdef AZ_MALI_HOST_TEST
            vk.init(true);
#else
            vk.init(false);
#endif
            initialized=true;
        }
        vk.begin();return true;
    }
    void upload(Buf b,size_t bytes,const void* data=nullptr){vk.upload(b,bytes,data);}
    void bind(Buf b,U index){vk.bind(b,b==META?8:index);}
    bool dispatch(unsigned i,U x,U y=1,U z=1,int variant=-1,unsigned filter=0){
        const auto shader=azds_spv::get(W,i);
        if(!shader.p)return fail("shader absent");
        vk.dispatch(i,shader.p,shader.n,x,y,z,{U(variant<0?0:variant),filter,0,0});
        return true;
    }
'''+s[end:]
start=s.index('    ~Renderer(){');end=s.index('    const char* fallbackReason()',start)
s=s[:start]+'    ~Renderer()=default;\n'+s[end:]
s=s.replace('if(!load()||!current())return fail("make current");\n        Release release{*this};\n        if(!initGL())return false;\n        if(textured&&storageBlocks<8)return reject("insufficient texture SSBO bindings");','if(!load())return fail("Vulkan init");')
s=s.replace('        if(glGetError())return fail("buffer allocation");\n','')
s=s.replace('        glMemoryBarrier(0x200);\n        glFlush();\n        if(glGetError())return fail("GPU submit");','        vk.submit();')
start=s.index('        if(!current())return fail("readback context");');end=s.index('        readMs=',start)
s=s[:start]+'''        const size_t pixels=size_t(W)*H;
        const void* mapped=vk.finish(OUTPUT,pixels*sizeof(U));
        result.resize(pixels);std::memcpy(result.data(),mapped,pixels*sizeof(U));
'''+s[end:]
# Protect existing CPU fallback from a permanently incomplete command stream.
s=s.replace('        if(pending)return fail("unconsumed GPU frame");','        try {\n        if(pending)return fail("unconsumed GPU frame");')
s=s.replace('        return true;\n    }\n    // Consume the same frame','        return true;\n        } catch(const std::exception& e){std::fprintf(stderr,"[az-ds-vulkan] %s\\n",e.what());return fail("Vulkan submission");}\n    }\n    // Consume the same frame')
s=s.replace('        if(!pending)return false;','        try {\n        if(!pending)return false;')
s=s.replace('        return true;\n    }\n    bool render(','        return true;\n        } catch(const std::exception& e){std::fprintf(stderr,"[az-ds-vulkan] %s\\n",e.what());return fail("Vulkan readback");}\n    }\n    bool render(')
assert 'glDispatchCompute' not in s and 'vk.submit()' in s and 'vk.finish(' in s
(out/'azeez-ds-gpu-live.h').write_text(s)
(out/'compute.h').write_bytes(Path(__file__).with_name('compute.h').read_bytes())

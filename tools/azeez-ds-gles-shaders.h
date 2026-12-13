// GLES 3.1 candidate for the pinned melonDS compute shader set.
// The upstream shader implementation remains GPL-3.0-or-later.
// This translates shader source only; it does not select a gameplay renderer.
#pragma once
#include <string>
#include <vector>
#include <initializer_list>
#include <stdexcept>
#include "GPU3D_Compute_shaders.h"
namespace azgles {
using namespace melonDS::ComputeRendererShaders;
struct Variant {
    const std::string* body;
    std::initializer_list<const char*> defines;
};
inline const Variant variants[]={
    {&InterpSpans, {"InterpSpans", "ZBuffer"}},
    {&InterpSpans, {"InterpSpans", "WBuffer"}},
    {&BinCombined, {"BinCombined"}},
    {&DepthBlend, {"DepthBlend", "ZBuffer"}},
    {&DepthBlend, {"DepthBlend", "WBuffer"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "NoTexture"}},
    {&Rasterise, {"Rasterise", "WBuffer", "NoTexture"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "NoTexture", "Toon"}},
    {&Rasterise, {"Rasterise", "WBuffer", "NoTexture", "Toon"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "NoTexture", "Highlight"}},
    {&Rasterise, {"Rasterise", "WBuffer", "NoTexture", "Highlight"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "UseTexture", "Decal"}},
    {&Rasterise, {"Rasterise", "WBuffer", "UseTexture", "Decal"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "UseTexture", "Modulate"}},
    {&Rasterise, {"Rasterise", "WBuffer", "UseTexture", "Modulate"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "UseTexture", "Toon"}},
    {&Rasterise, {"Rasterise", "WBuffer", "UseTexture", "Toon"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "UseTexture", "Highlight"}},
    {&Rasterise, {"Rasterise", "WBuffer", "UseTexture", "Highlight"}},
    {&Rasterise, {"Rasterise", "ZBuffer", "ShadowMask"}},
    {&Rasterise, {"Rasterise", "WBuffer", "ShadowMask"}},
    {&ClearCoarseBinMask, {"ClearCoarseBinMask"}},
    {&ClearIndirectWorkCount, {"ClearIndirectWorkCount"}},
    {&CalcOffsets, {"CalculateWorkOffsets"}},
    {&SortWork, {"SortWork"}},
    {&FinalPass, {"FinalPass"}},
    {&FinalPass, {"FinalPass", "EdgeMarking"}},
    {&FinalPass, {"FinalPass", "Fog"}},
    {&FinalPass, {"FinalPass", "EdgeMarking", "Fog"}},
    {&FinalPass, {"FinalPass", "AntiAliasing"}},
    {&FinalPass, {"FinalPass", "AntiAliasing", "EdgeMarking"}},
    {&FinalPass, {"FinalPass", "AntiAliasing", "Fog"}},
    {&FinalPass, {"FinalPass", "AntiAliasing", "EdgeMarking", "Fog"}},
};
static_assert(sizeof(variants)/sizeof(variants[0])==33);
inline void replace_once(std::string& s,const std::string& a,const std::string& b) {
    const auto pos=s.find(a);
    if(pos==std::string::npos||s.find(a,pos+a.size())!=std::string::npos)
        throw std::runtime_error("melonDS GLES shader anchor changed: "+a);
    s.replace(pos,a.size(),b);
}
inline std::string source(unsigned index,int width,int height) {
    if(index>=33||!((width==320&&height==240)||(width==640&&height==480)))
        throw std::runtime_error("invalid expanded shader dimensions");
    std::string s="#version 310 es\nprecision highp float;\nprecision highp int;\n"
        "precision highp usampler2D;\nprecision highp usampler2DArray;\n"
        "precision highp sampler2DArray;\nprecision highp image2D;\n";
    for(const char* def:variants[index].defines) s+="#define "+std::string(def)+"\n";
    s+="#define ScreenWidth "+std::to_string(width)+"\n#define ScreenHeight "+std::to_string(height)
       +"\n#define MaxWorkTiles "+std::to_string((width/8)*(height/8)*16)
       +"\n#define TileSize 8\nconst int CoarseTileCountY = 4;\n#define CoarseTileArea 32\n#define ClearCoarseBinMaskLocalSize 64\n";
    s+=Common;
    s+=*variants[index].body;
    // GLES 3.1 lacks desktop imageBuffer. Use two packed uints per
    // upstream 8-byte SetupIndices record, preserving the four u16 fields.
    if(index<2) {
        replace_once(s,"layout (binding = 0, rgba16ui) uniform readonly uimageBuffer SetupIndices;",
           "layout(std430,binding=3) readonly buffer AzSetupIndices { uvec2 SetupIndicesPacked[]; };");
        replace_once(s,"uvec4 setup = imageLoad(SetupIndices, int(gl_GlobalInvocationID.x));",
           "uvec2 packedIndices=SetupIndicesPacked[gl_GlobalInvocationID.x];\n"
           "    uvec4 setup=uvec4(packedIndices.x & 65535u, packedIndices.x >> 16u, packedIndices.y & 65535u, packedIndices.y >> 16u);");
    }
    return s;
}
}

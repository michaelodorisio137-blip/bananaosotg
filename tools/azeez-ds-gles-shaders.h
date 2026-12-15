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
    // GLSL ES does not have the desktop language's implicit int/uint conversion.
    // Keep integer arithmetic and explicitly preserve unsigned wraparound.
    const auto begin=s.find("const uint startTable[256] = uint[256](");
    if(begin!=std::string::npos) {
        const auto end=s.find(");",begin);
        const auto first=s.find("uint[256](",begin)+10;
        std::string table;
        unsigned count=0;
        for(size_t i=first;i<end;) {
            if(s[i]>='0'&&s[i]<='9') {
                while(i<end&&s[i]>='0'&&s[i]<='9')table+=s[i++];
                table+='u'; ++count;
            } else table+=s[i++];
        }
        if(count!=256)throw std::runtime_error("reciprocal table count");
        s.replace(first,end-first,table);
    }
    auto fix=[&](const std::string& a,const std::string& b) {
        for(size_t p=0;(p=s.find(a,p))!=std::string::npos;p+=b.size())s.replace(p,a.size(),b);
    };
    fix("uint k = 31 - findMSB(y);","uint k = uint(31 - findMSB(y));");
    fix("uint shift = 31 - findMSB(den);","uint shift = uint(31 - findMSB(den));");
    fix("startTable[ty - 256] + 256","startTable[ty - 256u] + 256u");
    fix("(32 - k - 1)","(32u - k - 1u)");
    fix("uint my = 0 - y;","uint my = 0u - y;");
    fix("q = q + 1;","q = q + 1u;");
    fix("? 2 : 1;","? 2u : 1u;");
    fix("uaddCarry(mulLo, 3<<24,","uaddCarry(mulLo, 3u<<24,");
    fix("return z0;","return uint(z0);");
    fix("disp > 0x3FF)","disp > 0x3FFu)");
    fix("umulExtended(disp * factor, abs(irecip) >> 8,","umulExtended(disp * factor, uint(abs(irecip) >> 8),");
    fix("uint(z0) + (((z1-z0) * ifactor) >> YFactorShift)","uint(z0) + uint(((z1-z0) * ifactor) >> YFactorShift)");
    fix("uint(z1) + (((z0-z1) * ((1<<YFactorShift)-ifactor)) >> YFactorShift)","uint(z1) + uint(((z0-z1) * ((1<<YFactorShift)-ifactor)) >> YFactorShift)");
    fix("umulExtended(z1-z0, ifactor,","umulExtended(uint(z1-z0), uint(ifactor),");
    fix("umulExtended(z0-z1, (1<<YFactorShift)-ifactor,","umulExtended(uint(z0-z1), uint((1<<YFactorShift)-ifactor),");
    fix("* span.W1d;","* uint(span.W1d);");
    fix("polyalpha < 31 ||","polyalpha < 31u ||");
    fix("const uint WorkDescsUnsortedStart = 0;","const uint WorkDescsUnsortedStart = 0u;");
    fix("WorkDescsUnsortedStart+MaxWorkTiles","WorkDescsUnsortedStart+uint(MaxWorkTiles)");
    fix("const uint ResultColorStart = 0;","const int ResultColorStart = 0;");
    fix("const uint ResultDepthStart","const int ResultDepthStart");
    fix("const uint ResultAttrStart","const int ResultAttrStart");
    fix("BinningCoarseMaskStart + gl_GlobalInvocationID.x*CoarseBinStride+","BinningCoarseMaskStart + int(gl_GlobalInvocationID.x)*CoarseBinStride+");
    fix("] = 0;","] = 0u;");
    fix("gl_GlobalInvocationID.x == 0)","gl_GlobalInvocationID.x == 0u)");
    fix("(VariantWorkCount[0].w + 31) / 32","(VariantWorkCount[0].w + 31u) / 32u");
    fix("polygonIdx < NumPolygons","uint(polygonIdx) < NumPolygons");
    fix("bitfieldInsert(fineTileTopLeft.x, fineTileTopLeft.y, 16, 16)","uint(bitfieldInsert(fineTileTopLeft.x, fineTileTopLeft.y, 16, 16))");
    fix("VariantWorkCount[variantIdx].z, 1)","VariantWorkCount[variantIdx].z, 1u)");
    fix("WorkDescsUnsortedStart + workOffset + idx","WorkDescsUnsortedStart + workOffset + uint(idx)");
    fix("uvec2(tilePositionCombined, bitfieldInsert(polygonIdx, inVariantOffset, 11, 21))","uvec2(tilePositionCombined, uint(bitfieldInsert(polygonIdx, inVariantOffset, 11, 21)))");
    fix("WorkDescsSortedStart + sortedIndex","WorkDescsSortedStart + uint(sortedIndex)");
    fix("z = xspan.Z0;","z = uint(xspan.Z0);");
    fix("a = int(polyalpha);","a = polyalpha;");
    fix("r = vr;","r = uint(vr);");fix("g = vg;","g = uint(vg);");fix("b = vb;","b = uint(vb);");
    for(const auto c: {"r","g","b"}) {
        const std::string channel=c, vertex="v"+channel;
        fix(channel+" = int(texcolor."+channel+");",channel+" = texcolor."+channel+";");
        fix(channel+" = int((texcolor."+channel+" * texcolor.a) + ("+vertex+" * (31-texcolor.a))) >> 5;",channel+" = ((texcolor."+channel+" * texcolor.a) + (uint("+vertex+") * (31u-texcolor.a))) >> 5;");
        fix(channel+" = int((texcolor."+channel+"+1) * ("+vertex+"+1) - 1) >> 6;",channel+" = ((texcolor."+channel+"+1u) * uint("+vertex+"+1) - 1u) >> 6;");
        const std::string bit=channel=="r"?"0":channel=="g"?"8":"16";
        fix(channel+" = min("+channel+" + int(bitfieldExtract(tooncolor, "+bit+", 8)), 63);",channel+" = min("+channel+" + bitfieldExtract(tooncolor, "+bit+", 8), 63u);");
    }
    fix("a = int((texcolor.a+1) * (polyalpha+1) - 1) >> 5;","a = ((texcolor.a+1u) * (polyalpha+1u) - 1u) >> 5;");
    fix("texcolor.a == 31)","texcolor.a == 31u)");
    fix("texcolor.a > 0)","texcolor.a > 0u)");
    fix("polyalpha == 0)","polyalpha == 0u)");
    fix("a = 31;","a = 31u;");
    fix("a > AlphaRef","int(a) > AlphaRef");
    fix("color = 0xFFFFFFFF;","color = 0xFFFFFFFFu;");
    fix("uint coarseBit = findLSB(coarseMask);","uint coarseBit = uint(findLSB(coarseMask));");
    fix("uint fineIdx = findLSB(fineMask);","uint fineIdx = uint(findLSB(fineMask));");
    fix("uint tileOffset = linearTile * BinStride + coarseBit + coarseOffset;","uint tileOffset = uint(linearTile * BinStride) + coarseBit + coarseOffset;");
    fix("BinningMaskStart + tileOffset","uint(BinningMaskStart) + tileOffset");
    fix("BinningWorkOffsetsStart + tileOffset","uint(BinningWorkOffsetsStart) + tileOffset");
    fix("uint pixelindex = tileInnerOffset + workIdx * TileSize * TileSize;","uint pixelindex = uint(tileInnerOffset) + workIdx * uint(TileSize * TileSize);");
    fix("(coarseBit + coarseOffset) * 32;","(coarseBit + coarseOffset) * 32u;");
    fix("uint alpha = (srcA >> 24) + 1;","uint alpha = (srcA >> 24) + 1u;");
    fix("32-alpha","32u-alpha");fix("128-density","128u-density");fix("32-coverage","32u-coverage");
    fix("gl_WorkGroupID.y * TilesPerLine","gl_WorkGroupID.y * uint(TilesPerLine)");
    fix("ProcessCoarseMask(linearTile, coarseMaskLo, 0,","ProcessCoarseMask(linearTile, coarseMaskLo, 0u,");
    fix("ProcessCoarseMask(linearTile, coarseMaskHi, BinStride/2,","ProcessCoarseMask(linearTile, coarseMaskHi, uint(BinStride/2),");
    fix("srcX > 0U","srcX > 0");
    fix("gl_GlobalInvocationID.y < ScreenHeight-1","gl_GlobalInvocationID.y < uint(ScreenHeight-1)");
    fix("densityid >= 32)","densityid >= 32u)");
    fix("densityid = 32;","densityid = 32u;");
    fix("densityfrac = 0;","densityfrac = 0u;");
    fix("uint densityid = 0, densityfrac = 0;","uint densityid = 0u, densityfrac = 0u;");
    fix("densityid+1]","densityid+1u]");
    fix("uint color = 0;","uint color = 0u;");
    fix("uint attr = 0;","uint attr = 0u;");
    fix("uint stencil = 0;","uint stencil = 0u;");
    fix("stencil = 0;","stencil = 0u;");
    fix("32U-YFactorShift","32u-uint(YFactorShift)");
    fix("uint densityid = 0, densityfrac = 0u;","uint densityid = 0u, densityfrac = 0u;");
    fix("(attr & (1U<<15)) == 0)","(attr & (1U<<15)) == 0u)");
    fix("dstA != 0)","dstA != 0u)");
    fix("dstDepth - tileDepth + 0xFFU <= 0x1FE","dstDepth - tileDepth + 0xFFU <= 0x1FEu");
    fix("depth.y - tileDepth + 0xFFU <= 0x1FE","depth.y - tileDepth + 0xFFU <= 0x1FEu");
    fix("depth.x - tileDepth + 0xFFU <= 0x1FE","depth.x - tileDepth + 0xFFU <= 0x1FEu");
    fix("tileDepth + 0x200 <= 0x400","tileDepth + 0x200u <= 0x400u");
    fix("(polygonAttr & (1U<<11)) != 0;","(polygonAttr & (1U<<11)) != 0u;");
    fix("(DispCnt & (1<<14)) != 0U","(DispCnt & (1u<<14)) != 0U");
    fix("1.0 / ScreenWidth","1.0 / float(ScreenWidth)");
    fix("if ((attr.x & 0xFU) != 0 &&","if ((attr.x & 0xFU) != 0u &&");
    fix("(attr.x & 0x3U) != 0)","(attr.x & 0x3U) != 0u)");
    fix("coverage != 0)","coverage != 0u)");
    fix("botA > 0)","botA > 0u)");
    fix("if ((polyalpha == 0)","if ((polyalpha == 0u)");
    // Keep native DS arithmetic signed where upstream uses signed coordinates.
    fix("if (den == 0)","if (den == 0u)");
    fix("(DispCnt & (1U<<6)) != 0","(DispCnt & (1U<<6)) != 0u");
    // Padded coarse groups in 240/480 tall rasters must never index beyond the fine tile grid.
    fix("int linearTile = fineTile.x + fineTile.y * TilesPerLine + coarseTile.x * CoarseTileCountX + coarseTile.y * TilesPerLine * CoarseTileCountY;","ivec2 azTile=fineTile+coarseTile*ivec2(CoarseTileCountX,CoarseTileCountY);\n    if(azTile.x>=TilesPerLine || azTile.y>=TileLines)return;\n    int linearTile=azTile.x+azTile.y*TilesPerLine;");
    // Texture atlas holds Gengis's decoded native RGB6/A5 texels.
    // The descriptor uses TextureLayer as an exact integer word offset.
    if(index>=11 && index<=18) {
        replace_once(s,"layout (binding = 0) uniform usampler2DArray CurrentTexture;",R"AZ(
layout(std430,binding=5) readonly buffer AzTextureAtlas { uint AzTexels[]; };
layout(location=4) uniform uint AzFilter;
int azWrap(int x,int size,uint mode) {
    if((mode&1u)==0u)return clamp(x,0,size-1);
    if((mode&2u)!=0u && (x&size)!=0)x=~x;
    return x&(size-1);
}
uvec4 azSample(uint base,int x,int y) {
    int w=int(AzTexels[base]),h=int(AzTexels[base+1u]);
    uint p=AzTexels[base+2u];
    int sx=azWrap(x,w,((p>>16u)&1u)|((p>>17u)&2u));
    int sy=azWrap(y,h,((p>>17u)&1u)|((p>>18u)&2u));
    uint c=AzTexels[base+3u+uint(sx+sy*w)];
    return uvec4(c&63u,(c>>8u)&63u,(c>>16u)&63u,(c>>24u)&31u);
}
uvec4 azFiltered(uint base,int u,int v) {
    uvec4 nearest=azSample(base,u>>4,v>>4);
    if(AzFilter==0u||nearest.a==0u)return nearest;
    int x=(u-8)>>4,y=(v-8)>>4;
    uint fx=uint((u-8)&15),fy=uint((v-8)&15);
    uvec4 c0=azSample(base,x,y),c1=azSample(base,x+1,y);
    uvec4 c2=azSample(base,x,y+1),c3=azSample(base,x+1,y+1);
    uvec4 weights;
    uint den;
    if(AzFilter==3u) {
        den=16u;
        if(fx+fy<=16u)weights=uvec4(16u-fx-fy,fx,fy,0u);
        else weights=uvec4(0u,16u-fy,16u-fx,fx+fy-16u);
    } else {
        den=256u;
        weights=uvec4((16u-fx)*(16u-fy),fx*(16u-fy),(16u-fx)*fy,fx*fy);
    }
    if((weights.x!=0u&&c0.a!=nearest.a)||(weights.y!=0u&&c1.a!=nearest.a)||
       (weights.z!=0u&&c2.a!=nearest.a)||(weights.w!=0u&&c3.a!=nearest.a))return nearest;
    return uvec4((c0.rgb*weights.x+c1.rgb*weights.y+c2.rgb*weights.z+c3.rgb*weights.w+uvec3(den/2u))/den,nearest.a);
}
)AZ");
        const auto start=s.find("            vec2 uvf =");
        const auto end=s.find("#ifdef Decal",start);
        if(start==std::string::npos||end==std::string::npos)throw std::runtime_error("texture sampling anchor");
        s.replace(start,end-start,"            uvec4 texcolor=azFiltered(uint(polygon.TextureLayer),u,v);\n\n");
    }
    return s;
}

inline std::string native_source(unsigned index,int width,int height) {
    if(index<25||index>=33)throw std::runtime_error("native resolve variant");
    auto s=source(index,width,height);
    replace_once(s,"layout (binding = 0, rgba8) writeonly uniform image2D FinalFB;",
                 "layout(std430,binding=0) writeonly buffer AzNativeOutput { uint NativePixels[]; };");
    const std::string dest=width==640
        ? "int outIndex=int(gl_GlobalInvocationID.y)*ScreenWidth+srcX/2+(srcX&1)*(ScreenWidth/2);"
        : "int outIndex=resultOffset;";
    replace_once(s,"imageStore(FinalFB, ivec2(gl_GlobalInvocationID.xy), result);",
                 dest+"\n    NativePixels[outIndex]=color.x & 0x1f3f3f3fu;");
    return s;
}
inline std::string polygon_aa_source(int width,int height) {
    return "#version 310 es\n#define W "+std::to_string(width)+"\n#define H "+std::to_string(height)+R"(
precision highp int;
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer NativeIn { uint InputPixels[]; };
layout(std430,binding=1) writeonly buffer NativeAA { uint OutputPixels[]; };
layout(std430,binding=5) readonly buffer DSResult { uint ResultWords[]; };
int nativeIndex(int x,int y) {
#if W == 640
    return y*W+x/2+(x&1)*(W/2);
#else
    return y*W+x;
#endif
}
bool farther(int i,int j) {
    return ((ResultWords[W*H*4+i]^ResultWords[W*H*4+j])&0x3f000000u)!=0u
        && ResultWords[W*H*2+j]>ResultWords[W*H*2+i];
}
void main() {
    int x=int(gl_GlobalInvocationID.x), y=int(gl_GlobalInvocationID.y);
    int i=y*W+x, at=nativeIndex(x,y);
    uint c=InputPixels[at];
    int delta=0;
    if (x>0 && x<W-1 && (c>>24u)==31u) {
        if(farther(i,i-1)) delta=-1;
        else if(farther(i,i+1)) delta=1;
    }
    if(delta!=0) {
        uint n=InputPixels[nativeIndex(x+delta,y)], alpha=n>>24u;
        if(alpha==0u) c=(c&0x00ffffffu)|0x17000000u;
        if(alpha==31u) {
            uvec3 rgb=uvec3(c,c>>8u,c>>16u)&63u;
            uvec3 farRgb=uvec3(n,n>>8u,n>>16u)&63u;
            uvec3 mixRgb=(3u*rgb+farRgb+2u)>>2u;
            c=(c&0xff000000u)|mixRgb.r|(mixRgb.g<<8u)|(mixRgb.b<<16u);
        }
    }
    OutputPixels[at]=c;
}
)";
}
}

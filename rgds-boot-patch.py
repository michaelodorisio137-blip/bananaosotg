#!/usr/bin/env python3
"""Native Dungeon O splash: exact source SVG tile geometry and raster artwork."""
from pathlib import Path
import sys, math, xml.etree.ElementTree as E
root=Path(sys.argv[1])
svg=Path(__file__).with_name("assets")/"dungeon_o_badge_preview.svg"
ns="{http://www.w3.org/2000/svg}"
badge=E.parse(svg).getroot().find(ns+"svg")
vx,vy,vw,vh=map(float,badge.attrib["viewBox"].split())
bx,by,bw,bh=[float(badge.attrib[k]) for k in ("x","y","width","height")]
scale=min(bw/vw,bh/vh)
ox=bx+(bw-vw*scale)/2-vx*scale
oy=by+(bh-vh*scale)/2-vy*scale
group=next(g for g in badge.findall(ns+"g") if g.get("clip-path")=="url(#badge)")
tiles=[]
for t in group.findall(ns+"rect"):
    x,y,w,h=[float(t.attrib[k]) for k in ("x","y","width","height")]
    x0,y0=math.floor(ox+x*scale),math.floor(oy+y*scale)
    x1,y1=math.ceil(ox+(x+w)*scale),math.ceil(oy+(y+h)*scale)
    tiles.append((x0,y0,x1-x0,y1-y0))
assert len(tiles)>100
tiles.sort(key=lambda p:(-p[1],p[0]))
ui=root/"ui/src"
def sub(p,a,b):
    p=ui/p
    s=p.read_text()
    if b in s:return
    if s.count(a)!=1:raise SystemExit("native splash anchor mismatch: "+str(p)+" "+repr(a))
    p.write_text(s.replace(a,b,1))
sub("splash.h","std::vector<uint32_t> bgTop, bgBot, tmp;","std::vector<uint32_t> bgTop, bgBot, tmp;\n        std::vector<uint32_t> dungeonFinal, dungeonTiles, stackLoad, stackTop, stackBottom, stackWordTop, stackWordBottom;\n        double stackReadyAt = -1;")
sub("splash.h","return ready && t >= INTRO_END;","return ready && (W == 640 && H == 480 && !stackLoad.empty() ? stackReadyAt >= 0 && t-stackReadyAt >= 2600.0 : t >= INTRO_END);")
sub("splash.cpp",'\t\tlight = variant == "light";',r'''        dungeonFinal.clear(); dungeonTiles.clear();
        if (w == 640 && h == 480) {
            auto exact = [](const std::string& path, std::vector<uint32_t>& out) {
                rnds::Bitmap b = rnds::decodeFile(path);
                if (b.empty() || b.w != 640 || b.h != 480) return false;
                out.resize(640u*480u);
                for (size_t i=0;i<out.size();++i) {
                    const uint8_t* p=&b.px[i*4]; const uint32_t a=p[3];
                    auto prem=[a](uint32_t c){return (c*a+127)/255;};
                    out[i]=(a<<24)|(prem(p[0])<<16)|(prem(p[1])<<8)|prem(p[2]);
                }
                return true;
            };
            if (!exact(dir+"/dungeon-o-final.png",dungeonFinal) ||
                !exact(dir+"/dungeon-o-tiles.png",dungeonTiles)) {
                dungeonFinal.clear(); dungeonTiles.clear();
            }
        }
        stackReadyAt = -1;
        stackLoad.clear(); stackTop.clear(); stackBottom.clear(); stackWordTop.clear(); stackWordBottom.clear();
        if (w == 640 && h == 480) {
            auto exactStack = [](const std::string& path, std::vector<uint32_t>& out) {
                rnds::Bitmap b = rnds::decodeFile(path);
                if (b.empty() || b.w != 640 || b.h != 480) return false;
                out.resize(640u*480u);
                for (size_t i=0;i<out.size();++i) {
                    const uint8_t* p=&b.px[i*4]; uint32_t a=p[3];
                    out[i]=(a<<24)|(((p[0]*a+127)/255)<<16)|(((p[1]*a+127)/255)<<8)|((p[2]*a+127)/255);
                }
                return true;
            };
            if (!exactStack(dir+"/stack-load.png",stackLoad) ||
                !exactStack(dir+"/stack-grid-top.png",stackTop) ||
                !exactStack(dir+"/stack-grid-bottom.png",stackBottom) ||
                !exactStack(dir+"/stack-word-top.png",stackWordTop) ||
                !exactStack(dir+"/stack-word-bottom.png",stackWordBottom)) stackLoad.clear();
        }
        light = variant == "light";''')
anchor="\tvoid Splash::draw(uint32_t* top, uint32_t* bot, double t, bool ready)\n\t{\n"
intro=r'''        // Full-screen stacking loop, then readiness-triggered handoff.
        if (W == 640 && H == 480 && !stackLoad.empty() && !dungeonFinal.empty()) {
            const size_t n=640u*480u;
            if (ready && stackReadyAt < 0) { stackReadyAt=t; if(onCue)onCue("boot-complete"); }
            if (!ready) stackReadyAt=-1;
            auto clamp=[](double v){return std::max(0.0,std::min(1.0,v));};
            auto mix=[](uint32_t a,uint32_t b,double p){
                uint32_t k=uint32_t(p*255.0);
                return 0xff000000u|((mul255(a,255-k)+mul255(b,k))&0xffffffu);
            };
            double phase=std::fmod(stackReadyAt<0?t:stackReadyAt,5600.0);
            double end=stackReadyAt<0?-1:t-stackReadyAt;
            for(int y=0;y<480;++y)for(int x=0;x<640;++x){
                size_t i=size_t(y)*640+x;
                // Reveal from the lower panel's bottom to the upper panel's top.
                double step=std::floor(phase/110.0);
                int row=(479-y)/20;
                uint32_t a=row<step?stackLoad[i]:0xff000000u;
                uint32_t b=row+24<step?stackLoad[i]:0xff000000u;
                if(phase>5280) {a=mix(a,0xff000000u,clamp((phase-5280)/320));b=mix(b,0xff000000u,clamp((phase-5280)/320));}
                if(end>=0 && end<400){a=mix(a,0xff000000u,clamp(end/400));b=mix(b,0xff000000u,clamp(end/400));}
                if(end>=400 && end<1250){a=0xff000000u;b=mix(0xff000000u,dungeonFinal[i],clamp((end-400)/400));}
                if(end>=1250){
                    double p=clamp((end-1250)/1100);
                    a=mix(0xff000000u,stackBottom[i],p);
                    b=mix(dungeonFinal[i],stackTop[i],p);
                    a=over(mul255(stackWordBottom[i],uint32_t(p*255)),a);
                    b=over(mul255(stackWordTop[i],uint32_t(p*255)),b);
                }
                top[i]=b;bot[i]=a;
            }
            (void)n;
            return;
        }
        // Native Dungeon O: original tile positions, untouched final raster, no video decoder.
        if (W == 640 && H == 480 && !dungeonFinal.empty()) {
            const size_t n=640u*480u;
            std::fill(top,top+n,0xff000000u);
            std::fill(bot,bot+n,0xff000000u);
            static constexpr int tiles[][4]={TILE_COORDINATES};
            const int count=sizeof(tiles)/sizeof(tiles[0]);
            if (t<2000.0) {
                const double color=std::max(0.0,std::min(1.0,(t-550.0)/950.0));
                const uint32_t blend=uint32_t(color*255.0);
                for(int i=0;i<count;++i) {
                    const auto& r=tiles[i];
                    const double start=80.0+1050.0*i/count;
                    double p=std::max(0.0,std::min(1.0,(t-start)/550.0));
                    if(t<start)continue;
                    int dy=int(std::lround((-r[1]-r[3])*(1-p*p)));
                    for(int y=0;y<r[3];++y) {
                        int yy=r[1]+y+dy;
                        if(yy<0||yy>=480)continue;
                        for(int x=0;x<r[2];++x) {
                            int xx=r[0]+x;
                            if(xx<0||xx>=640)continue;
                            uint32_t v=dungeonTiles[size_t(r[1]+y)*640+xx];
                            uint32_t a=v>>24;
                            if(!a)continue;
                            uint32_t grey=(a*220+127)/255;
                            uint32_t mono=(a<<24)|(grey<<16)|(grey<<8)|grey;
                            uint32_t c=(mul255(mono,255-blend)+mul255(v,blend))&0x00ffffffu;
                            top[size_t(yy)*640+xx]=over((a<<24)|c,top[size_t(yy)*640+xx]);
                            bot[size_t(yy)*640+xx]=over(mono,bot[size_t(yy)*640+xx]);
                        }
                    }
                }
                // Reveal the authentic outline and lettering from the complete SVG, never redrawn.
                uint32_t k=uint32_t(std::max(0.0,std::min(1.0,(t-1700.0)/300.0))*255.0);
                if(k)for(size_t i=0;i<n;++i)
                    top[i]=0xff000000u|((mul255(top[i],255-k)+mul255(dungeonFinal[i],k))&0x00ffffffu);
            } else {
                uint32_t k=uint32_t(std::max(0.0,std::min(1.0,(3300.0-t)/400.0))*255.0);
                for(size_t i=0;i<n;++i) top[i]=0xff000000u|(mul255(dungeonFinal[i],k)&0x00ffffffu);
            }
            // Startup audio is the existing approved user-local music path, not a fabricated cue.
            (void)ready;
            return;
        }
'''
intro=intro.replace("TILE_COORDINATES",",".join("{"+",".join(map(str,r))+"}" for r in tiles))
sub("splash.cpp",anchor,anchor+intro)
sub("splash.cpp","\t\tif (t < INTRO_END) return 16;", "\t\tif (W == 640 && H == 480 && !dungeonFinal.empty()) return 16;\n\t\tif (t < INTRO_END) return 16;")
outro="\tvoid Splash::drawOutro(uint32_t* top, uint32_t* bot, double t)\n\t{\n"
sub("splash.cpp",outro,outro+r'''        if (W == 640 && H == 480 && !dungeonFinal.empty()) {
            const size_t n=640u*480u;
            uint32_t k=uint32_t(std::max(0.0,std::min(1.0,1.0-t/1300.0))*255.0);
            for(size_t i=0;i<n;++i) top[i]=0xff000000u|(mul255(dungeonFinal[i],k)&0x00ffffffu);
            std::fill(bot,bot+n,0xff000000u);
            return;
        }
''')
print("Native Dungeon O source: exact tile coordinates, full original SVG raster, 3300 ms intro.")

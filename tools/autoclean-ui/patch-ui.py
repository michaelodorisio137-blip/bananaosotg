from pathlib import Path
import sys

root=Path(sys.argv[1])/"src"
def rep(p,a,b):
    s=p.read_text()
    assert s.count(a)==1, (p,a,s.count(a))
    p.write_text(s.replace(a,b,1))
h=root/"classic-layer-session.h"
rep(h,'unsigned count_=0,caps_=0;', 'unsigned count_=0,caps_=0,kind_=0;')
rep(h,'if(m==3||(m==2&&!(caps_&(1u<<i))))return false;', 'if(!available(i,m))return false;')
rep(h,'count_=caps_=defaults_=0;', 'count_=caps_=defaults_=kind_=0;')
rep(h,'bool extended(unsigned i)const{return i<count_&&(caps_&(1u<<i));}', '''bool extended(unsigned i)const{return i<count_&&(caps_&(1u<<i));}
    // Auto is a deliberately narrow protocol extension: NES BG only.
    // Other cores continue to interpret the reserved two-bit value as invalid.
    bool automatic(unsigned i)const{return kind_==1&&i==0&&extended(i);}
    bool available(unsigned i,unsigned m)const{
        return i<count_&&(m<2||(m==2&&extended(i))||(m==3&&automatic(i)));
    }''')
rep(h,'count_=n;caps_=c;defaults_=v;', 'kind_=k;count_=n;caps_=c;defaults_=v;')
rep(h,'if(!ready()||i>=count_||m>2||(m==2&&!extended(i))){failed_=true;return false;}', 'if(!ready()||!available(i,m)){failed_=true;return false;}')
f=root/"settings_gamepanel.cpp"
rep(f,'classicLayers.choose((unsigned)ch/3,(unsigned)ch%3);', 'classicLayers.choose((unsigned)ch/4,(unsigned)ch%4);')
rep(f,'''            for(int m=0;m<3;m++) {
                if(m==2&&!classicLayers.extended(i))continue;
                float left=190+m*142;
                if(x>=left&&x<left+132)return i*3+m;
            }''','''            const bool autoLayer=classicLayers.automatic(i);
            const float step=autoLayer?108:142, width=autoLayer?100:132;
            for(unsigned m=0;m<4;m++) {
                if(!classicLayers.available(i,m))continue;
                float left=190+m*step;
                if(x>=left&&x<left+width)return i*4+m;
            }''')
rep(f,'const char* labels[]={"Off","Native","Extended"};', 'const char* labels[]={"Off","Native","Extended","Auto Clean"};')
rep(f,'''            for(unsigned m=0;m<3;m++) {
                if(m==2&&!classicLayers.extended(i))continue;
                bool selected=classicLayers.mode(i)==m;
                float x=190+m*142;
                box(selected?"pick":"slot",selected,x,y,132,56);
                Color fg=selected?p.onPickAccent:p.ink;
                float w=text(labels[m],true,16,0,0,fg,false,0,true);
                text(labels[m],true,16,x+(132-w)/2,y+19,fg);
            }''','''            const bool autoLayer=classicLayers.automatic(i);
            const float step=autoLayer?108:142, width=autoLayer?100:132;
            for(unsigned m=0;m<4;m++) {
                if(!classicLayers.available(i,m))continue;
                bool selected=classicLayers.mode(i)==m;
                float x=190+m*step;
                box(selected?"pick":"slot",selected,x,y,width,56);
                Color fg=selected?p.onPickAccent:p.ink;
                float size=autoLayer?14:16;
                float w=text(labels[m],true,size,0,0,fg,false,0,true);
                text(labels[m],true,size,x+(width-w)/2,y+19,fg);
            }''')

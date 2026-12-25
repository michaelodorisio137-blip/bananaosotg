from pathlib import Path
import sys
p=Path(sys.argv[1])/'renderer_probe.go';s=p.read_text()
old='\tSHA256      string `json:"sha256"`\n'; assert s.count(old)==1
s=s.replace(old,old+'''\tProvenance uint8 `json:"provenance,omitempty"`
\tShapeSHA256 string `json:"shape_sha256,omitempty"`
\tCFGInstructions uint32 `json:"cfg_instructions,omitempty"`
\tCFGBranches uint32 `json:"cfg_branches,omitempty"`
\tCFGLoads uint32 `json:"cfg_loads,omitempty"`
\tCFGStores uint32 `json:"cfg_stores,omitempty"`
\tCFGMultiplies uint32 `json:"cfg_multiplies,omitempty"`
\tCFGDimCompares uint32 `json:"cfg_dim_compares,omitempty"`
''')
s=s.replace('if r.Version != 1 || pid < 2', 'if (r.Version != 1 && r.Version != 2) || pid < 2')
old='''\t\tif a.ExecutedPC != 0 && (a.ExecutedPC%4 != 0 || a.ExecutedPC < a.Destination ||
\t\t\tuint64(a.ExecutedPC) >= uint64(a.Destination)+uint64(a.Length)) {
\t\t\treturn false
\t\t}
'''
assert s.count(old)==1
s=s.replace(old,old+'''\t\tcounts := []uint32{a.CFGBranches,a.CFGLoads,a.CFGStores,a.CFGMultiplies,a.CFGDimCompares}
\t\tif r.Version==1 {
\t\t\tif a.Provenance!=0 || a.ShapeSHA256!="" || a.CFGInstructions!=0 {return false}
\t\t} else {
\t\t\tif a.Provenance!=1 && a.Provenance!=2 {return false}
\t\t\tif a.CFGInstructions>1024 {return false}
\t\t\tif a.CFGInstructions==0 {
\t\t\t\tif a.ShapeSHA256!="" && a.ShapeSHA256!="0000000000000000000000000000000000000000000000000000000000000000" {return false}
\t\t\t} else if !rendererHash.MatchString(a.ShapeSHA256) || a.ShapeSHA256=="0000000000000000000000000000000000000000000000000000000000000000" {return false}
\t\t}
\t\tfor _,n:=range counts {if n>a.CFGInstructions {return false}}
''')
p.write_text(s)
p=Path(sys.argv[1])/'renderer_probe_test.go';s=p.read_text()
old='a.Version = 2'; assert s.count(old)==1; s=s.replace(old,'a.Version = 3')
s+='''
func TestRendererProbeV2(t *testing.T) {
 now:=time.Now()
 r:=rendererReport{Version:2,CRC32:"0A8031F0",Epoch:now.Unix(),PID:123,DisplayMode:4}
 a:=rendererOverlay{Source:0x08332e98,Destination:0x03003c38,Length:512,ExecutedPC:0x03003d0c,SHA256:strings.Repeat("a",64),Provenance:2,ShapeSHA256:strings.Repeat("b",64),CFGInstructions:128,CFGBranches:4,CFGStores:15,CFGDimCompares:2}
 r.Overlays=[]rendererOverlay{a}
 if !validRendererReport(r,123,now){t.Fatal("valid v2 overlay rejected")}
 bad:=a;bad.Provenance=3;r.Overlays[0]=bad
 if validRendererReport(r,123,now){t.Fatal("bad provenance")}
 bad=a;bad.ShapeSHA256="raw instruction words";r.Overlays[0]=bad
 if validRendererReport(r,123,now){t.Fatal("raw/corrupted shape")}
 bad=a;bad.CFGStores=129;r.Overlays[0]=bad
 if validRendererReport(r,123,now){t.Fatal("invalid CFG count")}
 bad=a;bad.CFGInstructions=1025;r.Overlays[0]=bad
 if validRendererReport(r,123,now){t.Fatal("oversize CFG")}
 r.Version=1;r.Overlays[0]=a
 if validRendererReport(r,123,now){t.Fatal("v1 accepted v2 fields")}
 r.Version=2;bad=a;bad.CFGInstructions=0;bad.CFGBranches=0;bad.CFGStores=0;bad.CFGDimCompares=0;bad.ShapeSHA256=strings.Repeat("0",64);r.Overlays[0]=bad
 if !validRendererReport(r,123,now){t.Fatal("v2 optional shape rejected")}
}
'''
p.write_text(s)

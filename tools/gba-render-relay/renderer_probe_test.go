package main
import (
 "encoding/json"
 "os"
 "path/filepath"
 "strings"
 "testing"
 "time"
)
func TestRendererProbeLifetime(t *testing.T) {
 d:=t.TempDir();now:=time.Now()
 if !keepRendererProbe(d)||!freshRendererProbe(d,now) {t.Fatal("marker not armed")}
 marker:=filepath.Join(d,rendererProbeMarker)
 report:=filepath.Join(d,rendererProbeReport)
 if st,e:=os.Stat(marker);e!=nil||st.Mode().Perm()!=0600||st.Size()!=0 {t.Fatal("not a private marker")}
 r:=rendererReport{Version:1,CRC32:"0A8031F0",Epoch:now.Unix(),PID:55,Frame:120,DisplayMode:3,BG2PA:256,BG2PD:256,
  Overlays:[]rendererOverlay{{Source:0x08332e98,Destination:0x03003c38,Length:512,ExecutedPC:0x03003c38,WriteCalls:1,WriteBytes:8,SHA256:strings.Repeat("a",64)}},
  Stores:[]rendererStore{{PC:0x03003c38,Min:0x06000000,Max:0x06003fff,Calls:1,Bytes:4}}}
 b,_:=json.Marshal(r);if e:=atomicWrite(d,rendererProbeReport,b);e!=nil{t.Fatal(e)}
 out:=map[string]any{};addRendererProbe(out,d,55,now)
 if out["gba_renderer_probe"]==nil {t.Fatal("valid diagnostic not forwarded")}
 got,_:=json.Marshal(out)
 if strings.Contains(string(got),"\"pid\"") {t.Fatal("PID escaped")}
 for _,check:=range []string{"\"rom_crc32\":\"0A8031F0\"","\"display_mode\":3","\"write_calls\":1"}{
  if !strings.Contains(string(got),check){t.Fatal("missing field")}
 }
 for _,x:=range []struct{name string;data []byte;pid int;mode os.FileMode}{
  {"wrong PID",b,56,0600},{"unknown raw field",append(append([]byte{},b[:len(b)-1]...),[]byte(",\"raw_data\":\"SECRET\"}")...),55,0600},
  {"oversize",make([]byte,16385),55,0600},{"world readable",b,55,0644},
  {"old time",[]byte(strings.Replace(string(b),"\"epoch_seconds\":"+fmtInt(now.Unix()),"\"epoch_seconds\":"+fmtInt(now.Unix()-100),1)),55,0600},
 }{
  if e:=os.WriteFile(report,x.data,0600);e!=nil{t.Fatal(e)};os.Chmod(report,x.mode)
  out=map[string]any{};addRendererProbe(out,d,x.pid,now)
  if out["gba_renderer_probe"]!=nil{t.Fatalf("%s accepted",x.name)}
 }
 os.Remove(report);if e:=os.Symlink("/etc/passwd",report);e!=nil{t.Fatal(e)}
 out=map[string]any{};addRendererProbe(out,d,55,now);if out["gba_renderer_probe"]!=nil{t.Fatal("symlink accepted")}
 os.Chtimes(marker,now.Add(-10*time.Second),now.Add(-10*time.Second))
 if freshRendererProbe(d,now){t.Fatal("stale marker accepted")}
 m:=newMonitor();m.rendererDir=d;m.SetMode(1);m.SetMode(0)
 for _,f:=range []string{marker,report}{if _,e:=os.Lstat(f);!os.IsNotExist(e){t.Fatal("disconnect retained file",f)}}
}
func fmtInt(x int64) string {b,_:=json.Marshal(x);return string(b)}
func TestRendererProbeValidation(t *testing.T){
 now:=time.Now();base:=rendererReport{Version:1,CRC32:"0A8031F0",Epoch:now.Unix(),PID:123,DisplayMode:3}
 if !validRendererReport(base,123,now){t.Fatal("valid base rejected")}
 cases:=[]rendererReport{}
 a:=base;a.Version=2;cases=append(cases,a)
 a=base;a.CRC32="private-file-path";cases=append(cases,a)
 a=base;a.DisplayMode=8;cases=append(cases,a)
 a=base;a.Stores=make([]rendererStore,65);cases=append(cases,a)
 a=base;a.Overlays=make([]rendererOverlay,25);cases=append(cases,a)
 a=base;a.Stores=[]rendererStore{{PC:0x03003c38,Min:0x06000000,Max:0x06018000}};cases=append(cases,a)
 a=base;a.Overlays=[]rendererOverlay{{Source:0x08332e98,Destination:0x03007ff0,Length:64,SHA256:strings.Repeat("a",64)}};cases=append(cases,a)
 a=base;a.Overlays=[]rendererOverlay{{Source:0x08332e98,Destination:0x03003c38,Length:64,ExecutedPC:0x03004c38,SHA256:strings.Repeat("a",64)}};cases=append(cases,a)
 for i,r:=range cases{if validRendererReport(r,123,now){t.Fatalf("invalid %d accepted",i)}}
}

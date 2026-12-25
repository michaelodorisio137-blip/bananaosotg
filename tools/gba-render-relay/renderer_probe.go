package main

import (
 "bytes"
 "encoding/json"
 "io"
 "regexp"
 "os"
 "path/filepath"
 "syscall"
 "time"
)

const rendererProbeMarker = "gba-render-probe.enable"
const rendererProbeReport = "gba-render-probe.json"

// Authenticate first, then arm only the exact installed GBA engine process.
// The emulator independently enforces this file's owner, mode and freshness.
// The directory is fixed root-owned runtime storage, not any user ROM path.
// The monitor mutex serializes refresh/cleanup against disconnect.
func keepRendererProbe(dir string) bool {
 if dir == "" { return false }
 st, err := os.Lstat(dir)
 if err != nil || !st.IsDir() || st.Mode().Perm() & 0022 != 0 { return false }
 sys, ok := st.Sys().(*syscall.Stat_t)
 if !ok || int(sys.Uid)!=os.Geteuid() { return false }
 if err = atomicWrite(dir, rendererProbeMarker, nil); err != nil { return false }
 b, err := privateRegular(filepath.Join(dir,rendererProbeMarker),0)
 return err == nil && len(b)==0
}
func stopRendererProbe(dir string) {
 if dir=="" { return }
 for _,name:=range []string{rendererProbeMarker,rendererProbeReport} {
  // Remove only these fixed filenames; unlink does not follow symlinks.
  _ = os.Remove(filepath.Join(dir,name))
 }
}
func freshRendererProbe(dir string, now time.Time) bool {
 if dir=="" { return false }
 st,e:=os.Lstat(filepath.Join(dir,rendererProbeMarker))
 if e!=nil || !st.Mode().IsRegular() || st.Mode().Perm() != 0600 || st.Size()!=0 {return false}
 sys,ok:=st.Sys().(*syscall.Stat_t)
 if !ok || int(sys.Uid)!=os.Geteuid(){return false}
 age:=now.Sub(st.ModTime())
 return age>=-time.Second && age<=5*time.Second
}

type rendererOverlay struct {
 Source uint32 `json:"source"`
 Destination uint32 `json:"destination"`
 Length uint32 `json:"length"`
 ExecutedPC uint32 `json:"executed_pc"`
 WriteCalls uint32 `json:"write_calls"`
 WriteBytes uint32 `json:"write_bytes"`
 SHA256 string `json:"sha256"`
}
type rendererStore struct {
 PC uint32 `json:"pc"`
 Min uint32 `json:"min"`
 Max uint32 `json:"max"`
 Calls uint32 `json:"calls"`
 Bytes uint32 `json:"bytes"`
}
type rendererReport struct {
 Version uint32 `json:"version"`
 CRC32 string `json:"rom_crc32"`
 Epoch int64 `json:"epoch_seconds"`
 PID int `json:"pid"`
 Frame uint32 `json:"frame"`
 Dropped uint32 `json:"dropped"`
 DMACalls uint32 `json:"dma_calls"`
 DMAWords uint32 `json:"dma_words"`
 DisplayMode uint8 `json:"display_mode"`
 BG2PA uint16 `json:"bg2pa"`
 BG2PB uint16 `json:"bg2pb"`
 BG2PC uint16 `json:"bg2pc"`
 BG2PD uint16 `json:"bg2pd"`
 Overlays []rendererOverlay `json:"overlays"`
 Stores []rendererStore `json:"stores"`
}
var rendererCRC = regexp.MustCompile("^[0-9A-F]{8}$")
var rendererHash = regexp.MustCompile("^[0-9a-f]{64}$")
func gbaROMAddr(n uint32) bool {return n>=0x08000000 && n<=0x0dffffff}
func gbaIWRAMAddr(n uint32) bool {return n>=0x03000000 && n<=0x03007fff}
func gbaVRAMAddr(n uint32) bool {return n>=0x06000000 && n<0x06018000}
func validRendererReport(r rendererReport,pid int,now time.Time) bool {
 age:=now.Unix()-r.Epoch
 if r.Version!=1 || pid<2 || pid>=1<<30 || r.PID!=pid ||
   age < -1 || age > 10 || !rendererCRC.MatchString(r.CRC32) ||
   r.DisplayMode>7 || len(r.Overlays)>24 || len(r.Stores)>64 {
  return false
 }
 for _,a:=range r.Overlays {
  if !gbaROMAddr(a.Source) || !gbaIWRAMAddr(a.Destination) || a.Destination%4!=0 ||
    a.Length<32 || a.Length>32768 || uint64(a.Destination)+uint64(a.Length)>0x03008000 ||
    !rendererHash.MatchString(a.SHA256) {
   return false
  }
  if a.ExecutedPC!=0 && (a.ExecutedPC%4!=0 || a.ExecutedPC<a.Destination ||
    uint64(a.ExecutedPC)>=uint64(a.Destination)+uint64(a.Length)) {
   return false
  }
 }
 for _,a:=range r.Stores {
  if (!gbaROMAddr(a.PC) && !gbaIWRAMAddr(a.PC)) || a.PC%2!=0 ||
    !gbaVRAMAddr(a.Min) || !gbaVRAMAddr(a.Max) || a.Min>a.Max {
   return false
  }
 }
 return true
}
func addRendererProbe(out map[string]any, dir string, pid int, now time.Time) {
 if !freshRendererProbe(dir,now) {return}
 out["gba_renderer_probe_armed"]=true
 b,err:=privateRegular(filepath.Join(dir,rendererProbeReport),16384)
 if err!=nil {return}
 var r rendererReport
 d:=json.NewDecoder(bytes.NewReader(b));d.DisallowUnknownFields()
 if d.Decode(&r)!=nil || d.Decode(new(any))!=io.EOF || !validRendererReport(r,pid,now) {
  return
 }
 // Explicit output allowlist; PID is for local freshness only. No arbitrary
 // key, command, filename, opcode, raw bytes or guest memory escapes.
 out["gba_renderer_probe"]=map[string]any{
  "version":r.Version,"rom_crc32":r.CRC32,"epoch_seconds":r.Epoch,"frame":r.Frame,
  "dropped":r.Dropped,"dma_calls":r.DMACalls,"dma_words":r.DMAWords,
  "display_mode":r.DisplayMode,"bg2pa":r.BG2PA,"bg2pb":r.BG2PB,"bg2pc":r.BG2PC,
  "bg2pd":r.BG2PD,"overlays":r.Overlays,"stores":r.Stores,
 }
}

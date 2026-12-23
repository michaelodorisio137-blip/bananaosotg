package main

import (
	"bytes"
	"context"
	"crypto/tls"
	"encoding/base64"
	"encoding/json"
	"image/jpeg"
	"io"
	"net"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
	"unsafe"
)

type fakeInput struct {
	calls    int
	released bool
	closed   bool
}

func (f *fakeInput) Apply(c Command) error { f.calls++; return validate(c) }
func (f *fakeInput) Release()              { f.released = true }
func (f *fakeInput) Close()                { f.closed = true }
func testServer(t *testing.T) (*assist, *httptest.Server, Pair, *http.Client) {
	t.Helper()
	cert, p, e := makeTLS()
	if e != nil {
		t.Fatal(e)
	}
	token, e := randomCode(24)
	if e != nil {
		t.Fatal(e)
	}
	ctx, cancel := context.WithCancel(context.Background())
	_ = ctx
	t.Cleanup(cancel)
	a := &assist{token: token, dir: t.TempDir(), mon: newMonitor(), stop: cancel}
	srv := httptest.NewUnstartedServer(http.HandlerFunc(a.handler))
	srv.TLS = &tls.Config{Certificates: []tls.Certificate{cert}, MinVersion: tls.VersionTLS13}
	srv.StartTLS()
	t.Cleanup(srv.Close)
	pair := Pair{Endpoint: srv.URL, Pin: p, Token: token, Protocol: protocol}
	c, e := newClient(pair, "")
	if e != nil {
		t.Fatal(e)
	}
	return a, srv, pair, c
}
func requestStatus(t *testing.T, c *http.Client, p Pair, m, path, body string) int {
	t.Helper()
	r, e := http.NewRequest(m, p.Endpoint+path, strings.NewReader(body))
	if e != nil {
		t.Fatal(e)
	}
	r.Header.Set("Authorization", "Bearer "+p.Token)
	r.Header.Set("Content-Type", "application/json")
	res, e := c.Do(r)
	if e != nil {
		t.Fatal(e)
	}
	defer res.Body.Close()
	io.Copy(io.Discard, res.Body)
	return res.StatusCode
}
func TestPinnedTLSAndAuth(t *testing.T) {
	a, _, p, c := testServer(t)
	for _, tc := range []struct {
		m, path string
		status  int
	}{{"GET", "/metrics", 409}, {"GET", "/connect", 405}, {"POST", "/connect", 200}, {"GET", "/metrics", 200}, {"GET", "/shell", 404}, {"GET", "/data/roms", 404}, {"GET", "/metrics?token=foo", 401}} {
		if got := requestStatus(t, c, p, tc.m, tc.path, ""); got != tc.status {
			t.Fatalf("%s %s got %d expected %d", tc.m, tc.path, got, tc.status)
		}
	}
	wrong := p
	wrong.Token = base64.RawURLEncoding.EncodeToString(make([]byte, 24))
	if got := requestStatus(t, c, wrong, "POST", "/input", `{"action":"release"}`); got != 401 {
		t.Fatalf("wrong token accepted: %d", got)
	}
	bad := p
	bad.Pin = base64.RawURLEncoding.EncodeToString(make([]byte, 32))
	incorrect, e := newClient(bad, "")
	if e != nil {
		t.Fatal(e)
	}
	if _, e = call(incorrect, bad, "GET", "/metrics", nil); e == nil || !strings.Contains(e.Error(), "fingerprint mismatch") {
		t.Fatalf("incorrect pin not rejected: %v", e)
	}
	a.mu.Lock()
	a.last = time.Now().Add(-20 * time.Second)
	a.mu.Unlock()
	if got := requestStatus(t, c, p, "GET", "/metrics", ""); got != 409 {
		t.Fatal("expired session accepted")
	}
}
func TestInputAllowlistAndDisconnect(t *testing.T) {
	a, _, p, c := testServer(t)
	if requestStatus(t, c, p, "POST", "/connect", "") != 200 {
		t.Fatal("connect")
	}
	f := &fakeInput{}
	a.mu.Lock()
	a.in = f
	a.mu.Unlock()
	for _, body := range []string{`{"action":"key","key":"CTRL","down":true}`, `{"action":"shell","text":"id"}`, `{"action":"key","key":"PAD_A"}`, `{"action":"axis","axis":"LX","value":32768}`, `{"action":"type","text":"abc\n"}`, `{"action":"type","text":"abc","path":"/etc/passwd"}`, `{"action":"release"}{}`} {
		if requestStatus(t, c, p, "POST", "/input", body) != 400 {
			t.Fatalf("invalid command accepted: %s", body)
		}
	}
	for _, body := range []string{`{"action":"key","key":"PAD_A","down":true}`, `{"action":"axis","axis":"LX","value":100}`, `{"action":"type","text":"Ab3-_.+!@#?"}`, `{"action":"release"}`} {
		if requestStatus(t, c, p, "POST", "/input", body) != 200 {
			t.Fatalf("valid command rejected: %s", body)
		}
	}
	if f.calls != 4 {
		t.Fatal(f.calls)
	}
	if e := atomicWrite(a.dir, "stop", []byte("stop")); e != nil {
		t.Fatal(e)
	}
	if requestStatus(t, c, p, "POST", "/input", `{"action":"key","key":"PAD_B","down":true}`) != 409 {
		t.Fatal("local stop not enforced")
	}
	if !f.released || !f.closed {
		t.Fatal("remote keys not released on local stop")
	}
	if f.calls != 4 {
		t.Fatal("input after local stop")
	}
}
func TestPairPersistence(t *testing.T) {
	dir := filepath.Join(t.TempDir(), "identity")
	c, p, v, paired, e := loadIdentity(dir)
	if e != nil || paired {
		t.Fatalf("create: %v", e)
	}
	if len(c.Certificate) != 1 {
		t.Fatal("certificate")
	}
	if e = atomicWrite(dir, pairedFile, []byte("paired\n")); e != nil {
		t.Fatal(e)
	}
	c2, p2, v2, paired, e := loadIdentity(dir)
	if e != nil || !paired || p != p2 || v != v2 || !bytes.Equal(c.Certificate[0], c2.Certificate[0]) {
		t.Fatalf("identity not preserved: %v", e)
	}
	if e = os.Chmod(filepath.Join(dir, identityFile), 0644); e != nil {
		t.Fatal(e)
	}
	if _, _, _, _, e = loadIdentity(dir); e == nil {
		t.Fatal("public credential accepted")
	}
	if !containsVeto("veto files = /*accounts.conf/*mikeos-assist-private/*mikeos-assist-private-*/") {
		t.Fatal("share veto rejected")
	}
	if containsVeto("veto files = /*accounts.conf/*mikeos-assist-private/") {
		t.Fatal("incomplete veto accepted")
	}
	if privateIP("0.0.0.0") || privateIP("8.8.8.8") || privateIP("example.com") || !privateIP("100.64.10.11") {
		t.Fatal("private bind policy")
	}
}
func TestDisplayMappingAndPixels(t *testing.T) {
	d, e := parseDisplays("/dev/dri/card0 DSI-1 CRTC=51 640x480\n/dev/dri/card0 DSI-2 CRTC=52 640x480\n", "DSI-2")
	if e != nil || d["top"].crtc != "52" || d["bottom"].crtc != "51" {
		t.Fatal(d, e)
	}
	if _, e = parseDisplays("/dev/dri/card0 DSI-1 CRTC=51\n/dev/dri/card0 DSI-1 CRTC=52\n", "DSI-2"); e == nil {
		t.Fatal("ambiguous mapping accepted")
	}
	f := drmFB{W: 4, H: 3, Format: fourcc("XR24"), Handles: [4]uint32{1}, Pitches: [4]uint32{24}, Offsets: [4]uint32{8}}
	l, e := fbLayout(f)
	if e != nil {
		t.Fatal(e)
	}
	raw := make([]byte, 80)
	for y := 0; y < 3; y++ {
		for x := 0; x < 4; x++ {
			i := 8 + y*24 + x*4
			raw[i] = byte(10 + x)
			raw[i+1] = byte(40 + y)
			raw[i+2] = byte(90 + x + y)
		}
	}
	p := planeLayout{sx: 0, sy: 0, sw: 4, sh: 3, dx: 0, dy: 0, dw: 4, dh: 3, mw: 4, mh: 3, rotation: 1}
	got, e := samplePixels(raw, l, p, 4, 3)
	if e != nil {
		t.Fatal(e)
	}
	if !bytes.Equal(got[:3], []byte{90, 40, 10}) || !bytes.Equal(got[33:36], []byte{95, 42, 13}) {
		t.Fatalf("wrong native colors %v", got)
	}
	p.rotation = 4
	got, e = samplePixels(raw, l, p, 4, 3)
	if e != nil || !bytes.Equal(got[:3], []byte{95, 42, 13}) {
		t.Fatal("rotation 180", got, e)
	}
	p.rotation = 2
	p.mw = 3
	p.mh = 4
	p.dw = 3
	p.dh = 4
	got, e = samplePixels(raw, l, p, 3, 4)
	if e != nil || !bytes.Equal(got[:3], []byte{93, 40, 13}) {
		t.Fatal("rotation 90", got, e)
	}
	f.Modifiers[0] = 1
	if _, e = fbLayout(f); e == nil {
		t.Fatal("nonlinear accepted")
	}
	f.Modifiers[0] = 0
	f.Handles[1] = 2
	if _, e = fbLayout(f); e == nil {
		t.Fatal("multi-plane accepted")
	}
}
func TestDRMABI(t *testing.T) {
	sizes := []struct {
		n         string
		got, want uintptr
	}{{"crtc", unsafe.Sizeof(drmCrtc{}), 104}, {"mode", unsafe.Sizeof(drmMode{}), 68}, {"plane", unsafe.Sizeof(drmPlane{}), 32}, {"planeres", unsafe.Sizeof(drmPlaneRes{}), 16}, {"props", unsafe.Sizeof(drmPropList{}), 32}, {"property", unsafe.Sizeof(drmProp{}), 64}, {"fb2", unsafe.Sizeof(drmFB{}), 104}, {"prime", unsafe.Sizeof(drmPrime{}), 12}, {"sequence", unsafe.Sizeof(drmSeq{}), 24}, {"event", unsafe.Sizeof(inputEvent{}), 24}}
	for _, v := range sizes {
		if v.got != v.want {
			t.Fatalf("%s ABI %d expected %d", v.n, v.got, v.want)
		}
	}
	if got := ioc(3, 'd', 0xce, 104); got != 0xc06864ce {
		t.Fatalf("getfb2 ioctl %#x", got)
	}
}
func TestAnomalyAndImageLifetime(t *testing.T) {
	m := newMonitor()
	b := make([]byte, 32*24*3)
	m.ingest("top", &m.top, b, 32, 24, time.Second)
	if _, _, e := m.Frame("top"); e == nil {
		t.Fatal("captured while disconnected")
	}
	m.SetMode(1)
	for i := 0; i < 4; i++ {
		m.ingest("top", &m.top, b, 32, 24, time.Second)
	}
	v := m.Snapshot()
	if len(v["events"].([]Event)) != 1 || v["events"].([]Event)[0].Kind != "possible_dark_image" {
		t.Fatal(v)
	}
	data, _, e := m.Frame("top")
	if e != nil {
		t.Fatal(e)
	}
	im, e := jpeg.Decode(bytes.NewReader(data))
	if e != nil || im.Bounds().Dx() != 32 {
		t.Fatal("jpeg", e)
	}
	data2, _, e := m.Frame("top")
	if e != nil || !bytes.Equal(data, data2) {
		t.Fatal("JPEG cache changed in one capture")
	}
	for i := 0; i < 100; i++ {
		m.addEvent("test", "bottom")
	}
	if len(m.Snapshot()["events"].([]Event)) != 2 {
		t.Fatal("event rate limit")
	}
	m.SetMode(0)
	if _, _, e = m.Frame("top"); e == nil {
		t.Fatal("frame survived disconnect")
	}
	if len(m.Snapshot()["events"].([]Event)) != 0 {
		t.Fatal("events survived disconnect")
	}
}
func TestActualLoopbackServe(t *testing.T) {
	// Exercise the shipped entrypoint with isolated runtime directory and
	// real pinned TLS client over a local socket; never touch device files.
	old := runtimeDir
	runtimeDir = filepath.Join(t.TempDir(), "run")
	defer func() { runtimeDir = old }()
	l, e := net.Listen("tcp4", "127.0.0.1:0")
	if e != nil {
		t.Fatal(e)
	}
	port := strings.Split(l.Addr().String(), ":")[1]
	l.Close()
	done := make(chan error, 1)
	go func() { done <- serve([]string{"--bind", "127.0.0.1", "--port", port}) }()
	var p Pair
	for i := 0; i < 100; i++ {
		b, e := os.ReadFile(filepath.Join(runtimeDir, "pair.json"))
		if e == nil && json.Unmarshal(b, &p) == nil {
			break
		}
		time.Sleep(20 * time.Millisecond)
	}
	if p.Token == "" {
		t.Fatal("server pairing did not start")
	}
	c, e := newClient(p, "")
	if e != nil {
		t.Fatal(e)
	}
	if _, e = call(c, p, "POST", "/connect", nil); e != nil {
		t.Fatal(e)
	}
	if _, e = call(c, p, "GET", "/metrics", nil); e != nil {
		t.Fatal(e)
	}
	if e = localStop(); e != nil {
		t.Fatal(e)
	}
	select {
	case e = <-done:
		if e != nil {
			t.Fatal(e)
		}
	case <-time.After(5 * time.Second):
		t.Fatal("stop did not terminate service")
	}
	if _, e = os.Stat(runtimeDir); !os.IsNotExist(e) {
		t.Fatal("run directory not removed", e)
	}
	if _, e = call(c, p, "POST", "/connect", nil); e == nil {
		t.Fatal("service reachable after stop")
	}
}
func BenchmarkApproxSignature(b *testing.B) {
	rgb := make([]byte, 32*24*3)
	b.ReportAllocs()
	for i := 0; i < b.N; i++ {
		signature(rgb, 32, 24)
	}
}
func BenchmarkSample32(b *testing.B) {
	raw := make([]byte, 640*480*4)
	l := pixelLayout{w: 640, h: 480, pitch: 640 * 4, bpp: 4, format: fourcc("XR24")}
	p := planeLayout{sw: 640, sh: 480, dw: 640, dh: 480, mw: 640, mh: 480, rotation: 1}
	b.ReportAllocs()
	for i := 0; i < b.N; i++ {
		_, _ = samplePixels(raw, l, p, 32, 24)
	}
}
func BenchmarkSample320(b *testing.B) {
	raw := make([]byte, 640*480*4)
	l := pixelLayout{w: 640, h: 480, pitch: 640 * 4, bpp: 4, format: fourcc("XR24")}
	p := planeLayout{sw: 640, sh: 480, dw: 640, dh: 480, mw: 640, mh: 480, rotation: 1}
	b.ReportAllocs()
	for i := 0; i < b.N; i++ {
		_, _ = samplePixels(raw, l, p, 320, 240)
	}
}

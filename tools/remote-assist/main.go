// MikeOS assistance session. Intentionally no filesystem, shell, arbitrary
// keycodes, network proxy, or device-management API.
package main

import (
	"bufio"
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"crypto/tls"
	"crypto/x509"
	"crypto/x509/pkix"
	"encoding/base64"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"log"
	"math/big"
	"net"
	"net/http"
	"net/url"
	"os"
	"os/signal"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"
)

const idleLimit = 15 * time.Second
const protocol = "mikeos-assist-v1"

var runtimeDir = "/run/banana/mikeos-assist"

// Never accept an address wildcard, public IP, or hostname to listen on.
func privateIP(s string) bool {
	p := net.ParseIP(s)
	if p == nil || p.To4() == nil {
		return false
	}
	v := p.To4()
	return p.IsLoopback() || p.IsPrivate() || (v[0] == 100 && v[1] >= 64 && v[1] <= 127)
}
func randomCode(n int) (string, error) {
	b := make([]byte, n)
	_, e := rand.Read(b)
	return base64.RawURLEncoding.EncodeToString(b), e
}
func pin(raw []byte) string {
	h := sha256.Sum256(raw)
	return base64.RawURLEncoding.EncodeToString(h[:])
}
func equal(a, b string) bool { return subtle.ConstantTimeCompare([]byte(a), []byte(b)) == 1 }
func makeTLS() (tls.Certificate, string, error) {
	pub, priv, e := ed25519.GenerateKey(rand.Reader)
	if e != nil {
		return tls.Certificate{}, "", e
	}
	serial, e := rand.Int(rand.Reader, new(big.Int).Lsh(big.NewInt(1), 128))
	if e != nil {
		return tls.Certificate{}, "", e
	}
	now := time.Now()
	tmpl := x509.Certificate{SerialNumber: serial, Subject: pkix.Name{CommonName: "MikeOS local assistance"}, NotBefore: now.Add(-time.Hour), NotAfter: now.Add(10 * 365 * 24 * time.Hour), KeyUsage: x509.KeyUsageDigitalSignature, ExtKeyUsage: []x509.ExtKeyUsage{x509.ExtKeyUsageServerAuth}, BasicConstraintsValid: true}
	der, e := x509.CreateCertificate(rand.Reader, &tmpl, &tmpl, pub, priv)
	if e != nil {
		return tls.Certificate{}, "", e
	}
	return tls.Certificate{Certificate: [][]byte{der}, PrivateKey: priv}, pin(der), nil
}
func atomicWrite(dir, name string, data []byte) error {
	f, e := os.CreateTemp(dir, "."+name+".")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	defer f.Close()
	if e = f.Chmod(0600); e != nil {
		return e
	}
	if _, e = f.Write(data); e != nil {
		return e
	}
	if e = f.Close(); e != nil {
		return e
	}
	return os.Rename(f.Name(), filepath.Join(dir, name))
}

type Pair struct {
	Endpoint string `json:"endpoint"`
	Pin      string `json:"pin"`
	Token    string `json:"token"`
	Protocol string `json:"protocol"`
}

func writePair(dir string, p Pair) error {
	b, e := json.Marshal(p)
	if e != nil {
		return e
	}
	return atomicWrite(dir, "pair.json", append(b, '\n'))
}

type inputDevice interface {
	Apply(Command) error
	Release()
	Close()
}
type assist struct {
	mu                                                sync.Mutex
	token, dir, state                                 string
	armedAt, last, liveUntil, nativeUntil, lastNative time.Time
	active                                            bool
	in                                                inputDevice
	mon                                               *monitor
	stop                                              context.CancelFunc
	rateAt                                            time.Time
	rateCount                                         int
	stopping                                          bool
}
type Command struct {
	Action string `json:"action"`
	Key    string `json:"key,omitempty"`
	Down   *bool  `json:"down,omitempty"`
	Axis   string `json:"axis,omitempty"`
	Value  int32  `json:"value,omitempty"`
	Text   string `json:"text,omitempty"`
}

func (a *assist) status(s string) {
	if a.dir != "" {
		_ = atomicWrite(a.dir, "status", []byte(s+"\n"))
	}
}
func (a *assist) resetLocked() {
	if a.in != nil {
		a.in.Release()
		a.in.Close()
		a.in = nil
	}
	a.active = false
	a.liveUntil = time.Time{}
	a.nativeUntil = time.Time{}
	if a.mon != nil {
		a.mon.SetMode(0)
	}
}
func (a *assist) watch(ctx context.Context) {
	tick := time.NewTicker(time.Second)
	defer tick.Stop()
	for {
		select {
		case <-ctx.Done():
			a.mu.Lock()
			a.resetLocked()
			a.status("Stopped")
			a.mu.Unlock()
			return
		case <-tick.C:
			a.mu.Lock()
			if a.dir != "" {
				if _, e := os.Stat(filepath.Join(a.dir, "stop")); e == nil {
					a.stopping = true
					a.resetLocked()
					a.mu.Unlock()
					a.stop()
					return
				}
			}
			if a.active && time.Since(a.last) > idleLimit {
				a.resetLocked()
				a.status("Paired - waiting for authenticated connection")
			}
			mode := 0
			if a.active {
				mode = 1
				if time.Now().Before(a.liveUntil) {
					mode = 2
				}
				if time.Now().Before(a.nativeUntil) {
					mode = 3
				}
			}
			if a.mon != nil {
				a.mon.SetMode(mode)
			}
			a.mu.Unlock()
		}
	}
}
func noCache(w http.ResponseWriter) {
	w.Header().Set("Cache-Control", "no-store, max-age=0")
	w.Header().Set("X-Content-Type-Options", "nosniff")
	w.Header().Set("Referrer-Policy", "no-referrer")
	w.Header().Set("Content-Security-Policy", "default-src 'none'")
}
func errResponse(w http.ResponseWriter, n int) { http.Error(w, http.StatusText(n), n) }
func jsonResponse(w http.ResponseWriter, v any) {
	w.Header().Set("Content-Type", "application/json")
	_ = json.NewEncoder(w).Encode(v)
}
func (a *assist) guard(w http.ResponseWriter, r *http.Request) bool {
	noCache(w)
	if r.URL.RawQuery != "" || len(r.Header.Get("Authorization")) > 200 || !equal(r.Header.Get("Authorization"), "Bearer "+a.token) {
		errResponse(w, 401)
		return false
	}
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.dir != "" {
		if _, e := os.Stat(filepath.Join(a.dir, "stop")); e == nil {
			a.stopping = true
		}
	}
	if a.stopping {
		a.resetLocked()
		errResponse(w, 409)
		return false
	}
	if a.active && time.Since(a.last) > idleLimit {
		a.resetLocked()
		a.status("Paired - waiting for authenticated connection")
	}
	if !a.active && r.URL.Path != "/connect" {
		errResponse(w, 409)
		return false
	}
	return true
}
func (a *assist) touchLocked() { a.last = time.Now() }
func (a *assist) handler(w http.ResponseWriter, r *http.Request) {
	if !a.guard(w, r) {
		return
	}
	switch r.URL.Path {
	case "/connect":
		if r.Method != "POST" {
			errResponse(w, 405)
			return
		}
		a.mu.Lock()
		if a.stopping {
			a.mu.Unlock()
			errResponse(w, 409)
			return
		}
		if !a.active {
			if a.state != "" {
				if e := atomicWrite(a.state, pairedFile, []byte("paired\n")); e != nil {
					a.mu.Unlock()
					errResponse(w, 503)
					return
				}
			}
			a.active = true
			a.status("Connected - remote assistance active")
			if a.dir != "" {
				_ = os.Remove(filepath.Join(a.dir, "pair.json"))
			}
		}
		a.touchLocked()
		a.mu.Unlock()
		jsonResponse(w, map[string]any{"protocol": protocol, "idle_timeout_seconds": 15})
	case "/heartbeat":
		if r.Method != "POST" {
			errResponse(w, 405)
			return
		}
		a.mu.Lock()
		if !a.active {
			a.mu.Unlock()
			errResponse(w, 409)
			return
		}
		a.touchLocked()
		a.mu.Unlock()
		jsonResponse(w, map[string]bool{"connected": true})
	case "/disconnect":
		if r.Method != "POST" {
			errResponse(w, 405)
			return
		}
		a.mu.Lock()
		a.stopping = true
		a.resetLocked()
		a.status("Stopped by paired controller")
		a.mu.Unlock()
		jsonResponse(w, map[string]bool{"stopped": true})
		a.stop()
	case "/metrics":
		if r.Method != "GET" {
			errResponse(w, 405)
			return
		}
		a.mu.Lock()
		a.touchLocked()
		a.mu.Unlock()
		if a.mon == nil {
			jsonResponse(w, map[string]any{"capture": "unavailable"})
			return
		}
		jsonResponse(w, a.mon.Snapshot())
	case "/view":
		if r.Method != "POST" {
			errResponse(w, 405)
			return
		}
		a.mu.Lock()
		if !a.active {
			a.mu.Unlock()
			errResponse(w, 409)
			return
		}
		a.liveUntil = time.Now().Add(6 * time.Second)
		a.touchLocked()
		a.mu.Unlock()
		jsonResponse(w, map[string]any{"stream": "poll /frame/top and /frame/bottom", "live_seconds": 6})
	case "/snapshot":
		if r.Method != "POST" {
			errResponse(w, 405)
			return
		}
		a.mu.Lock()
		if !a.active {
			a.mu.Unlock()
			errResponse(w, 409)
			return
		}
		now := time.Now()
		if now.Sub(a.lastNative) < 10*time.Second {
			a.mu.Unlock()
			errResponse(w, 429)
			return
		}
		a.lastNative = now
		a.nativeUntil = now.Add(3 * time.Second)
		a.touchLocked()
		a.mu.Unlock()
		jsonResponse(w, map[string]any{"native_snapshot_window_seconds": 3, "minimum_interval_seconds": 10})
	case "/frame/top", "/frame/bottom":
		if r.Method != "GET" {
			errResponse(w, 405)
			return
		}
		a.mu.Lock()
		if !a.active {
			a.mu.Unlock()
			errResponse(w, 409)
			return
		}
		a.touchLocked()
		a.mu.Unlock()
		if a.mon == nil {
			errResponse(w, 503)
			return
		}
		b, ts, e := a.mon.Frame(strings.TrimPrefix(r.URL.Path, "/frame/"))
		if e != nil {
			errResponse(w, 503)
			return
		}
		w.Header().Set("Content-Type", "image/jpeg")
		w.Header().Set("X-MikeOS-Capture-Time", ts.UTC().Format(time.RFC3339Nano))
		w.Write(b)
	case "/input":
		if r.Method != "POST" {
			errResponse(w, 405)
			return
		}
		if !strings.HasPrefix(r.Header.Get("Content-Type"), "application/json") {
			errResponse(w, 415)
			return
		}
		r.Body = http.MaxBytesReader(w, r.Body, 1024)
		dec := json.NewDecoder(r.Body)
		dec.DisallowUnknownFields()
		var c Command
		if e := dec.Decode(&c); e != nil {
			errResponse(w, 400)
			return
		}
		var extra any
		if dec.Decode(&extra) != io.EOF {
			errResponse(w, 400)
			return
		}
		if e := validate(c); e != nil {
			errResponse(w, 400)
			return
		}
		a.mu.Lock()
		defer a.mu.Unlock()
		if !a.active {
			errResponse(w, 409)
			return
		}
		now := time.Now()
		if now.Sub(a.rateAt) > time.Second {
			a.rateAt = now
			a.rateCount = 0
		}
		a.rateCount++
		if a.rateCount > 30 {
			errResponse(w, 429)
			return
		}
		if a.in == nil {
			d, e := newInput()
			if e != nil {
				errResponse(w, 503)
				return
			}
			a.in = d
		}
		a.touchLocked()
		if e := a.in.Apply(c); e != nil {
			a.in.Release()
			errResponse(w, 503)
			return
		}
		jsonResponse(w, map[string]bool{"ok": true})
	default:
		errResponse(w, 404)
	}
}

// Bounded TCP connections, including stalled unauthenticated TLS handshakes.
type limitedListener struct {
	net.Listener
	slots chan struct{}
}
type limitedConn struct {
	net.Conn
	once sync.Once
	done func()
}

func (c *limitedConn) Close() error { e := c.Conn.Close(); c.once.Do(c.done); return e }
func (l limitedListener) Accept() (net.Conn, error) {
	for {
		c, e := l.Listener.Accept()
		if e != nil {
			return nil, e
		}
		select {
		case l.slots <- struct{}{}:
			return &limitedConn{Conn: c, done: func() { <-l.slots }}, nil
		default:
			c.Close()
		}
	}
}
func serve(args []string) error {
	fs := flag.NewFlagSet("serve", flag.ContinueOnError)
	bind := fs.String("bind", "127.0.0.1", "specific private IPv4; loopback for tunnel")
	port := fs.Int("port", 8765, "scoped service port")
	advertise := fs.String("advertise", "", "private overlay IPv4 advertised to paired client, if different from bind")
	persist := fs.Bool("persist", false, "persist one-time pairing only in guarded local identity directory")
	if e := fs.Parse(args); e != nil {
		return e
	}
	if !privateIP(*bind) || *port < 1024 || *port > 65535 || (*advertise != "" && !privateIP(*advertise)) {
		return errors.New("explicit private IPv4 and unprivileged port required")
	}
	lock, e := os.OpenFile(runtimeDir+".lock", os.O_CREATE|os.O_RDWR|syscall.O_NOFOLLOW|syscall.O_CLOEXEC, 0600)
	if e != nil {
		return e
	}
	defer lock.Close()
	if e = syscall.Flock(int(lock.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); e != nil {
		return errors.New("assistance already running")
	}
	if st, e := os.Lstat(runtimeDir); e == nil {
		sys, ok := st.Sys().(*syscall.Stat_t)
		if !ok || int(sys.Uid) != os.Geteuid() || !st.IsDir() {
			return errors.New("invalid stale run directory")
		}
		if e = os.RemoveAll(runtimeDir); e != nil {
			return e
		}
	}
	if e = os.Mkdir(runtimeDir, 0700); e != nil {
		return e
	}
	defer os.RemoveAll(runtimeDir)
	if e := os.Chmod(runtimeDir, 0700); e != nil {
		return e
	}
	var cert tls.Certificate
	var certPin, secret, state string
	var paired bool
	if *persist {
		if e = checkSharingGuard(); e != nil {
			return e
		}
		state = privateDir
		cert, certPin, secret, paired, e = loadIdentity(state)
	} else {
		cert, certPin, e = makeTLS()
		if e == nil {
			secret, e = randomCode(24)
		}
	}
	if e != nil {
		return e
	}
	addr := net.JoinHostPort(*bind, strconv.Itoa(*port))
	raw, e := net.Listen("tcp4", addr)
	if e != nil {
		return e
	}
	defer raw.Close()
	ctx, cancel := signal.NotifyContext(context.Background(), syscall.SIGTERM, syscall.SIGINT, syscall.SIGHUP)
	defer cancel()
	publicAddr := addr
	if *advertise != "" {
		publicAddr = net.JoinHostPort(*advertise, strconv.Itoa(*port))
	}
	p := Pair{Endpoint: "https://" + publicAddr, Pin: certPin, Token: secret, Protocol: protocol}
	if !paired {
		if e = writePair(runtimeDir, p); e != nil {
			return e
		}
	}
	a := &assist{token: secret, dir: runtimeDir, state: state, armedAt: time.Now(), mon: newMonitor(), stop: cancel}
	if paired {
		a.status("Paired - available on private connection")
	} else {
		a.status("Ready - waiting for private pairing")
	}
	var workers sync.WaitGroup
	workers.Add(2)
	go func() { defer workers.Done(); a.mon.Run(ctx) }()
	go func() { defer workers.Done(); a.watch(ctx) }()
	defer func() { cancel(); workers.Wait() }()
	tlsCfg := &tls.Config{Certificates: []tls.Certificate{cert}, MinVersion: tls.VersionTLS13}
	srv := &http.Server{Handler: http.HandlerFunc(a.handler), ReadHeaderTimeout: 3 * time.Second, ReadTimeout: 5 * time.Second, WriteTimeout: 8 * time.Second, IdleTimeout: 10 * time.Second, MaxHeaderBytes: 4096, ErrorLog: log.New(io.Discard, "", 0)}
	l := tls.NewListener(limitedListener{Listener: raw, slots: make(chan struct{}, 8)}, tlsCfg)
	go func() { <-ctx.Done(); a.mu.Lock(); a.resetLocked(); a.mu.Unlock(); srv.Close() }()
	e = srv.Serve(l)
	if errors.Is(e, http.ErrServerClosed) {
		return nil
	}
	return e
}
func fromPairFile(p string) (Pair, error) {
	var q Pair
	b, e := privateRegular(p, 2048)
	if e != nil {
		return q, e
	}
	if e = json.Unmarshal(b, &q); e != nil {
		return q, e
	}
	return q, validatePair(q)
}
func validatePair(p Pair) error {
	u, e := url.Parse(p.Endpoint)
	if e != nil || u.Scheme != "https" || u.User != nil || u.Path != "" || u.RawQuery != "" || u.Fragment != "" || !privateIP(u.Hostname()) || u.Port() == "" || p.Protocol != protocol {
		return errors.New("invalid private TLS endpoint")
	}
	h, e := base64.RawURLEncoding.DecodeString(p.Pin)
	if e != nil || len(h) != 32 {
		return errors.New("missing exact TLS fingerprint")
	}
	t, e := base64.RawURLEncoding.DecodeString(p.Token)
	if e != nil || len(t) != 24 {
		return errors.New("invalid pairing credential")
	}
	return nil
}

// Minimal SOCKS5 TCP dial to a local userspace Tailscale proxy. Never use an
// arbitrary proxy from the network or environment.
func socksDial(ctx context.Context, proxy, addr string) (net.Conn, error) {
	h, _, e := net.SplitHostPort(proxy)
	if e != nil || !net.ParseIP(h).IsLoopback() {
		return nil, errors.New("SOCKS5 must be loopback")
	}
	c, e := (&net.Dialer{Timeout: 5 * time.Second}).DialContext(ctx, "tcp", proxy)
	if e != nil {
		return nil, e
	}
	fail := func(e error) (net.Conn, error) { c.Close(); return nil, e }
	c.SetDeadline(time.Now().Add(5 * time.Second))
	if _, e = c.Write([]byte{5, 1, 0}); e != nil {
		return fail(e)
	}
	b := make([]byte, 2)
	if _, e = io.ReadFull(c, b); e != nil || b[0] != 5 || b[1] != 0 {
		return fail(errors.New("SOCKS no-auth rejected"))
	}
	h, p, e := net.SplitHostPort(addr)
	if e != nil || !privateIP(h) {
		return fail(errors.New("private endpoint required"))
	}
	ip := net.ParseIP(h).To4()
	n, e := strconv.Atoi(p)
	if e != nil || n < 1 || n > 65535 {
		return fail(errors.New("bad destination port"))
	}
	req := []byte{5, 1, 0, 1, ip[0], ip[1], ip[2], ip[3], byte(n >> 8), byte(n)}
	if _, e = c.Write(req); e != nil {
		return fail(e)
	}
	r := make([]byte, 4)
	if _, e = io.ReadFull(c, r); e != nil || r[0] != 5 || r[1] != 0 {
		return fail(errors.New("SOCKS connection rejected"))
	}
	size := 0
	switch r[3] {
	case 1:
		size = 4
	case 4:
		size = 16
	case 3:
		var z [1]byte
		if _, e = io.ReadFull(c, z[:]); e != nil {
			return fail(e)
		}
		size = int(z[0])
	default:
		return fail(errors.New("SOCKS address type"))
	}
	if _, e = io.ReadFull(c, make([]byte, size+2)); e != nil {
		return fail(e)
	}
	c.SetDeadline(time.Time{})
	return c, nil
}
func newClient(p Pair, proxy string) (*http.Client, error) {
	if e := validatePair(p); e != nil {
		return nil, e
	}
	cfg := &tls.Config{MinVersion: tls.VersionTLS13,
		// Trust the exact ephemeral certificate fingerprint from local physical pairing,
		// not the public CA namespace. No connection is accepted without this comparison.
		InsecureSkipVerify: true, VerifyConnection: func(cs tls.ConnectionState) error {
			if len(cs.PeerCertificates) != 1 || !equal(pin(cs.PeerCertificates[0].Raw), p.Pin) {
				return errors.New("assistance TLS fingerprint mismatch")
			}
			return nil
		}}
	tr := &http.Transport{TLSClientConfig: cfg, DisableCompression: true, MaxIdleConnsPerHost: 2, IdleConnTimeout: 10 * time.Second}
	if proxy != "" {
		tr.DialContext = func(ctx context.Context, _, addr string) (net.Conn, error) { return socksDial(ctx, proxy, addr) }
	}
	return &http.Client{Transport: tr, Timeout: 8 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return errors.New("redirect forbidden") }}, nil
}
func call(c *http.Client, p Pair, method, path string, body []byte) ([]byte, error) {
	req, e := http.NewRequest(method, p.Endpoint+path, strings.NewReader(string(body)))
	if e != nil {
		return nil, e
	}
	req.Header.Set("Authorization", "Bearer "+p.Token)
	if body != nil {
		req.Header.Set("Content-Type", "application/json")
	}
	res, e := c.Do(req)
	if e != nil {
		return nil, e
	}
	defer res.Body.Close()
	if res.StatusCode != 200 {
		return nil, fmt.Errorf("assistance service: HTTP %d", res.StatusCode)
	}
	b, e := io.ReadAll(io.LimitReader(res.Body, 2*1024*1024+1))
	if len(b) > 2*1024*1024 {
		return nil, errors.New("response exceeded limit")
	}
	return b, e
}
func client(args []string) error {
	fs := flag.NewFlagSet("client", flag.ContinueOnError)
	pairPath := fs.String("pair", "", "private pairing JSON file")
	proxy := fs.String("socks", "", "loopback userspace Tailscale SOCKS5")
	if e := fs.Parse(args); e != nil {
		return e
	}
	p, e := fromPairFile(*pairPath)
	if e != nil {
		return e
	}
	c, e := newClient(p, *proxy)
	if e != nil {
		return e
	}
	if fs.NArg() != 1 {
		return errors.New("one command required: connect, heartbeat, metrics, top, bottom, view, snapshot, input, disconnect, watch")
	}
	action := fs.Arg(0)
	method, path := "GET", ""
	var body []byte
	switch action {
	case "connect", "heartbeat", "view", "snapshot", "disconnect":
		method, path = "POST", "/"+action
	case "metrics":
		path = "/metrics"
	case "top", "bottom":
		path = "/frame/" + action
	case "input":
		method, path = "POST", "/input"
		body, e = io.ReadAll(io.LimitReader(os.Stdin, 1025))
		if e != nil || len(body) > 1024 {
			return errors.New("input JSON too large")
		}
	case "watch":
		// No routine images or files are retained; emit one bounded metrics summary per tick.
		s := bufio.NewWriter(os.Stdout)
		t := time.NewTicker(time.Second)
		defer t.Stop()
		for range t.C {
			b, e := call(c, p, "GET", "/metrics", nil)
			if e != nil {
				return e
			}
			s.Write(b)
			s.Flush()
		}
		return nil
	default:
		return errors.New("unsupported command")
	}
	data, e := call(c, p, method, path, body)
	if e != nil {
		return e
	}
	_, e = os.Stdout.Write(data)
	return e
}
func localStatus() error {
	b, e := os.ReadFile(filepath.Join(runtimeDir, "status"))
	if os.IsNotExist(e) {
		fmt.Println("Stopped")
		return nil
	}
	if e != nil {
		return e
	}
	_, e = os.Stdout.Write(b)
	return e
}
func localStop() error {
	if _, e := os.Stat(runtimeDir); os.IsNotExist(e) {
		return nil
	}
	return atomicWrite(runtimeDir, "stop", []byte("stop\n"))
}
func localPair() error {
	// Deliberately available only at the local UI/terminal, after local start.
	// Pairing JSON is removed once the first authenticated connection succeeds.
	b, e := os.ReadFile(filepath.Join(runtimeDir, "pair.json"))
	if e != nil {
		return errors.New("no pending local pairing")
	}
	_, e = os.Stdout.Write(b)
	return e
}
func main() {
	if len(os.Args) < 2 {
		fmt.Fprintln(os.Stderr, "usage: mikeos-assist serve|status|pair|stop|unpair|client")
		os.Exit(2)
	}
	var e error
	switch os.Args[1] {
	case "serve":
		e = serve(os.Args[2:])
	case "client":
		e = client(os.Args[2:])
	case "status":
		e = localStatus()
	case "pair":
		e = localPair()
	case "stop":
		e = localStop()
	case "unpair":
		e = localUnpair()
	default:
		e = errors.New("unsupported local command")
	}
	if e != nil {
		fmt.Fprintln(os.Stderr, e)
		os.Exit(1)
	}
}

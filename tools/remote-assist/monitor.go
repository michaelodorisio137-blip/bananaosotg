package main

import (
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"image"
	"image/jpeg"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"sync"
	"time"
)

const displayList = "/usr/libexec/banana/cast/display-list"

type panel struct {
	mu                     sync.Mutex
	rgb, encoded           []byte
	w, h                   int
	when                   time.Time
	signature              string
	dark, repeat           int
	frames, missed         uint64
	status                 string
	interval               time.Duration
	lastEvent              time.Time
	lastSeq, fbChanges     uint64
	lastSeqNS              int64
	lastFB                 uint32
	vblankHz, sampleCostMS float64
}
type Event struct {
	Time  time.Time `json:"time"`
	Kind  string    `json:"kind"`
	Panel string    `json:"panel,omitempty"`
}
type monitor struct {
	mu          sync.Mutex
	mode        int
	changed     chan struct{}
	top, bottom panel
	events      []Event
	metrics     map[string]any
	previousPID int
	prevCPU     [2]uint64
	workers     sync.WaitGroup
}

func newMonitor() *monitor {
	return &monitor{changed: make(chan struct{}, 1), metrics: make(map[string]any)}
}
func (m *monitor) SetMode(mode int) {
	m.mu.Lock()
	if m.mode == mode {
		m.mu.Unlock()
		return
	}
	m.mode = mode
	if mode == 0 {
		m.events = nil
		m.metrics = map[string]any{}
		m.previousPID = 0
		m.prevCPU = [2]uint64{}
		for _, p := range []*panel{&m.top, &m.bottom} {
			p.mu.Lock()
			p.rgb = nil
			p.encoded = nil
			p.when = time.Time{}
			p.signature = ""
			p.repeat = 0
			p.dark = 0
			p.frames = 0
			p.missed = 0
			p.lastSeq = 0
			p.lastSeqNS = 0
			p.lastFB = 0
			p.fbChanges = 0
			p.vblankHz = 0
			p.sampleCostMS = 0
			p.status = "Disconnected"
			p.mu.Unlock()
		}
	}
	m.mu.Unlock()
	select {
	case m.changed <- struct{}{}:
	default:
	}
}
func (m *monitor) modeNow() int { m.mu.Lock(); defer m.mu.Unlock(); return m.mode }
func (m *monitor) addEvent(k, p string) {
	m.mu.Lock()
	defer m.mu.Unlock()
	if m.mode == 0 {
		return
	}
	for i := len(m.events) - 1; i >= 0; i-- {
		if m.events[i].Kind == k && m.events[i].Panel == p && time.Since(m.events[i].Time) < 15*time.Second {
			return
		}
	}
	if len(m.events) >= 32 {
		m.events = append([]Event(nil), m.events[len(m.events)-31:]...)
	}
	m.events = append(m.events, Event{Time: time.Now(), Kind: k, Panel: p})
}
func (m *monitor) Snapshot() map[string]any {
	m.mu.Lock()
	out := map[string]any{"connection_mode": m.mode, "events": append([]Event(nil), m.events...), "actual_emulator_fps": nil}
	for k, v := range m.metrics {
		out[k] = v
	}
	m.mu.Unlock()
	for n, p := range map[string]*panel{"top": &m.top, "bottom": &m.bottom} {
		p.mu.Lock()
		out[n] = map[string]any{"status": p.status, "capture_frames": p.frames, "capture_intervals_missed": p.missed, "last_capture": p.when, "capture_interval_ms": p.interval.Milliseconds(), "approx_signature": p.signature, "possible_static_samples": p.repeat, "dark_samples": p.dark, "scanout_vblank_hz": p.vblankHz, "sampled_framebuffer_id_changes": p.fbChanges, "sample_cost_ms": p.sampleCostMS}
		p.mu.Unlock()
	}
	return out
}
func (m *monitor) Frame(which string) ([]byte, time.Time, error) {
	p := &m.top
	if which == "bottom" {
		p = &m.bottom
	}
	p.mu.Lock()
	defer p.mu.Unlock()
	if len(p.rgb) == 0 || time.Since(p.when) > 5*time.Second {
		return nil, time.Time{}, errors.New("no recent frame")
	}
	if len(p.encoded) > 0 {
		return append([]byte(nil), p.encoded...), p.when, nil
	}
	im := image.NewRGBA(image.Rect(0, 0, p.w, p.h))
	for i, j := 0, 0; i < len(p.rgb); i, j = i+3, j+4 {
		im.Pix[j] = p.rgb[i]
		im.Pix[j+1] = p.rgb[i+1]
		im.Pix[j+2] = p.rgb[i+2]
		im.Pix[j+3] = 255
	}
	var out bytes.Buffer
	if e := jpeg.Encode(&out, im, &jpeg.Options{Quality: 72}); e != nil {
		return nil, time.Time{}, e
	}
	p.encoded = out.Bytes()
	return append([]byte(nil), p.encoded...), p.when, nil
}

// Cheap coarse luminance bins: 16x12 spatial samples, not full-frame CRC.
func signature(b []byte, w, h int) (string, bool) {
	var q [192]byte
	dark := 0
	for y := 0; y < 12; y++ {
		for x := 0; x < 16; x++ {
			i := ((2*y+1)*h/24*w + (2*x+1)*w/32) * 3
			l := (int(b[i])*77 + int(b[i+1])*150 + int(b[i+2])*29) >> 8
			q[y*16+x] = byte(l / 16)
			if l < 16 {
				dark++
			}
		}
	}
	v := sha256.Sum256(q[:])
	return hex.EncodeToString(v[:8]), dark >= 185
}
func (m *monitor) ingest(which string, p *panel, b []byte, w, h int, interval time.Duration) {
	now := time.Now()
	sig, black := signature(b, w, h)
	m.mu.Lock()
	if m.mode == 0 {
		m.mu.Unlock()
		return
	}
	p.mu.Lock()
	if !p.when.IsZero() && now.Sub(p.when) > interval*2 {
		p.missed++
	}
	if sig == p.signature {
		p.repeat++
	} else {
		p.repeat = 0
	}
	if black {
		p.dark++
	} else {
		p.dark = 0
	}
	p.signature = sig
	p.rgb = append(p.rgb[:0], b...)
	p.encoded = nil
	p.w = w
	p.h = h
	p.when = now
	p.frames++
	p.status = "Receiving KMS samples"
	p.interval = interval
	dk, rp := p.dark, p.repeat
	emit := now.Sub(p.lastEvent) > 15*time.Second && (dk >= 3 || rp >= 8)
	if emit {
		p.lastEvent = now
	}
	p.mu.Unlock()
	m.mu.Unlock()
	if emit {
		if dk >= 3 {
			m.addEvent("possible_dark_image", which)
		} else if rp >= 8 {
			m.addEvent("possible_static_image", which)
		}
	}
}

var cardRe = regexp.MustCompile(`^/dev/dri/card[0-9]+$`)
var crtcRe = regexp.MustCompile(`^CRTC=([0-9]+)$`)

type display struct{ card, crtc string }

func parseDisplays(out, physicalTop string) (map[string]display, error) {
	if physicalTop != "DSI-1" && physicalTop != "DSI-2" {
		return nil, errors.New("unknown display mapping")
	}
	result := map[string]display{}
	for _, line := range strings.Split(out, "\n") {
		f := strings.Fields(line)
		if len(f) < 3 || !cardRe.MatchString(f[0]) || f[1] != "DSI-1" && f[1] != "DSI-2" {
			continue
		}
		n := crtcRe.FindStringSubmatch(f[2])
		if len(n) != 2 {
			continue
		}
		if n[1] == "0" {
			continue
		}
		which := "bottom"
		if f[1] == physicalTop {
			which = "top"
		}
		if _, ok := result[which]; ok {
			return nil, errors.New("ambiguous display mapping")
		}
		result[which] = display{f[0], n[1]}
	}
	if len(result) != 2 || result["top"] == result["bottom"] {
		return nil, errors.New("both physical panels must resolve distinctly")
	}
	return result, nil
}
func resolve(ctx context.Context) (map[string]display, error) {
	c, cancel := context.WithTimeout(ctx, 2*time.Second)
	defer cancel()
	b, e := exec.CommandContext(c, displayList).Output()
	if e != nil {
		return nil, e
	}
	top := os.Getenv("BANANA_TOP")
	if top == "" {
		top = "DSI-2"
	}
	return parseDisplays(string(b), top)
}
func captureSpec(mode int) (w, h, fps int) {
	if mode == 3 {
		return 640, 480, 1
	}
	if mode == 2 {
		return 320, 240, 5
	}
	return 32, 24, 1
}
func (m *monitor) capture(ctx context.Context, name string, p *panel, d display, mode int) {
	defer m.workers.Done()
	w, h, fps := captureSpec(mode)
	interval := time.Second / time.Duration(fps)
	ticker := time.NewTicker(interval)
	defer ticker.Stop()
	var cost time.Duration
	for {
		if ctx.Err() != nil {
			return
		}
		if cost > interval/4 || cost > 12*time.Millisecond {
			// Capture is not allowed to continuously occupy the device. Back off
			// if mapping/sampling consumed more than 25% of its requested interval.
			select {
			case <-ctx.Done():
				return
			case <-time.After(2 * interval):
			}
		}
		r, e := drmSample(d, w, h)
		if ctx.Err() != nil {
			return
		}
		if e != nil {
			p.mu.Lock()
			p.status = "Sample unavailable: " + e.Error()
			p.missed++
			p.mu.Unlock()
			m.addEvent("capture_unavailable", name)
		} else {
			cost = r.Cost
			m.ingest(name, p, r.RGB, w, h, interval)
			if ctx.Err() != nil || m.modeNow() == 0 {
				return
			}
			p.mu.Lock()
			if p.lastSeq > 0 && r.Seq > p.lastSeq && r.SeqNS > p.lastSeqNS {
				p.vblankHz = float64(r.Seq-p.lastSeq) * 1e9 / float64(r.SeqNS-p.lastSeqNS)
			}
			p.lastSeq = r.Seq
			p.lastSeqNS = r.SeqNS
			if p.lastFB != 0 && p.lastFB != r.FB {
				p.fbChanges++
			}
			p.lastFB = r.FB
			p.sampleCostMS = float64(cost) / float64(time.Millisecond)
			p.mu.Unlock()
		}
		select {
		case <-ctx.Done():
			return
		case <-ticker.C:
		}
	}
}
func readInt(path string, limit int64) (int64, bool) {
	f, e := os.Open(path)
	if e != nil {
		return 0, false
	}
	defer f.Close()
	b, e := io.ReadAll(io.LimitReader(f, limit))
	if e != nil {
		return 0, false
	}
	n, e := strconv.ParseInt(strings.TrimSpace(string(b)), 10, 64)
	return n, e == nil
}
func limitedText(path string, n int64) string {
	f, e := os.Open(path)
	if e != nil {
		return ""
	}
	defer f.Close()
	b, e := io.ReadAll(io.LimitReader(f, n))
	if e != nil {
		return ""
	}
	return string(b)
}
func (m *monitor) sampleNumeric() {
	if m.modeNow() == 0 {
		return
	}
	out := map[string]any{}
	freqs := []int64{}
	paths, _ := filepath.Glob("/sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq")
	for _, p := range paths {
		if n, b := readInt(p, 32); b && n >= 0 {
			freqs = append(freqs, n)
		}
	}
	out["cpu_frequency_khz"] = freqs
	g := []int64{}
	paths, _ = filepath.Glob("/sys/class/devfreq/*/cur_freq")
	for _, p := range paths {
		if strings.Contains(strings.ToLower(p), "gpu") {
			if n, b := readInt(p, 32); b && n >= 0 {
				g = append(g, n)
			}
		}
	}
	out["gpu_frequency_hz"] = g
	temps := []int64{}
	paths, _ = filepath.Glob("/sys/class/thermal/thermal_zone*/temp")
	for _, p := range paths {
		if n, b := readInt(p, 32); b {
			temps = append(temps, n)
		}
	}
	out["temperature_raw_millidegrees"] = temps
	xrun := 0
	audioAvail := []int64{}
	paths, _ = filepath.Glob("/proc/asound/card*/pcm*p/sub*/status")
	for _, p := range paths {
		s := limitedText(p, 1024)
		if strings.Contains(s, "XRUN") {
			xrun++
		}
		for _, l := range strings.Split(s, "\n") {
			f := strings.Fields(l)
			if len(f) == 2 && f[0] == "avail:" {
				if n, e := strconv.ParseInt(f[1], 10, 64); e == nil && n >= 0 {
					audioAvail = append(audioAvail, n)
				}
			}
		}
	}
	out["alsa_playback_xrun_states"] = xrun
	out["alsa_available_frames"] = audioAvail
	m.mu.Lock()
	previous := m.previousPID
	m.mu.Unlock()
	n, engine := findGameProcess("/proc", "/run/banana/game.pid", previous)
	running := n != 0
	out["game_running"] = running
	if running {
		out["game_engine"] = engine
		if engine == "retroarch" {
			addN64Metrics(out, n64MetricsDir, n, time.Now())
		}
	}
	addN64Exit(out, n64MetricsDir, time.Now())
	_, inputErr := os.Stat("/dev/uinput")
	out["input_device_present"] = inputErr == nil
	var total, idle uint64
	s := strings.SplitN(limitedText("/proc/stat", 1024), "\n", 2)[0]
	f := strings.Fields(s)
	if len(f) >= 5 && f[0] == "cpu" {
		for i, v := range f[1:] {
			if i >= 8 {
				break
			}
			x, e := strconv.ParseUint(v, 10, 64)
			if e != nil {
				break
			}
			total += x
			if i == 3 || i == 4 {
				idle += x
			}
		}
	}
	m.mu.Lock()
	if m.mode == 0 {
		m.mu.Unlock()
		return
	}
	oldpid := m.previousPID
	if running {
		m.previousPID = int(n)
	} else {
		m.previousPID = 0
	}
	if m.prevCPU[0] > 0 && total > m.prevCPU[0] && idle >= m.prevCPU[1] {
		d := total - m.prevCPU[0]
		di := idle - m.prevCPU[1]
		if di <= d {
			out["system_cpu_busy_percent"] = float64(d-di) * 100 / float64(d)
		}
	}
	m.prevCPU = [2]uint64{total, idle}
	m.metrics = out
	m.mu.Unlock()
	if oldpid != 0 && !running {
		m.addEvent("game_process_ended", "")
	}
	if xrun > 0 {
		m.addEvent("alsa_playback_xrun_state", "")
	}
}
func (m *monitor) Run(ctx context.Context) {
	var cancel context.CancelFunc
	defer func() {
		if cancel != nil {
			cancel()
		}
		m.workers.Wait()
	}()
	tick := time.NewTicker(time.Second)
	defer tick.Stop()
	current := 0
	var started time.Time
	for {
		select {
		case <-ctx.Done():
			return
		case <-m.changed:
		case <-tick.C:
		}
		mode := m.modeNow()
		// Renew grabbers periodically to catch mode/lease changes without modifying DRM.
		if mode != current || (mode > 0 && time.Since(started) > 30*time.Second) {
			if cancel != nil {
				cancel()
				m.workers.Wait()
				cancel = nil
			}
			current = mode
			started = time.Now()
			if mode > 0 {
				caps, e := resolve(ctx)
				if e != nil {
					for _, p := range []*panel{&m.top, &m.bottom} {
						p.mu.Lock()
						p.status = "Physical panel mapping unavailable"
						p.mu.Unlock()
					}
					m.addEvent("panel_mapping_unavailable", "")
				} else {
					c, x := context.WithCancel(ctx)
					cancel = x
					m.workers.Add(2)
					go m.capture(c, "top", &m.top, caps["top"], mode)
					go m.capture(c, "bottom", &m.bottom, caps["bottom"], mode)
				}
			}
		}
		if mode > 0 {
			m.sampleNumeric()
		}
	}
}

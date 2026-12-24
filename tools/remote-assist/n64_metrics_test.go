package main

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestN64Metrics(t *testing.T) {
	dir := t.TempDir()
	now := time.Unix(1780000000, 0)
	write := func(name, data string) {
		t.Helper()
		if err := os.WriteFile(filepath.Join(dir, name), []byte(data), 0600); err != nil {
			t.Fatal(err)
		}
	}
	g := fmt.Sprintf("1 %d 120 2 1025", now.Unix()) + strings.Repeat(" 240", 32)
	write("n64-geometry-v1", g)
	write("n64-timing-v1", fmt.Sprintf("1 %d 120 1000 45 30 60", now.Unix()))
	out := map[string]any{}
	addN64Metrics(out, dir, 120, now)
	if out["n64_emulated_vi_hz"] != float64(45) || out["n64_core_video_callbacks_hz"] != float64(30) || out["n64_emulation_speed_percent"] != float64(75) {
		t.Fatalf("bad timing: %v", out)
	}
	geo, ok := out["n64_geometry"].(map[string]int64)
	if !ok || geo["branch"] != 2 || geo["native_w"] != 240 {
		t.Fatal("geometry not parsed")
	}
	if _, ok := geo["pid"]; ok {
		t.Fatal("PID exposed")
	}
	for _, tc := range []struct {
		pid int
		at  time.Time
	}{{121, now}, {120, now.Add(21 * time.Second)}} {
		o := map[string]any{}
		addN64Metrics(o, dir, tc.pid, tc.at)
		if len(o) != 0 {
			t.Fatalf("accepted stale or wrong PID: %v", o)
		}
	}
	write("n64-timing-v1", fmt.Sprintf("1 %d 120 0 45 30 60", now.Unix()))
	out = map[string]any{}
	addN64Metrics(out, dir, 120, now)
	if _, ok := out["n64_emulated_vi_hz"]; ok {
		t.Fatal("zero time accepted")
	}
	if err := os.Chmod(filepath.Join(dir, "n64-geometry-v1"), 0644); err != nil {
		t.Fatal(err)
	}
	out = map[string]any{}
	addN64Metrics(out, dir, 120, now)
	if _, ok := out["n64_geometry"]; ok {
		t.Fatal("nonprivate geometry accepted")
	}
}

func TestGateAndExit(t *testing.T) {
	dir := t.TempDir()
	now := time.Unix(1780000000, 0)
	w := func(name, data string) {
		t.Helper()
		if err := os.WriteFile(filepath.Join(dir, name), []byte(data), 0600); err != nil {
			t.Fatal(err)
		}
	}
	w("n64-gate-v1", fmt.Sprintf("1 %d 120 16 120 20 92 72 1184 884 640 480 544 -408 7", now.Unix()))
	w("n64-exit-v1", fmt.Sprintf("1 %d 123 -11 0", now.Unix()))
	w("n64-clock-v1", fmt.Sprintf("1 %d 120 0 0 0 2 0 0 1500 0", now.Unix()))
	out := map[string]any{}
	addN64Metrics(out, dir, 120, now)
	addN64Exit(out, dir, now)
	g, ok := out["n64_gate"].(map[string]int64)
	if !ok || g["scissor_x0_q4"] != 92 || g["accepted"] != 20 {
		t.Fatalf("gate missing: %v", out)
	}
	c, ok := out["n64_clock"].(map[string]int64)
	if !ok || c["effective_count_per_op"] != 2 {
		t.Fatal("clock missing")
	}
	e, ok := out["n64_last_exit"].(map[string]int64)
	if !ok || e["signal"] != 11 || e["exit_code"] != -1 {
		t.Fatalf("exit missing: %v", out)
	}
	if _, ok = g["pid"]; ok {
		t.Fatal("PID exposed")
	}
	if _, ok = e["pid"]; ok {
		t.Fatal("PID exposed")
	}
	out = map[string]any{}
	addN64Metrics(out, dir, 121, now)
	if len(out) != 0 {
		t.Fatal("wrong process")
	}
	out = map[string]any{}
	addN64Exit(out, dir, now.Add(61*time.Second))
	if len(out) != 0 {
		t.Fatal("stale exit")
	}
	w("n64-exit-v1", fmt.Sprintf("1 %d 123 300 0", now.Unix()))
	out = map[string]any{}
	addN64Exit(out, dir, now)
	if len(out) != 0 {
		t.Fatal("invalid exit")
	}
	w("n64-clock-v1", fmt.Sprintf("1 %d 120 0 0 0 2 21 0 1500 0", now.Unix()))
	w("n64-gate-v1", fmt.Sprintf("1 %d 120 16 2 20 92 72 1184 884 640 480 544 -408 7", now.Unix()))
	out = map[string]any{}
	addN64Metrics(out, dir, 120, now)
	if len(out) != 0 {
		t.Fatal("invalid count")
	}
}

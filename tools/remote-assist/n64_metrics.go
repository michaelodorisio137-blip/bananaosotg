package main

import (
	"path/filepath"
	"strconv"
	"strings"
	"time"
)

const n64MetricsDir = "/run/banana/mikeos-assist"

var n64GeometryKeys = strings.Fields("version epoch_seconds pid branch flags native_w native_h texture_w texture_h vi_width vi_hres vi_vres vi_hstart vi_vstart vi_xadd vi_yadd src_x0 src_y0 src_x1 src_y1 dst_x0 dst_y0 dst_x1 dst_y1 scissor_x0_q4 scissor_y0_q4 scissor_x1_q4 scissor_y1_q4 canvas_w canvas_h canvas_x canvas_y canvas_src_x canvas_src_y canvas_scale out_w out_h")

// Owner-only regular file, never symlinks/FIFOs. Read exactly known signed
// decimal fields, bounded length, timestamp and matching current engine PID.
// No user names, paths, or arbitrary data are forwarded.
func readPrivateN64Numbers(path string, count int, now time.Time, maxAge int64) []int64 {
	b, err := privateRegular(path, 512)
	if err != nil {
		return nil
	}
	fields := strings.Fields(string(b))
	if len(fields) != count {
		return nil
	}
	values := make([]int64, count)
	for i, s := range fields {
		if len(s) > 12 || len(s) == 0 {
			return nil
		}
		n, err := strconv.ParseInt(s, 10, 64)
		if err != nil {
			return nil
		}
		values[i] = n
	}
	age := now.Unix() - values[1]
	if values[0] != 1 || values[2] < 2 || values[2] >= 1<<30 || age < -1 || age > maxAge {
		return nil
	}
	return values
}

func readN64Numbers(path string, count, pid int, now time.Time, maxAge int64) []int64 {
	v := readPrivateN64Numbers(path, count, now, maxAge)
	if len(v) != count || v[2] != int64(pid) {
		return nil
	}
	return v
}

// Exit is published by the trusted launcher after waitpid and may arrive
// after the executable has disappeared. The runtime directory is scoped to
// one authorized session. A short lifetime prevents confusing old exits.
func addN64Exit(out map[string]any, dir string, now time.Time) {
	v := readPrivateN64Numbers(filepath.Join(dir, "n64-exit-v1"), 5, now, 60)
	if len(v) != 5 || v[3] < -64 || v[3] > 255 || v[4] < 0 || v[4] > 64 {
		return
	}
	code, sig := v[3], int64(0)
	if code < 0 {
		sig, code = -code, -1
	}
	out["n64_last_exit"] = map[string]int64{"epoch_seconds": v[1], "exit_code": code, "signal": sig, "forwarded_signal": v[4]}
}

var n64GateKeys = strings.Fields("version epoch_seconds pid gate_mask attempts accepted scissor_x0_q4 scissor_y0_q4 scissor_x1_q4 scissor_y1_q4 vp_tx_q4 vp_ty_q4 vp_sx_q4 vp_sy_q4 matrix_flags")

func addN64Metrics(out map[string]any, dir string, pid int, now time.Time) {
	g := readN64Numbers(filepath.Join(dir, "n64-geometry-v1"), len(n64GeometryKeys), pid, now, 20)
	if len(g) == len(n64GeometryKeys) && g[3] >= 0 && g[3] <= 3 && g[4] >= 0 && g[4] <= 8191 {
		valid := true
		for _, v := range g[5:] {
			if v < -4294967295 || v > 4294967295 {
				valid = false
			}
		}
		if valid {
			geo := map[string]int64{}
			for i, k := range n64GeometryKeys {
				// Never send PID, even though matching is important locally.
				if i != 2 {
					geo[k] = g[i]
				}
			}
			out["n64_geometry"] = geo
		}
	}
	gate := readN64Numbers(filepath.Join(dir, "n64-gate-v1"), len(n64GateKeys), pid, now, 20)
	if len(gate) == len(n64GateKeys) && gate[3] >= 0 && gate[3] <= 255 && gate[4] >= 0 && gate[4] <= 1000000 && gate[5] >= 0 && gate[5] <= gate[4] && gate[14] >= 0 && gate[14] <= 7 {
		valid := true
		for _, v := range gate[6:14] {
			if v < -32768 || v > 16380 {
				valid = false
			}
		}
		if valid {
			m := map[string]int64{}
			for i, k := range n64GateKeys {
				if i != 2 {
					m[k] = gate[i]
				}
			}
			out["n64_gate"] = m
		}
	}
	clockKeys := strings.Fields("version epoch_seconds pid fullspeed count_per_op_option count_per_op_denom_option effective_count_per_op effective_count_per_op_denom count_per_scanline_override effective_count_per_scanline frame_duping")
	clock := readN64Numbers(filepath.Join(dir, "n64-clock-v1"), len(clockKeys), pid, now, 20)
	if len(clock) == len(clockKeys) && clock[3] >= 0 && clock[3] <= 1 && clock[10] >= 0 && clock[10] <= 1 && clock[7] >= 0 && clock[7] <= 20 {
		valid := true
		for _, v := range clock[4:10] {
			if v < 0 || v > 4294967295 {
				valid = false
			}
		}
		if valid {
			m := map[string]int64{}
			for i, k := range clockKeys {
				if i != 2 {
					m[k] = clock[i]
				}
			}
			out["n64_clock"] = m
		}
	}
	t := readN64Numbers(filepath.Join(dir, "n64-timing-v1"), 7, pid, now, 5)
	if len(t) == 7 && t[3] >= 700 && t[3] <= 5000 && t[4] >= 0 && t[4] <= 2000 && t[5] >= 0 && t[5] <= 2000 && (t[6] == 50 || t[6] == 60) {
		elapsed := float64(t[3])
		out["n64_emulated_vi_hz"] = float64(t[4]) * 1000 / elapsed
		out["n64_core_video_callbacks_hz"] = float64(t[5]) * 1000 / elapsed
		out["n64_expected_vi_hz"] = t[6]
		out["n64_emulation_speed_percent"] = float64(t[4]) * 100000 / elapsed / float64(t[6])
	}
}

package main

import (
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

// Strictly match shipped executable paths, not user-controlled process names,
// command lines, ROM paths, arguments, environment, or arbitrary file content.
var gameExecutables = map[string]string{
	"/usr/libexec/banana/retroarch-reflection-bin": "retroarch",
	"/usr/libexec/banana/retroarch-vulkan-bin":     "retroarch",
	"/usr/bin/bananafront":                         "bananafront",
	"/usr/bin/gameman":                             "gameman",
	"/usr/bin/t2mgba":                              "gba",
	"/usr/bin/rgds-mgba-vulkan":                    "gba",
	"/usr/bin/bananads":                            "ds",
	"/usr/bin/bananads-vulkan":                     "ds",
	"/usr/lib/azeez-n64/bin/mupen64plus":           "mupen",
}

func gameProcess(proc string, pid int) string {
	if pid < 2 || pid >= 1<<30 {
		return ""
	}
	p := filepath.Join(proc, strconv.Itoa(pid))
	exe, err := os.Readlink(filepath.Join(p, "exe"))
	if err != nil {
		return ""
	}
	kind := gameExecutables[exe]
	if kind == "" {
		return ""
	}
	// Inspect only the process state; reject zombies and stale marker PIDs.
	s := limitedText(filepath.Join(p, "stat"), 4096)
	i := strings.LastIndexByte(s, ')')
	if i < 0 || i+3 >= len(s) || s[i+1] != ' ' || s[i+3] != ' ' ||
		s[i+2] == 'Z' || s[i+2] == 'X' || s[i+2] == 'x' {
		return ""
	}
	return kind
}

// The old marker is only an optimization. MikeOS's actual RA launchers
// do not write it. Discover a running exact allowlisted binary with a bounded
// read-only scan and cache the PID; no process arguments are opened or sent.
func findGameProcess(proc string, marker string, previous int) (int, string) {
	if kind := gameProcess(proc, previous); kind != "" {
		return previous, kind
	}
	if n, ok := readInt(marker, 32); ok {
		if kind := gameProcess(proc, int(n)); kind != "" {
			return int(n), kind
		}
	}
	f, err := os.Open(proc)
	if err != nil {
		return 0, ""
	}
	defer f.Close()
	for count := 0; count < 2048; {
		entries, err := f.ReadDir(64)
		for _, e := range entries {
			count++
			if !e.IsDir() {
				continue
			}
			pid, err := strconv.Atoi(e.Name())
			if err != nil {
				continue
			}
			if kind := gameProcess(proc, pid); kind != "" {
				return pid, kind
			}
		}
		if err != nil || len(entries) == 0 {
			break
		}
	}
	return 0, ""
}

package main

import (
	"os"
	"path/filepath"
	"strconv"
	"testing"
)

func TestGameProcessDetection(t *testing.T) {
	proc := t.TempDir()
	marker := filepath.Join(proc, "game.pid")
	fake := func(pid int, exe, state string) {
		p := filepath.Join(proc, strconv.Itoa(pid))
		if err := os.Mkdir(p, 0700); err != nil {
			t.Fatal(err)
		}
		if err := os.Symlink(exe, filepath.Join(p, "exe")); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(filepath.Join(p, "stat"), []byte(strconv.Itoa(pid)+" (weird ) name) "+state+" 1 2 3"), 0600); err != nil {
			t.Fatal(err)
		}
	}
	fake(100, "/tmp/retroarch-vulkan-bin", "S")
	fake(101, "/usr/libexec/banana/retroarch-vulkan-bin", "Z")
	fake(102, "/usr/libexec/banana/retroarch-vulkan-bin", "S")
	if err := os.WriteFile(marker, []byte("100"), 0600); err != nil {
		t.Fatal(err)
	}
	pid, engine := findGameProcess(proc, marker, 101)
	if pid != 102 || engine != "retroarch" {
		t.Fatalf("found %d %s", pid, engine)
	}
	if err := os.RemoveAll(filepath.Join(proc, "102")); err != nil {
		t.Fatal(err)
	}
	if pid, engine = findGameProcess(proc, marker, 102); pid != 0 || engine != "" {
		t.Fatalf("stale %d %s", pid, engine)
	}
	fake(103, "/usr/bin/t2mgba", "R")
	if pid, engine = findGameProcess(proc, marker, 0); pid != 103 || engine != "gba" {
		t.Fatalf("standalone %d %s", pid, engine)
	}
}

package main

import (
	"errors"
	"testing"
)

func TestReadOnlyAtomicPropertyVisibility(t *testing.T) {
	calls := 0
	if err := enablePlaneProperties(func(cap drmCap) error {
		calls++
		if cap.Capability != 3 || cap.Value != 1 {
			t.Fatalf("unexpected capability: %+v", cap)
		}
		return nil
	}); err != nil || calls != 1 {
		t.Fatal(err, calls)
	}
	unsupported := errors.New("atomic unsupported")
	if err := enablePlaneProperties(func(drmCap) error { return unsupported }); !errors.Is(err, unsupported) {
		t.Fatal("must fail closed", err)
	}
}

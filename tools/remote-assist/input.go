//go:build linux

package main

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"os"
	"sync"
	"syscall"
	"time"
	"unsafe"
)

const (
	evSyn        = 0
	evKey        = 1
	evAbs        = 3
	uiDevCreate  = 0x5501
	uiDevDestroy = 0x5502
	uiSetEV      = 0x40045564
	uiSetKey     = 0x40045565
	uiSetABS     = 0x40045567
	keyShift     = 42
)

var keyboard = map[string]uint16{"ESC": 1, "1": 2, "2": 3, "3": 4, "4": 5, "5": 6, "6": 7, "7": 8, "8": 9, "9": 10, "0": 11, "MINUS": 12, "EQUAL": 13, "BACKSPACE": 14, "TAB": 15, "Q": 16, "W": 17, "E": 18, "R": 19, "T": 20, "Y": 21, "U": 22, "I": 23, "O": 24, "P": 25, "LEFTBRACE": 26, "RIGHTBRACE": 27, "ENTER": 28, "A": 30, "S": 31, "D": 32, "F": 33, "G": 34, "H": 35, "J": 36, "K": 37, "L": 38, "SEMICOLON": 39, "APOSTROPHE": 40, "GRAVE": 41, "BACKSLASH": 43, "Z": 44, "X": 45, "C": 46, "V": 47, "B": 48, "N": 49, "M": 50, "COMMA": 51, "DOT": 52, "SLASH": 53, "SPACE": 57, "UP": 103, "LEFT": 105, "RIGHT": 106, "DOWN": 108}
var gamepad = map[string]uint16{"PAD_A": 305, "PAD_B": 304, "PAD_X": 307, "PAD_Y": 308, "PAD_L": 310, "PAD_R": 311, "PAD_L2": 312, "PAD_R2": 313, "PAD_SELECT": 314, "PAD_START": 315, "PAD_L3": 317, "PAD_R3": 318, "PAD_UP": 544, "PAD_DOWN": 545, "PAD_LEFT": 546, "PAD_RIGHT": 547}
var axes = map[string]uint16{"LX": 0, "LY": 1, "RX": 3, "RY": 4}

type keyStroke struct {
	code  uint16
	shift bool
}

func textStroke(c byte) (keyStroke, bool) {
	if c >= 'a' && c <= 'z' {
		x, ok := keyboard[string(c-'a'+'A')]
		return keyStroke{x, false}, ok
	}
	if c >= 'A' && c <= 'Z' {
		x, ok := keyboard[string(c)]
		return keyStroke{x, true}, ok
	}
	if c >= '0' && c <= '9' {
		x, ok := keyboard[string(c)]
		return keyStroke{x, false}, ok
	}
	plain := " -=[];'\x60\\,./"
	names := []string{"SPACE", "MINUS", "EQUAL", "LEFTBRACE", "RIGHTBRACE", "SEMICOLON", "APOSTROPHE", "GRAVE", "BACKSLASH", "COMMA", "DOT", "SLASH"}
	shifted := "_+{}:\"~|<>?"
	for i, b := range []byte(plain) {
		if c == b {
			return keyStroke{keyboard[names[i]], false}, true
		}
	}
	for i, b := range []byte(shifted) {
		if c == b {
			return keyStroke{keyboard[names[i+1]], true}, true
		}
	}
	for i, b := range []byte("!@#$%^&*()") {
		if c == b {
			d := "1234567890"[i]
			return keyStroke{keyboard[string(d)], true}, true
		}
	}
	return keyStroke{}, false
}
func validate(c Command) error {
	switch c.Action {
	case "key":
		_, a := keyboard[c.Key]
		_, b := gamepad[c.Key]
		if (!a && !b) || c.Down == nil || c.Axis != "" || c.Text != "" || c.Value != 0 {
			return errors.New("unsupported key command")
		}
	case "axis":
		if _, ok := axes[c.Axis]; !ok || c.Value < -32767 || c.Value > 32767 || c.Key != "" || c.Text != "" || c.Down != nil {
			return errors.New("invalid axis")
		}
	case "type":
		if len(c.Text) < 1 || len(c.Text) > 128 || c.Key != "" || c.Axis != "" || c.Down != nil || c.Value != 0 {
			return errors.New("invalid text")
		}
		for _, b := range []byte(c.Text) {
			if _, ok := textStroke(b); !ok {
				return errors.New("only printable ASCII supported")
			}
		}
	case "release":
		if c.Key != "" || c.Text != "" || c.Axis != "" || c.Down != nil || c.Value != 0 {
			return errors.New("invalid release")
		}
	default:
		return errors.New("unknown input action")
	}
	return nil
}

type userDevice struct {
	f       *os.File
	pressed map[uint16]bool
	axis    map[uint16]int32
	lock    sync.Mutex
}

func ioctl(fd uintptr, cmd, arg uintptr) error {
	_, _, e := syscall.Syscall(syscall.SYS_IOCTL, fd, cmd, arg)
	if e != 0 {
		return e
	}
	return nil
}
func createUInput(name string, keys map[string]uint16, game bool) (*userDevice, error) {
	f, e := os.OpenFile("/dev/uinput", os.O_WRONLY|syscall.O_CLOEXEC, 0)
	if e != nil {
		return nil, e
	}
	closeErr := func(e error) (*userDevice, error) { f.Close(); return nil, e }
	if e = ioctl(f.Fd(), uiSetEV, evKey); e != nil {
		return closeErr(e)
	}
	for _, x := range keys {
		if e = ioctl(f.Fd(), uiSetKey, uintptr(x)); e != nil {
			return closeErr(e)
		}
	}
	if !game {
		if e = ioctl(f.Fd(), uiSetKey, keyShift); e != nil {
			return closeErr(e)
		}
	} else {
		if e = ioctl(f.Fd(), uiSetEV, evAbs); e != nil {
			return closeErr(e)
		}
		for _, x := range axes {
			if e = ioctl(f.Fd(), uiSetABS, uintptr(x)); e != nil {
				return closeErr(e)
			}
		}
	}
	// Legacy uinput_user_dev ABI: 80 byte name, input_id, ff_effects_max, four
	// arrays of ABS_MAX+1 int32 values. Linux ARM64 and x86_64 use same layout.
	var p bytes.Buffer
	var n [80]byte
	copy(n[:], name)
	p.Write(n[:])
	for _, x := range []uint16{3, 0x1209, 0x8765, 1} {
		binary.Write(&p, binary.LittleEndian, x)
	}
	binary.Write(&p, binary.LittleEndian, uint32(0))
	var max, min, fuzz, flat [64]int32
	if game {
		for _, x := range axes {
			max[x] = 32767
			min[x] = -32767
			flat[x] = 128
		}
	}
	for _, v := range [][64]int32{max, min, fuzz, flat} {
		binary.Write(&p, binary.LittleEndian, v)
	}
	if p.Len() != 1116 {
		return closeErr(errors.New("uinput ABI size mismatch"))
	}
	if n, e := f.Write(p.Bytes()); e != nil || n != p.Len() {
		return closeErr(errors.New("uinput setup write failed"))
	}
	if e = ioctl(f.Fd(), uiDevCreate, 0); e != nil {
		return closeErr(e)
	}
	return &userDevice{f: f, pressed: make(map[uint16]bool), axis: make(map[uint16]int32)}, nil
}

type inputEvent struct {
	Sec   int64
	Usec  int64
	Type  uint16
	Code  uint16
	Value int32
}

func (d *userDevice) event(typ, code uint16, val int32) error {
	x := inputEvent{Type: typ, Code: code, Value: val}
	if unsafe.Sizeof(x) != 24 {
		return errors.New("Linux input_event ABI mismatch")
	}
	if e := binary.Write(d.f, binary.LittleEndian, x); e != nil {
		return e
	}
	if typ == evKey {
		if val == 0 {
			delete(d.pressed, code)
		} else {
			d.pressed[code] = true
		}
	}
	if typ == evAbs {
		d.axis[code] = val
	}
	return nil
}
func (d *userDevice) sync() error { return d.event(evSyn, 0, 0) }
func (d *userDevice) key(k uint16, down bool) error {
	v := int32(0)
	if down {
		v = 1
	}
	if e := d.event(evKey, k, v); e != nil {
		return e
	}
	return d.sync()
}
func (d *userDevice) release() {
	for k := range d.pressed {
		_ = d.event(evKey, k, 0)
	}
	for k := range d.axis {
		_ = d.event(evAbs, k, 0)
	}
	_ = d.sync()
}
func (d *userDevice) close() { d.release(); _ = ioctl(d.f.Fd(), uiDevDestroy, 0); _ = d.f.Close() }

type virtualInput struct{ k, g *userDevice }

func newInput() (inputDevice, error) {
	k, e := createUInput("MikeOS Remote Keyboard", keyboard, false)
	if e != nil {
		return nil, e
	}
	g, e := createUInput("MikeOS Remote Controller", gamepad, true)
	if e != nil {
		k.close()
		return nil, e
	}
	time.Sleep(250 * time.Millisecond) // hotplug enumeration before first events
	return &virtualInput{k, g}, nil
}
func (v *virtualInput) Apply(c Command) error {
	if e := validate(c); e != nil {
		return e
	}
	switch c.Action {
	case "key":
		if k, ok := keyboard[c.Key]; ok {
			return v.k.key(k, *c.Down)
		}
		return v.g.key(gamepad[c.Key], *c.Down)
	case "axis":
		if e := v.g.event(evAbs, axes[c.Axis], c.Value); e != nil {
			return e
		}
		return v.g.sync()
	case "release":
		v.Release()
		return nil
	case "type":
		v.k.release()
		for _, b := range []byte(c.Text) {
			if _, e := os.Stat(runtimeDir + "/stop"); e == nil {
				v.Release()
				return errors.New("local stop requested")
			}
			k, _ := textStroke(b)
			if k.shift {
				if e := v.k.key(keyShift, true); e != nil {
					return e
				}
			}
			if e := v.k.key(k.code, true); e != nil {
				return e
			}
			time.Sleep(6 * time.Millisecond)
			if e := v.k.key(k.code, false); e != nil {
				return e
			}
			if k.shift {
				if e := v.k.key(keyShift, false); e != nil {
					return e
				}
			}
			time.Sleep(6 * time.Millisecond)
		}
		return nil
	}
	return fmt.Errorf("invalid command")
}
func (v *virtualInput) Release() { v.k.release(); v.g.release() }
func (v *virtualInput) Close()   { v.k.close(); v.g.close() }

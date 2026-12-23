//go:build linux

// Read-only KMS scanout sampling. No DRM master, modesetting, GPU draw,
// framebuffer writes, new surfaces, or emulation-thread hooks.
package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"os"
	"runtime"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unsafe"
)

type drmMode struct {
	Clock                                                                                        uint32
	HDisplay, HSyncStart, HSyncEnd, HTotal, HSkew, VDisplay, VSyncStart, VSyncEnd, VTotal, VScan uint16
	VRefresh, Flags, Type                                                                        uint32
	Name                                                                                         [32]byte
}
type drmCrtc struct {
	Connectors                        uint64
	Count, ID, FB, X, Y, Gamma, Valid uint32
	Mode                              drmMode
}
type drmPlaneRes struct {
	Ptr   uint64
	Count uint32
	Pad   uint32
}
type drmPlane struct {
	ID, CRTC, FB, Possible, Gamma, Count uint32
	Formats                              uint64
}
type drmPropList struct {
	IDs, Values          uint64
	Count, ID, Type, Pad uint32
}
type drmProp struct {
	Values, Enum           uint64
	ID, Flags              uint32
	Name                   [32]byte
	CountValues, CountEnum uint32
}
type drmFB struct {
	ID, W, H, Format, Flags   uint32
	Handles, Pitches, Offsets [4]uint32
	Modifiers                 [4]uint64
}
type drmPrime struct {
	Handle, Flags uint32
	FD            int32
}
type drmClose struct{ Handle, Pad uint32 }
type drmCap struct{ Capability, Value uint64 }
type drmSeq struct {
	ID, Active uint32
	Sequence   uint64
	NS         int64
}

const (
	drmModePlaneObject = 0xeeeeeeee
	drmModifiers       = 1 << 1
	drmInterlaced      = 1
)

func ioc(dir, typ, nr, size uintptr) uintptr { return dir<<30 | typ<<8 | nr | size<<16 }
func drmReadWrite(fd uintptr, n uintptr, p unsafe.Pointer, size uintptr) error {
	return ioctl(fd, ioc(3, 'd', n, size), uintptr(p))
}
func drmWrite(fd uintptr, n uintptr, p unsafe.Pointer, size uintptr) error {
	return ioctl(fd, ioc(1, 'd', n, size), uintptr(p))
}
func fourcc(s string) uint32 { return binary.LittleEndian.Uint32([]byte(s)) }

type pixelLayout struct {
	w, h, pitch, offset, bpp int
	format                   uint32
}

func fbLayout(f drmFB) (pixelLayout, error) {
	var l pixelLayout
	if f.W < 1 || f.H < 1 || f.W > 2048 || f.H > 2048 || f.Flags&drmInterlaced != 0 || f.Handles[0] == 0 {
		return l, errors.New("unsupported framebuffer dimensions, privilege or interlace")
	}
	for i := 1; i < 4; i++ {
		if f.Handles[i] != 0 || f.Pitches[i] != 0 || f.Offsets[i] != 0 {
			return l, errors.New("multi-plane format not sampled")
		}
	}
	if f.Modifiers[0] != 0 {
		return l, errors.New("nonlinear scanout modifier not sampled")
	}
	bpp := 0
	switch f.Format {
	case fourcc("XR24"), fourcc("AR24"), fourcc("XB24"), fourcc("AB24"):
		bpp = 4
	case fourcc("RG24"), fourcc("BG24"):
		bpp = 3
	case fourcc("RG16"), fourcc("BG16"):
		bpp = 2
	default:
		return l, errors.New("unsupported scanout pixel format")
	}
	if f.Pitches[0] < f.W*uint32(bpp) || f.Pitches[0] > 32768 || f.Offsets[0] > 32*1024*1024 {
		return l, errors.New("invalid scanout pitch/offset")
	}
	l = pixelLayout{int(f.W), int(f.H), int(f.Pitches[0]), int(f.Offsets[0]), bpp, f.Format}
	if l.offset+l.pitch*l.h > 64*1024*1024 {
		return l, errors.New("scanout exceeds map bound")
	}
	return l, nil
}

type planeLayout struct{ sx, sy, sw, sh, dx, dy, dw, dh, rotation, mw, mh int }

func planeGeometry(props map[string]uint64, crtc drmCrtc, fb pixelLayout) (planeLayout, error) {
	var p planeLayout
	if crtc.Valid != 1 || crtc.Mode.HDisplay < 1 || crtc.Mode.VDisplay < 1 || crtc.Mode.HDisplay > 2048 || crtc.Mode.VDisplay > 2048 {
		return p, errors.New("invalid active CRTC")
	}
	req := []string{"SRC_X", "SRC_Y", "SRC_W", "SRC_H", "CRTC_X", "CRTC_Y", "CRTC_W", "CRTC_H"}
	for _, k := range req {
		if _, ok := props[k]; !ok {
			return p, errors.New("plane geometry unavailable")
		}
	}
	for _, k := range req[:4] {
		if props[k]&65535 != 0 || props[k]>>16 > 4096 {
			return p, errors.New("fractional or invalid plane source")
		}
	}
	p = planeLayout{sx: int(props["SRC_X"] >> 16), sy: int(props["SRC_Y"] >> 16), sw: int(props["SRC_W"] >> 16), sh: int(props["SRC_H"] >> 16), dx: int(int32(props["CRTC_X"])), dy: int(int32(props["CRTC_Y"])), dw: int(props["CRTC_W"]), dh: int(props["CRTC_H"]), rotation: 1, mw: int(crtc.Mode.HDisplay), mh: int(crtc.Mode.VDisplay)}
	if r, ok := props["rotation"]; ok {
		p.rotation = int(r)
	}
	if p.rotation != 1 && p.rotation != 2 && p.rotation != 4 && p.rotation != 8 {
		return p, errors.New("unsupported reflection/rotation")
	}
	if p.sw < 1 || p.sh < 1 || p.sx+p.sw > fb.w || p.sy+p.sh > fb.h || p.dw < 1 || p.dh < 1 || p.dw > 4096 || p.dh > 4096 || p.dx < -4096 || p.dx > 4096 || p.dy < -4096 || p.dy > 4096 {
		return p, errors.New("geometry outside bounded scanout")
	}
	return p, nil
}
func pixel(b []byte, l pixelLayout, x, y int) (byte, byte, byte) {
	i := l.offset + y*l.pitch + x*l.bpp
	switch l.format {
	case fourcc("XR24"), fourcc("AR24"), fourcc("RG24"):
		return b[i+2], b[i+1], b[i]
	case fourcc("XB24"), fourcc("AB24"), fourcc("BG24"):
		return b[i], b[i+1], b[i+2]
	default:
		v := binary.LittleEndian.Uint16(b[i : i+2])
		r := byte(((v >> 11) & 31) * 255 / 31)
		g := byte(((v >> 5) & 63) * 255 / 63)
		bl := byte((v & 31) * 255 / 31)
		if l.format == fourcc("BG16") {
			r, bl = bl, r
		}
		return r, g, bl
	}
}
func samplePixels(b []byte, l pixelLayout, p planeLayout, w, h int) ([]byte, error) {
	if len(b) < l.offset+l.pitch*l.h || w < 1 || h < 1 || w > 640 || h > 480 {
		return nil, errors.New("sample shape invalid")
	}
	out := make([]byte, w*h*3)
	// Letterbox the actual physical CRTC aspect into requested sample dimensions.
	ow, oh := w, h
	if w*p.mh > h*p.mw {
		ow = h * p.mw / p.mh
	} else {
		oh = w * p.mh / p.mw
	}
	if ow < 1 || oh < 1 {
		return nil, errors.New("aspect sample invalid")
	}
	left, top := (w-ow)/2, (h-oh)/2
	for y := 0; y < oh; y++ {
		for x := 0; x < ow; x++ {
			tx := (2*x+1)*p.mw/(2*ow) - p.dx
			ty := (2*y+1)*p.mh/(2*oh) - p.dy
			if tx < 0 || tx >= p.dw || ty < 0 || ty >= p.dh {
				continue
			}
			sx, sy := 0, 0
			switch p.rotation {
			case 1:
				sx = tx * p.sw / p.dw
				sy = ty * p.sh / p.dh
			case 2:
				sx = p.sw - 1 - ty*p.sw/p.dh
				sy = tx * p.sh / p.dw
			case 4:
				sx = p.sw - 1 - tx*p.sw/p.dw
				sy = p.sh - 1 - ty*p.sh/p.dh
			case 8:
				sx = ty * p.sw / p.dh
				sy = p.sh - 1 - tx*p.sh/p.dw
			}
			r, g, bl := pixel(b, l, p.sx+sx, p.sy+sy)
			i := ((top+y)*w + left + x) * 3
			out[i] = r
			out[i+1] = g
			out[i+2] = bl
		}
	}
	return out, nil
}
func drmPlaneProps(fd uintptr, id uint32) (map[string]uint64, error) {
	q := drmPropList{ID: id, Type: drmModePlaneObject}
	if e := drmReadWrite(fd, 0xb9, unsafe.Pointer(&q), unsafe.Sizeof(q)); e != nil {
		return nil, e
	}
	if q.Count == 0 || q.Count > 128 {
		return nil, errors.New("unexpected plane properties")
	}
	ids := make([]uint32, q.Count)
	vals := make([]uint64, q.Count)
	q.IDs = uint64(uintptr(unsafe.Pointer(&ids[0])))
	q.Values = uint64(uintptr(unsafe.Pointer(&vals[0])))
	if e := drmReadWrite(fd, 0xb9, unsafe.Pointer(&q), unsafe.Sizeof(q)); e != nil {
		return nil, e
	}
	runtime.KeepAlive(ids)
	runtime.KeepAlive(vals)
	if int(q.Count) > len(ids) {
		return nil, errors.New("plane properties changed")
	}
	out := map[string]uint64{}
	for i := 0; i < int(q.Count); i++ {
		r := drmProp{ID: ids[i]}
		if e := drmReadWrite(fd, 0xaa, unsafe.Pointer(&r), unsafe.Sizeof(r)); e != nil {
			return nil, e
		}
		out[strings.TrimRight(string(r.Name[:]), "\x00")] = vals[i]
	}
	return out, nil
}

// DRM_CLIENT_CAP_ATOMIC exposes SRC_* and CRTC_* object properties.
// This is a per-file read visibility capability, not a modeset or DRM master.
func enablePlaneProperties(set func(drmCap) error) error {
	return set(drmCap{Capability: 3, Value: 1})
}
func onePlane(fd uintptr, crtc uint32) (drmPlane, map[string]uint64, error) {
	if e := enablePlaneProperties(func(cap drmCap) error {
		return drmWrite(fd, 0x0d, unsafe.Pointer(&cap), unsafe.Sizeof(cap))
	}); e != nil {
		return drmPlane{}, nil, fmt.Errorf("atomic property visibility unavailable: %w", e)
	}
	q := drmPlaneRes{}
	if e := drmReadWrite(fd, 0xb5, unsafe.Pointer(&q), unsafe.Sizeof(q)); e != nil {
		return drmPlane{}, nil, e
	}
	if q.Count < 1 || q.Count > 128 {
		return drmPlane{}, nil, errors.New("unexpected DRM plane count")
	}
	ids := make([]uint32, q.Count)
	q.Ptr = uint64(uintptr(unsafe.Pointer(&ids[0])))
	if e := drmReadWrite(fd, 0xb5, unsafe.Pointer(&q), unsafe.Sizeof(q)); e != nil {
		return drmPlane{}, nil, e
	}
	runtime.KeepAlive(ids)
	if int(q.Count) > len(ids) {
		return drmPlane{}, nil, errors.New("plane count changed")
	}
	var found drmPlane
	for _, id := range ids[:q.Count] {
		p := drmPlane{ID: id}
		if e := drmReadWrite(fd, 0xb6, unsafe.Pointer(&p), unsafe.Sizeof(p)); e != nil {
			return drmPlane{}, nil, e
		}
		if p.CRTC != crtc || p.FB == 0 {
			continue
		}
		if found.ID != 0 {
			return drmPlane{}, nil, errors.New("multiple active planes; exact composite unavailable")
		}
		found = p
	}
	if found.ID == 0 {
		return drmPlane{}, nil, errors.New("no active plane")
	}
	props, e := drmPlaneProps(fd, found.ID)
	if e != nil {
		return drmPlane{}, nil, e
	}
	if t, ok := props["type"]; ok && t != 1 {
		return drmPlane{}, nil, errors.New("non-primary plane not sampled")
	}
	return found, props, nil
}
func gemCloseUnique(fd uintptr, handles [4]uint32) {
	seen := map[uint32]bool{}
	for _, h := range handles {
		if h != 0 && !seen[h] {
			seen[h] = true
			c := drmClose{Handle: h}
			_ = drmWrite(fd, 0x09, unsafe.Pointer(&c), unsafe.Sizeof(c))
		}
	}
}
func readyRead(fd int) bool {
	var set syscall.FdSet
	if fd < 0 || fd >= 1024 {
		return false
	}
	set.Bits[fd/64] |= int64(1) << uint(fd%64)
	t := syscall.Timeval{}
	n, e := syscall.Select(fd+1, &set, nil, nil, &t)
	return e == nil && n > 0
}
func dmaSync(fd int, flags uint64) error {
	return ioctl(uintptr(fd), ioc(1, 'b', 0, unsafe.Sizeof(flags)), uintptr(unsafe.Pointer(&flags)))
}

type sampleResult struct {
	RGB   []byte
	FB    uint32
	Seq   uint64
	SeqNS int64
	Cost  time.Duration
}

func drmSample(d display, w, h int) (sampleResult, error) {
	start := time.Now()
	var out sampleResult
	if !cardRe.MatchString(d.card) {
		return out, errors.New("invalid DRM card")
	}
	n, e := strconv.ParseUint(d.crtc, 10, 32)
	if e != nil || n == 0 {
		return out, errors.New("invalid CRTC")
	}
	f, e := os.OpenFile(d.card, os.O_RDONLY|syscall.O_CLOEXEC, 0)
	if e != nil {
		return out, e
	}
	defer f.Close()
	fd := f.Fd()
	crtc := drmCrtc{ID: uint32(n)}
	if e = drmReadWrite(fd, 0xa1, unsafe.Pointer(&crtc), unsafe.Sizeof(crtc)); e != nil {
		return out, e
	}
	plane, props, e := onePlane(fd, uint32(n))
	if e != nil {
		return out, e
	}
	fb := drmFB{ID: plane.FB}
	if e = drmReadWrite(fd, 0xce, unsafe.Pointer(&fb), unsafe.Sizeof(fb)); e != nil {
		return out, e
	}
	defer gemCloseUnique(fd, fb.Handles)
	l, e := fbLayout(fb)
	if e != nil {
		return out, e
	}
	p, e := planeGeometry(props, crtc, l)
	if e != nil {
		return out, e
	}
	prime := drmPrime{Handle: fb.Handles[0], Flags: syscall.O_CLOEXEC, FD: -1}
	if e = drmReadWrite(fd, 0x2d, unsafe.Pointer(&prime), unsafe.Sizeof(prime)); e != nil || prime.FD < 0 {
		return out, errors.New("read-only DMA-BUF export failed")
	}
	dm := int(prime.FD)
	defer syscall.Close(dm)
	size, e := syscall.Seek(dm, 0, 2)
	need := l.offset + l.pitch*l.h
	if e != nil || size < int64(need) || size > 64*1024*1024 {
		return out, errors.New("unbounded DMA-BUF size")
	}
	// Never intentionally wait on an unsignaled writer; skip this sample.
	if !readyRead(dm) {
		return out, errors.New("scanout writer busy")
	}
	b, e := syscall.Mmap(dm, 0, need, syscall.PROT_READ, syscall.MAP_SHARED)
	if e != nil {
		return out, e
	}
	defer syscall.Munmap(b)
	if e = dmaSync(dm, 1); e != nil {
		return out, fmt.Errorf("DMA sync start: %w", e)
	}
	rgb, err := samplePixels(b, l, p, w, h)
	endErr := dmaSync(dm, 5)
	if err != nil {
		return out, err
	}
	if endErr != nil {
		return out, endErr
	}
	// Detect buffer/mode changes during sampling; discard potentially torn frames.
	again := drmPlane{ID: plane.ID}
	if e = drmReadWrite(fd, 0xb6, unsafe.Pointer(&again), unsafe.Sizeof(again)); e != nil || again.FB != plane.FB || again.CRTC != plane.CRTC {
		return out, errors.New("scanout changed during sample")
	}
	out.RGB = rgb
	out.FB = plane.FB
	out.Cost = time.Since(start)
	seq := drmSeq{ID: uint32(n)}
	if e = drmReadWrite(fd, 0x3b, unsafe.Pointer(&seq), unsafe.Sizeof(seq)); e == nil && seq.Active != 0 {
		out.Seq = seq.Sequence
		out.SeqNS = seq.NS
	}
	return out, nil
}

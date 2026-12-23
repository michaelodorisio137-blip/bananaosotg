package main

import (
	"crypto/ed25519"
	"crypto/tls"
	"crypto/x509"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"syscall"
)

const privateDir = "/data/banana/mikeos-assist-private"
const identityFile = "mikeos-assist-private-identity.json"
const pairedFile = "mikeos-assist-private-paired"

type identity struct {
	Certificate []byte `json:"certificate"`
	SecretKey   []byte `json:"secret_key"`
	Token       string `json:"token"`
}

func privateRegular(path string, limit int64) ([]byte, error) {
	f, e := os.OpenFile(path, os.O_RDONLY|syscall.O_NOFOLLOW|syscall.O_NONBLOCK, 0)
	if e != nil {
		return nil, e
	}
	defer f.Close()
	st, e := f.Stat()
	if e != nil {
		return nil, e
	}
	sys, ok := st.Sys().(*syscall.Stat_t)
	if !ok || int(sys.Uid) != os.Geteuid() || !st.Mode().IsRegular() || st.Mode().Perm()&0077 != 0 {
		return nil, errors.New("private file ownership or mode invalid")
	}
	b, e := io.ReadAll(io.LimitReader(f, limit+1))
	if e != nil || int64(len(b)) > limit {
		return nil, errors.New("private file invalid size")
	}
	return b, nil
}
func verifyPrivateDir(dir string) error {
	if e := os.Mkdir(dir, 0700); e != nil && !os.IsExist(e) {
		return e
	}
	st, e := os.Lstat(dir)
	if e != nil {
		return e
	}
	sys, ok := st.Sys().(*syscall.Stat_t)
	if !ok || int(sys.Uid) != os.Geteuid() || !st.IsDir() || st.Mode().Perm()&0077 != 0 {
		return errors.New("pairing storage is not owner-only; refusing to write credentials")
	}
	return nil
}
func loadIdentity(dir string) (tls.Certificate, string, string, bool, error) {
	if e := verifyPrivateDir(dir); e != nil {
		return tls.Certificate{}, "", "", false, e
	}
	path := filepath.Join(dir, identityFile)
	b, e := privateRegular(path, 4096)
	if os.IsNotExist(e) {
		cert, pin, e := makeTLS()
		if e != nil {
			return cert, "", "", false, e
		}
		token, e := randomCode(24)
		if e != nil {
			return cert, "", "", false, e
		}
		id := identity{Certificate: cert.Certificate[0], SecretKey: []byte(cert.PrivateKey.(ed25519.PrivateKey)), Token: token}
		data, e := json.Marshal(id)
		if e != nil {
			return cert, "", "", false, e
		}
		if e = atomicWrite(dir, identityFile, data); e != nil {
			return cert, "", "", false, e
		}
		// Refuse filesystems that do not enforce owner-only modes.
		if _, e = privateRegular(path, 4096); e != nil {
			_ = os.Remove(path)
			return cert, "", "", false, e
		}
		return cert, pin, token, false, nil
	}
	if e != nil {
		return tls.Certificate{}, "", "", false, e
	}
	var id identity
	if e = json.Unmarshal(b, &id); e != nil {
		return tls.Certificate{}, "", "", false, e
	}
	if len(id.SecretKey) != ed25519.PrivateKeySize {
		return tls.Certificate{}, "", "", false, errors.New("invalid stored private identity")
	}
	token, e := base64.RawURLEncoding.DecodeString(id.Token)
	if e != nil || len(token) != 24 {
		return tls.Certificate{}, "", "", false, errors.New("invalid stored pairing token")
	}
	cert, e := x509.ParseCertificate(id.Certificate)
	if e != nil {
		return tls.Certificate{}, "", "", false, e
	}
	k := ed25519.PrivateKey(id.SecretKey)
	pub, ok := cert.PublicKey.(ed25519.PublicKey)
	if !ok || !pub.Equal(k.Public()) {
		return tls.Certificate{}, "", "", false, errors.New("stored certificate and key mismatch")
	}
	paired := false
	if _, e := privateRegular(filepath.Join(dir, pairedFile), 64); e == nil {
		paired = true
	} else if !os.IsNotExist(e) {
		return tls.Certificate{}, "", "", false, e
	}
	return tls.Certificate{Certificate: [][]byte{id.Certificate}, PrivateKey: k}, pin(id.Certificate), id.Token, paired, nil
}
func checkSharingGuard() error {
	// The existing SMB daemon forces root identity. POSIX permissions alone
	// cannot protect this secret from its share. Never persist on /data until
	// the share configuration vetoes the entire private subtree and credentials.
	b, e := os.ReadFile("/usr/libexec/banana/share")
	if e != nil {
		return e
	}
	if !containsVeto(string(b)) {
		return errors.New("private pairing sharing guard missing; refusing to persist credentials")
	}
	// If sharing was already started, require the actually running configuration
	// to have its veto too; a patched script alone is not proof.
	if b, e = os.ReadFile("/run/banana/ksmbd.conf"); e == nil && !containsVeto(string(b)) {
		return errors.New("restart file sharing before persistent pairing")
	}
	return nil
}
func containsVeto(s string) bool {
	const marker = "/*mikeos-assist-private/"
	const wildcard = "/*mikeos-assist-private-*"
	// Require both tokens on the same veto-files line.
	for _, line := range splitLines(s) {
		if has(line, "veto files =") && has(line, marker) && has(line, wildcard) {
			return true
		}
	}
	return false
}
func splitLines(s string) []string {
	var result []string
	for i := 0; i < len(s); {
		j := i
		for j < len(s) && s[j] != '\n' {
			j++
		}
		result = append(result, s[i:j])
		i = j + 1
	}
	return result
}
func has(s, sub string) bool {
	for i := 0; i+len(sub) <= len(s); i++ {
		if s[i:i+len(sub)] == sub {
			return true
		}
	}
	return false
}
func localUnpair() error {
	if _, e := os.Stat(runtimeDir); e == nil {
		return errors.New("disconnect first, then remove pairing")
	}
	if _, e := os.Stat(privateDir); os.IsNotExist(e) {
		return nil
	}
	if e := verifyPrivateDir(privateDir); e != nil {
		return e
	}
	for _, n := range []string{identityFile, pairedFile} {
		if e := os.Remove(filepath.Join(privateDir, n)); e != nil && !os.IsNotExist(e) {
			return fmt.Errorf("pair removal failed: %w", e)
		}
	}
	return nil
}

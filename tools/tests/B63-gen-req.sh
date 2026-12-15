#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Regenerate ../fleet/test-requests/B63.md from the lane sysroot.
set -eu
cd /Users/ariya/eden-os/wt/B63
OUT=/Users/ariya/eden-os/out/B63
REQ=/Users/ariya/eden-os/fleet/test-requests/B63.md
TMP=$OUT/B63.md.new
mkdir -p "$OUT"
{
	cat <<'EOF'
# B63 requests - Homebrew breadth 6: the real CLT story (CANON Phase 2)

Goal: the arm64 image itself ships the developer tools earlier Homebrew lanes
had to stage from the probe - /Library/Developer/CommandLineTools (clang, ld,
ar, ranlib, nm, strip, dsymutil + SDK), /usr/bin proxies for them,
/usr/bin/make (GNU make from the tree's gmake source) and /usr/bin/install -
then `brew install --build-from-source hello` runs with no CLT/make staging,
plus the B51 installer/ripgrep/doctor/nice regression.

## History
- r1 (BULKTEST, 11:48): FAIL probes 0/1, 13 checks. Root causes: CLT tools
  dyld /opt/homebrew libs; no /usr/bin/cc; nice missing in the baseline;
  installer rejects git; uid-501 T dir missing; confstr EIO.
- r2 (BULKTEST3, 11:53): installer PASS (git shim also at /usr/local/bin/git;
  8 installer/pin checks), ripgrep bottle install PASS; still FAIL: CLT tools
  dyld /opt/homebrew/opt/{zstd,openssl@3} (load commands name Homebrew paths),
  /var/folders/<2> missing (mkdir EACCES for uid 501), confstr EIO.

## r3
- CLT: Homebrew load commands rewritten to /usr/local/lib/<name> (the
  original paths have no header space for a longer one) and
  libzstd/libssl/libcrypto shipped there.
- TMPDIR: the probe creates the shared /var/folders/<2-char> dir 0755
  root:wheel before ravyn-userdirs runs as uid 501 (dirhelper should create
  it; C63 owns that fix, requested in fleet/progress/C63.md). confstr EIO is
  reported as a named base gap (libsystem dirhelper), not a B63 failure.
- Expect `^B63-GATE-OK$`.
- Cold boot: HFS free space and an explicit virtio-net NIC (serial mode adds
  no NIC; the gate brings en0 up and falls back to the documented QEMU
  user-net addresses 10.0.2.15/24 gw 10.0.2.2 dns 10.0.2.3).

```req
ready: yes
mode: serial
hfs_free_mb: 4096
timeout_s: 3600
warm: no
extra_qemu: -netdev user,id=net0 -device virtio-net-pci,netdev=net0
artifacts:
EOF
	tools/tests/B63-req-list.sh
	cat <<'EOF'
probes:
  /usr/local/bin/B63-probe.sh gate => ^B63-GATE-OK$
```
EOF
} > "$TMP"
mv "$TMP" "$REQ"
echo "wrote $REQ ($(wc -l < "$REQ") lines)"

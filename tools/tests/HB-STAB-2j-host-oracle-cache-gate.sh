#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-STAB-2j-host-oracle-cache-gate.sh
# Verification gate for STAB-2j: Aqua-session host oracle cache & headless reuse.
#
# Verifies:
#   (a) Aqua session detection works on host (and detects headless/detached context)
#   (b) Cache refresh in Aqua session stores <id>.log + <id>.sha and refuses hash-conflict overwrite
#   (c) Headless run-host --cache-key reuses cached reference and passes compare; cache miss fails loudly
#   (d) Corrupt, tampered, or stale cache fails loudly
#   (e) Real CoreMIDI-1 oracle probe refreshes cache in Aqua, reuses it headless, and compares green vs EdenOS arm64
#
# Usage:
#   sh tools/tests/HB-STAB-2j-host-oracle-cache-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-STAB-2j-host-oracle-cache"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "STAB-2j-host-oracle-cache" "$@"

ORACLE="$GATE_ROOT/tools/tests/diff-oracle.sh"
COREMIDI_PROBE="$GATE_ROOT/tools/tests/apitests/coremidi/coremidi_parity_test.c"
COREMIDI_GATE="$GATE_ROOT/tools/tests/HB-APP-FF-coremidi-gate.sh"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$ORACLE" ] || gate_die "Missing diff-oracle.sh: $ORACLE"
[ -f "$COREMIDI_PROBE" ] || gate_die "Missing CoreMIDI probe: $COREMIDI_PROBE"
[ -f "$COREMIDI_GATE" ] || gate_die "Missing CoreMIDI gate: $COREMIDI_GATE"

FAILS=0
emit_check() {
    _key="$1"
    _val="$2"
    echo "CHECK ${_key}: ${_val}"
    if [ "$_val" != "1" ]; then
        FAILS=$((FAILS + 1))
    fi
}

# ---------------------------------------------------------------------------
# (a) Aqua session detection on host
# ---------------------------------------------------------------------------
gate_info "(a) Checking Aqua session detection"
_aqua_host=0
if gate_is_aqua_session; then
    _aqua_host=1
fi
emit_check "aqua_detect_host" "$_aqua_host"

_headless_override=0
if ! EDEN_ORACLE_FORCE_HEADLESS=1 sh "$ORACLE" is-aqua; then
    _headless_override=1
fi
emit_check "aqua_detect_headless_override" "$_headless_override"

# ---------------------------------------------------------------------------
# (b) Cache refresh in Aqua session & hash-conflict refusal
# ---------------------------------------------------------------------------
gate_info "(b) Testing Aqua cache refresh and probe-hash conflict protection"
UNIT_DIR="$GATE_OUT/unit"
UNIT_CACHE="$UNIT_DIR/oracle-cache"
rm -rf "$UNIT_DIR"
mkdir -p "$UNIT_DIR" "$UNIT_CACHE"

SYNTH_V1="$UNIT_DIR/synth_probe_v1.c"
SYNTH_V2="$UNIT_DIR/synth_probe_v2.c"
cat > "$SYNTH_V1" <<'EOF'
#include <stdio.h>
int main(void) {
    printf("CHECK synth.alpha: 42\n");
    printf("CHECK synth.beta: ok\n");
    return 0;
}
EOF
cat > "$SYNTH_V2" <<'EOF'
#include <stdio.h>
int main(void) {
    printf("CHECK synth.alpha: 99\n");
    printf("CHECK synth.beta: changed\n");
    return 0;
}
EOF

SYNTH_AQUA_OUT="$UNIT_DIR/synth_aqua.out"
_cache_populate=0
if gate_diff_host --cache-key SYNTH-TEST-1 --cache-dir "$UNIT_CACHE" "$SYNTH_V1" "$SYNTH_AQUA_OUT" -- -std=c11; then
    if [ -f "$UNIT_CACHE/SYNTH-TEST-1.log" ] && [ -f "$UNIT_CACHE/SYNTH-TEST-1.sha" ]; then
        _cache_populate=1
    fi
fi
emit_check "cache_aqua_populate" "$_cache_populate"

_expected_sha=$(shasum -a 256 "$SYNTH_V1" | awk '{print $1}')
_stored_sha=$(tr -d '[:space:]' < "$UNIT_CACHE/SYNTH-TEST-1.sha" 2>/dev/null || true)
_sha_match=0
[ "$_expected_sha" = "$_stored_sha" ] && _sha_match=1
emit_check "cache_sha_match" "$_sha_match"

_conflict_refused=0
_conflict_err="$UNIT_DIR/conflict.err"
if ! EDEN_ORACLE_CACHE_DIR="$UNIT_CACHE" sh "$ORACLE" run-host --cache-key SYNTH-TEST-1 "$SYNTH_V2" "$UNIT_DIR/conflict.out" -- -std=c11 >"$UNIT_DIR/conflict.stdout" 2>"$_conflict_err"; then
    if grep -q "HOST-ORACLE-CACHE CONFLICT for SYNTH-TEST-1" "$_conflict_err"; then
        _after_sha=$(tr -d '[:space:]' < "$UNIT_CACHE/SYNTH-TEST-1.sha" 2>/dev/null || true)
        [ "$_after_sha" = "$_expected_sha" ] && _conflict_refused=1
    fi
fi
emit_check "cache_refuse_hash_overwrite" "$_conflict_refused"

# ---------------------------------------------------------------------------
# (c) Headless reuse & compare pass; cache miss fails loudly
# ---------------------------------------------------------------------------
gate_info "(c) Testing headless cache reuse, compare, and loud cache miss"
SYNTH_HEADLESS_OUT="$UNIT_DIR/synth_headless.out"
SYNTH_HEADLESS_LOG="$UNIT_DIR/synth_headless.run.log"
_headless_reuse=0
if EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$UNIT_CACHE" \
    sh "$ORACLE" run-host --cache-key SYNTH-TEST-1 "$SYNTH_V1" "$SYNTH_HEADLESS_OUT" -- -std=c11 >"$SYNTH_HEADLESS_LOG" 2>&1; then
    if grep -q "DIFF-ORACLE \[host-cache\]: reused SYNTH-TEST-1" "$SYNTH_HEADLESS_LOG" \
        && cmp -s "$SYNTH_AQUA_OUT" "$SYNTH_HEADLESS_OUT"; then
        _headless_reuse=1
    fi
fi
emit_check "headless_cache_reuse" "$_headless_reuse"

_headless_compare=0
if gate_diff_compare "$SYNTH_HEADLESS_OUT" "$SYNTH_AQUA_OUT" "STAB-2j-synth-headless"; then
    _headless_compare=1
fi
emit_check "headless_cache_compare" "$_headless_compare"

_miss_fails=0
_miss_err="$UNIT_DIR/miss.err"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$UNIT_CACHE" \
    sh "$ORACLE" run-host --cache-key MISSING-KEY-99 "$SYNTH_V1" "$UNIT_DIR/miss.out" -- -std=c11 >"$UNIT_DIR/miss.stdout" 2>"$_miss_err"; then
    if grep -q "HOST-ORACLE-CACHE MISS for MISSING-KEY-99" "$_miss_err"; then
        _miss_fails=1
    fi
fi
emit_check "headless_cache_miss_fails" "$_miss_fails"

# ---------------------------------------------------------------------------
# (d) Corrupt, tampered, or stale cache fails loudly
# ---------------------------------------------------------------------------
gate_info "(d) Testing corrupt, tampered, and stale cache rejection"

# d1: corrupt log (garbage / 0 CHECK lines)
cp -f "$UNIT_CACHE/SYNTH-TEST-1.sha" "$UNIT_CACHE/CORRUPT-LOG-1.sha"
printf 'not a valid oracle log\n' > "$UNIT_CACHE/CORRUPT-LOG-1.log"
_corrupt_fails=0
_corrupt_err="$UNIT_DIR/corrupt.err"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$UNIT_CACHE" \
    sh "$ORACLE" run-host --cache-key CORRUPT-LOG-1 "$SYNTH_V1" "$UNIT_DIR/corrupt.out" -- -std=c11 >"$UNIT_DIR/corrupt.stdout" 2>"$_corrupt_err"; then
    if grep -q "HOST-ORACLE-CACHE CORRUPT for CORRUPT-LOG-1" "$_corrupt_err"; then
        _corrupt_fails=1
    fi
fi
emit_check "corrupt_log_fails" "$_corrupt_fails"

# d2: tampered log (valid CHECK line mutated after caching -> integrity digest mismatch)
cp -f "$UNIT_CACHE/SYNTH-TEST-1.sha" "$UNIT_CACHE/TAMPER-LOG-1.sha"
cp -f "$UNIT_CACHE/SYNTH-TEST-1.log.sha256" "$UNIT_CACHE/TAMPER-LOG-1.log.sha256"
sed 's/42/43/' "$UNIT_CACHE/SYNTH-TEST-1.log" > "$UNIT_CACHE/TAMPER-LOG-1.log"
_tamper_fails=0
_tamper_err="$UNIT_DIR/tamper.err"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$UNIT_CACHE" \
    sh "$ORACLE" run-host --cache-key TAMPER-LOG-1 "$SYNTH_V1" "$UNIT_DIR/tamper.out" -- -std=c11 >"$UNIT_DIR/tamper.stdout" 2>"$_tamper_err"; then
    if grep -q "HOST-ORACLE-CACHE CORRUPT for TAMPER-LOG-1" "$_tamper_err"; then
        _tamper_fails=1
    fi
fi
emit_check "tampered_log_fails" "$_tamper_fails"

# d3: stale probe hash (probe modified relative to cached .sha)
_stale_fails=0
_stale_err="$UNIT_DIR/stale.err"
if ! EDEN_ORACLE_FORCE_HEADLESS=1 EDEN_ORACLE_CACHE_DIR="$UNIT_CACHE" \
    sh "$ORACLE" run-host --cache-key SYNTH-TEST-1 "$SYNTH_V2" "$UNIT_DIR/stale.out" -- -std=c11 >"$UNIT_DIR/stale.stdout" 2>"$_stale_err"; then
    if grep -q "HOST-ORACLE-CACHE STALE for SYNTH-TEST-1" "$_stale_err"; then
        _stale_fails=1
    fi
fi
emit_check "stale_sha_fails" "$_stale_fails"

# ---------------------------------------------------------------------------
# (e) Real CoreMIDI-1 oracle: Aqua cache refresh -> headless reuse -> Eden arm64 compare
# ---------------------------------------------------------------------------
gate_info "(e) Refreshing real CoreMIDI-1 oracle cache in Aqua and reusing headless"
COREMIDI_AQUA_OUT="$GATE_OUT/coremidi_aqua.out"
COREMIDI_HOST_OUT="$GATE_OUT/coremidi_headless_cached.out"
REAL_CACHE_DIR=$(gate_oracle_cache_dir)

if gate_is_aqua_session; then
    gate_diff_host_cached "APP-FF-COREMIDI-1" "$COREMIDI_PROBE" "$COREMIDI_AQUA_OUT" -- \
        -std=c11 -fblocks -Wall -Wextra -Wno-deprecated-declarations \
        -isysroot "$HOST_SDK" -framework CoreMIDI -framework CoreFoundation
fi

_coremidi_headless_ok=0
if ( EDEN_ORACLE_FORCE_HEADLESS=1 gate_diff_host_cached "APP-FF-COREMIDI-1" "$COREMIDI_PROBE" "$COREMIDI_HOST_OUT" -- \
    -std=c11 -fblocks -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" -framework CoreMIDI -framework CoreFoundation ); then
    if grep -q "^FAILS=0$" "$COREMIDI_HOST_OUT" \
        && grep -q "^HB-APP-FF-COREMIDI-PROBE-DONE$" "$COREMIDI_HOST_OUT" \
        && [ -f "$REAL_CACHE_DIR/APP-FF-COREMIDI-1.log" ] \
        && [ -f "$REAL_CACHE_DIR/APP-FF-COREMIDI-1.sha" ]; then
        _coremidi_headless_ok=1
    fi
fi
emit_check "coremidi_headless_cache_reuse" "$_coremidi_headless_ok"

if [ -f "$COREMIDI_AQUA_OUT" ]; then
    _coremidi_self_cmp=0
    if gate_diff_compare "$COREMIDI_HOST_OUT" "$COREMIDI_AQUA_OUT" "STAB-2j-COREMIDI-host-cache"; then
        _coremidi_self_cmp=1
    fi
    emit_check "coremidi_host_cache_compare" "$_coremidi_self_cmp"
fi

if [ "$GATE_HOST_ONLY" = "1" ]; then
    echo "FAILS=$FAILS"
    [ "$FAILS" -eq 0 ] || gate_die "Host-only STAB-2j checks failed (FAILS=$FAILS)"
    gate_info "HOST-ONLY PASS (cache_dir=$REAL_CACHE_DIR)"
    exit 0
fi

find_qemu() {
    _bin="$1"
    if [ -n "${EDEN_QEMU_BIN:-}" ] && [ -x "$EDEN_QEMU_BIN" ]; then
        printf '%s\n' "$EDEN_QEMU_BIN"
        return 0
    fi
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            printf '%s\n' "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    if [ -n "${EDEN_EDK2_FD:-}" ] && [ -f "$EDEN_EDK2_FD" ]; then
        printf '%s\n' "$EDEN_EDK2_FD"
        return 0
    fi
    if [ -n "${LADDER_FW:-}" ] && [ -f "$LADDER_FW" ]; then
        printf '%s\n' "$LADDER_FW"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            printf '%s\n' "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

run_coremidi_arm64_qemu() {
    _esp="$1"
    _hfs="$2"
    _outdir="$3"
    _timeout="$4"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"
    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:10]
timeout = float(timeout_s)

cmd = [
    qemu,
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
    "-bios", bios,
    "-drive", f"if=none,id=esp,format=raw,file={esp}",
    "-device", "virtio-blk-device,drive=esp",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs}",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-rng-device",
    "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
    "-serial", "stdio",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"STAB_2J_COREMIDI_END_RC=(\d+)")
login_re = re.compile(r"(?:^|\n)[^\n]*login:\s*$")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore").replace("\r", "")
            if not logged_in and ("login:" in text):
                logged_in = True
                login_pos = text.rfind("login:")
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.8)
                cmd_line = "sh /usr/local/bin/HB-APP-FF-coremidi-gate.sh --guest; echo STAB_2J_COREMIDI_END_RC=$?\n"
                proc.stdin.write(cmd_line.encode("utf-8"))
                proc.stdin.flush()
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
            if "cannot mount root" in text or "panic(" in text:
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

parity_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-FF-COREMIDI-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-FF-COREMIDI-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
if not done or "HB-APP-FF-COREMIDI-PASS" not in clean or "STAB_2J_COREMIDI_END_RC=0" not in clean:
    print(f"STAB-2j-QEMU-FAIL [arm64] done={done} elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
print(f"STAB-2j-QEMU-PASS [arm64] elapsed={elapsed:.1f}s checks={len(parity_lines)} log={clean_path}")
PY
}

for _a in $GATE_ARCHES; do
    if [ "$_a" != "arm64" ]; then
        gate_die "STAB-2j QEMU gate supports arm64 HVF only (got --arch $_a)"
    fi
    gate_arch_vars "$_a"
    _outdir="$GATE_OUT/$_a"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-FF-COREMIDI-probe"

    gate_info "[$_a] Verifying CoreMIDI.framework and building arm64 probe"
    gate_verify_bin "$_a" "$EDEN_SYSROOT/System/Library/Frameworks/CoreMIDI.framework/Versions/A/CoreMIDI"
    xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -std=c11 -fblocks -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -framework CoreMIDI -framework CoreFoundation \
        "$COREMIDI_PROBE" -o "$_probe_bin"
    gate_verify_bin "$_a" "$_probe_bin"

    gate_info "[$_a] Staging CoreMIDI probe and building cold boot image"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-FF-COREMIDI-probe"
    cp -f "$COREMIDI_GATE" "$EDEN_SYSROOT/usr/local/bin/HB-APP-FF-coremidi-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-FF-COREMIDI-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-FF-coremidi-gate.sh"

    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_a] Booting arm64 HVF and comparing against headless-cached host oracle"
    run_coremidi_arm64_qemu "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$COREMIDI_HOST_OUT" "$_outdir/eden.out" "STAB-2j-COREMIDI-$_a"
    emit_check "coremidi_eden_arm64_compare" "1"
done

echo "FAILS=$FAILS"
[ "$FAILS" -eq 0 ] || gate_die "STAB-2j gate failed (FAILS=$FAILS)"
gate_info "ALL PASS (arches=$GATE_ARCHES)"

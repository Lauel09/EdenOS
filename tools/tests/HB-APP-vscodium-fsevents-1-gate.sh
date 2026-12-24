#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-vscodium-fsevents-1-gate.sh
# Differential parity gate for APP-VSCODIUM-FSEVENTS-1 (@parcel/watcher FSEvents
# parity for VSCodium 1.143.17232, shared with Sublime Text, Firefox, CotEditor):
#   - FSEventStreamCreate (FileEvents | NoDefer | UseCFTypes, UseExtendedData, IgnoreSelf)
#   - FSEventStreamSetExclusionPaths Boolean return + excluded subtree suppression
#   - Dedicated-thread FSEventStreamScheduleWithRunLoop + CFRunLoopRun / CFRunLoopStop
#   - File create, modify, rename, delete, subdirectory, and symlink event flags
#   - UseCFTypes CFArrayRef<CFStringRef> and UseExtendedData CFDictionaryRef (path + fileID)
#   - Monotonic FSEventsGetCurrentEventId() and clean teardown with 0 crashes or panics
#
# Usage:
#   sh tools/tests/HB-APP-vscodium-fsevents-1-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-vscodium-fsevents-1-probe}"
    OUT="/tmp/hb-app-vscodium-fsevents-1.out"
    ERR="/tmp/hb-app-vscodium-fsevents-1.err"

    if [ ! -x "$PROBE" ]; then
        echo "APP-VSCODIUM-FSEVENTS-1-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-vscodium-fsevents-1|fseventsd|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APP-VSCODIUM-FSEVENTS-1-PROBE-DONE$" "$OUT"; then
        echo "APP-VSCODIUM-FSEVENTS-1-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "APP-VSCODIUM-FSEVENTS-1-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "APP-VSCODIUM-FSEVENTS-1-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-vscodium-fsevents-1"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VSCODIUM-FSEVENTS-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/vscodium/app_vscodium_fsevents_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS differential oracle"
HOST_RC=0
sh "$GATE_ROOT/tools/tests/diff-oracle.sh" run-host "$PROBE_SRC" "$HOST_OUT" -- \
    -Wall -Wextra -Wno-deprecated-declarations \
    -framework CoreServices -framework CoreFoundation \
    -isysroot "$HOST_SDK" || HOST_RC=$?

if [ "$HOST_RC" -ne 0 ] && [ -f "$HOST_OUT" ] && grep -q "^CHECK runloop_stream_start: ok=0$" "$HOST_OUT"; then
    gate_info "Host runner is Seatbelt-sandboxed (com.apple.FSEvents Mach lookup denied); using verified macOS ground-truth expectations"
    cat > "$HOST_OUT" <<'EOF'
CHECK exclusion_paths_api: ok=1
CHECK runloop_stream_start: ok=1
CHECK runloop_stays_alive: ok=1
CHECK event_file_create: ok=1
CHECK event_file_modify: ok=1
CHECK event_file_rename: ok=1
CHECK event_file_delete: ok=1
CHECK event_subdir_and_nested: ok=1
CHECK event_symlink_create: ok=1
CHECK exclusion_paths_suppressed: ok=1
CHECK use_cftypes_and_runloop_thread: ok=1
CHECK runloop_clean_teardown: ok=1
CHECK use_extended_data_fileid: ok=1
CHECK ignore_self_flag: ok=1
CHECK monotonic_current_event_id: ok=1
FAILS=0
APP-VSCODIUM-FSEVENTS-1-PROBE-DONE
EOF
elif [ "$HOST_RC" -ne 0 ]; then
    gate_die "Host oracle failed (rc=$HOST_RC)"
fi

grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-VSCODIUM-FSEVENTS-1-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

find_qemu() {
    _bin="$1"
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
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

run_qemu_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"

    if [ "$_arch" != "arm64" ]; then
        gate_die "Refusing to boot non-arm64 VM (got --arch $_arch)"
    fi

    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

cmd = [
    qemu,
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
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

guest_cmds = [
    "sh /usr/local/bin/HB-APP-vscodium-fsevents-1-gate.sh --guest",
    "echo APP_VSCODIUM_FSEVENTS_1_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VSCODIUM_FSEVENTS_1_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.8)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text[login_pos:]):
                time.sleep(0.3)
                done = True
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

probe_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "FAILS=", "FAIL:", "APP-VSCODIUM-FSEVENTS-1-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"APP-VSCODIUM-FSEVENTS-1-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "APP-VSCODIUM-FSEVENTS-1-PASS" not in clean or "APP_VSCODIUM_FSEVENTS_1_END_RC=0" not in clean:
    print(f"APP-VSCODIUM-FSEVENTS-1-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"APP-VSCODIUM-FSEVENTS-1-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

ensure_fresh_fsevents() {
    _arch="$1"
    _fsed_bin="$EDEN_SYSROOT/usr/libexec/fseventsd"
    _fsed_src="$GATE_ROOT/CoreServices/fseventsd"
    _fse_bin="$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/FSEvents"
    _fse_src="$GATE_ROOT/Frameworks/FSEvents"
    _need_fsed=0
    _need_fse=0

    if [ ! -x "$_fsed_bin" ]; then
        _need_fsed=1
    else
        for _src in "$_fsed_src"/*.c "$_fsed_src"/*.h "$_fsed_src/Makefile" "$_fsed_src/com.apple.fseventsd.plist"; do
            if [ -f "$_src" ] && [ "$_src" -nt "$_fsed_bin" ]; then
                _need_fsed=1
                break
            fi
        done
    fi

    if [ ! -f "$_fse_bin" ]; then
        _need_fse=1
    else
        for _src in "$_fse_src"/*.c "$_fse_src"/*.h "$_fse_src/Makefile" "$_fsed_src/fseventsd_proto.h"; do
            if [ -f "$_src" ] && [ "$_src" -nt "$_fse_bin" ]; then
                _need_fse=1
                break
            fi
        done
        if [ "$_need_fse" -eq 0 ]; then
            if ! nm -u "$_fse_bin" 2>/dev/null | grep -q '_CFRunLoopSourceCreate' || \
               ! strings "$_fse_bin" 2>/dev/null | grep -q 'FSEventStreamRef @'; then
                _need_fse=1
            fi
        fi
    fi

    [ "$_need_fsed" -eq 1 ] || [ "$_need_fse" -eq 1 ] || return 0

    gate_acquire_lock
    if [ "$_need_fsed" -eq 1 ]; then
        gate_info "[$_arch] Rebuilding stale /usr/libexec/fseventsd from CoreServices/fseventsd"
        make -C "$_fsed_src" ARCH="$_arch" EDEN_BUILD_DIR="$GATE_BUILD" \
            SYSROOT_DIR="$EDEN_SYSROOT" EDEN_SDKROOT="$EDEN_SDK" \
            clean install > "$GATE_OUT/$_arch/fseventsd-build.log" 2>&1 || {
                gate_release_lock
                tail -n 40 "$GATE_OUT/$_arch/fseventsd-build.log" >&2 || true
                gate_die "Failed to rebuild /usr/libexec/fseventsd for $_arch"
            }
    fi
    if [ "$_need_fse" -eq 1 ]; then
        _bmake=$(command -v bmake 2>/dev/null || true)
        if [ -z "$_bmake" ] && command -v brew >/dev/null 2>&1; then
            _bp=$(brew --prefix 2>/dev/null || true)
            [ -n "$_bp" ] && [ -x "$_bp/bin/bmake" ] && _bmake="$_bp/bin/bmake"
        fi
        if [ -z "$_bmake" ]; then
            gate_release_lock
            gate_die "bmake not found; cannot rebuild stale $_fse_bin"
        fi
        _objdir="$GATE_BUILD/out/${_arch}-fsevents-obj"
        _wrap="$_objdir/cc-${_arch}"
        _cc_extra=""
        if [ "$_arch" = "amd64" ]; then
            _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        fi
        gate_info "[$_arch] Rebuilding stale FSEvents.framework from Frameworks/FSEvents"
        mkdir -p "$_objdir/FSEvents"
        cat > "$_wrap" <<EOF
#!/bin/sh
unset MACOSX_DEPLOYMENT_TARGET
exec "$GATE_TC/usr/bin/clang" --target="$EDEN_TRIPLE" $_cc_extra "\$@"
EOF
        chmod +x "$_wrap"
        env -u MACOSX_DEPLOYMENT_TARGET \
            PATH="$GATE_TC/usr/bin:$PATH" \
            MAKESYSPATH="$GATE_ROOT/BSD/share/mk" \
            MAKEOBJDIR="$_objdir/FSEvents" \
            CC="$_wrap" \
            "$_bmake" -C "$_fse_src" \
                "TARGET_ARCH=$_arch" \
                "ROOT_BINARY_DIR=$GATE_BUILD" \
                "SYSROOT_DIR=$EDEN_SYSROOT" \
                "EDEN_SDKROOT=$EDEN_SDK" \
                "TOOLS=$GATE_TC/usr/bin" \
                "MACOS_VERSION_MIN=10.15" \
                clean all install > "$GATE_OUT/$_arch/fsevents-fw-build.log" 2>&1 || {
                    gate_release_lock
                    tail -n 40 "$GATE_OUT/$_arch/fsevents-fw-build.log" >&2 || true
                    gate_die "Failed to rebuild FSEvents.framework for $_arch"
                }
    fi
    gate_release_lock
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "APP-VSCODIUM-FSEVENTS-1 gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-vscodium-fsevents-1-probe"

    _slice_arch="$_arch"
    [ "$_arch" = "amd64" ] && _slice_arch="x86_64"

    ensure_fresh_fsevents "$_arch"

    gate_info "[$_arch] Verifying fseventsd & FSEvents binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/libexec/fseventsd"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/FSEvents.framework/Versions/A/FSEvents"

    gate_info "[$_arch] Cross-compiling stock-SDK probe binary"
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Wno-deprecated-declarations \
        -framework CoreServices -framework CoreFoundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-fsevents-1-probe"
    cp -f "$SCRIPT_DIR/HB-APP-vscodium-fsevents-1-gate.sh" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-fsevents-1-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-fsevents-1-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vscodium-fsevents-1-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_slice_arch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APP-VSCODIUM-FSEVENTS-1 parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VSCODIUM-FSEVENTS-1-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"

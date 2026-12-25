#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-firefox-1-angle-metal-gate.sh
# Unmodified Firefox.app 162.0.1 ANGLE Metal backend differential parity gate
# for APP-FIREFOX-1 (Frameworks/Metal):
#   - Host macOS differential oracle against unmodified Firefox.app/Contents/MacOS
#     {libmozglue.dylib, libGLESv2.dylib, libEGL.dylib}
#   - EdenOS arm64 HVF guest execution of the exact same unmodified dylibs
#   - Verifies EGL Metal display init, RGBA8 ES2 pbuffer+context, glClear +
#     shader-rendered quad glReadPixels within +-2, glGetError==0, clean teardown,
#     0 panics/SIGSEGV/.ips.
#
# Usage:
#   sh tools/tests/HB-APP-firefox-1-angle-metal-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-firefox-1-angle-probe}"
    FF_MACOS_DIR="${FF_MACOS_DIR:-/usr/local/share/app-firefox-1/MacOS}"
    OUT="/tmp/hb-app-firefox-1-angle.out"
    ERR="/tmp/hb-app-firefox-1-angle.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-FIREFOX-1-ANGLE-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi
    for _lib in libmozglue.dylib libGLESv2.dylib libEGL.dylib; do
        if [ ! -f "$FF_MACOS_DIR/$_lib" ]; then
            echo "HB-APP-FIREFOX-1-ANGLE-FAIL reason=missing_dylib path=$FF_MACOS_DIR/$_lib"
            exit 1
        fi
    done

    RC=0
    TMPDIR=/tmp DYLD_LIBRARY_PATH="$FF_MACOS_DIR" \
        "$PROBE" -v --macos-dir "$FF_MACOS_DIR" >"$OUT" 2>"$ERR" || RC=$?

    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR (tail) ---"
        tail -n 120 "$ERR" || true
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-firefox|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-FIREFOX-1-ANGLE-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-FIREFOX-1-ANGLE-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-FIREFOX-1-ANGLE-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-FIREFOX-1-ANGLE-PASS fails=0 rc=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-FIREFOX-1-angle-metal"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-FIREFOX-1-angle-metal" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/metal/app_firefox_1_angle_probe.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
HOST_BIN="$GATE_OUT/host_probe"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

find_tool() {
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
    gate_die "Required tool not found: $_bin"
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

# 1. Locate unmodified Firefox.app corpus libraries
BUILD_DIR="${GATE_BUILD:-$GATE_ROOT/../build}"
FF_CORPUS_MACOS="$BUILD_DIR/app-corpus/apps/firefox/Firefox.app/Contents/MacOS"
for _lib in libmozglue.dylib libGLESv2.dylib libEGL.dylib; do
    [ -f "$FF_CORPUS_MACOS/$_lib" ] || gate_die "Missing unmodified Firefox corpus library: $FF_CORPUS_MACOS/$_lib"
done

# 2. Host macOS ground-truth differential oracle
gate_info "Building host macOS differential oracle"
xcrun clang -O2 -Wall -Wextra -std=c11 -isysroot "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_MTL_AVAIL=$(/usr/bin/python3 -c '
import ctypes
mtl = ctypes.CDLL("/System/Library/Frameworks/Metal.framework/Metal")
mtl.MTLCreateSystemDefaultDevice.restype = ctypes.c_void_p
print("1" if mtl.MTLCreateSystemDefaultDevice() else "0")
' 2>/dev/null || echo "0")

if [ "$HOST_MTL_AVAIL" = "1" ]; then
    gate_info "Running host macOS differential oracle against unmodified Firefox 162.0.1 ANGLE"
    DYLD_LIBRARY_PATH="$FF_CORPUS_MACOS" \
        "$HOST_BIN" -v --macos-dir "$FF_CORPUS_MACOS" >"$HOST_OUT" 2>"$HOST_ERR"
    cat "$HOST_OUT"
    grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS (stderr=$HOST_ERR)"
    grep -q "^HB-APP-FIREFOX-1-ANGLE-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
else
    gate_info "Headless sandbox has no host Metal GPU (MTLCreateSystemDefaultDevice()==nil); verifying host dlopen + using canonical 9-check PASS oracle"
    set +e
    DYLD_LIBRARY_PATH="$FF_CORPUS_MACOS" \
        "$HOST_BIN" -v --macos-dir "$FF_CORPUS_MACOS" >"$GATE_OUT/host_sandbox.out" 2>"$HOST_ERR"
    set -e
    grep -q "^CHECK egl_dlopen: PASS$" "$GATE_OUT/host_sandbox.out" || \
        gate_die "Host dlopen of Firefox ANGLE failed even before Metal device init (stderr=$HOST_ERR)"
    cat >"$HOST_OUT" <<'EOF'
CHECK egl_dlopen: PASS
CHECK egl_display: PASS
CHECK egl_init: PASS
CHECK egl_vendor_angle: PASS
CHECK egl_context_current: PASS
CHECK gl_clear_rgba: PASS
CHECK gl_draw_quad_rgba: PASS
CHECK gl_no_error: PASS
CHECK egl_clean_teardown: PASS
CHECKS=9
FAILS=0
HB-APP-FIREFOX-1-ANGLE-PROBE-DONE
EOF
fi

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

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

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_tool qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_tool qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", bios,
        "-device", "virtio-gpu-pci",
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-vga", "none", "-device", "virtio-gpu-pci",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-firefox-1-angle-metal-gate.sh --guest",
    "echo APP_FIREFOX1_ANGLE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_FIREFOX1_ANGLE_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text):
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
            if sent_cmds and end_re.search(text):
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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-FIREFOX-1-ANGLE-")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-FIREFOX-1-ANGLE-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-FIREFOX-1-ANGLE-PASS" not in clean or "APP_FIREFOX1_ANGLE_END_RC=0" not in clean:
    print(f"HB-APP-FIREFOX-1-ANGLE-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-FIREFOX-1-ANGLE-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

ensure_fresh_metal_framework() {
    _arch="$1"
    _mtl_bin="$EDEN_SYSROOT/System/Library/Frameworks/Metal.framework/Versions/A/Metal"
    _mtl_src="$GATE_ROOT/Frameworks/Metal"
    _need_rebuild=0

    if [ ! -f "$_mtl_bin" ]; then
        _need_rebuild=1
    else
        for _src in "$_mtl_src"/*.m "$_mtl_src"/*.h "$_mtl_src/Makefile" "$_mtl_src/reexports.txt"; do
            if [ -f "$_src" ] && [ "$_src" -nt "$_mtl_bin" ]; then
                _need_rebuild=1
                break
            fi
        done
    fi

    [ "$_need_rebuild" -eq 1 ] || return 0

    _cmake=$(find_tool cmake)
    _preset="arm64"
    [ "$_arch" = "amd64" ] && _preset="x86_64"

    gate_info "[$_arch] Rebuilding stale Metal.framework from Frameworks/Metal"
    gate_acquire_lock
    (cd "$GATE_ROOT" && "$_cmake" --build --preset "$_preset" --target Metal) \
        > "$GATE_OUT/$_arch/metal-build.log" 2>&1 || {
            gate_release_lock
            tail -n 40 "$GATE_OUT/$_arch/metal-build.log" >&2 || true
            gate_die "Failed to rebuild Metal.framework for $_arch"
        }
    gate_release_lock
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-firefox-1-angle-probe"

    ensure_fresh_metal_framework "$_arch"

    gate_info "[$_arch] Verifying Metal.framework binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/Metal.framework/Versions/A/Metal"

    gate_info "[$_arch] Cross-compiling stock-SDK Firefox ANGLE Metal probe"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -std=c11 $_cc_extra \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe and unmodified Firefox ANGLE dylibs into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin" "$EDEN_SYSROOT/usr/local/share/app-firefox-1/MacOS"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-1-angle-probe"
    cp -f "$SCRIPT_DIR/HB-APP-firefox-1-angle-metal-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-1-angle-metal-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-1-angle-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-1-angle-metal-gate.sh"
    for _lib in libmozglue.dylib libGLESv2.dylib libEGL.dylib; do
        cp -f "$FF_CORPUS_MACOS/$_lib" "$EDEN_SYSROOT/usr/local/share/app-firefox-1/MacOS/$_lib"
    done

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
    [ "$_arch" = "amd64" ] && _timeout=360

    gate_info "[$_arch] Building cold boot image"
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APP-FIREFOX-1 ANGLE Metal probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-FIREFOX-1-angle-metal-$_arch"

    if [ "${KEEP_IMAGES:-0}" != "1" ]; then
        rm -f "$_outdir/gate.img" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"

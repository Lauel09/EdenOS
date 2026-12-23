#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-vlc-7-playback-gate.sh
# End-to-end host-first + EdenOS arm64 HVF gate for APP-VLC-7:
#   1. Differential AudioUnit HALOutput render-callback parity probe
#      (SetRenderCallback + AudioOutputUnitStart -> non-silent PCM -> Stop + teardown)
#   2. Live unmodified VLC 3.0.24 H.264+AAC MP4 playback
#      (--intf dummy --play-and-exit --aout auhal --vout dummy)
#      verifying real non-silent PCM delivery through AudioToolbox -> CoreAudio -> coreaudiod
#      and clean EOF exit (VLC_RC=0) with 0 panics/crashes/corpses.
#
# Usage:
#   sh tools/tests/HB-APP-vlc-7-playback-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-VLC-7-AUHAL-PLAYBACK-probe}"
    VLC_BIN="${VLC_BIN:-/opt/app-vlc-7/VLC.app/Contents/MacOS/VLC}"
    CLIP_MP4="${CLIP_MP4:-/opt/app-vlc-7/test_h264_aac.mp4}"
    OUT="/tmp/hb-app-vlc-7-probe.out"
    ERR="/tmp/hb-app-vlc-7-probe.err"
    MON_OUT="/tmp/hb-app-vlc-7-monitor.out"
    VLC_OUT="/tmp/hb-app-vlc-7-vlc.log"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi
    if [ ! -x "$VLC_BIN" ]; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=missing_vlc path=$VLC_BIN"
        exit 1
    fi
    if [ ! -f "$CLIP_MP4" ]; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=missing_clip path=$CLIP_MP4"
        exit 1
    fi

    # 1. Run C AudioUnit HALOutput render-callback parity probe
    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    echo ""
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-VLC-7-AUHAL-PLAYBACK-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=probe_failed rc=$RC"
        exit 1
    fi

    # 2. Start coreaudiod monitor ring inspector alongside live unmodified VLC.app
    rm -f "$MON_OUT" "$VLC_OUT"
    mkdir -p /tmp/vlc-home
    chmod 777 /tmp/vlc-home
    "$PROBE" --monitor-ring 60000 >"$MON_OUT" 2>&1 &
    MON_PID=$!
    sleep 1

    VLC_RC=0
    HOME=/tmp/vlc-home "$PROBE" --exec-as-uid 501 20 \
        "$VLC_BIN" --intf dummy --play-and-exit --aout auhal --vout dummy -v "$CLIP_MP4" \
        >"$VLC_OUT" 2>&1 || VLC_RC=$?

    kill -TERM "$MON_PID" 2>/dev/null || true
    wait "$MON_PID" 2>/dev/null || true

    echo "--- VLC LIVE SUMMARY ---"
    echo "VLC_RC=$VLC_RC"
    if [ -f "$MON_OUT" ]; then
        cat "$MON_OUT"
    fi
    echo "--- VLC KEY LOGS ---"
    if [ "$VLC_RC" -ne 0 ]; then
        head -n 80 "$VLC_OUT" || true
    else
        grep -iE 'auhal|coreaudio|audiotoolbox|videotoolbox|faad|audio output|error|warning|end of' "$VLC_OUT" | head -n 60 || true
    fi

    # 3. Validate VLC playback assertions
    AUHAL_ERRS=$(grep -ciE 'auhal.*error|opening auhal output failed|AudioOutputUnitStart.*failed|failed to create audio output' "$VLC_OUT" || true)
    MON_OK=$(sed -n 's/.*VLC_MONITOR_STATS .*ok=\([0-9]*\).*/\1/p' "$MON_OUT" | head -n 1 || true)
    MON_FRAMES=$(sed -n 's/.* frames=\([0-9]*\).*/\1/p' "$MON_OUT" | head -n 1 || true)
    MON_NZ=$(sed -n 's/.*nonzero_frames=\([0-9]*\).*/\1/p' "$MON_OUT" | head -n 1 || true)
    MON_PEAK=$(sed -n 's/.*peak_milli=\([0-9]*\).*/\1/p' "$MON_OUT" | head -n 1 || true)

    [ -n "$MON_OK" ] || MON_OK=0
    [ -n "$MON_FRAMES" ] || MON_FRAMES=0
    [ -n "$MON_NZ" ] || MON_NZ=0
    [ -n "$MON_PEAK" ] || MON_PEAK=0

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'VLC|HB-APP-VLC-7|coreaudiod|\.crash$|\.ips$' || true)
    fi

    echo "VLC_ASSERT vlc_rc=$VLC_RC auhal_errs=$AUHAL_ERRS mon_ok=$MON_OK mon_frames=$MON_FRAMES mon_nz=$MON_NZ mon_peak_milli=$MON_PEAK crashes=$CRASHES"

    if [ "$VLC_RC" -ne 0 ]; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=vlc_nonzero_rc vlc_rc=$VLC_RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$AUHAL_ERRS" -ne 0 ]; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=auhal_errors count=$AUHAL_ERRS crashes=$CRASHES"
        exit 1
    fi
    if [ "$MON_OK" -ne 1 ] || [ "$MON_NZ" -le 0 ] || [ "$MON_PEAK" -lt 10 ]; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=silent_or_no_pcm mon_ok=$MON_OK mon_frames=$MON_FRAMES mon_nz=$MON_NZ mon_peak_milli=$MON_PEAK"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-VLC-7-PLAYBACK-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-VLC-7-PLAYBACK-PASS fails=0 vlc_rc=0 auhal_errs=0 nonzero_frames=$MON_NZ peak_milli=$MON_PEAK crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-vlc-7"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-VLC-7" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/audiotoolbox/app_vlc_7_auhal_playback_test.c"
VLC_APP="$GATE_BUILD/app-corpus/apps/vlc/VLC.app"
HOST_OUT="$GATE_OUT/host.out"
HOST_VLC_LOG="$GATE_OUT/host-vlc.log"
CLIP_MP4="$GATE_OUT/test_h264_aac.mp4"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
[ -x "$VLC_APP/Contents/MacOS/VLC" ] || gate_die "Missing unmodified VLC.app bundle: $VLC_APP"

find_host_tool() {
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
    return 1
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

# 1. Generate deterministic ~1.5s H.264 + AAC 440Hz sine MP4 test clip in $GATE_OUT
FFMPEG=$(find_host_tool ffmpeg) || gate_die "Host ffmpeg not found (required to generate test MP4)"
gate_info "Generating deterministic 1.5s H.264+AAC 440Hz sine MP4 clip"
"$FFMPEG" -y -loglevel error \
    -f lavfi -i "testsrc2=size=320x240:rate=25:duration=1.5" \
    -f lavfi -i "sine=frequency=440:sample_rate=44100:duration=1.5" \
    -c:v libx264 -pix_fmt yuv420p -profile:v baseline -level 3.0 \
    -c:a aac -b:a 128k -ac 2 -ar 44100 -movflags +faststart \
    "$CLIP_MP4"
[ -s "$CLIP_MP4" ] || gate_die "Failed to generate test clip: $CLIP_MP4"

# 2. Host macOS ground-truth oracle: C AudioUnit HAL probe + unmodified VLC.app
gate_info "Running host macOS differential oracle (C HAL probe)"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -Wall -Wextra \
    -Wno-deprecated-declarations -isysroot "$HOST_SDK" \
    -framework AudioToolbox -framework CoreAudio -framework CoreFoundation -lm
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-VLC-7-AUHAL-PLAYBACK-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

gate_info "Running host macOS reference playback (unmodified VLC.app)"
HOST_VLC_RC=0
"$VLC_APP/Contents/MacOS/VLC" --intf dummy --play-and-exit --aout auhal --vout dummy -v "$CLIP_MP4" \
    >"$HOST_VLC_LOG" 2>&1 || HOST_VLC_RC=$?
echo "  [host] HOST_VLC_RC=$HOST_VLC_RC log=$HOST_VLC_LOG"
[ "$HOST_VLC_RC" -eq 0 ] || gate_die "Host VLC playback failed (rc=$HOST_VLC_RC, see $HOST_VLC_LOG)"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete (FAILS=0, HOST_VLC_RC=0)"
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
        _qemu=$(find_host_tool qemu-system-aarch64) || gate_die "qemu-system-aarch64 not found"
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_host_tool qemu-system-x86_64) || gate_die "qemu-system-x86_64 not found"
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
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
        "-bios", bios,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-audiodev", "none,id=aud0",
        "-device", "ich9-intel-hda",
        "-device", "hda-duplex,audiodev=aud0",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-vlc-7-playback-gate.sh --guest",
    "echo APP_VLC_7_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_VLC_7_END_RC=(\d+)")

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
                time.sleep(1.0)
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
diag_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-VLC-7-AUHAL-PLAYBACK-PROBE-DONE")):
        probe_lines.append(line)
    if line.startswith(("auhal_probe_diag:", "VLC_RC=", "VLC_MONITOR_STATS ", "VLC_ASSERT ", "HB-APP-VLC-7-PLAYBACK-")):
        diag_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")
for line in diag_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-VLC-7-PLAYBACK-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-VLC-7-PLAYBACK-PASS" not in clean or "APP_VLC_7_END_RC=0" not in clean:
    print(f"HB-APP-VLC-7-PLAYBACK-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-VLC-7-PLAYBACK-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-VLC-7-AUHAL-PLAYBACK-probe"

    gate_info "[$_arch] Verifying AudioToolbox & CoreAudio binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/AudioToolbox.framework/Versions/A/AudioToolbox"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreAudio.framework/Versions/A/CoreAudio"

    gate_info "[$_arch] Cross-compiling stock-SDK probe binary"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Wno-deprecated-declarations $_cc_extra \
        -Wl,-no_data_const -framework AudioToolbox -framework CoreAudio -framework CoreFoundation -lm \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe, unmodified VLC.app & test clip into temporary image"
    _stage_dir="$EDEN_SYSROOT/opt/app-vlc-7"
    gate_acquire_lock
    trap 'rm -rf "$_stage_dir"; gate_release_lock' EXIT INT TERM
    mkdir -p "$EDEN_SYSROOT/usr/local/bin" "$_stage_dir"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-7-AUHAL-PLAYBACK-probe"
    cp -f "$SCRIPT_DIR/HB-APP-vlc-7-playback-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-7-playback-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-VLC-7-AUHAL-PLAYBACK-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-vlc-7-playback-gate.sh"
    rm -rf "$_stage_dir/VLC.app"
    cp -R "$VLC_APP" "$_stage_dir/VLC.app"
    cp -f "$CLIP_MP4" "$_stage_dir/test_h264_aac.mp4"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
    [ "$_arch" = "amd64" ] && _timeout=480

    gate_info "[$_arch] Building cold boot image"
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --hfs-free-mb 128 --root "$EDEN_SYSROOT" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --hfs-free-mb 128 --root "$EDEN_SYSROOT" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    rm -rf "$_stage_dir"
    trap - EXIT INT TERM
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running APP-VLC-7 live VLC playback gate"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-VLC-7-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"

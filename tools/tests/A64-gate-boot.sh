#!/bin/sh
if [ -z "${GATE_SNAPSHOT:-}" ]; then
    GATE_SNAPSHOT=$(mktemp "${TMPDIR:-/tmp}/gate-snap.XXXXXX") && cp "$0" "$GATE_SNAPSHOT" && export GATE_SNAPSHOT GATE_SELF="$0" \
        && exec sh "$GATE_SNAPSHOT" "$@"
fi
GATE_SELF=${GATE_SELF:-$0}; rm -f "$GATE_SNAPSHOT"; unset GATE_SNAPSHOT
# A64-gate-boot (lane A8): boot the arm64 image once under HVF with a socket
# chardev driven by tools/tests/A64-interactive.py in a gate MODE, mirroring
# tools/tests/A64-ladder.sh's interactive boot (mkimage --arch arm64 --format
# real from ../build/sysroot-arm64, ESP on virtio-blk for EDK2, HFS root on
# AHCI ahci0.0, serial=3 appended so typed input reaches getty).  Extra QEMU
# devices (e.g. a second AHCI disk for E2) go in GATE_EXTRA_QEMU.
#
# Env:
#   GATE_OUT              artifact dir (required; serial.log, driver.log,
#                         driver.done, gate-boot.log, loader.log, images)
#   GATE_MODE             driver mode: e2 | e3kextstat | x4cc | e1smp (lane
#                       A10: SMP sysctl/probe/commpage checks + soak) |
#                       d9d11 (lane A11: DarwinBoot D9a/D9b/D10/D11) |
#                       d12 | d14 (lane A12: Foundation probes / /dev/fb GOP
#                       probes; d14 defaults GATE_EXTRA_QEMU=-device ramfb,
#                       the only aarch64 GOP with a linear framebuffer) |
#                       desktop (lane A13: minimal desktop screenshot gate;
#                       defaults GATE_EXTRA_QEMU to virtio-gpu (GOP source;
#                       ramfb breaks EDK2 ExitBootServices here, A12
#                       cycle318) + virtio keyboard/tablet + QMP socket at
#                       $GATE_OUT/qmp.sock; verdict also requires
#                       a13-qmp.py rc=0 and a13-checkshots.py PASS) |
#                       proto (coordinator PROTO: first protolang program
#                       /usr/local/bin/protohello prints its line, rc=0) |
#                       wsdraw (lane A14: WindowServer.app under launchd with
#                       RV_DRAW_PROOF; QMP screendump + a14-checkshots.py
#                       prove the desktop fill and proof rect on screen;
#                       defaults GATE_EXTRA_QEMU to ramfb + QMP; ramfb is
#                       the only aarch64 GOP with a linear framebuffer) |
#                       wswin (lane A14 milestone 2: wsdraw plus the
#                       a14wsclient AppKit client; a third screendump proves
#                       the client's window is composited on screen) |
#                       wsapple (lane A14: same pixel proof but launched by
#                       launchd as com.apple.WindowServer with the Apple
#                       MachServices plist; the server must check in
#                       com.apple.windowserver)
#                       (required)
#   GATE_EXTRA_QEMU       extra qemu args, word-split (default empty)
#   GATE_BOOT_ARGS        extra ESP \boot-args tokens (serial=3 auto-added
#                         unless a serial= token is already present)
#   GATE_SMP              guest vCPUs (default 1)
#   GATE_TIMEOUT_S        boot deadline seconds (default 900)
#   GATE_DRIVER_TIMEOUT_S driver session bound (default 600)
#   GATE_SILENCE_S        serial-silence fast-fail seconds (default 300;
#                         a hung in-guest command must be reported by the
#                         driver's own per-command timeout, not cut here)
#
# Exit: 0 = driver done-file PASS; 2 = driver FAIL (session completed);
#       1 = infrastructure failure (image/boot/driver never completed).
# Locks: coord/buildlock for the mkimage step only, coord/bootslot.1 for the
# boot (BULKTEST runs one guest at a time), both bounded.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$GATE_SELF")/../.." && pwd)
cd "$ROOT" || exit 1
COORD="$ROOT/../coord"
SYSROOT_ARM64="${GATE_SYSROOT:-$ROOT/../build/sysroot-arm64}"
OUT=${GATE_OUT:?GATE_OUT required}
mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)
MODE=${GATE_MODE:?GATE_MODE required (e2|e3kextstat|x4cc|e1smp|d9d11|d12|d14|desktop|desktop2|proto)}
case "$MODE" in e2|e3kextstat|x4cc|e1smp|d9d11|d12|d14|desktop|desktop2|wsdraw|wswin|wsapple|proto|proto2|compat|compat19|compat21|compat22|hidload|hidboot|a16|net|b4|b13|dyldp|serial) ;; *) echo "A64-gate-boot: FAIL bad GATE_MODE=$MODE" >&2; exit 1;; esac
EXTRA_QEMU=${GATE_EXTRA_QEMU:-}
# D14 (lane A12): EDK2 needs a GOP device on QEMU virt or the loader finds
# no linear framebuffer (boot_args.Video stays zero, /dev/fb ENXIO).
# Default GOP source is ramfb: on QEMU aarch64 it is the only GOP device with
# a linear framebuffer (VirtioGpuDxe is Blt-only; round 4 logged "GOP has no
# linear framebuffer" with virtio-gpu-pci). ramfb used to break
# ExitBootServices in the loader; that was fixed by the gMirrorConOut=0 before
# the final GetMemoryMap (X3, round 4 handed off fine). Geometry/base still
# come from the GOP protocol at runtime, nothing is hardcoded. Override with
# GATE_EXTRA_QEMU=-device virtio-gpu-pci to test the Blt-only path.
if [ "$MODE" = d14 ] && [ -z "$EXTRA_QEMU" ]; then
    EXTRA_QEMU="-device ramfb"
fi
# Desktop (lane A13): GOP source + QEMU-side input devices the guest
# virtio-input producer claims, plus the QMP socket a13-qmp.py drives
# (screendumps + input-send-event). Device ids vkbd/vtab let QMP target
# each device; absolute tablet coords are 0..32767 by device spec.
# GOP source is ramfb: on QEMU aarch64 it is the only GOP device with a
# linear framebuffer (virtio-gpu-pci is Blt-only, loader logs "GOP has no
# linear framebuffer"; A14 §8, cycle329). ramfb previously broke
# ExitBootServices, fixed by the loader's gMirrorConOut=0 before the final
# GetMemoryMap (X3, cycle329 EBS succeeds).
if { [ "$MODE" = desktop ] || [ "$MODE" = desktop2 ]; } && [ -z "$EXTRA_QEMU" ]; then
    EXTRA_QEMU="-device ramfb -device virtio-keyboard-pci,id=vkbd -device virtio-tablet-pci,id=vtab -qmp unix:$OUT/qmp.sock,server,nowait"
fi
# A19 compat19 gate: same device set as desktop2 (ramfb + virtio input + QMP).
if { [ "$MODE" = compat19 ] || [ "$MODE" = compat21 ] || [ "$MODE" = compat22 ]; } && [ -z "$EXTRA_QEMU" ]; then
    EXTRA_QEMU="-device ramfb -device virtio-keyboard-pci,id=vkbd -device virtio-tablet-pci,id=vtab -qmp unix:$OUT/qmp.sock,server,nowait"
fi
# WindowServer draw gate (lane A14): ramfb is the aarch64 GOP source with a
# linear framebuffer. VirtioGpuDxe reports PixelBltOnly (no linear FB) and
# QemuVideoDxe is not built into ArmVirtQemu; BULKTEST cycle325 observed
# "GOP has no linear framebuffer" with virtio-gpu-pci. QMP for the screendump.
# A15 compat gate: same ramfb (Cocoa client needs the compositor), no QMP
# dependency for the CLI set.
if { [ "$MODE" = wsdraw ] || [ "$MODE" = wswin ] || [ "$MODE" = wsapple ] || [ "$MODE" = compat ]; } && [ -z "$EXTRA_QEMU" ]; then
    EXTRA_QEMU="-device ramfb -qmp unix:$OUT/qmp.sock,server,nowait"
fi
# B1 guest networking (CANON Phase 2): QEMU user-mode backend (SLIRP:
# DHCP 10.0.2.15/24, gateway/DHCP/DNS at 10.0.2.2/.3) + virtio-net-pci.
if { [ "$MODE" = net ] || [ "$MODE" = b4 ]; } && [ -z "$EXTRA_QEMU" ]; then
    EXTRA_QEMU="-netdev user,id=net0 -device virtio-net-pci,netdev=net0"
fi
SMP=${GATE_SMP:-1}
case "$SMP" in ''|*[!0-9]*) SMP=1;; esac
[ "$SMP" -ge 1 ] || SMP=1
TIMEOUT_S=${GATE_TIMEOUT_S:-900}
ITIMEOUT_S=${GATE_DRIVER_TIMEOUT_S:-600}
SILENCE_S=${GATE_SILENCE_S:-300}
FW=${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}
SERIAL="$OUT/serial.log"
mkdir -p "$OUT"

fail() { echo "A64-gate-boot: FAIL $*" >&2; exit 1; }
command -v qemu-system-aarch64 >/dev/null 2>&1 || fail "qemu-system-aarch64 missing"
command -v mcopy >/dev/null 2>&1 || fail "mcopy (mtools) missing, needed to read loader.log off the ESP"
[ -f "$FW" ] || fail "firmware missing: $FW (set LADDER_FW)"

KERNEL_PATH="$SYSROOT_ARM64/System/Library/Kernels/kernel"
KC_PATH="$SYSROOT_ARM64/System/Library/Kernels/kernelcache"
[ -f "$KERNEL_PATH" ] || fail "kernel artifact absent: $KERNEL_PATH"
_kmagic=$(od -An -tx1 -N4 "$KERNEL_PATH" 2>/dev/null | tr -d ' \n')
[ "$_kmagic" = cffaedfe ] || fail "kernel not Mach-O 64-bit (magic $_kmagic): $KERNEL_PATH"
echo "A64-gate-boot: mode=$MODE smp=$SMP kernel=$(shasum -a 256 "$KERNEL_PATH" | cut -c1-16)" >&2
[ -f "$KC_PATH" ] && echo "A64-gate-boot: kernelcache=$(shasum -a 256 "$KC_PATH" | cut -c1-16)" >&2

BL=0; SLOT=; QPID=; DRIVER_PID=; QMP_PID=
release_locks() {
    [ -z "$QMP_PID" ] || { kill "$QMP_PID" 2>/dev/null || true; QMP_PID=; }
    [ -z "$DRIVER_PID" ] || { kill "$DRIVER_PID" 2>/dev/null || true; DRIVER_PID=; }
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=; }
}
trap release_locks EXIT INT TERM

# --- image build under the build lock ---------------------------------------
# The lock guards the shared sysroot only: a private --root clone (testers'
# baseline+overlay, preamble LAST-GOOD BASELINE) builds without waiting.
_shared_sr=$(cd "$ROOT/../build/sysroot-arm64" 2>/dev/null && pwd -P)
_this_sr=$(cd "$SYSROOT_ARM64" 2>/dev/null && pwd -P)
if [ "$_this_sr" = "$_shared_sr" ] || [ "${GATE_LOCK_IMAGE:-0}" = 1 ]; then
_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || fail "buildlock busy >600s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))"
    sleep 2
done
BL=1
printf 'A8 %s A64-gate-boot %s image\n' "$$" "$MODE" > "$COORD/buildlock/owner"
fi

_ba=${GATE_BOOT_ARGS:-}
case " $_ba " in
    *" serial="*) ;;
    *) _ba="${_ba:+$_ba }serial=3" ;;
esac
# shellcheck disable=SC2086  # fixed flag + token string
_hf=
[ -n "${GATE_HFS_FREE_MB:-}" ] && _hf="--hfs-free-mb $GATE_HFS_FREE_MB"
sh tools/mkimage.sh --arch arm64 --format real --root "$SYSROOT_ARM64" \
    --boot-args "$_ba" -o "$OUT/gate.img" --verify $_hf > "$OUT/mkimage.log" 2>&1 || \
    fail "mkimage --format real failed (see $OUT/mkimage.log)"
ESP_IMG="$OUT/gate.esp.img"; HFS_IMG="$OUT/gate.hfs.img"
[ -f "$ESP_IMG" ] && [ -f "$HFS_IMG" ] || fail "mkimage sidecars missing (see $OUT/mkimage.log)"
release_locks

if [ -n "${BOOT_SLOTS:-}" ]; then
    _slots="$BOOT_SLOTS"
else
    case "$OUT" in
        *HB-*|*hb-*) _slots="4 5 6 7 8 1 2 3" ;;
        *)
            if [ "${GATE_PRIORITY:-0}" = 1 ]; then
                _slots="4 5 6 7 8 1 2 3"
            else
                _slots="1 2 3"
            fi
            ;;
    esac
fi
_deadline=$(( $(date +%s) + 600 ))
until [ -n "$SLOT" ]; do
    for _n in $_slots; do
        _sd="$COORD/bootslot.$_n"
        if mkdir "$_sd" 2>/dev/null; then SLOT=$_n; break; fi
        if [ -f "$_sd/owner" ]; then
            _opid=$(awk '{print $2; exit}' "$_sd/owner" 2>/dev/null || true)
            if [ -n "$_opid" ] && ! kill -0 "$_opid" 2>/dev/null; then
                rm -rf "$_sd" 2>/dev/null || true
                if mkdir "$_sd" 2>/dev/null; then SLOT=$_n; break; fi
            fi
        else
            _dm=$(stat -f %m "$_sd" 2>/dev/null || stat -c %Y "$_sd" 2>/dev/null || echo 0)
            if [ "$_dm" -gt 0 ] && [ $(( $(date +%s) - _dm )) -gt 15 ]; then
                rm -rf "$_sd" 2>/dev/null || true
                if mkdir "$_sd" 2>/dev/null; then SLOT=$_n; break; fi
            fi
        fi
    done
    [ -n "$SLOT" ] && break
    [ "$(date +%s)" -lt "$_deadline" ] || fail "no bootslot ($_slots) within 600s"
    sleep 2
done
printf 'A8 %s A64-gate-boot %s boot\n' "$$" "$MODE" > "$COORD/bootslot.$SLOT/owner"
echo "A64-gate-boot: took bootslot.$SLOT" >&2

SER_SOCK="$OUT/serial.sock"
rm -f "$SER_SOCK" "$OUT/driver.done" "$OUT/qmp.sock"
: > "$SERIAL"; : > "$OUT/qemu.log"
# shellcheck disable=SC2086  # EXTRA_QEMU is a fixed device-arg string by contract
qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 2G -smp "$SMP" -bios "$FW" \
    -drive "if=none,id=esp,format=raw,file=$ESP_IMG" \
    -device virtio-blk-device,drive=esp \
    -device virtio-rng-device -display none \
    -chardev "socket,id=ser0,path=$SER_SOCK,server=on,wait=off,logfile=$SERIAL" \
    -serial chardev:ser0 -monitor none -no-reboot \
    -device ahci,id=ahci0 \
    -drive "if=none,id=root,format=raw,file=$HFS_IMG" \
    -device ide-hd,drive=root,bus=ahci0.0 \
    $EXTRA_QEMU \
    > "$OUT/qemu.log" 2>&1 &
QPID=$!
python3 -u "$ROOT/tools/tests/A64-interactive.py" "$SER_SOCK" "$SERIAL" \
    "$OUT/driver.done" "$SMP" "$ITIMEOUT_S" "$MODE" \
    > "$OUT/driver.log" 2>&1 &
DRIVER_PID=$!
# Desktop (lane A13): QMP stimulus in parallel with the serial driver;
# a13-qmp.py syncs on the same DESK-*/TERM-* serial markers. The stale
# socket was removed above, BEFORE QEMU binds it (removing it after the
# launch could unlink the live socket).
if [ "$MODE" = desktop ]; then
    python3 -u "$ROOT/tools/tests/a13-qmp.py" "$OUT/qmp.sock" "$SERIAL" \
        "$OUT/shots" > "$OUT/qmp.log" 2>&1 &
    QMP_PID=$!
elif [ "$MODE" = compat19 ] || [ "$MODE" = compat21 ] || [ "$MODE" = compat22 ]; then
    python3 -u "$ROOT/tools/tests/a19-qmp.py" "$OUT/qmp.sock" \
        "$SERIAL" "$OUT/shots" "$MODE" > "$OUT/qmp.log" 2>&1 &
    QMP_PID=$!
elif [ "$MODE" = desktop2 ]; then
    python3 -u "$ROOT/tools/tests/a13-desktop2-qmp.py" "$OUT/qmp.sock" \
        "$SERIAL" "$OUT/shots" > "$OUT/qmp.log" 2>&1 &
    QMP_PID=$!
elif { [ "$MODE" = wsdraw ] || [ "$MODE" = wswin ] || [ "$MODE" = wsapple ] || [ "$MODE" = compat ]; }; then
    python3 -u "$ROOT/tools/tests/a14-qmp.py" "$OUT/qmp.sock" "$SERIAL" \
        "$OUT/shots" "$MODE" > "$OUT/qmp.log" 2>&1 &
    QMP_PID=$!
fi
if [ -z "${QMP_PID:-}" ] && [ -n "${GATE_QMP_SCRIPT:-}" ]; then
    python3 -u "$GATE_QMP_SCRIPT" "$OUT/qmp.sock" "$SERIAL" "$OUT" > "$OUT/qmp.log" 2>&1 &
    QMP_PID=$!
fi

guest_running() {
    _state=$(ps -p "$QPID" -o stat= 2>/dev/null | tr -d ' ')
    [ -n "$_state" ] || return 1
    case $_state in Z*) return 1;; esac
    return 0
}
STOP_REASON=not-booted; ELAPSED=0
_t0=$(date +%s); _last_size=0; _last_change=$_t0
while :; do
    _now=$(date +%s)
    ELAPSED=$((_now - _t0))
    if ! guest_running; then STOP_REASON="qemu exited"; break; fi
    _size=$(wc -c < "$SERIAL" 2>/dev/null | tr -d ' '); _size=${_size:-0}
    if [ "$_size" != "$_last_size" ]; then _last_size=$_size; _last_change=$_now; fi
    if _ff=$(grep -a -m1 -E 'panic\(|Debugger called:|Kernel trap|Fatal trap|double fault|Triple fault|kxld:.*[Ff]ailed|[Kk]ext.*[Ff]ailed to load|[Ff]ailed to load kext' "$SERIAL" 2>/dev/null); then
        STOP_REASON="fast-fail signature: $_ff"; break
    fi
    if [ -f "$OUT/driver.done" ]; then STOP_REASON="driver session complete"; break; fi
    _dst=$(ps -p "$DRIVER_PID" -o stat= 2>/dev/null | tr -d ' ')
    case $_dst in Z*|'') STOP_REASON="driver exited (see $OUT/driver.log)"; break;; esac
    _still=$(grep -ac 'Still waiting for root device' "$SERIAL" 2>/dev/null || true)
    if [ "${_still:-0}" -ge 3 ] && ! grep -aq '^BSD root: ' "$SERIAL" 2>/dev/null; then
        STOP_REASON="fast-fail root-wait: Still waiting for root device x$_still with no BSD root"; break
    fi
    if [ "$_size" -gt 0 ] && [ $((_now - _last_change)) -ge "$SILENCE_S" ]; then
        STOP_REASON="hang: no serial output for ${SILENCE_S}s"; break
    fi
    if [ "$ELAPSED" -ge "$TIMEOUT_S" ]; then STOP_REASON="timeout after ${TIMEOUT_S}s"; break; fi
    sleep 1
done
echo "A64-gate-boot: stop=\"$STOP_REASON\" elapsed=${ELAPSED}s serial=$SERIAL" >&2
if guest_running; then
    kill "$QPID" 2>/dev/null || true
    _n=0
    while guest_running && [ "$_n" -lt 10 ]; do sleep 0.5; _n=$((_n + 1)); done
    guest_running && kill -9 "$QPID" 2>/dev/null || true
fi
wait "$QPID" 2>/dev/null || true; QPID=
[ -z "$DRIVER_PID" ] || { kill "$DRIVER_PID" 2>/dev/null || true; wait "$DRIVER_PID" 2>/dev/null || true; DRIVER_PID=; }
# Desktop (lane A13): collect the QMP stimulus rc BEFORE release_locks
# kills QMP_PID. Grace window first: a13-qmp.py exits on its own when
# the last marker (TERM>> hi) lands, usually just before driver.done.
_qmp_alive() {
    _st=$(ps -p "$QMP_PID" -o stat= 2>/dev/null | tr -d ' ')
    [ -n "$_st" ] || return 1
    case $_st in Z*) return 1;; esac
    return 0
}
_qmp_rc=none
if { [ -n "${GATE_QMP_SCRIPT:-}" ] || [ "$MODE" = desktop ] || [ "$MODE" = desktop2 ] || [ "$MODE" = compat19 ] || [ "$MODE" = compat21 ] || [ "$MODE" = compat22 ] || [ "$MODE" = wsdraw ] || [ "$MODE" = wswin ] || [ "$MODE" = wsapple ] || [ "$MODE" = compat ]; } && [ -n "${QMP_PID:-}" ]; then
    _n=0
    while _qmp_alive && [ "$_n" -lt 30 ]; do sleep 0.5; _n=$((_n + 1)); done
    if _qmp_alive; then
        kill "$QMP_PID" 2>/dev/null || true
        _n=0
        while _qmp_alive && [ "$_n" -lt 10 ]; do sleep 0.5; _n=$((_n + 1)); done
        kill -9 "$QMP_PID" 2>/dev/null || true
        _qmp_rc=killed
    else
        wait "$QMP_PID" 2>/dev/null; _qmp_rc=$?
    fi
    QMP_PID=
    echo "A64-gate-boot: qmp rc=$_qmp_rc (log $OUT/qmp.log)" >&2
    echo "$_qmp_rc" > "$OUT/qmp.exit"
fi
rm -f "$SER_SOCK"
rm -f "$OUT/loader.log"
mcopy -i "$ESP_IMG" ::/ravyn/loader.log "$OUT/loader.log" >/dev/null 2>&1 || true
release_locks
trap - EXIT INT TERM

[ -f "$OUT/driver.done" ] || { echo "A64-gate-boot: FAIL no driver.done (stop: $STOP_REASON; see $OUT/driver.log, $OUT/qemu.log)" >&2; exit 1; }
_verdict=$(tr -d '\r' < "$OUT/driver.done" | head -1)
echo "A64-gate-boot: driver $_verdict (log $OUT/driver.log)" >&2
case "$_verdict" in
    *PASS*) _gate_rc=0;;
    *FAIL*) _gate_rc=2;;
    *) echo "A64-gate-boot: FAIL bad driver.done: $_verdict" >&2; exit 1;;
esac
# Desktop (lane A13): the serial driver alone is not the gate — the QMP
# stimulus must have completed (rc=0; rc=3 = BLOCKED-VIDEO, DESK-FAIL
# seen) and the screendump pixel checks must pass.
if [ "$MODE" = desktop ] || [ "$MODE" = desktop2 ] || [ "$MODE" = compat19 ] || [ "$MODE" = compat21 ] || [ "$MODE" = compat22 ] || [ "$MODE" = wsdraw ] || [ "$MODE" = wswin ] || [ "$MODE" = wsapple ] || [ "$MODE" = compat ]; then
    case "$MODE" in
        desktop)  _shotcheck="$ROOT/tools/tests/a13-checkshots.py" ;;
        desktop2) _shotcheck="$ROOT/tools/tests/a13-desktop2-checkshots.py" ;;
        compat19|compat21|compat22) _shotcheck="$ROOT/tools/tests/a19-checkshots.py" ;;
        *)        _shotcheck="$ROOT/tools/tests/a14-checkshots.py" ;;
    esac
    python3 -u "$_shotcheck" "$OUT/shots" "$MODE" \
        > "$OUT/checkshots.log" 2>&1
    _shots_rc=$?
    tail -3 "$OUT/checkshots.log" >&2 2>/dev/null || true
    if [ "$_qmp_rc" = 3 ]; then
        echo "A64-gate-boot: BLOCKED-VIDEO ($MODE-qmp rc=3; see $OUT/qmp.log, $OUT/driver.log)" >&2
        _gate_rc=2
    elif [ "$_qmp_rc" != 0 ] || [ "$_shots_rc" != 0 ]; then
        echo "A64-gate-boot: FAIL $MODE stimulus/shots (qmp rc=$_qmp_rc shots rc=$_shots_rc; see $OUT/qmp.log, $OUT/checkshots.log)" >&2
        _gate_rc=2
    fi
fi
exit "$_gate_rc"

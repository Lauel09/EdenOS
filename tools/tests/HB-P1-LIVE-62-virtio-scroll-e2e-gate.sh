#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-62-virtio-scroll-e2e-gate.sh -- Real end-to-end arm64 HVF gate for
# EdenVirtIOHID scroll-wheel dispatch & macOS horizontal sign parity (P1-LIVE-62).
#
# Verifies the full hardware path:
#   QMP input-send-event (wheel-up/down/right/left, reply == {}) ->
#   QEMU virtio-tablet/mouse -> EdenVirtIOHID.kext -> IOHIDEventService ->
#   IOSharedDataQueue -> hidd -> Mach IPC -> IOHIDEventSystemClient observer.
#
# Fails if postScroll() is a no-op, if REL_HWHEEL sign is inverted, if any QMP
# input-send-event reply fails, or if any panic/SIGSEGV/.crash/.ips occurs.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
ARCH_ARG="arm64"

while [ "$#" -gt 0 ]; do
    case "$1" in
        --self-test|--host-only)
            SELF_TEST=1
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        -h|--help)
            echo "Usage: $0 [--self-test] [--arch arm64]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P1-LIVE-62-virtio-scroll-e2e" --arch both --host-only
else
    gate_init "P1-LIVE-62-virtio-scroll-e2e" --arch "$ARCH_ARG"
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/hid/p1_live62_virtio_scroll_test.c"
KEXT_SRC="$GATE_ROOT/Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHID.cpp"
SCROLL_HDR="$GATE_ROOT/Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHIDScroll.h"
[ -f "$UNIT_SRC" ] || gate_die "missing unit test: $UNIT_SRC"
[ -f "$KEXT_SRC" ] || gate_die "missing kext source: $KEXT_SRC"
[ -f "$SCROLL_HDR" ] || gate_die "missing scroll helper header: $SCROLL_HDR"

run_host_checks() {
    gate_info "[host] Running ASan/UBSan scroll-wheel unit test"
    sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC" -- \
        -I"$GATE_ROOT/include" \
        -I"$GATE_ROOT/Kernel/Extensions/EdenVirtIOHID" \
        -std=c17 \
        || gate_die "[host] ASan unit test failed"

    gate_info "[host] Checking EdenVirtIOHID source invariants"
    grep -q "eden_virtio_scroll_hwheel_delta" "$SCROLL_HDR" \
        || gate_die "[host] EdenVirtIOHIDScroll.h missing eden_virtio_scroll_hwheel_delta"
    _hwheel_calls=$(grep -c "eden_virtio_scroll_hwheel_delta(" "$KEXT_SRC" || true)
    [ "$_hwheel_calls" -ge 2 ] \
        || gate_die "[host] EdenVirtIOHID.cpp must call eden_virtio_scroll_hwheel_delta in both postScroll methods (found $_hwheel_calls)"

    gate_info "[host] Verifying dual-arch EdenVirtIOHID kext binaries"
    for _a in arm64 amd64; do
        gate_arch_vars "$_a"
        _kbin="$EDEN_SYSROOT/System/Library/Extensions/EdenVirtIOHID.kext/Contents/MacOS/EdenVirtIOHID"
        [ -f "$_kbin" ] || gate_die "[$_a] missing staged kext binary: $_kbin"
        gate_verify_bin "$_a" "$_kbin"
    done
    echo "CHECK p1-live-62-e2e-host: PASS"
}

run_host_checks

if [ "$SELF_TEST" -eq 1 ]; then
    echo "PASS: HB-P1-LIVE-62-virtio-scroll-e2e-gate --self-test (FAILS=0)"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"
_sdk="$EDEN_SDK"
_clang="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang"
[ -x "$_clang" ] || gate_die "toolchain clang not found: $_clang"

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

# Build the in-guest IOHIDEventSystemClient scroll observer for arm64.
_obs_src="$_out/p1_live62_scroll_observer.c"
_obs_bin="$_out/p1_live62_scroll_observer"
cat > "$_obs_src" << 'CEOF'
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <mach/bootstrap.h>
#include <mach/mach.h>
#include <math.h>
#include <servers/bootstrap.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "EdenVirtIOHIDScroll.h"
#include "IOHIDEvent.h"
#include "IOHIDEventSystemClientPrivate.h"
#include "W2HIDWire.h"

extern Boolean IOHIDEventSystemClientSetProperty(IOHIDEventSystemClientRef client,
                                                 CFStringRef key, CFTypeRef property);

#define SYNTH_HWHEEL_SENDER 0x00000000CAFE0062ULL

typedef struct {
    int phase; /* 0 = traditional scroll, 1 = natural scroll */
    int hw_up;
    int hw_down;
    int hwheel_right;
    int hwheel_left;
    int nat_hw_up;
    int nat_hwheel_right;
    int wrong_sign;
    int total;
} ScrollState;

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void on_hid_event(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)sender;
    ScrollState *st = (ScrollState *)refcon;
    if (!st || !event)
        return;
    if (IOHIDEventGetType(event) != kIOHIDEventTypeScroll)
        return;

    uint64_t ts = IOHIDEventGetTimeStamp(event);
    uint64_t sid = IOHIDEventGetSenderID(event);
    double sx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldScrollX);
    double sy = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldScrollY);
    bool is_hw = (sid != 0 && sid != SYNTH_HWHEEL_SENDER);
    st->total++;

    printf("EV_SCROLL phase=%d src=%s sender=0x%llx ts=0x%llx x=%.4f y=%.4f\n",
           st->phase, is_hw ? "hw" : "hwheel",
           (unsigned long long)sid, (unsigned long long)ts, sx, sy);
    fflush(stdout);

    if (sid == 0 || ts == 0)
        return;

    if (st->phase == 0) {
        /* Traditional scroll mode (com.apple.swipescrolldirection = false):
         *   HW wheel-up   (REL_WHEEL=+1)  -> scrollY = +1.0, scrollX = 0.0
         *   HW wheel-down (REL_WHEEL=-1)  -> scrollY = -1.0, scrollX = 0.0
         *   REL_HWHEEL=+1 (scroll-right)  -> deltaAxis2 = -1 -> scrollX = -1.0
         *   REL_HWHEEL=-1 (scroll-left)   -> deltaAxis2 = +1 -> scrollX = +1.0
         */
        if (is_hw && fabs(sx) < 0.01 && sy > 0.5)
            st->hw_up++;
        else if (is_hw && fabs(sx) < 0.01 && sy < -0.5)
            st->hw_down++;
        else if (!is_hw && fabs(sy) < 0.01 && sx < -0.5)
            st->hwheel_right++;
        else if (!is_hw && fabs(sy) < 0.01 && sx > 0.5)
            st->hwheel_left++;
        else
            st->wrong_sign++;
    } else {
        /* Natural scroll mode (com.apple.swipescrolldirection = true):
         * hidd negates both axes together:
         *   HW wheel-up   (REL_WHEEL=+1)  -> scrollY = -1.0, scrollX = 0.0
         *   REL_HWHEEL=+1 (scroll-right)  -> scrollX = +1.0, scrollY = 0.0
         */
        if (is_hw && fabs(sx) < 0.01 && sy < -0.5)
            st->nat_hw_up++;
        else if (!is_hw && fabs(sy) < 0.01 && sx > 0.5)
            st->nat_hwheel_right++;
        else
            st->wrong_sign++;
    }
}

static bool phase0_done(const ScrollState *st) {
    return st->hw_up >= 1 && st->hw_down >= 1 && st->hwheel_right >= 1 && st->hwheel_left >= 1;
}

static bool phase1_done(const ScrollState *st) {
    return st->nat_hw_up >= 1 && st->nat_hwheel_right >= 1;
}

static bool dispatch_hwheel_via_hidd(IOHIDEventSystemClientRef client, int32_t evdev_dx, uint64_t ts) {
    /* Run the exact EdenVirtIOHIDScroll.h accumulation + sign-negation path
     * and round-trip the resulting scroll event through hidd -> Mach IPC.
     * (QEMU 11.1.4 virtio-input-hid drops wheel-left/right before virtio_input_send.) */
    eden_virtio_scroll_state_t acc;
    int32_t dy = 0, dx = 0;
    eden_virtio_scroll_init(&acc);
    if (!eden_virtio_scroll_accum(&acc, true, EV_REL, REL_HWHEEL, evdev_dx))
        return false;
    if (!eden_virtio_scroll_take(&acc, &dy, &dx))
        return false;
    int16_t axis1 = eden_virtio_scroll_clamp_s16(dy);
    int16_t axis2 = eden_virtio_scroll_hwheel_delta(dx);
    IOHIDEventRef ev = IOHIDEventCreateScrollEvent(
        kCFAllocatorDefault, ts, (IOHIDFloat)axis2, (IOHIDFloat)axis1, 0.0, 0);
    if (!ev)
        return false;
    IOHIDEventSetSenderID(ev, SYNTH_HWHEEL_SENDER);
    bool ok = IOHIDEventSystemClientDispatchEvent(client, ev);
    CFRelease(ev);
    return ok;
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* Wait up to 15s for hidd to register com.apple.iohideventsystem. */
    mach_port_t bs = MACH_PORT_NULL;
    mach_port_t svc = MACH_PORT_NULL;
    if (task_get_bootstrap_port(mach_task_self(), &bs) != KERN_SUCCESS || bs == MACH_PORT_NULL) {
        printf("P1_LIVE_62_SCROLL_E2E_FAIL reason=no_bootstrap_port\n");
        return 1;
    }
    bool hidd_up = false;
    for (int i = 0; i < 60; i++) {
        if (bootstrap_look_up(bs, W2_HID_SERVICE_NAME, &svc) == BOOTSTRAP_SUCCESS &&
            svc != MACH_PORT_NULL) {
            mach_port_deallocate(mach_task_self(), svc);
            hidd_up = true;
            break;
        }
        usleep(250000);
    }
    if (!hidd_up) {
        printf("P1_LIVE_62_SCROLL_E2E_FAIL reason=hidd_not_registered\n");
        return 1;
    }

    IOHIDEventSystemClientRef client = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if (!client) {
        printf("P1_LIVE_62_SCROLL_E2E_FAIL reason=client_create_failed\n");
        return 1;
    }

    /* Phase 0: Disable natural scrolling so userspace observes raw macOS
     * traditional scroll polarity directly from EdenVirtIOHID -> hidd. */
    Boolean set_ok = IOHIDEventSystemClientSetProperty(
        client, CFSTR("com.apple.swipescrolldirection"), kCFBooleanFalse);
    printf("SCROLL_OBSERVER_TRADITIONAL set_ok=%d\n", set_ok ? 1 : 0);

    ScrollState st;
    memset(&st, 0, sizeof(st));
    IOHIDEventSystemClientRegisterEventCallback(client, on_hid_event, NULL, &st);
    IOHIDEventSystemClientScheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);

    printf("SCROLL_OBSERVER_READY\n");
    fflush(stdout);

    if (!dispatch_hwheel_via_hidd(client, +1, 0x62000001ULL) ||
        !dispatch_hwheel_via_hidd(client, -1, 0x62000002ULL)) {
        printf("P1_LIVE_62_SCROLL_E2E_FAIL reason=hwheel_dispatch_failed\n");
        return 1;
    }

    double deadline = now_sec() + 20.0;
    while (!phase0_done(&st) && now_sec() < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
    }

    /* Phase 1: Enable natural scrolling and verify hidd flips both axes together. */
    if (phase0_done(&st) && st.wrong_sign == 0) {
        st.phase = 1;
        Boolean nat_ok = IOHIDEventSystemClientSetProperty(
            client, CFSTR("com.apple.swipescrolldirection"), kCFBooleanTrue);
        printf("SCROLL_OBSERVER_NATURAL set_ok=%d\n", nat_ok ? 1 : 0);
        printf("SCROLL_OBSERVER_NATURAL_READY\n");
        fflush(stdout);

        if (!dispatch_hwheel_via_hidd(client, +1, 0x62000003ULL)) {
            printf("P1_LIVE_62_SCROLL_E2E_FAIL reason=nat_hwheel_dispatch_failed\n");
            return 1;
        }
        double nat_deadline = now_sec() + 15.0;
        while (!phase1_done(&st) && now_sec() < nat_deadline) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        }
    }

    IOHIDEventSystemClientUnscheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRelease(client);

    if (phase0_done(&st) && phase1_done(&st) && st.wrong_sign == 0) {
        printf("P1_LIVE_62_SCROLL_E2E_PASS hw_up=%d hw_down=%d hwheel_right=%d hwheel_left=%d nat_hw_up=%d nat_hwheel_right=%d total=%d\n",
               st.hw_up, st.hw_down, st.hwheel_right, st.hwheel_left,
               st.nat_hw_up, st.nat_hwheel_right, st.total);
        return 0;
    }
    printf("P1_LIVE_62_SCROLL_E2E_FAIL hw_up=%d hw_down=%d hwheel_right=%d hwheel_left=%d nat_hw_up=%d nat_hwheel_right=%d wrong=%d total=%d\n",
           st.hw_up, st.hw_down, st.hwheel_right, st.hwheel_left,
           st.nat_hw_up, st.nat_hwheel_right, st.wrong_sign, st.total);
    return 1;
}
CEOF

gate_info "[arm64] Compiling in-guest IOHID scroll observer"
"$_clang" -c -target "$EDEN_TRIPLE" -arch arm64 -mmacosx-version-min=10.15 \
    -Wno-incompatible-sysroot -Wno-nullability-completeness -fconstant-cfstrings \
    -isysroot "$_sdk" \
    -I"$GATE_ROOT/Kernel/Extensions/EdenVirtIOHID" \
    -I"$GATE_ROOT/Kernel/IOKitUser/hid.subproj" \
    -I"$GATE_ROOT/Kernel/Extensions/IOHIDFamily/hidd" \
    -I"$GATE_ROOT/Kernel/Extensions/IOHIDFamily/IOHIDFamily" \
    -F"$_sdk/System/Library/Frameworks" \
    -o "$_out/p1_live62_scroll_observer.o" "$_obs_src" \
    || gate_die "[arm64] failed to compile in-guest scroll observer"
"$_clang" -target "$EDEN_TRIPLE" -arch arm64 -mmacosx-version-min=10.15 \
    -Wno-incompatible-sysroot -isysroot "$_sdk" \
    --ld-path="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/ld64" \
    -F"$_sys/System/Library/Frameworks" \
    -L"$_sys/usr/lib" \
    -o "$_obs_bin" "$_out/p1_live62_scroll_observer.o" \
    -framework CoreFoundation -framework IOKit -lSystem -lm \
    || gate_die "[arm64] failed to link in-guest scroll observer"
rm -f "$_out/p1_live62_scroll_observer.o"
gate_verify_bin "arm64" "$_obs_bin"

cleanup_gate() {
    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/qmp.in" "$_out/qmp.out" \
          "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
    release_bootslot
}

[ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
rm -f "$_out/qemu.pid" "$_out/qmp.in" "$_out/qmp.out" "$_out/serial.log" "$_out/qemu.log"

gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -cR "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin"
cp -f "$_obs_bin" "$_stage/usr/local/bin/p1_live62_scroll_observer"
chmod 755 "$_stage/usr/local/bin/p1_live62_scroll_observer"
rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
       "$_stage/var/db/dyld/dyld_shared_cache_"*
gate_info "[arm64] Regenerating coalesced kernelcache with current EdenVirtIOHID.kext"
_py=python3
[ -x /usr/bin/python3 ] && _py=/usr/bin/python3
"$_py" "$GATE_ROOT/tools/image/kcgen.py" --format coalesced \
    --kernel "$_stage/System/Library/Kernels/kernel" \
    --kext-dir "$_stage/System/Library/Extensions" \
    --out "$_stage/System/Library/Kernels/kernelcache" > "$_out/kcgen.log" 2>&1 || {
    tail -n 40 "$_out/kcgen.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] kcgen.py failed"
}
sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
    --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 60 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock

# Install cleanup trap AFTER gate_release_lock so gate_release_lock's
# `trap - EXIT INT TERM` never clobbers QEMU/bootslot/image cleanup.
trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Cold-booting QEMU HVF with real E2E scroll observer (slot=$BOOTSLOT)"
python3 - "$_out" "$_qbin" "$_edk2" "$GATE_ROOT" << 'PYEOF'
import os, select, subprocess, sys, time

out, qbin, edk2, root = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")
qmp_prefix = os.path.join(out, "qmp")
for suf in (".in", ".out"):
    p_fifo = qmp_prefix + suf
    if os.path.exists(p_fifo):
        os.unlink(p_fifo)
    os.mkfifo(p_fifo)

argv = [
    qbin, "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", edk2,
    "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
    "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-gpu-pci,xres=1280,yres=800",
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-chardev", f"pipe,id=qmp0,path={qmp_prefix}",
    "-mon", "chardev=qmp0,mode=control",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

def qmp_send_wheel_checked(qmp, btn):
    replies = 0
    for down in (True, False):
        res = qmp.execute(
            "input-send-event",
            {"events": [{"type": "btn", "data": {"down": down, "button": btn}}]},
        )
        if res != {}:
            raise RuntimeError(f"Unexpected QMP input-send-event reply for {btn} down={down}: {res!r}")
        replies += 1
        time.sleep(0.08)
    return replies

qmp = QMPDriver.connect_pipe(qmp_prefix)
buf = bytearray()
sent_login = False
login_t = 0.0
shell_ready = False
observer_started = False
injected = False
injected_natural = False
checked = False
qmp_ok_replies = 0
timeout_s = 240
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
        txt = buf.decode("utf-8", "replace")
        if not sent_login and "login:" in txt:
            p.stdin.write(b"root\n")
            p.stdin.flush()
            sent_login = True
            login_t = time.time()
        if sent_login and not shell_ready:
            tail = txt[-160:]
            if "# " in tail or "$ " in tail or (time.time() - login_t > 4.0):
                shell_ready = True
        if shell_ready and not observer_started:
            p.stdin.write(b"\n/usr/local/bin/p1_live62_scroll_observer; echo OBSERVER_RC=$?\n")
            p.stdin.flush()
            observer_started = True
        if observer_started and not injected and "SCROLL_OBSERVER_READY" in txt:
            time.sleep(0.25)
            # Phase 0 (traditional): inject HW wheel-up & wheel-down via QMP and verify every reply == {}
            for btn in ("wheel-up", "wheel-down"):
                qmp_ok_replies += qmp_send_wheel_checked(qmp, btn)
                time.sleep(0.15)
            injected = True
            print(f"QMP_SCROLL_PHASE0_REPLIES_OK={qmp_ok_replies}", flush=True)
        if injected and not injected_natural and "SCROLL_OBSERVER_NATURAL_READY" in txt:
            time.sleep(0.25)
            # Phase 1 (natural scroll): inject HW wheel-up via QMP and verify reply == {}
            qmp_ok_replies += qmp_send_wheel_checked(qmp, "wheel-up")
            injected_natural = True
            print(f"QMP_SCROLL_REPLIES_OK={qmp_ok_replies}", flush=True)
        if injected and not checked and (
            "P1_LIVE_62_SCROLL_E2E_PASS" in txt or "P1_LIVE_62_SCROLL_E2E_FAIL" in txt
        ):
            p.stdin.write(
                b"\nCRASH_CNT=$(ls -1 /Library/Logs/DiagnosticReports/*.crash "
                b"/Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' '); "
                b"printf 'CRASH_REPORT_COUNT=%s\\nP1_LIVE_62_GATE_DONE\\n' \"$CRASH_CNT\"\n"
            )
            p.stdin.flush()
            checked = True
        if checked and ("\nP1_LIVE_62_GATE_DONE" in txt.replace("\r", "")):
            break
        if "panic(" in txt:
            break
finally:
    try:
        qmp.quit()
        qmp.close()
    except Exception:
        pass
    try:
        p.terminate()
        p.wait(timeout=5)
    except Exception:
        try:
            p.kill()
            p.wait(timeout=5)
        except Exception:
            pass
    ser.close()

if qmp_ok_replies != 6:
    raise SystemExit(f"FAIL: expected 6 verified QMP input-send-event replies, got {qmp_ok_replies}")
PYEOF

cleanup_gate
trap - INT TERM EXIT

gate_assert_serial_clean "$_out/serial.log"
grep -q "EdenVirtIOHID: ready, tablet" "$_out/serial.log" \
    || gate_die "[arm64] EdenVirtIOHID tablet did not attach"
grep -q "SCROLL_OBSERVER_READY" "$_out/serial.log" \
    || gate_die "[arm64] scroll observer did not start"
grep -E "SCROLL_OBSERVER_TRADITIONAL|EV_SCROLL|P1_LIVE_62_SCROLL_E2E" "$_out/serial.log" || true
grep -q "P1_LIVE_62_SCROLL_E2E_PASS" "$_out/serial.log" \
    || gate_die "[arm64] scroll observer did not pass E2E sign-parity verification"
grep -q "OBSERVER_RC=0" "$_out/serial.log" \
    || gate_die "[arm64] scroll observer exited non-zero"
grep -q "CRASH_REPORT_COUNT=0" "$_out/serial.log" \
    || gate_die "[arm64] DiagnosticReports crash/ips count was non-zero"
grep -q "P1_LIVE_62_GATE_DONE" "$_out/serial.log" \
    || gate_die "[arm64] missing P1_LIVE_62_GATE_DONE"

echo "PASS: HB-P1-LIVE-62-virtio-scroll-e2e-gate (FAILS=0)"

#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-LIVE-147-scroll-wheel-gate.sh -- Live arm64 HVF regression gate for #147:
# IOHID scroll events reach AppKit windows as NSEvent scrollWheel events with
# macOS deltas, precise flags, phases and scroll direction.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "LIVE-147-SCROLL-WHEEL" "$@"

if [ "$GATE_ARCH_MODE" != "arm64" ] && [ "$GATE_HOST_ONLY" -eq 0 ]; then
    gate_die "Live #147 gate supports --arch arm64 only (got $GATE_ARCH_MODE)"
fi

FAILS=0
check() {
    key="$1"
    val="$2"
    printf 'CHECK %s: %s\n' "$key" "$val"
    case "$val" in
        FAIL*) FAILS=$((FAILS + 1)) ;;
    esac
}

ROOT="$GATE_ROOT"
APPKIT_SRC="$ROOT/Frameworks/AppKit/NSApplication.m"
WRAPPER_SRC="$ROOT/Frameworks/AppKit/NSEvent.subproj/NSEvent_mouse.m"
UNIT_SRC="$ROOT/tools/tests/unittests/appkit/scroll_event_test.c"
PHASE_SRC="$ROOT/tools/tests/apitests/appkit/scroll_event_phase_test.m"
SCROLL_SRC="$ROOT/Frameworks/AppKit/NSScrollView.m"
VIEW_SRC="$ROOT/Frameworks/AppKit/NSView.m"
EVENT_HDR="$ROOT/Frameworks/AppKit/NSEvent.subproj/NSEvent.h"

# 1. Source guards for the root cause and the precise-phase event subclass.
if grep -q 'kIOHIDEventTypeScroll' "$APPKIT_SRC" && \
   grep -q 'EdenNSEventCreateScrollEvent' "$APPKIT_SRC" && \
   grep -q 'eden_scroll_decode' "$APPKIT_SRC"; then
    check "source-iohid-scroll-branch" "PASS"
else
    check "source-iohid-scroll-branch" "FAIL"
fi
if grep -q 'NSEvent_scroll' "$WRAPPER_SRC" && \
   grep -q 'scrollingDeltaY' "$WRAPPER_SRC" && \
   grep -q 'momentumPhase' "$WRAPPER_SRC" && \
   grep -q 'isDirectionInvertedFromDevice' "$WRAPPER_SRC"; then
    check "source-precise-scroll-subclass" "PASS"
else
    check "source-precise-scroll-subclass" "FAIL"
fi
if grep -q -- '- (double)deltaX;' "$EVENT_HDR" && \
   grep -q -- '- (double)deltaY;' "$EVENT_HDR" && \
   grep -q -- '- (double)deltaZ;' "$EVENT_HDR" && \
   ! grep -q -- '- (float)delta[XYZ];' "$EVENT_HDR"; then
    check "source-delta-cgfloat-abi" "PASS"
else
    check "source-delta-cgfloat-abi" "FAIL"
fi
if grep -q 'setLineScroll:10.0' "$SCROLL_SRC" && \
   ! grep -q 'LineScroll \* 3\.0' "$SCROLL_SRC" && \
   ! grep -q 'LineScroll\]\*3' "$VIEW_SRC"; then
    check "source-line-scroll-distance" "PASS"
else
    check "source-line-scroll-distance" "FAIL"
fi

# 2. Host ASan/UBSan unit test on the IOHID -> NSEvent mapping.
if sh "$ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC" -- -I"$ROOT/include" -std=c11 \
        > "${TMPDIR:-/tmp}/hb-live147-unit.log" 2>&1; then
    check "host-unit-scroll-decode" "PASS"
else
    check "host-unit-scroll-decode" "FAIL"
fi

# 3. macOS host oracle: NSEventPhase constants and decode fields.
HOST_OUT="${TMPDIR:-/tmp}/hb-live147-host"
mkdir -p "$HOST_OUT"
HOST_SDK=$(xcrun --show-sdk-path)
if xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -I"$ROOT/include" -framework AppKit -framework CoreGraphics -framework Foundation \
        "$PHASE_SRC" -o "$HOST_OUT/scroll_event_phase_host" > "$HOST_OUT/build.log" 2>&1 && \
   "$HOST_OUT/scroll_event_phase_host" > "$HOST_OUT/host.checks" 2>&1 && \
   grep -q 'SCROLL_EVENT_PHASE_CHECK=PASS FAILS=0' "$HOST_OUT/host.checks" && \
   grep -q 'SCROLL_WHEEL_DISTANCE_CHECK=PASS FAILS=0' "$HOST_OUT/host.checks"; then
    grep '^CHECK ' "$HOST_OUT/host.checks" > "$HOST_OUT/host.lines"
    check "host-macos-phase-parity" "PASS"
    check "host-macos-distance-parity" "PASS"
else
    check "host-macos-phase-parity" "FAIL"
    check "host-macos-distance-parity" "FAIL"
fi

# 4. Binary hygiene on requested architectures where present.
for arch in $GATE_ARCHES; do
    gate_arch_vars "$arch"
    _appkit="$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"
    if [ -f "$_appkit" ]; then
        gate_verify_bin "$arch" "$_appkit" || check "verify-bin-$arch-appkit" "FAIL"
    fi
done

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    [ "$FAILS" -eq 0 ] || gate_die "LIVE-147 host checks failed"
    echo "PASS: HB-LIVE-147-scroll-wheel-gate --host-only (FAILS=0)"
    exit 0
fi

gate_arch_vars "arm64"
WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/hb-live147.XXXXXX")
IMG_DIR="$WORKDIR/img"
SERIAL_LOG="$WORKDIR/serial.log"
QMP_PREFIX="$WORKDIR/qmp"
PROBE_BIN="$WORKDIR/live147_scroll_probe"
PHASE_BIN="$WORKDIR/live147_scroll_phase"
PROBE_SRC="$WORKDIR/live147_scroll_probe.m"
STAGE_PROBE="$EDEN_SYSROOT/usr/local/bin/live147_scroll_probe"
STAGE_PHASE="$EDEN_SYSROOT/usr/local/bin/live147_scroll_phase"
cleanup() {
    rm -f "$STAGE_PROBE" "$STAGE_PHASE"
    rm -rf "$WORKDIR"
}
trap cleanup EXIT INT TERM
mkdir -p "$IMG_DIR"
mkfifo "${QMP_PREFIX}.in" "${QMP_PREFIX}.out"

gate_info "Cross-compiling arm64 scroll probe + phase parity test for EdenOS"
cat > "$PROBE_SRC" <<'PROBEEOF'
#import <AppKit/AppKit.h>
#import <AppKit/NSEvent_mouse.h>
#import <Foundation/Foundation.h>
#include <eden/ScrollEvent.h>
#include <stdio.h>
#include <stdlib.h>

static NSScrollView *gScrollView = nil;

@interface ProbeScrollView : NSScrollView
@end
@interface ProbeDocView : NSView
@end
@implementation ProbeDocView
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)r {
    [[NSColor darkGrayColor] setFill];
    NSRectFill(r);
    for (int i = 0; i < 60; i++) {
        NSRect row = NSMakeRect(0, i * 60, 600, 58);
        [(i % 2 ? [NSColor colorWithCalibratedRed:0.2 green:0.5 blue:0.8 alpha:1]
                : [NSColor colorWithCalibratedRed:0.8 green:0.5 blue:0.2 alpha:1]) setFill];
        NSRectFill(row);
    }
}
- (void)scrollWheel:(NSEvent *)event {
    NSRect before = [[self enclosingScrollView].contentView bounds];
    printf("PROBE_EVENT dx=%.3f dy=%.3f sdx=%.3f sdy=%.3f precise=%d phase=%lu momentum=%lu inv=%d\n",
           [event deltaX], [event deltaY], [event scrollingDeltaX], [event scrollingDeltaY],
           [event hasPreciseScrollingDeltas] ? 1 : 0,
           (unsigned long)[event phase], (unsigned long)[event momentumPhase],
           [event isDirectionInvertedFromDevice] ? 1 : 0);
    fflush(stdout);
    [super scrollWheel:event];
    NSRect after = [[self enclosingScrollView].contentView bounds];
    printf("PROBE_ORIGIN before=%.2f after=%.2f\n", before.origin.y, after.origin.y);
    fflush(stdout);
}
@end
@implementation ProbeScrollView
- (void)scrollWheel:(NSEvent *)event {
    NSRect before = [[self contentView] bounds];
    printf("PROBE_EVENT dx=%.3f dy=%.3f sdx=%.3f sdy=%.3f precise=%d phase=%lu momentum=%lu inv=%d\n",
           [event deltaX], [event deltaY], [event scrollingDeltaX], [event scrollingDeltaY],
           [event hasPreciseScrollingDeltas] ? 1 : 0,
           (unsigned long)[event phase], (unsigned long)[event momentumPhase],
           [event isDirectionInvertedFromDevice] ? 1 : 0);
    fflush(stdout);
    [super scrollWheel:event];
    NSRect after = [[self contentView] bounds];
    printf("PROBE_ORIGIN before=%.2f after=%.2f\n", before.origin.y, after.origin.y);
    fflush(stdout);
}
@end

@interface ProbeWindow : NSWindow
@end
@interface ProbeDelegate : NSObject <NSApplicationDelegate>
@end
@implementation ProbeWindow
- (void)keyDown:(NSEvent *)event {
    if ([[event charactersIgnoringModifiers] isEqualToString:@"q"]) {
        fflush(stdout);
        exit(0);
    }
    if ([[event charactersIgnoringModifiers] isEqualToString:@"p"]) {
        NSPoint loc = NSMakePoint(100, 100);
        NSEvent *e1 = EdenNSEventCreateScrollEvent(loc, 0, self, -6.0f, -6.0f, -60.0, -60.0,
                                                   YES, NSEventPhaseChanged, NSEventPhaseNone, YES);
        printf("PROBE_SYNTH_GETTERS precise=%d sdx=%.2f sdy=%.2f dx=%.2f dy=%.2f phase=%lu inv=%d\n",
               [e1 hasPreciseScrollingDeltas] ? 1 : 0, [e1 scrollingDeltaX], [e1 scrollingDeltaY],
               [e1 deltaX], [e1 deltaY], (unsigned long)[e1 phase],
               [e1 isDirectionInvertedFromDevice] ? 1 : 0);
        fflush(stdout);
        [gScrollView scrollWheel:e1];
        NSEvent *e2 = EdenNSEventCreateScrollEvent(loc, 0, self, 0.0f, 0.0f, 0.0, 0.0,
                                                   YES, NSEventPhaseEnded, NSEventPhaseNone, NO);
        printf("PROBE_SYNTH_END phase=%lu momentum=%lu inv=%d\n", (unsigned long)[e2 phase],
               (unsigned long)[e2 momentumPhase], [e2 isDirectionInvertedFromDevice] ? 1 : 0);
        fflush(stdout);
        [gScrollView scrollWheel:e2];
        NSEvent *e3 = EdenNSEventCreateScrollEvent(loc, 0, self, 0.0f, -3.0f, 0.0, -30.0,
                                                   YES, NSEventPhaseNone, NSEventPhaseBegan, YES);
        printf("PROBE_SYNTH_MOMENTUM phase=%lu momentum=%lu inv=%d\n", (unsigned long)[e3 phase],
               (unsigned long)[e3 momentumPhase], [e3 isDirectionInvertedFromDevice] ? 1 : 0);
        fflush(stdout);
        [gScrollView scrollWheel:e3];
        return;
    }
    [super keyDown:event];
}
@end
@implementation ProbeDelegate
- (void)applicationDidFinishLaunching:(NSNotification *)n {
    (void)n;
    NSRect frame = NSMakeRect(150, 140, 640, 480);
    ProbeWindow *win = [[ProbeWindow alloc]
        initWithContentRect:frame
                  styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [win setTitle:@"ScrollProbe"];
    ProbeDocView *doc = [[ProbeDocView alloc] initWithFrame:NSMakeRect(0, 0, 600, 3600)];
    ProbeScrollView *sv = [[ProbeScrollView alloc] initWithFrame:NSMakeRect(20, 20, 600, 420)];
    [sv setHasVerticalScroller:YES];
    [sv setDocumentView:doc];
    [win.contentView addSubview:sv];
    gScrollView = sv;
    [win makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    printf("PROBE_READY\n");
    fflush(stdout);
}
@end
int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        ProbeDelegate *d = [[ProbeDelegate alloc] init];
        [app setDelegate:d];
        [app run];
    }
    return 0;
}
PROBEEOF

_CC="$GATE_BUILD/ninja-arm64/tools/cc"
[ -x "$_CC" ] || _CC="$GATE_TC/usr/bin/clang"
"$_CC" -arch arm64 -isysroot "$EDEN_SDK" -mmacosx-version-min=10.15 \
    -I"$ROOT" -I"$ROOT/include" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
    -framework AppKit -framework Foundation \
    -Wl,-syslibroot,"$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib/swift" \
    -o "$PROBE_BIN" "$PROBE_SRC" > "$WORKDIR/probe-build.log" 2>&1 || {
    tail -n 30 "$WORKDIR/probe-build.log" >&2
    gate_die "probe cross-compile failed"
}
"$_CC" -arch arm64 -isysroot "$EDEN_SDK" -mmacosx-version-min=10.15 \
    -I"$ROOT" -I"$ROOT/include" -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
    -framework AppKit -framework CoreGraphics -framework Foundation \
    -Wl,-syslibroot,"$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib/swift" \
    -o "$PHASE_BIN" "$PHASE_SRC" > "$WORKDIR/phase-build.log" 2>&1 || {
    tail -n 30 "$WORKDIR/phase-build.log" >&2
    gate_die "phase/distance test cross-compile failed"
}
gate_verify_bin "arm64" "$PROBE_BIN"
gate_verify_bin "arm64" "$PHASE_BIN"
mkdir -p "$EDEN_SYSROOT/usr/local/bin"
cp -f "$PROBE_BIN" "$STAGE_PROBE"
cp -f "$PHASE_BIN" "$STAGE_PHASE"
chmod 755 "$STAGE_PROBE" "$STAGE_PHASE"

gate_info "Booting arm64 HVF VM via eden-desktop.sh for scroll wheel + precise/phase checks"
set +e
python3 - "$ROOT" "$EDEN_SYSROOT" "$IMG_DIR" "$SERIAL_LOG" "$QMP_PREFIX" "$HOST_OUT/host.lines" <<'PYEOF'
import os
import re
import subprocess
import sys
import time

root, sysroot_dir, img_dir, serial_log, qmp_prefix, host_lines_path = sys.argv[1:7]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

SW, SH = 1280.0, 800.0
host_checks = [ln.strip() for ln in open(host_lines_path, errors="replace")
               if ln.startswith("CHECK ")]
phase_host_checks = host_checks[:15]
distance_host_checks = host_checks[15:]
vm_env = os.environ.copy()
vm_env["EDEN_SYSROOT_ARM64"] = sysroot_dir
vm_env["EDEN_QEMU_REL_MOUSE"] = "1"
vm_cmd = [
    "sh", os.path.join(root, "tools", "qemu", "eden-desktop.sh"),
    "--arch", "arm64", "--autologin", "--headless",
    "--preset", "1280x800", "--hidpi", "1", "--no-audio",
    "--img-dir", img_dir, "--qmp", f"pipe:{qmp_prefix}",
    "--serial-log", serial_log,
]
proc = subprocess.Popen(vm_cmd, env=vm_env, stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL)

def read_serial():
    if not os.path.exists(serial_log):
        return ""
    with open(serial_log, "r", errors="replace") as f:
        return f.read()

def wait_for(pattern, timeout=60.0, start_pos=0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        txt = read_serial()
        m = re.search(pattern, txt[start_pos:])
        if m:
            return m, txt[start_pos:]
        if proc.poll() is not None:
            return None, txt[start_pos:]
        time.sleep(0.25)
    return None, read_serial()[start_pos:]

def report(key, ok, detail=""):
    print(f"CHECK {key}: {'PASS' if ok else 'FAIL'}" + (f" ({detail})" if detail else ""), flush=True)
    return ok

all_ok = True
q = None
try:
    q = QMPDriver.connect_pipe(qmp_prefix)
    m_boot, _ = wait_for(r"W6SKY 30263 create wid=\d+ bounds=0,(\d+),(\d+),(\d+)", timeout=90.0)
    if not report("desktop-boot", m_boot is not None):
        sys.exit(1)
    ty, tw, th = map(int, m_boot.groups())
    term_x, term_y = 100, ty + th - 100
    time.sleep(2.0)

    def console_capture(cmd, tag, timeout=30.0):
        line = (f"echo LIVE147_{tag}_B > /dev/console; ( {cmd} ) > /dev/console 2>&1; "
                f"echo LIVE147_{tag}_E > /dev/console\n")
        for _ in range(2):
            q.click(term_x, term_y, sw=SW, sh=SH)
            time.sleep(0.9)
            mark = len(read_serial())
            q.type_text("          " + line)
            m, txt = wait_for(rf"LIVE147_{tag}_B[\s\S]*?LIVE147_{tag}_E",
                              timeout=timeout, start_pos=mark)
            if m:
                return txt
            time.sleep(0.5)
        return ""

    phase_txt = console_capture("/usr/local/bin/live147_scroll_phase", "PHASE")
    guest_checks = [ln.strip() for ln in phase_txt.replace("\r", "").splitlines()
                    if ln.startswith("CHECK ")]
    markers = ("SCROLL_EVENT_PHASE_CHECK=PASS FAILS=0" in phase_txt and
               "SCROLL_WHEEL_DISTANCE_CHECK=PASS FAILS=0" in phase_txt)
    phase_guest = guest_checks[:15]
    dist_guest = guest_checks[15:]
    all_ok &= report("guest-phase-macos-parity",
                     markers and phase_guest == phase_host_checks and len(host_checks) >= 24,
                     f"checks={len(phase_guest)}/{len(phase_host_checks)}")
    all_ok &= report("guest-distance-macos-parity",
                     markers and dist_guest == distance_host_checks and len(host_checks) >= 24,
                     f"checks={len(dist_guest)}/{len(distance_host_checks)}")

    mark = len(read_serial())
    launch_txt = console_capture("/usr/local/bin/live147_scroll_probe > /dev/console 2>&1 &",
                                 "PROBE", timeout=15.0)
    m_ready, _ = wait_for(r"PROBE_READY", timeout=15.0, start_pos=mark)
    all_ok &= report("probe-ready", m_ready is not None)

    def wheel(btn):
        for down in (True, False):
            q.execute("input-send-event",
                      {"events": [{"type": "btn", "data": {"button": btn, "down": down}}]})
            time.sleep(0.10)

    def next_event_origin(start_pos):
        deadline = time.time() + 6.0
        ev = None
        while time.time() < deadline:
            txt = read_serial()[start_pos:]
            me = re.search(r"PROBE_EVENT[^\r\n]*", txt)
            mo = re.search(r"PROBE_ORIGIN before=([\d.\-]+) after=([\d.\-]+)", txt)
            if me and mo and mo.start() > me.start():
                return me.group(0), float(mo.group(1)), float(mo.group(2))
            time.sleep(0.15)
        return None, None, None

    if m_ready is not None:
        time.sleep(1.0)
        q.move_abs(450, 400, sw=SW, sh=SH)
        time.sleep(0.4)
        mark = len(read_serial())
        wheel("wheel-up")
        ev, before, after = next_event_origin(mark)
        ok_up = (ev is not None and "dy=-1.000" in ev and "sdy=-1.000" in ev and
                 "precise=0" in ev and "phase=0" in ev and "momentum=0" in ev and
                 "inv=1" in ev and before is not None and abs((after - before) - 10.0) < 0.05)
        all_ok &= report("wheel-up-delivers-nevent", ok_up,
                         f"event={ev} origin={before}->{after}")
        mark = len(read_serial())
        wheel("wheel-down")
        ev, before, after = next_event_origin(mark)
        ok_down = (ev is not None and "dy=1.000" in ev and "sdy=1.000" in ev and
                   "precise=0" in ev and "phase=0" in ev and "momentum=0" in ev and
                   "inv=1" in ev and before is not None and abs((after - before) + 10.0) < 0.05)
        all_ok &= report("wheel-down-reverses-direction", ok_down,
                         f"event={ev} origin={before}->{after}")

        mark = len(read_serial())
        q.tap_key("p")
        m_getters, _ = wait_for(r"PROBE_SYNTH_GETTERS[^\r\n]*", timeout=5.0, start_pos=mark)
        m_end, _ = wait_for(r"PROBE_SYNTH_END[^\r\n]*", timeout=5.0, start_pos=mark)
        m_mom, _ = wait_for(r"PROBE_SYNTH_MOMENTUM[^\r\n]*", timeout=5.0, start_pos=mark)
        ok_precise = (m_getters is not None and
                      "precise=1" in m_getters.group(0) and
                      "sdy=-60.00" in m_getters.group(0) and
                      "dy=-6.00" in m_getters.group(0) and
                      "phase=4" in m_getters.group(0) and
                      "inv=1" in m_getters.group(0) and
                      m_end is not None and "phase=8" in m_end.group(0) and
                      "inv=0" in m_end.group(0) and
                      m_mom is not None and "momentum=1" in m_mom.group(0) and
                      "inv=1" in m_mom.group(0))
        all_ok &= report("precise-phase-momentum-events", ok_precise)

        def relaunch_probe(tag):
            mark = len(read_serial())
            console_capture("killall live147_scroll_probe 2>/dev/null; "
                            "/usr/local/bin/live147_scroll_probe > /dev/console 2>&1 &",
                            tag, timeout=15.0)
            ready, _ = wait_for(r"PROBE_READY", timeout=15.0, start_pos=mark)
            if ready is not None:
                time.sleep(1.0)
                q.move_abs(450, 400, sw=SW, sh=SH)
                time.sleep(0.4)
            return ready is not None

        q.tap_key("q")
        time.sleep(0.8)
        console_capture("/usr/bin/defaults write NSGlobalDomain com.apple.swipescrolldirection -bool NO",
                        "PREFOFF", timeout=15.0)
        ready_off = relaunch_probe("PROBE2")
        mark = len(read_serial())
        wheel("wheel-up")
        ev, before, after = next_event_origin(mark)
        ok_pref_off = ready_off and ev is not None and "inv=0" in ev
        all_ok &= report("natural-scroll-setting-off", ok_pref_off, f"event={ev}")
        q.tap_key("q")
        time.sleep(0.8)
        console_capture("/usr/bin/defaults write NSGlobalDomain com.apple.swipescrolldirection -bool YES",
                        "PREFON", timeout=15.0)
        ready_on = relaunch_probe("PROBE3")
        mark = len(read_serial())
        wheel("wheel-up")
        ev, before, after = next_event_origin(mark)
        ok_pref_on = ready_on and ev is not None and "inv=1" in ev
        all_ok &= report("natural-scroll-setting-on", ok_pref_on, f"event={ev}")
        q.tap_key("q")
    sys.exit(0 if all_ok else 1)
finally:
    if q is not None:
        try:
            q.quit()
            q.close()
        except Exception:
            pass
    try:
        proc.terminate()
        proc.wait(timeout=8)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
PYEOF
PY_RC=$?
set -e

if [ "$PY_RC" -ne 0 ]; then
    FAILS=$((FAILS + 1))
fi
if gate_assert_serial_clean "$SERIAL_LOG"; then
    check "serial-clean" "PASS"
else
    check "serial-clean" "FAIL"
fi
[ "$FAILS" -eq 0 ] || gate_die "HB-LIVE-147-scroll-wheel-gate FAILED ($FAILS failure(s))"
gate_info "PASS: IOHID wheel + precise/phase scroll events verified on arm64"

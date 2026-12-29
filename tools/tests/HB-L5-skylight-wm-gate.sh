#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L5-skylight-wm-gate.sh -- Cold-boot SkyLight WM gate (arm64 + amd64).
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in --arch) ARCH_MODE="$2"; shift 2 ;; --arch=*) ARCH_MODE="${1#--arch=}"; shift ;; *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;; esac
done
case "$ARCH_MODE" in arm64|amd64|both) ;; *) echo "Bad --arch: $ARCH_MODE" >&2; exit 2 ;; esac
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
APPLE_SDK=$(xcrun --sdk macosx --show-sdk-path)
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/hb-l5-skylight-wm-gate}"
mkdir -p "$OUT_BASE"
acquire_lock() {
    mkdir -p "$COORD"
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && rm -rf "$LOCK" && continue
        sleep 2
    done
    printf 'HB-L5-skylight-wm-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }
stage_test_bins() {
    _arch="$1" _sysroot="$2" _sdk="$3"
    if [ "$_arch" = "arm64" ]; then _carch="arm64"; _triple="aarch64-apple-darwin"; _min="11.0"
    else _carch="x86_64"; _triple="x86_64-apple-darwin"; _min="10.15"; fi
    _tmp="$OUT_BASE/src-$_arch"; mkdir -p "$_tmp"
    cat > "$_tmp/wmapp.m" << 'OBJC'
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <unistd.h>
@interface WMDel : NSObject <NSApplicationDelegate> { NSWindow *_w; } @end
@implementation WMDel
- (void)applicationDidFinishLaunching:(NSNotification *)n { (void)n;
    NSArray<NSString *> *a = [[NSProcessInfo processInfo] arguments];
    NSString *title = @"WMApp"; double x=80,y=260,w=360,h=240,r=0.2,g=0.5,b=0.9;
    for (NSUInteger i=1; i+1<[a count]; i+=2) {
        NSString *k=a[i], *v=a[i+1];
        if ([k isEqualToString:@"--title"]) title=v;
        else if ([k isEqualToString:@"--x"]) x=[v doubleValue]; else if ([k isEqualToString:@"--y"]) y=[v doubleValue];
        else if ([k isEqualToString:@"--w"]) w=[v doubleValue]; else if ([k isEqualToString:@"--h"]) h=[v doubleValue];
        else if ([k isEqualToString:@"--r"]) r=[v doubleValue]; else if ([k isEqualToString:@"--g"]) g=[v doubleValue];
        else if ([k isEqualToString:@"--b"]) b=[v doubleValue];
    }
    _w = [[NSWindow alloc] initWithContentRect:NSMakeRect(x,y,w,h)
          styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable|NSWindowStyleMaskResizable
          backing:NSBackingStoreBuffered defer:NO];
    [_w setTitle:title]; [_w setBackgroundColor:[NSColor colorWithCalibratedRed:r green:g blue:b alpha:1.0]];
    [_w makeKeyAndOrderFront:nil]; [NSApp activateIgnoringOtherApps:YES];
    printf("WMAPP-READY title=%s pid=%d wid=%ld\n", [title UTF8String], (int)getpid(), (long)[_w windowNumber]); fflush(stdout);
}
@end
int main(void) { @autoreleasepool { [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    WMDel *d=[WMDel new]; [NSApp setDelegate:d]; [NSApp run]; } return 0; }
OBJC
    for _name in WMAlpha WMBeta; do
        _app="$_sysroot/Applications/$_name.app"
        rm -rf "$_app"; mkdir -p "$_app/Contents/MacOS"
        /usr/bin/clang -arch "$_carch" -O2 -isysroot "$APPLE_SDK" -mmacosx-version-min=11.0 \
            -fobjc-arc -framework Cocoa -o "$_app/Contents/MacOS/$_name" "$_tmp/wmapp.m"
        printf '<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>CFBundleExecutable</key><string>%s</string><key>CFBundleIdentifier</key><string>org.edenos.%s</string><key>CFBundleName</key><string>%s</string></dict></plist>\n' "$_name" "$_name" "$_name" > "$_app/Contents/Info.plist"
    done
    cat > "$_tmp/probe.c" << 'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <SkyLight/SkyLight.h>
#include "SkyLightServer/CARenderProto.h"
static int wm_query(uint32_t wid, ca_msg_wm_query_rep_t *out) {
    mach_port_t srv=MACH_PORT_NULL, rep=MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, "com.apple.CARenderServer", &srv) != KERN_SUCCESS) return -1;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rep) != KERN_SUCCESS) return -1;
    ca_msg_wm_query_req_t req; memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE, 0, 0);
    req.header.msgh_size = sizeof(req); req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = rep; req.header.msgh_id = CA_MSG_WM_QUERY; req.wid = wid;
    struct { ca_msg_wm_query_rep_t r; mach_msg_trailer_t t; } rb; memset(&rb, 0, sizeof(rb));
    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG|MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) kr = mach_msg(&rb.r.header, MACH_RCV_MSG|MACH_RCV_TIMEOUT, 0, sizeof(rb), rep, 2000, MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), rep, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS || rb.r.status != 0) return -1;
    *out = rb.r; return 0;
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    unsigned int did = SLMainDisplayID();
    if (!strcmp(argv[1], "disp")) {
        unsigned int w=0,h=0; float sc=0; uint32_t seq=0,aw=0; double s1=0,s2=0,s3=0;
        if (SLSGetDisplayProperties(did,&w,&h,&sc,&seq,&aw) != 0) return 1;
        SLSGetDisplayBackingScaleFactor(did,&s1); SLSSetDisplayBackingScaleFactor(did,2.0);
        SLSGetDisplayBackingScaleFactor(did,&s2); SLSSetDisplayBackingScaleFactor(did,1.0);
        SLSGetDisplayBackingScaleFactor(did,&s3);
        printf("DISP w=%u h=%u s1=%.1f s2=%.1f s3=%.1f seq=%u\n", w,h,s1,s2,s3,seq);
        return (w==1280 && h==800 && s1==1.0 && s2==2.0 && s3==1.0) ? 0 : 1;
    }
    if (!strcmp(argv[1], "modeset")) {
        unsigned int w=0,h=0;
        if (SLSSetDisplayMode(did,1024,768) != 0) return 1;
        SLSGetDisplayProperties(did,&w,&h,NULL,NULL,NULL);
        int ok1 = (w==1024 && h==768);
        if (SLSSetDisplayMode(did,1280,800) != 0) return 1;
        SLSGetDisplayProperties(did,&w,&h,NULL,NULL,NULL);
        printf("MODESET ok1=%d final=%ux%u\n", ok1, w, h);
        return (ok1 && w==1280 && h==800) ? 0 : 1;
    }
    if (!strcmp(argv[1], "seq")) {
        uint32_t seq=0; if (SLSGetDisplayProperties(did,NULL,NULL,NULL,&seq,NULL)!=0) return 1;
        printf("%u\n", seq); return 0;
    }
    if (!strcmp(argv[1], "q")) {
        ca_msg_wm_query_rep_t r; uint32_t wid = argc>=3 ? (uint32_t)atoi(argv[2]) : 0;
        if (wm_query(wid, &r) != 0) return 1;
        printf("WM focused=%u wins=%u sw=%u app=%s x=%d y=%d w=%d h=%d mini=%u zoom=%u seq=%u\n",
               r.focused_wid, r.active_windows, r.switcher_active, r.active_app, r.x, r.y, r.w, r.h, r.minimized, r.zoomed, r.present_seq);
        return 0;
    }
    if (!strcmp(argv[1], "demini") && argc >= 3)
        return SLSWindowPerformWMAction(SLSMainConnectionID(), (uint32_t)atoi(argv[2]), CA_WM_ACT_DEMINIATURIZE, 0, 0, NULL);
    return 2;
}
C
    "$TC/usr/bin/clang" --target="$_triple" --sysroot="$_sdk" -mmacos-version-min="$_min" -O2 \
        -I"$ROOT/Frameworks" -I"$ROOT/CoreServices" -F"$_sysroot/System/Library/Frameworks" \
        -F"$_sysroot/System/Library/PrivateFrameworks" -L"$_sdk/usr/lib/system" -fuse-ld="$TC/usr/bin/ld64" \
        -framework SkyLight -framework CoreFoundation -lSystem -o "$_sysroot/usr/local/bin/hb-wm-probe" "$_tmp/probe.c"
    mkdir -p "$_sysroot/usr/local/share"
    cat > "$_sysroot/usr/local/share/gate-cmds.sh" << GUEST
#!/bin/sh
set -u; export HOME=/tmp; ARCH="$_arch"; P=/usr/local/bin/hb-wm-probe
fail() { echo "WM-GATE-FAIL: \$*"; exit 1; }
i=0; while [ \$i -lt 30 ]; do \$P disp && break; sleep 1; i=\$((i+1)); done; [ \$i -lt 30 ] || fail "display/scale check"
[ "\$ARCH" = "arm64" ] && { \$P modeset || fail "virtio-gpu modeset"; }
: > /tmp/a.log; : > /tmp/b.log
/Applications/WMAlpha.app/Contents/MacOS/WMAlpha --title WMAlpha --x 80 --y 360 --w 360 --h 240 --r 0.15 --g 0.45 --b 0.90 > /tmp/a.log 2>&1 & PID_A=\$!
i=0; while [ \$i -lt 45 ] && ! grep -q WMAPP-READY /tmp/a.log; do sleep 1; i=\$((i+1)); done
grep -q WMAPP-READY /tmp/a.log || fail "WMAlpha start"; cat /tmp/a.log
/Applications/WMBeta.app/Contents/MacOS/WMBeta --title WMBeta --x 260 --y 260 --w 360 --h 240 --r 0.90 --g 0.35 --b 0.25 > /tmp/b.log 2>&1 & PID_B=\$!
i=0; while [ \$i -lt 45 ] && ! grep -q WMAPP-READY /tmp/b.log; do sleep 1; i=\$((i+1)); done
grep -q WMAPP-READY /tmp/b.log || fail "WMBeta start"; cat /tmp/b.log
WID_A=\$(sed -n 's/.*wid=\([0-9]*\).*/\1/p' /tmp/a.log | head -n1); WID_B=\$(sed -n 's/.*wid=\([0-9]*\).*/\1/p' /tmp/b.log | head -n1)
sleep 1; echo "WM-INIT-A: \$(\$P q \$WID_A)"; echo "WM-INIT-B: \$(\$P q \$WID_B)"
echo "WM-QMP-STEP1-FOCUS wid_a=\$WID_A wid_b=\$WID_B"; sleep 3
S1=\$(\$P q \$WID_A); echo "WM-AFTER-CLICK: \$S1"
echo "\$S1" | grep -q "focused=\$WID_A" || fail "click-to-focus"
echo "\$S1" | grep -q "app=WMAlpha" || fail "menubar switch"
echo "WM-QMP-STEP2-CMDTAB"; sleep 3
S2=\$(\$P q \$WID_B); echo "WM-AFTER-CMDTAB: \$S2"
echo "\$S2" | grep -q "focused=\$WID_B" || fail "Cmd+Tab focus"
echo "\$S2" | grep -q "app=WMBeta" || fail "Cmd+Tab menubar"
echo "WM-QMP-STEP3-MINIMIZE"; sleep 3
S3=\$(\$P q \$WID_B); echo "WM-AFTER-MINIMIZE: \$S3"
echo "\$S3" | grep -q "focused=\$WID_A" || fail "minimize focus fallback"
echo "\$S3" | grep -q "mini=1" || fail "minimize flag"
\$P demini "\$WID_B" || fail "deminiaturize"; sleep 1
S3B=\$(\$P q \$WID_B); echo "WM-AFTER-RESTORE: \$S3B"
echo "\$S3B" | grep -q "focused=\$WID_B" || fail "restore focus"
echo "WM-QMP-STEP4-RESIZE"; sleep 4
S4=\$(\$P q \$WID_B); echo "WM-AFTER-RESIZE: \$S4"
RW=\$(echo "\$S4" | sed -n 's/.*w=\([0-9]*\).*/\1/p'); RH=\$(echo "\$S4" | sed -n 's/.*h=\([0-9]*\).*/\1/p')
[ "\${RW:-0}" -gt 360 ] && [ "\${RH:-0}" -gt 240 ] || fail "resize (\${RW}x\${RH})"
sleep 1; SEQ1=\$(\$P seq); sleep 3; SEQ2=\$(\$P seq)
echo "WM-IDLE-BLITS before=\$SEQ1 after=\$SEQ2"
[ "\$SEQ1" = "\$SEQ2" ] || fail "idle blits (\$SEQ1->\$SEQ2)"
kill -9 "\$PID_B" 2>/dev/null || true; wait "\$PID_B" 2>/dev/null || true; sleep 2
S5=\$(\$P q \$WID_A); echo "WM-AFTER-CRASH: \$S5"
echo "\$S5" | grep -q "focused=\$WID_A" || fail "crash focus restore"
echo "\$S5" | grep -q "app=WMAlpha" || fail "crash menubar restore"
kill "\$PID_A" 2>/dev/null || true; echo "WM-GATE-PASS"; echo "GATE-OK"
GUEST
    chmod 755 "$_sysroot/usr/local/share/gate-cmds.sh"
}
verify_serial() {
    _arch="$1" _ser="$2" _fails=0
    chk() { grep -aEq "$2" "$_ser" && echo "  [$_arch] PASS: $1" || { echo "  [$_arch] FAIL: $1"; _fails=$((_fails+1)); }; }
    chk "R1/R3 kernel handoff" "RAVYNOS-KERNEL-LOAD|Darwin Kernel Version"
    chk "R4 XNU banner"        "Darwin Kernel Version|kernel_bootstrap"
    chk "R6 kexts loaded"      "corecrypto|Starting pthread"
    chk "R7 root HFS+ mounted" "hfs: mounted"
    chk "R8 launchd started"   "launchd\[1\]"
    chk "R9 login prompt"      "login:"
    chk "WM gate PASS"         "WM-GATE-PASS"
    grep -aEq "panic\(|Kernel Panic" "$_ser" && { echo "  [$_arch] FAIL: kernel panic"; _fails=$((_fails+1)); } || echo "  [$_arch] PASS: zero kernel panics"
    [ "$_fails" -eq 0 ]
}
run_arch() {
    _arch="$1" _out="$OUT_BASE/$1"
    mkdir -p "$_out"; rm -f "$_out/serial.log" "$_out/step1.ppm" "$_out/after.ppm" "$_out/qmp.in" "$_out/qmp.out"
    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; _mkarch="arm64"; _to=240
    else
        _sys="$BUILD/sysroot-amd64"; _sdk="$ROOT/out/amd64-sdk"; _mkarch="x86_64"; _to=420
    fi
    acquire_lock; stage_test_bins "$_arch" "$_sys" "$_sdk"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real --root "$_sys" --output "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_lock
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" "$_to" << 'PY'
import json, os, re, select, subprocess, sys, time
arch, out, timeout = sys.argv[1], sys.argv[2], float(sys.argv[3])
qb = f"{out}/qmp"; ser = f"{out}/serial.log"
for s in (".in", ".out"):
    p = qb + s
    if os.path.exists(p): os.unlink(p)
    os.mkfifo(p)
if arch == "arm64":
    argv = [os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
            "-accel", "hvf", "-cpu", "host", "-smp", "2", "-m", "2G",
            "-bios", os.environ["EDEN_QEMU_FW"],
            "-device", "virtio-gpu-pci", "-device", "virtio-keyboard-pci,id=vkbd",
            "-device", "virtio-tablet-pci,id=vtab", "-device", "virtio-mouse-pci,id=vmouse",
            "-chardev", f"pipe,id=qmp0,path={qb}", "-mon", "chardev=qmp0,mode=control",
            "-drive", f"if=none,id=esp,format=raw,file={out}/gate.esp.img", "-device", "virtio-blk-device,drive=esp",
            "-device", "ahci,id=ahci0", "-drive", f"if=none,id=root,format=raw,file={out}/gate.hfs.img",
            "-device", "ide-hd,drive=root,bus=ahci0.0", "-display", "none", "-monitor", "none", "-no-reboot", "-serial", "stdio"]
else:
    argv = [os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
            "-vga", "none", "-device", "VGA,xres=1280,yres=800", "-device", "virtio-rng-pci",
            "-device", "virtio-keyboard-pci,id=vkbd", "-device", "virtio-tablet-pci,id=vtab", "-device", "virtio-mouse-pci,id=vmouse",
            "-chardev", f"pipe,id=qmp0,path={qb}", "-mon", "chardev=qmp0,mode=control",
            "-drive", f"file={out}/gate.esp.img,format=raw,file.locking=off",
            "-drive", f"file={out}/gate.hfs.img,format=raw,file.locking=off",
            "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
            "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio"]
lf = open(ser, "wb", buffering=0); ef = open(f"{out}/qemu.log", "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=ef, bufsize=0)
qw = os.open(qb + ".in", os.O_WRONLY); qr = os.open(qb + ".out", os.O_RDONLY); qbuf = b""
def qrl():
    global qbuf
    while b"\n" not in qbuf:
        c = os.read(qr, 65536)
        if not c: raise RuntimeError("QMP EOF")
        qbuf += c
    line, qbuf = qbuf.split(b"\n", 1); return json.loads(line.decode())
def qcmd(o):
    os.write(qw, (json.dumps(o) + "\n").encode())
    while True:
        m = qrl()
        if "return" in m: return m["return"]
        if "error" in m: raise RuntimeError(f"QMP error: {m['error']}")
qrl(); qcmd({"execute": "qmp_capabilities"})
def qev(e): qcmd({"execute": "input-send-event", "arguments": {"events": e}})
def move(x, y): qev([{"type":"abs","data":{"axis":"x","value":int(x*32767/1280)}},{"type":"abs","data":{"axis":"y","value":int(y*32767/800)}}])
def click(x, y): move(x,y); time.sleep(0.05); qev([{"type":"btn","data":{"down":True,"button":"left"}}]); time.sleep(0.1); qev([{"type":"btn","data":{"down":False,"button":"left"}}])
def key(k, d): qev([{"type":"key","data":{"down":d,"key":{"type":"qcode","data":k}}}])
buf = bytearray(); sl = sg = ok = fail = False; step = 0; dl = time.time() + timeout
ax, ay, aw, ah = 80, 200, 360, 240; bx, by, bw, bh = 260, 300, 360, 240
try:
    while time.time() < dl:
        if select.select([proc.stdout], [], [], 0.2)[0]:
            c = os.read(proc.stdout.fileno(), 4096)
            if not c: break
            lf.write(c); buf.extend(c)
            t = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[-16384:].decode("utf-8", "replace").replace("\r", ""))
            if not sl and "login:" in t: proc.stdin.write(b"root\n"); proc.stdin.flush(); sl = True
            elif sl and not sg and re.search(r"(#|\$) \s*$", t): proc.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); proc.stdin.flush(); sg = True
            if step == 0 and "WM-QMP-STEP1-FOCUS" in t:
                ma = re.search(r"WM-INIT-A:.*x=(-?\d+)\s+y=(-?\d+)\s+w=(\d+)\s+h=(\d+)", t)
                mb = re.search(r"WM-INIT-B:.*x=(-?\d+)\s+y=(-?\d+)\s+w=(\d+)\s+h=(\d+)", t)
                if ma: ax, ay, aw, ah = map(int, ma.groups())
                if mb: bx, by, bw, bh = map(int, mb.groups())
                qcmd({"execute": "screendump", "arguments": {"filename": f"{out}/step1.ppm"}})
                click(ax + 40, ay + 40); step = 1
            elif step == 1 and "WM-QMP-STEP2-CMDTAB" in t:
                key("meta_l", True); time.sleep(0.1); key("tab", True); time.sleep(0.08); key("tab", False); time.sleep(0.25); key("meta_l", False); step = 2
            elif step == 2 and "WM-QMP-STEP3-MINIMIZE" in t:
                click(bx + 34, by - 13); step = 3
            elif step == 3 and "WM-QMP-STEP4-RESIZE" in t:
                move(bx + bw - 2, by + bh - 2); time.sleep(0.05); qev([{"type":"btn","data":{"down":True,"button":"left"}}]); time.sleep(0.08)
                move(bx + bw + 78, by + bh + 58); time.sleep(0.1); qev([{"type":"btn","data":{"down":False,"button":"left"}}])
                qcmd({"execute": "screendump", "arguments": {"filename": f"{out}/after.ppm"}}); step = 4
            if "WM-GATE-PASS" in t: ok = True; break
            if "WM-GATE-FAIL" in t: fail = True; break
        if proc.poll() is not None: break
finally:
    proc.terminate()
    try: proc.wait(timeout=5)
    except Exception: proc.kill()
    os.close(qw); os.close(qr); lf.close(); ef.close()
sys.exit(0 if (ok and not fail) else 1)
PY
    verify_serial "$_arch" "$_out/serial.log"
    echo "HB-L5-SKYLIGHT-WM-GATE[$_arch]: PASS"
}
[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_arch arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_arch amd64
echo "HB-L5-SKYLIGHT-WM-GATE-ALL-PASS"

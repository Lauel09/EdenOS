#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-focus-notify-gate.sh -- Dual-arch build/hygiene + host ASan +
# arm64 HVF guest verification gate for P2-LIVE-63 (SkyLightServer focus-change
# push notification via notifyd + SLSGetFocusedWindowIDCached zero-IPC cache).
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-63-focus-notify-gate.sh [--arch arm64] [--host-only]
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P2-LIVE-63-focus-notify" "$@"

mkdir -p "$GATE_OUT"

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

resolve_sdk() {
    _a="$1"
    gate_arch_vars "$_a"
    if [ "$_a" = "amd64" ] && [ -d "$GATE_ROOT/out/amd64-sdk/usr/include" ]; then
        echo "$GATE_ROOT/out/amd64-sdk"
        return 0
    fi
    if [ -d "$EDEN_SDK/usr/include" ] || [ -d "$EDEN_SDK/System/Library/Frameworks" ]; then
        echo "$EDEN_SDK"
        return 0
    fi
    if [ -d "$GATE_ROOT/out/${_a}-sdk" ]; then
        echo "$GATE_ROOT/out/${_a}-sdk"
        return 0
    fi
    echo "$EDEN_SYSROOT"
}

stage_skylight_framework() {
    _dst_root="$1"
    _fw_bin="$2"
    _fw_hdr="$3"
    _fw_dir="$_dst_root/System/Library/PrivateFrameworks/SkyLight.framework"
    mkdir -p "$_fw_dir/Versions/A/Headers" "$_fw_dir/Versions/A/PrivateHeaders"
    cp -f "$_fw_bin" "$_fw_dir/Versions/A/SkyLight"
    cp -f "$_fw_hdr" "$_fw_dir/Versions/A/Headers/SkyLight.h"
    cp -f "$_fw_hdr" "$_fw_dir/Versions/A/PrivateHeaders/SkyLight.h"
    ln -sfn A "$_fw_dir/Versions/Current"
    ln -sfn Versions/A/SkyLight "$_fw_dir/SkyLight"
    ln -sfn Versions/A/Headers "$_fw_dir/Headers"
    ln -sfn Versions/A/PrivateHeaders "$_fw_dir/PrivateHeaders"
}

build_and_stage_all() {
    _clang="$GATE_TC/usr/bin/clang"
    _ld="$GATE_TC/usr/bin/ld64"
    [ -x "$_clang" ] || gate_die "EdenOS clang missing: $_clang"
    [ -x "$_ld" ] || gate_die "EdenOS ld64 missing: $_ld"

    if [ "${GATE_HOST_ONLY:-0}" -eq 1 ]; then
        _stage_arches="$GATE_ARCHES"
    else
        # The guest gate always boots arm64 HVF; always stage THIS run's arm64
        # binaries alongside any requested amd64 build so --arch amd64 never
        # boots stale arm64 binaries from a prior run.
        _stage_arches="arm64"
        case " $GATE_ARCHES " in
            *" amd64 "*) _stage_arches="$_stage_arches amd64" ;;
        esac
    fi

    gate_info "Building & staging SkyLight.framework and SkyLightServer ($_stage_arches)"
    gate_acquire_lock

    for _a in $_stage_arches; do
        gate_arch_vars "$_a"
        _sdk=$(resolve_sdk "$_a")
        _sys="$EDEN_SYSROOT"
        _tmp="$GATE_OUT/build-$_a/SkyLightServer"
        _fw_tmp="$GATE_OUT/build-$_a/SkyLight.framework"
        mkdir -p "$_tmp" "$_fw_tmp"
        if [ "$_a" = "amd64" ]; then
            _arch_flags="-arch x86_64 -mno-avx -mno-avx2 -mno-fma"
        else
            _arch_flags="-arch arm64"
        fi

        # 1. Compile and stage SkyLight.framework into sysroot and arch SDKs.
        _fw_src="$GATE_ROOT/Frameworks/SkyLight"
        # shellcheck disable=SC2086
        "$_clang" $_arch_flags --sysroot="$_sdk" -mmacos-version-min=10.15 -O2 -std=gnu17 \
            -dynamiclib \
            -install_name /System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight \
            -I"$_fw_src" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/CoreServices" \
            -I"$GATE_ROOT/include" -I"$_sys/usr/include" \
            -Wno-nullability-completeness -Wno-incompatible-sysroot -w \
            "$_fw_src/SkyLight.c" \
            -fuse-ld="$_ld" \
            -L"$_sys/usr/lib/system" -L"$_sys/usr/lib" -L"$_sdk/usr/lib/system" \
            -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
            -framework CoreFoundation -framework IOSurface -lSystem \
            -o "$_fw_tmp/SkyLight" || {
            gate_release_lock
            gate_die "[$_a] SkyLight.framework build failed"
        }
        codesign -s - --pagesize 4096 --force "$_fw_tmp/SkyLight" >/dev/null 2>&1
        stage_skylight_framework "$_sys" "$_fw_tmp/SkyLight" "$_fw_src/SkyLight.h"
        for _sdk_dst in "$_sdk" "$EDEN_SDK" "$GATE_ROOT/out/${_a}-sdk"; do
            if [ -n "$_sdk_dst" ] && [ -d "$_sdk_dst" ] && [ "$_sdk_dst" != "$_sys" ]; then
                stage_skylight_framework "$_sdk_dst" "$_fw_tmp/SkyLight" "$_fw_src/SkyLight.h"
            fi
        done

        # 2. Compile and stage SkyLightServer.
        _sl_dir="$GATE_ROOT/CoreServices/SkyLightServer"
        for _src in SkyLightServer.c CARenderServerCore.c SLBackdropBlur.c SLChromeRender.c SLVulkanCompositor.c; do
            # shellcheck disable=SC2086
            "$_clang" $_arch_flags --sysroot="$_sdk" -mmacos-version-min=10.15 -O2 -std=gnu17 \
                -I"$_sl_dir" -I"$GATE_ROOT/include" -I"$GATE_ROOT/Frameworks" \
                -I"$GATE_ROOT/PrivateFrameworks" -I"$GATE_ROOT/Libraries" -I"$_sys/usr/include" \
                -Wno-nullability-completeness -Wno-incompatible-sysroot -w \
                -c "$_sl_dir/$_src" -o "$_tmp/${_src%.c}.o" || {
                gate_release_lock
                gate_die "[$_a] SkyLightServer compile failed: $_src"
            }
        done
        # shellcheck disable=SC2086
        "$_clang" $_arch_flags --sysroot="$_sdk" -mmacos-version-min=10.15 \
            -fuse-ld="$_ld" \
            -L"$_sys/usr/lib/system" -L"$_sys/usr/lib" -L"$_sdk/usr/lib/system" \
            -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
            -o "$_tmp/SkyLightServer" \
            "$_tmp/SkyLightServer.o" \
            "$_tmp/CARenderServerCore.o" \
            "$_tmp/SLBackdropBlur.o" \
            "$_tmp/SLChromeRender.o" \
            "$_tmp/SLVulkanCompositor.o" \
            -lSystem -lpthread -lvulkan.1 -framework IOKit -framework CoreFoundation \
            -framework IOSurface -framework CoreGraphics -framework CoreText -framework CoreUI || {
            gate_release_lock
            gate_die "[$_a] SkyLightServer link failed"
        }
        codesign -s - --pagesize 4096 --force "$_tmp/SkyLightServer" >/dev/null 2>&1
        mkdir -p "$_sys/System/Library/CoreServices" "$_sys/usr/local/bin"
        cp -f "$_tmp/SkyLightServer" "$_sys/System/Library/CoreServices/SkyLightServer"
        cp -f "$_tmp/SkyLightServer" "$_sys/usr/local/bin/SkyLightServer"
    done

    gate_release_lock

    for _a in $_stage_arches; do
        gate_arch_vars "$_a"
        _sys="$EDEN_SYSROOT"
        _fw="$_sys/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight"
        [ -f "$_fw" ] || gate_die "[$_a] missing staged SkyLight binary: $_fw"
        gate_verify_bin "$_a" "$_fw"
        gate_verify_bin "$_a" "$_sys/System/Library/CoreServices/SkyLightServer"
    done
    echo "CHECK dual-arch-build-and-verify: PASS"
}

build_guest_probe() {
    _a="$1"
    _out_bin="$2"
    _clang="$GATE_TC/usr/bin/clang"
    _ld="$GATE_TC/usr/bin/ld64"
    gate_arch_vars "$_a"
    _sdk=$(resolve_sdk "$_a")
    _sys="$EDEN_SYSROOT"
    _probe_src="$GATE_OUT/p2_live63_probe.c"

    cat > "$_probe_src" << 'PROBE_EOF'
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>
#include <SkyLight/SkyLight.h>
#include <notify.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static IOSurfaceRef make_test_surface(int width, int height) {
    int bpe = 4;
    int bpr = width * bpe;
    int alloc_sz = bpr * height;
    int pixfmt = 0x42475241; /* 'BGRA' */

    CFNumberRef cf_w = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &width);
    CFNumberRef cf_h = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &height);
    CFNumberRef cf_bpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bpe);
    CFNumberRef cf_bpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bpr);
    CFNumberRef cf_sz = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &alloc_sz);
    CFNumberRef cf_fmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pixfmt);

    const void *keys[] = {
        kIOSurfaceWidth,
        kIOSurfaceHeight,
        kIOSurfaceBytesPerElement,
        kIOSurfaceBytesPerRow,
        kIOSurfaceAllocSize,
        kIOSurfacePixelFormat,
    };
    const void *vals[] = {cf_w, cf_h, cf_bpe, cf_bpr, cf_sz, cf_fmt};
    CFDictionaryRef props = CFDictionaryCreate(
        kCFAllocatorDefault, keys, vals, 6, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);

    IOSurfaceRef surf = IOSurfaceCreate(props);
    CFRelease(props);
    CFRelease(cf_w);
    CFRelease(cf_h);
    CFRelease(cf_bpe);
    CFRelease(cf_bpr);
    CFRelease(cf_sz);
    CFRelease(cf_fmt);
    return surf;
}

/* Strictly requires notify_check() to report changed != 0 with expected_wid.
 * No post-timeout notify_get_state() fallback so a missing notify_post() fails. */
static int wait_notify_wid(int tok, uint32_t expected_wid, int max_ms, uint64_t *out_state) {
    for (int ms = 0; ms <= max_ms; ms++) {
        int changed = 0;
        if (notify_check(tok, &changed) == NOTIFY_STATUS_OK && changed) {
            uint64_t st = 0;
            if (notify_get_state(tok, &st) == NOTIFY_STATUS_OK) {
                if (out_state)
                    *out_state = st;
                if ((uint32_t)st == expected_wid)
                    return 0;
            }
        }
        if (ms < max_ms)
            usleep(1000);
    }
    return -1;
}

static int verify_transition(CGSConnectionID cid, int tok, uint32_t expected_wid,
                             const char *label) {
    uint64_t notify_st = 0;
    int got_notify = (wait_notify_wid(tok, expected_wid, 300, &notify_st) == 0);

    uint32_t wm_wid = 0, cached = 0;
    int rc_wm = SLSQueryWMState(cid, &wm_wid, NULL, NULL, NULL, NULL, 0, NULL, 0);
    int rc_cached = SLSGetFocusedWindowIDCached(cid, &cached);

    int ok = (rc_wm == kSLSErrorSuccess && rc_cached == kSLSErrorSuccess &&
              wm_wid == expected_wid && cached == expected_wid &&
              got_notify && (uint32_t)notify_st == expected_wid);
    printf("CHECK %s: %s (expected=%u wm=%u cached=%u got_notify=%d notify_state=%llu)\n",
           label, ok ? "PASS" : "FAIL", expected_wid, wm_wid, cached,
           got_notify, (unsigned long long)notify_st);
    return ok ? 0 : 1;
}

static int run_idle_zero_ipc_check(CGSConnectionID cid, int tok, uint32_t expected_wid,
                                   uint64_t *out_hits, uint64_t *out_ipcs,
                                   uint64_t *out_fallbacks, int *out_changed_after) {
    int changed_before = 0;
    (void)notify_check(tok, &changed_before);

    SLSFocusCacheStats st_before, st_after;
    SLSGetFocusCacheStats(&st_before);

    int idle_ok = 1;
    for (int i = 0; i < 20; i++) {
        uint32_t got = 0;
        if (SLSGetFocusedWindowIDCached(cid, &got) != kSLSErrorSuccess || got != expected_wid) {
            idle_ok = 0;
            break;
        }
    }

    SLSGetFocusCacheStats(&st_after);
    int changed_after = 0;
    (void)notify_check(tok, &changed_after);

    uint64_t hits = st_after.cache_hits - st_before.cache_hits;
    uint64_t ipcs = st_after.query_wm_state_calls - st_before.query_wm_state_calls;
    uint64_t fallbacks = st_after.ipc_fallbacks - st_before.ipc_fallbacks;

    if (out_hits)
        *out_hits = hits;
    if (out_ipcs)
        *out_ipcs = ipcs;
    if (out_fallbacks)
        *out_fallbacks = fallbacks;
    if (out_changed_after)
        *out_changed_after = changed_after;

    return (idle_ok && changed_after == 0 && hits == 20ULL && ipcs == 0ULL &&
            fallbacks == 0ULL) ? 1 : 0;
}

int main(void) {
    int fails = 0;
    CGSConnectionID cid = _SLSDefaultConnection();
    if (cid == 0) {
        printf("CHECK connect-skylight: FAIL (cid=0)\n");
        return 1;
    }

    int tok = NOTIFY_TOKEN_INVALID;
    if (notify_register_check(kSLSFocusChangedNotification, &tok) != NOTIFY_STATUS_OK) {
        printf("CHECK notify-register: FAIL\n");
        return 1;
    }
    int init_changed = 0;
    (void)notify_check(tok, &init_changed);

    IOSurfaceRef surf1 = make_test_surface(64, 64);
    IOSurfaceRef surf2 = make_test_surface(64, 64);
    if (surf1 == NULL || surf2 == NULL) {
        printf("CHECK iosurface-create: FAIL\n");
        notify_cancel(tok);
        return 1;
    }

    CGSWindowID w1 = 0, w2 = 0;
    if (SLSNewWindow(cid, 2, 120.0f, 120.0f, NULL, &w1) != kSLSErrorSuccess || w1 == 0 ||
        SLSNewWindow(cid, 2, 220.0f, 160.0f, NULL, &w2) != kSLSErrorSuccess || w2 == 0) {
        printf("CHECK window-create: FAIL (w1=%u w2=%u)\n", w1, w2);
        CFRelease(surf1);
        CFRelease(surf2);
        notify_cancel(tok);
        return 1;
    }

    (void)SLSSetWindowSurface(cid, w1, surf1);
    (void)SLSSetWindowSurface(cid, w2, surf2);

    /* Transition 1: focus w1 */
    (void)SLSOrderWindow(cid, w1, kCGSOrderAbove, 0);
    fails += verify_transition(cid, tok, w1, "focus-transition-w1");

    /* Transition 2: focus w2 */
    (void)SLSOrderWindow(cid, w2, kCGSOrderAbove, 0);
    fails += verify_transition(cid, tok, w2, "focus-transition-w2");

    /* Transition 3: focus back to w1 */
    (void)SLSOrderWindow(cid, w1, kCGSOrderAbove, 0);
    fails += verify_transition(cid, tok, w1, "focus-transition-back-w1");

    /* Idle check: 20 repeated SLSGetFocusedWindowIDCached calls with 0 Mach IPC. */
    uint64_t hits = 0, ipcs = 0, fallbacks = 0;
    int changed_after = 0;
    int idle_pass = run_idle_zero_ipc_check(cid, tok, w1, &hits, &ipcs, &fallbacks, &changed_after);
    if (!idle_pass) {
        printf("CHECK idle-zero-ipc-cache: FAIL (hits=%llu ipcs=%llu fallbacks=%llu changed_after=%d)\n",
               (unsigned long long)hits, (unsigned long long)ipcs,
               (unsigned long long)fallbacks, changed_after);
        fails++;
    } else {
        printf("CHECK idle-zero-ipc-cache: PASS (20 polls, hits=%llu, ipcs=%llu, fallbacks=%llu, changed_after=0)\n",
               (unsigned long long)hits, (unsigned long long)ipcs,
               (unsigned long long)fallbacks);
    }

    /* Negative proof: with caching disabled, the exact same idle check MUST FAIL
     * and observe 20 real SLSQueryWMState Mach IPCs / 0 cache hits. */
    setenv("EDEN_SLS_DISABLE_FOCUS_CACHE", "1", 1);
    uint64_t neg_hits = 0, neg_ipcs = 0, neg_fallbacks = 0;
    int neg_changed = 0;
    int neg_pass = run_idle_zero_ipc_check(cid, tok, w1, &neg_hits, &neg_ipcs, &neg_fallbacks,
                                           &neg_changed);
    unsetenv("EDEN_SLS_DISABLE_FOCUS_CACHE");
    if (neg_pass || neg_hits != 0ULL || neg_ipcs != 20ULL) {
        printf("CHECK idle-cache-disabled-fails: FAIL (neg_pass=%d neg_hits=%llu neg_ipcs=%llu)\n",
               neg_pass, (unsigned long long)neg_hits, (unsigned long long)neg_ipcs);
        fails++;
    } else {
        printf("CHECK idle-cache-disabled-fails: PASS (disabled cache failed zero-IPC check: hits=%llu ipcs=%llu)\n",
               (unsigned long long)neg_hits, (unsigned long long)neg_ipcs);
    }

    /* Cleanup both windows and verify cached state tracks focus release. */
    (void)SLSReleaseWindow(cid, w1);
    (void)SLSReleaseWindow(cid, w2);
    usleep(50000);
    uint32_t post_wm = 0, post_cached = 0;
    int rc_post_wm = SLSQueryWMState(cid, &post_wm, NULL, NULL, NULL, NULL, 0, NULL, 0);
    int rc_post_c = SLSGetFocusedWindowIDCached(cid, &post_cached);
    if (rc_post_wm != kSLSErrorSuccess || rc_post_c != kSLSErrorSuccess || post_wm != post_cached) {
        printf("CHECK focus-release-sync: FAIL (wm=%u cached=%u)\n", post_wm, post_cached);
        fails++;
    } else {
        printf("CHECK focus-release-sync: PASS (wm=%u cached=%u)\n", post_wm, post_cached);
    }

    CFRelease(surf1);
    CFRelease(surf2);
    notify_cancel(tok);
    printf("P2-LIVE-63-PROBE FAILS=%d\n", fails);
    return fails == 0 ? 0 : 1;
}
PROBE_EOF

    if [ "$_a" = "amd64" ]; then
        _arch_flags="-arch x86_64 -mno-avx -mno-avx2 -mno-fma"
    else
        _arch_flags="-arch arm64"
    fi
    # shellcheck disable=SC2086
    "$_clang" $_arch_flags --sysroot="$_sdk" -mmacos-version-min=10.15 -O2 -std=gnu17 \
        -I"$GATE_ROOT/Frameworks" -I"$_sys/usr/include" \
        -Wno-nullability-completeness -Wno-incompatible-sysroot -w \
        "$_probe_src" \
        -fuse-ld="$_ld" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/PrivateFrameworks" \
        -lSystem -framework CoreFoundation -framework IOSurface -framework SkyLight \
        -o "$_out_bin" || gate_die "[$_a] guest probe build failed"
    codesign -s - --pagesize 4096 --force "$_out_bin" >/dev/null 2>&1
    gate_verify_bin "$_a" "$_out_bin"
    chmod 755 "$_out_bin"
    echo "CHECK guest-probe-build-$_a: PASS"
}

run_host_tests() {
    gate_info "[host] Running ASan/UBSan unit test, static analysis, and source invariants"
    gate_verify_code --asan \
        "$GATE_ROOT/tools/tests/unittests/skylight/p2_live63_focus_notify_test.c"
    gate_verify_code \
        "$GATE_ROOT/CoreServices/SkyLightServer/CARenderServerCore.h" \
        "$GATE_ROOT/CoreServices/SkyLightServer/SkyLightServer.c" \
        "$GATE_ROOT/Frameworks/SkyLight/SkyLight.h" \
        "$GATE_ROOT/Frameworks/SkyLight/SkyLight.c"

    grep -q "CA_FOCUS_CHANGED_NOTIFY_NAME" "$GATE_ROOT/CoreServices/SkyLightServer/CARenderServerCore.h" \
        || gate_die "[host] CARenderServerCore.h missing CA_FOCUS_CHANGED_NOTIFY_NAME"
    grep -q "ca_focus_notify_sync" "$GATE_ROOT/CoreServices/SkyLightServer/CARenderServerCore.h" \
        || gate_die "[host] CARenderServerCore.h missing ca_focus_notify_sync"
    grep -q "sls_focus_notify_publish" "$GATE_ROOT/CoreServices/SkyLightServer/SkyLightServer.c" \
        || gate_die "[host] SkyLightServer.c missing sls_focus_notify_publish"
    grep -q "kSLSFocusChangedNotification" "$GATE_ROOT/Frameworks/SkyLight/SkyLight.c" \
        || gate_die "[host] SkyLight.c missing kSLSFocusChangedNotification"
    grep -q "SLSGetFocusedWindowIDCached" "$GATE_ROOT/Frameworks/SkyLight/SkyLight.c" \
        || gate_die "[host] SkyLight.c missing SLSGetFocusedWindowIDCached"
    grep -q "SLSGetFocusCacheStats" "$GATE_ROOT/Frameworks/SkyLight/SkyLight.c" \
        || gate_die "[host] SkyLight.c missing SLSGetFocusCacheStats"

    echo "CHECK host-unit-and-static-analysis: PASS"
}

stage_guest_cmds() {
    _root="$1"
    mkdir -p "$_root/usr/local/share"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P2-LIVE-63-GUEST: Waiting for SkyLightServer + notifyd ==="
_wait=0
while [ "$_wait" -lt 30 ]; do
    if pgrep -x SkyLightServer >/dev/null 2>&1; then
        break
    fi
    sleep 1
    _wait=$((_wait + 1))
done
if pgrep -x SkyLightServer >/dev/null 2>&1; then
    echo "CHECK guest-skylightserver-running: PASS"
else
    echo "CHECK guest-skylightserver-running: FAIL"
    FAILS=$((FAILS + 1))
fi

echo "=== P2-LIVE-63-GUEST: Running live focus-notify probe ==="
/usr/local/bin/p2_live63_probe
RC=$?
echo "P2-LIVE-63-GUEST probe_rc=$RC"
[ "$RC" -eq 0 ] || FAILS=$((FAILS + 1))

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/*.crash /tmp/*.ips 2>/dev/null | wc -l | tr -d ' ')
echo "P2-LIVE-63-GUEST CORPSES=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P2-LIVE-63-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P2-LIVE-63-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_guest_gate() {
    _arch="$1"
    [ "$_arch" = "arm64" ] || gate_die "Guest VM boots are restricted to arm64 HVF only"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    gate_arch_vars "$_arch"
    _sys="$EDEN_SYSROOT"

    _qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
    [ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
    _edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

    _stage="$_out/stage-root"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -rf "$_stage"
        rm -f "$_out/qemu.pid" "$_out/gate.img" "$_out/gate.esp.img" "$_out/gate.hfs.img"
        release_bootslot
        gate_release_lock
    }

    [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
    rm -f "$_out/qemu.pid" "$_out/serial.log" "$_out/qemu.log"

    gate_acquire_lock
    trap cleanup_gate INT TERM EXIT

    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    mkdir -p "$_stage/usr/local/bin"
    cp -f "$GATE_OUT/p2_live63_probe.$_arch" "$_stage/usr/local/bin/p2_live63_probe"
    chmod 755 "$_stage/usr/local/bin/p2_live63_probe"
    stage_guest_cmds "$_stage"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
        tail -n 60 "$_out/mkimage.log" >&2
        gate_die "[$_arch] mkimage.sh failed"
    }
    rm -rf "$_stage"
    gate_release_lock

    acquire_bootslot
    gate_info "[$_arch] Cold-booting QEMU HVF (slot=$BOOTSLOT)"
    python3 - "$_out" "$_qbin" "$_edk2" << 'PYEOF'
import os, select, subprocess, sys, time

out, qbin, edk2 = sys.argv[1], sys.argv[2], sys.argv[3]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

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
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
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
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P2-LIVE-63-GUEST" in txt or "panic(" in txt:
                break
finally:
    try:
        p.terminate(); p.wait(timeout=5)
    except Exception:
        try:
            p.kill(); p.wait(timeout=5)
        except Exception:
            pass
    ser.close()
PYEOF

    cleanup_gate
    trap - INT TERM EXIT

    gate_assert_serial_clean "$_out/serial.log"
    grep -q "P2-LIVE-63-GUEST FAILS=0" "$_out/serial.log" || {
        tail -n 80 "$_out/serial.log" >&2
        gate_die "[$_arch] missing P2-LIVE-63-GUEST FAILS=0"
    }
    grep -q "GATE-OK" "$_out/serial.log" || {
        tail -n 80 "$_out/serial.log" >&2
        gate_die "[$_arch] missing GATE-OK"
    }
    grep -E "^CHECK |CORPSES=|FAILS=|GATE-OK" "$_out/serial.log" || true
    echo "OK [$_arch] P2-LIVE-63 guest gate PASS (FAILS=0)"
}

build_and_stage_all
run_host_tests
build_guest_probe "arm64" "$GATE_OUT/p2_live63_probe.arm64"

if [ "${GATE_HOST_ONLY:-0}" -eq 1 ]; then
    echo "PASS: HB-P2-LIVE-63-focus-notify-gate --host-only (FAILS=0)"
    exit 0
fi

run_guest_gate "arm64"
echo "PASS: HB-P2-LIVE-63-focus-notify-gate (FAILS=0)"

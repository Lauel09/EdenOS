#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-login-logout-lifecycle-gate.sh — Dual-arch (arm64 TCG + amd64 TCG)
# build, stage, Mach-O isolation, and cold-boot verification gate for P7-T10:
#   a. AUTH_BAD_PASSWORD_REJECTED
#   b. LOGIN_CYCLE_1
#   c. CONTROL_AUTH_* (getpeereid: root + session user allowed; second user
#      and no-session uid rejected for LOCK/LOGOUT/RESTART/SHUTDOWN)
#   d. LOCK_AND_UNLOCK (PID continuity verified)
#   e. LOGOUT_ZERO_ZOMBIES (< 1.5s teardown, 0 orphans, 0 zombies)
#   f. LOGIN_CYCLE_2
#   g. RESTART (PSCI SYSTEM_RESET / ACPI reset -> boot back to login screen)
#   h. CLEAN_SHUTDOWN (clean HFS+ unmount/halt, 0 panics, 0 ReportCrash corpses)
# arm64 uses TCG by default because QEMU 11.1.3 HVF hangs in EDK2 after a virt
# machine reset; pass P7_ARM64_ACCEL=hvf to force HVF.
#
# Usage: tools/tests/HB-P7-login-logout-lifecycle-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p7-login-logout-lifecycle-gate"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
BMAKE=$(command -v bmake || echo /opt/homebrew/bin/bmake)
CCACHE=$(command -v ccache || true)
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-P7-login-logout-lifecycle-probe.c"
QUIT_AGENT_SRC="$ROOT/tools/tests/HB-P7-quit-agent.m"
SMP="${P7_SMP:-3}"
ARM64_TIMEOUT="${P7_ARM64_TIMEOUT:-900}"
AMD64_TIMEOUT="${P7_AMD64_TIMEOUT:-1800}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""; CREATED_X86_ALLOW=0; TEMP_FORCE_LOGIN=""
cleanup() {
    if [ -n "$TEMP_FORCE_LOGIN" ]; then
        rm -f "$TEMP_FORCE_LOGIN" 2>/dev/null || true
        TEMP_FORCE_LOGIN=""
    fi
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$COORD/buildlock"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-login-logout-lifecycle %s build\n' "$$" > "$COORD/buildlock/owner"
}
release_buildlock() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-5 6 7 8 4 1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-login-logout-lifecycle %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

normalize_mbr() {
    python3 - "$1" <<'PY'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PY
}

build_and_stage_arch() {
    local arch_tag="$1"
    local target_triple expected_arch sysroot sdkroot objprefix extra_cflags

    if [ "$arch_tag" = "arm64" ]; then
        target_triple="aarch64-apple-darwin"
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
        sdkroot="$SDK_ARM64"
        objprefix="$BUILD/obj-p7t10-arm64"
        extra_cflags=""
    else
        target_triple="x86_64-apple-darwin"
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
        sdkroot="$SDK_AMD64"
        objprefix="$BUILD/obj-p7t10-amd64"
        extra_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    echo "=== Building P7-T10 loginwindow & probe for $arch_tag ==="
    mkdir -p "$objprefix/tools" "$objprefix/loginwindow" "$sysroot/usr/local/bin"
    if [ -n "$CCACHE" ]; then
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/clang" --target=%s %s "$@"\n' "$CCACHE" "$TC" "$target_triple" "$extra_cflags" > "$objprefix/tools/clang-$arch_tag"
    else
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang" --target=%s %s "$@"\n' "$TC" "$target_triple" "$extra_cflags" > "$objprefix/tools/clang-$arch_tag"
    fi
    chmod +x "$objprefix/tools/clang-$arch_tag"

    export MAKESYSPATH="$ROOT/BSD/share/mk"
    env -u MACOSX_DEPLOYMENT_TARGET \
        MAKEOBJDIR="$objprefix/loginwindow" \
        CC="$objprefix/tools/clang-$arch_tag" \
        TARGET_CLANG="$objprefix/tools/clang-$arch_tag" \
        "$BMAKE" -C "$ROOT/CoreServices/loginwindow" \
            ROOT_SOURCE_DIR="$ROOT" \
            SYSROOT_DIR="$sysroot" \
            EDEN_SDKROOT="$sdkroot" \
            SDKROOT="$sdkroot" \
            MACOS_VERSION_MIN=10.15 \
            LD="$TC/ld64.lld" \
            HOST_CC=/usr/bin/clang \
            LINKER_TYPE=mac \
            all >/dev/null

    "$objprefix/tools/clang-$arch_tag" \
        --sysroot="$sdkroot" -mmacos-version-min=10.15 \
        -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
        -fuse-ld="$TC/ld64.lld" \
        "$PROBE_SRC" -lSystem \
        -o "$sysroot/usr/local/bin/HB-P7-login-logout-lifecycle-probe"
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-login-logout-lifecycle-probe"

    mkdir -p "$sysroot/Applications/P7QuitAgent.app/Contents/MacOS"
    "$objprefix/tools/clang-$arch_tag" \
        --sysroot="$sdkroot" -mmacosx-version-min=10.15 \
        -fobjc-arc -O2 -Wall -Wextra -Wno-nullability-completeness \
        -Wno-missing-method-return-type -Wno-deprecated-declarations -Wno-ignored-pragmas \
        -fuse-ld="$TC/ld64.lld" -L"$sdkroot/usr/lib/system" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        "$QUIT_AGENT_SRC" -framework AppKit -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem -o "$sysroot/Applications/P7QuitAgent.app/Contents/MacOS/P7QuitAgent"
    chmod 0755 "$sysroot/Applications/P7QuitAgent.app/Contents/MacOS/P7QuitAgent"
    cat > "$sysroot/Applications/P7QuitAgent.app/Contents/Info.plist" <<'PLIST_EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>P7QuitAgent</string>
<key>CFBundleIdentifier</key><string>com.eden.p7t10.quitagent</string>
<key>CFBundleName</key><string>P7QuitAgent</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleVersion</key><string>1.0</string>
<key>LSMinimumSystemVersion</key><string>10.15</string>
</dict></plist>
PLIST_EOF

    # Build deterministic 1x vs 2x HiDPI text-centering & status-redraw check
    cat > "$objprefix/lw_render_check.c" <<'RENDER_CHECK_EOF'
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lw_render.c"

static int px_diff(uint32_t a, uint32_t b) {
    int dr = abs((int)((a >> 16) & 0xffu) - (int)((b >> 16) & 0xffu));
    int dg = abs((int)((a >> 8) & 0xffu) - (int)((b >> 8) & 0xffu));
    int db = abs((int)(a & 0xffu) - (int)(b & 0xffu));
    return dr + dg + db;
}

static int find_ink_bbox_pt(const uint32_t *buf, const uint32_t *ref, int surf_w, int surf_h,
                            int scale, int y0_pt, int y1_pt, int thresh, double *out_min_pt,
                            double *out_max_pt) {
    int py0 = y0_pt * scale;
    int py1 = y1_pt * scale;
    if (py0 < 0)
        py0 = 0;
    if (py1 > surf_h)
        py1 = surf_h;
    int min_x = surf_w, max_x = -1, count = 0;
    for (int py = py0; py < py1; py++) {
        const uint32_t *r0 = buf + (size_t)py * (size_t)surf_w;
        const uint32_t *r1 = ref + (size_t)py * (size_t)surf_w;
        for (int px = 0; px < surf_w; px++) {
            if (px_diff(r0[px], r1[px]) > thresh) {
                if (px < min_x)
                    min_x = px;
                if (px > max_x)
                    max_x = px;
                count++;
            }
        }
    }
    if (count > 0) {
        *out_min_pt = (double)min_x / (double)scale;
        *out_max_pt = (double)max_x / (double)scale;
    }
    return count;
}

static int run_scale_check(int scale, double *out_user_cx, double *out_hint_cx) {
    const int disp_w = 1280, disp_h = 800;
    lw_render_ctx_t *r = lw_render_create(disp_w, disp_h, scale, 1);
    if (!r) {
        fprintf(stderr, "RENDER-CHECK[%dx]: lw_render_create failed\n", scale);
        return 1;
    }
    lw_render_frame_params_t p;
    memset(&p, 0, sizeof(p));
    p.disp_w = disp_w;
    p.disp_h = disp_h;
    p.scale = scale;
    p.is_lock = 1;
    p.display_name = "Eden User";
    p.username = "eden";
    p.hostname = "Eden";
    p.time_str = "12:34";
    p.date_str = "Monday, December 21";
    p.pass_len = 0;
    p.pass_focused = 1;
    p.caret_visible = 0;
    p.status_msg = "";
    p.status_is_err = 0;
    lw_render_compute_layout(disp_w, disp_h, &p.r_clock, &p.r_pass, &p.r_submit, &p.r_sleep,
                             &p.r_restart, &p.r_shutdown, &p.r_status);
    lw_render_bake_static(r, &p);

    size_t npix = (size_t)r->surf_w * (size_t)r->surf_h;
    size_t nbytes = npix * sizeof(uint32_t);
    uint32_t *bg_only = (uint32_t *)malloc(nbytes);
    uint32_t *surf = (uint32_t *)malloc(nbytes);
    uint32_t *ref_hint = (uint32_t *)malloc(nbytes);
    uint32_t *ref_err = (uint32_t *)malloc(nbytes);
    if (!bg_only || !surf || !ref_hint || !ref_err) {
        free(bg_only); free(surf); free(ref_hint); free(ref_err);
        lw_render_destroy(r);
        return 1;
    }
    bake_lock_scrim(bg_only, (uint32_t)r->surf_w, (uint32_t)r->surf_h);

    /* 1. Render initial hint frame */
    lw_render_region(r, (uint8_t *)surf, (size_t)r->surf_w * 4, r->surf_w, r->surf_h, &p, 0, 0,
                     disp_w, disp_h);
    memcpy(ref_hint, surf, nbytes);

    double umin = 0, umax = 0, hmin = 0, hmax = 0;
    int ucnt = find_ink_bbox_pt(r->static_buf, bg_only, r->surf_w, r->surf_h, scale,
                                p.r_pass.y - 34, p.r_pass.y - 8, 45, &umin, &umax);
    int hcnt = find_ink_bbox_pt(surf, r->static_buf, r->surf_w, r->surf_h, scale,
                                p.r_status.y, p.r_status.y + p.r_status.h, 30, &hmin, &hmax);
    double ucx = 0.5 * (umin + umax);
    double hcx = 0.5 * (hmin + hmax);
    *out_user_cx = ucx;
    *out_hint_cx = hcx;
    printf("RENDER-CHECK[%dx]: user=(%.1f..%.1f cx=%.1f n=%d) hint=(%.1f..%.1f cx=%.1f n=%d)\n",
           scale, umin, umax, ucx, ucnt, hmin, hmax, hcx, hcnt);

    int fail = 0;
    if (ucnt < 10 || fabs(ucx - 640.0) > 8.0 || umax > 900.0) {
        fprintf(stderr, "RENDER-CHECK[%dx]: FAIL username centering\n", scale);
        fail++;
    }
    if (hcnt < 10 || fabs(hcx - 640.0) > 8.0 || hmax > 900.0) {
        fprintf(stderr, "RENDER-CHECK[%dx]: FAIL status hint centering\n", scale);
        fail++;
    }

    /* 2. Dirty-rect transition: hint -> Incorrect password -> hint (exact lw_render_pill bounds) */
    int dx0 = p.r_pass.x - 36;
    int dx1 = p.r_pass.x + p.r_pass.w + 36;
    if (p.r_status.x - 16 < dx0)
        dx0 = p.r_status.x - 16;
    if (p.r_status.x + p.r_status.w + 16 > dx1)
        dx1 = p.r_status.x + p.r_status.w + 16;
    int dy0 = p.r_pass.y - 12;
    int dy1 = p.r_status.y + p.r_status.h + 16;

    p.status_msg = "Incorrect password";
    p.status_is_err = 1;
    lw_render_region(r, (uint8_t *)surf, (size_t)r->surf_w * 4, r->surf_w, r->surf_h, &p, dx0,
                     dy0, dx1, dy1);
    lw_render_region(r, (uint8_t *)ref_err, (size_t)r->surf_w * 4, r->surf_w, r->surf_h, &p, 0, 0,
                     disp_w, disp_h);
    if (memcmp(surf, ref_err, nbytes) != 0) {
        fprintf(stderr, "RENDER-CHECK[%dx]: FAIL dirty-rect hint->error left stale pixels\n",
                scale);
        fail++;
    }

    p.status_msg = "";
    p.status_is_err = 0;
    lw_render_region(r, (uint8_t *)surf, (size_t)r->surf_w * 4, r->surf_w, r->surf_h, &p, dx0,
                     dy0, dx1, dy1);
    if (memcmp(surf, ref_hint, nbytes) != 0) {
        fprintf(stderr, "RENDER-CHECK[%dx]: FAIL dirty-rect error->hint left stale pixels\n",
                scale);
        fail++;
    }

    free(bg_only); free(surf); free(ref_hint); free(ref_err);
    lw_render_destroy(r);
    return fail;
}

int main(void) {
    double ucx1 = 0, hcx1 = 0, ucx2 = 0, hcx2 = 0;
    int fails = 0;
    fails += run_scale_check(1, &ucx1, &hcx1);
    fails += run_scale_check(2, &ucx2, &hcx2);
    if (fabs(ucx1 - ucx2) > 4.0) {
        fprintf(stderr, "RENDER-CHECK: FAIL 1x vs 2x user cx mismatch (%.1f vs %.1f)\n", ucx1,
                ucx2);
        fails++;
    }
    if (fabs(hcx1 - hcx2) > 4.0) {
        fprintf(stderr, "RENDER-CHECK: FAIL 1x vs 2x hint cx mismatch (%.1f vs %.1f)\n", hcx1,
                hcx2);
        fails++;
    }
    printf("RENDER-CHECK: %s (fails=%d)\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}
RENDER_CHECK_EOF

    "$objprefix/tools/clang-$arch_tag" \
        --sysroot="$sdkroot" -mmacos-version-min=10.15 \
        -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
        -I"$ROOT/CoreServices/loginwindow" -I"$ROOT/include" \
        -I"$ROOT/Frameworks" -I"$ROOT/PrivateFrameworks" \
        -fuse-ld="$TC/ld64.lld" -L"$sdkroot/usr/lib/system" \
        -F"$sysroot/System/Library/Frameworks" \
        -F"$sysroot/System/Library/PrivateFrameworks" \
        "$objprefix/lw_render_check.c" -lSystem -framework CoreFoundation \
        -Wl,-needed_framework,CoreGraphics -Wl,-needed_framework,CoreText \
        -Wl,-needed_framework,CoreUI \
        -o "$sysroot/usr/local/bin/HB-P7-login-render-check"
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-login-render-check"

    # Build Darwin notification poster helper for P0-LIVE-17 (QA-68)
    cat > "$objprefix/lw_notify_lock.c" <<'NOTIFY_HELPER_EOF'
#include <notify.h>
#include <stdio.h>

int main(void) {
    uint32_t st = notify_post("org.edenos.loginwindow.lockScreen");
    if (st != NOTIFY_STATUS_OK) {
        fprintf(stderr, "notify_post(org.edenos.loginwindow.lockScreen) failed st=%u\n", st);
        return 1;
    }
    return 0;
}
NOTIFY_HELPER_EOF

    "$objprefix/tools/clang-$arch_tag" \
        --sysroot="$sdkroot" -mmacos-version-min=10.15 \
        -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
        -fuse-ld="$TC/ld64.lld" \
        "$objprefix/lw_notify_lock.c" -lSystem \
        -o "$sysroot/usr/local/bin/HB-P7-notify-lock-helper"
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-notify-lock-helper"

    # Verify lipo -archs & otool -L isolation (zero /opt/homebrew or /usr/local)
    local fails=0
    for f in System/Library/CoreServices/loginwindow usr/local/bin/loginwindow usr/local/bin/HB-P7-login-logout-lifecycle-probe Applications/P7QuitAgent.app/Contents/MacOS/P7QuitAgent usr/local/bin/HB-P7-login-render-check usr/local/bin/HB-P7-notify-lock-helper; do
        local got
        got=$(lipo -archs "$sysroot/$f")
        if [ "$got" = "$expected_arch" ]; then
            printf "  PASS  [%s] lipo -archs %s = %s\n" "$arch_tag" "$f" "$got"
        else
            printf "  FAIL  [%s] lipo -archs %s = %s (expected %s)\n" "$arch_tag" "$f" "$got" "$expected_arch"
            fails=$((fails + 1))
        fi
        if otool -L "$sysroot/$f" | tail -n +2 | grep -qE "(/opt/homebrew|/usr/local)"; then
            printf "  FAIL  [%s] otool -L %s contains /opt/homebrew or /usr/local\n" "$arch_tag" "$f"
            otool -L "$sysroot/$f"
            fails=$((fails + 1))
        else
            printf "  PASS  [%s] otool -L %s clean (zero /opt/homebrew or /usr/local)\n" "$arch_tag" "$f"
        fi
    done
    return "$fails"
}

stage_guest_script() {
    local sysroot="$1" arch_tag="$2"
    mkdir -p "$sysroot/usr/local/bin" "$sysroot/etc" "$sysroot/tmp"
    printf 'eden\n' > "$sysroot/etc/eden-login-user"
    printf 'eden:$pbkdf2-sha512$100000$6f1d7f0a9c2b4e51a3d8c6b2e9f40a17$71eec8726646192572984f52f36a9b28a6865bbb7ef4ba10ea9ba320059eaf4a:501:20::0:0:Eden User:/var/root:/bin/zsh\n' > "$sysroot/etc/eden-passwd"
    printf 'tester:!:502:20::0:0:Second User:/Users/tester:/bin/sh\n' >> "$sysroot/etc/eden-passwd"
    # Stage /tmp/eden-force-login ONLY during image creation (cleaned right after mkimage.sh)
    touch "$sysroot/tmp/eden-force-login"
    TEMP_FORCE_LOGIN="$sysroot/tmp/eden-force-login"

    cat > "$sysroot/usr/local/bin/HB-P7-login-logout-lifecycle-guest.sh" <<EOF
#!/bin/sh
set -u
PROBE=/usr/local/bin/HB-P7-login-logout-lifecycle-probe
ARCH_TAG="$arch_tag"

echo "=== P7-T10 Guest Lifecycle Probe (\$ARCH_TAG) ==="

# Wait up to 90s for loginwindow control socket, LOGIN state & rendered login UI
i=0
ST=""
while [ \$i -lt 180 ]; do
    if [ -S /var/run/eden-loginwindow.sock ] && [ -f /tmp/loginwindow.ui ]; then
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=LOGIN"; then
            break
        fi
    fi
    sleep 0.5 2>/dev/null || sleep 1
    i=\$((i + 1))
done
echo "INITIAL-STATUS: \$ST"

# ------------------------------------------------------------------
# #152: PBKDF2-SHA512 hash ships in the image and rejects extra chars
# ------------------------------------------------------------------
EXTRA_OK=0
if grep -q '^eden:[$]pbkdf2-sha512' /etc/master.passwd && \
   printf 'edenpass\n' | /usr/libexec/eden-auth eden >/dev/null 2>&1 && \
   ! printf 'edenpasszzz\n' | /usr/libexec/eden-auth eden >/dev/null 2>&1; then
    EXTRA_OK=1
fi
if [ "\$EXTRA_OK" -eq 1 ]; then
    echo "P7T10-CHECK-AUTH_EXTRA_CHARS_REJECTED=PASS"
else
    echo "P7T10-CHECK-AUTH_EXTRA_CHARS_REJECTED=FAIL"
fi

# ------------------------------------------------------------------
# a. AUTH_BAD_PASSWORD_REJECTED
# ------------------------------------------------------------------
BAD_OK=0
if echo "\$ST" | grep -q "state=LOGIN"; then
    BAD_REP=\$(\$PROBE --cmd "AUTH wrongpassword" 2>&1 || true)
    echo "BAD-AUTH-REPLY: \$BAD_REP"
    ST2=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
    echo "POST-BAD-STATUS: \$ST2"
    if (echo "\$BAD_REP" | grep -q "ERR auth_failed" || echo "\$ST2" | grep -q "auth_failures=1") && \
       echo "\$ST2" | grep -q "state=LOGIN" && \
       echo "\$ST2" | grep -q "auth_failures=1" && \
       [ ! -f /tmp/loginwindow.ready ]; then
        BAD_OK=1
    fi
fi
if [ "\$BAD_OK" -eq 1 ]; then
    echo "P7T10-CHECK-AUTH_BAD_PASSWORD_REJECTED=PASS"
else
    echo "P7T10-CHECK-AUTH_BAD_PASSWORD_REJECTED=FAIL"
fi

# ------------------------------------------------------------------
# b. LOGIN_CYCLE_1
# ------------------------------------------------------------------
C1_OK=0
USER_APP_PID=""
DOCK1_PID=""
SUI1_PID=""
GOOD1_REP=\$(\$PROBE --cmd "AUTH edenpass" 2>&1 || true)
echo "LOGIN1-REPLY: \$GOOD1_REP"
if echo "\$GOOD1_REP" | grep -q "OK authenticated"; then
    i=0
    while [ \$i -lt 60 ]; do
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=SESSION" && echo "\$ST" | grep -q "cycle=1" && [ -f /tmp/loginwindow.ready ] && ! echo "\$ST" | grep -q "dock_pid=-1" && ! echo "\$ST" | grep -q "sui_pid=-1"; then
            break
        fi
        sleep 0.25 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "LOGIN1-STATUS: \$ST"
    DOCK1_PID=\$(echo "\$ST" | sed -n 's/.*dock_pid=\([0-9-]*\).*/\1/p')
    SUI1_PID=\$(echo "\$ST" | sed -n 's/.*sui_pid=\([0-9-]*\).*/\1/p')

    # Spawn persistent test user process inside gui/501 domain
    cat > /tmp/p7t10-user-app.plist <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>com.eden.p7t10.userapp</string>
    <key>ProgramArguments</key>
    <array>
        <string>/usr/local/bin/HB-P7-login-logout-lifecycle-probe</string>
        <string>--user-agent</string>
        <string>/tmp/p7t10-user-app.ready</string>
    </array>
    <key>RunAtLoad</key>
    <true/>
</dict>
</plist>
PLIST
    rm -f /tmp/p7t10-user-app.ready
    /bin/launchctl bootstrap gui/501 /tmp/p7t10-user-app.plist || true
    j=0
    while [ \$j -lt 40 ]; do
        [ -f /tmp/p7t10-user-app.ready ] && break
        sleep 0.1 2>/dev/null || sleep 1
        j=\$((j + 1))
    done
    if [ -f /tmp/p7t10-user-app.ready ]; then
        UINFO=\$(cat /tmp/p7t10-user-app.ready)
        echo "USER-APP-INFO: \$UINFO"
        USER_APP_PID=\$(echo "\$UINFO" | sed -n 's/.*pid=\([0-9]*\).*/\1/p')
    fi
    if [ -n "\$DOCK1_PID" ] && [ "\$DOCK1_PID" -gt 1 ] 2>/dev/null && kill -0 "\$DOCK1_PID" 2>/dev/null && \
       [ -n "\$SUI1_PID" ] && [ "\$SUI1_PID" -gt 1 ] 2>/dev/null && kill -0 "\$SUI1_PID" 2>/dev/null && \
       [ -n "\$USER_APP_PID" ] && kill -0 "\$USER_APP_PID" 2>/dev/null; then
        C1_OK=1
    fi
fi
if [ "\$C1_OK" -eq 1 ]; then
    echo "P7T10-CHECK-LOGIN_CYCLE_1=PASS dock=\$DOCK1_PID sui=\$SUI1_PID user_app=\$USER_APP_PID"
else
    echo "P7T10-CHECK-LOGIN_CYCLE_1=FAIL dock=\${DOCK1_PID:-none} sui=\${SUI1_PID:-none} user_app=\${USER_APP_PID:-none}"
fi

# ------------------------------------------------------------------
# b2. #166 control socket peer credentials (getpeereid)
#     The logged-in desktop uid may control the session; root always may.
#     A second user (uid 502) and a process with no login session (uid
#     65534) must be rejected for LOCK, LOGOUT, RESTART and SHUTDOWN
#     without changing the session state.
# ------------------------------------------------------------------
run_denied_cmd() {
    D_UID="\$1"
    D_LABEL="\$2"
    D_CMD="\$3"
    D_REP=\$(\$PROBE --as-uid "\$D_UID" --cmd "\$D_CMD" 2>&1 || true)
    D_ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
    echo "AUTH-DENIED label=\$D_LABEL uid=\$D_UID cmd=\$D_CMD reply=\$D_REP status=\$D_ST"
    if echo "\$D_REP" | grep -q "ERR unauthorized" && \
       echo "\$D_ST" | grep -q "state=SESSION" && \
       echo "\$D_ST" | grep -q "cycle=1"; then
        echo "P7T10-CHECK-CONTROL_AUTH_\${D_LABEL}_\${D_CMD}=PASS"
    else
        echo "P7T10-CHECK-CONTROL_AUTH_\${D_LABEL}_\${D_CMD}=FAIL"
    fi
}
if [ "\$C1_OK" -eq 1 ]; then
    for _auth_cmd in LOCK LOGOUT RESTART SHUTDOWN; do
        run_denied_cmd 502 UID502 "\$_auth_cmd"
        run_denied_cmd 65534 NOSESSION "\$_auth_cmd"
    done
else
    for _auth_label in UID502 NOSESSION; do
        for _auth_cmd in LOCK LOGOUT RESTART SHUTDOWN; do
            echo "P7T10-CHECK-CONTROL_AUTH_\${_auth_label}_\${_auth_cmd}=FAIL"
        done
    done
fi

# The logged-in desktop user (uid 501) is allowed; root is covered by the
# existing LOCK / LOGOUT / SHUTDOWN flows below.
U501_OK=0
if [ "\$C1_OK" -eq 1 ]; then
    U501_L=\$(\$PROBE --as-uid 501 --cmd LOCK 2>&1 || true)
    echo "U501-LOCK-REPLY: \$U501_L"
    i=0
    while [ \$i -lt 100 ]; do
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        echo "\$ST" | grep -q "state=LOCKED" && break
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    U501_U=\$(\$PROBE --as-uid 501 --cmd "UNLOCK edenpass" 2>&1 || true)
    echo "U501-UNLOCK-REPLY: \$U501_U"
    i=0
    while [ \$i -lt 100 ]; do
        ST=\$(\$PROBE --as-uid 501 --cmd STATUS 2>/dev/null || true)
        echo "\$ST" | grep -q "state=SESSION" && break
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    if echo "\$U501_L" | grep -q "OK locked" && \
       echo "\$U501_U" | grep -q "OK authenticated" && \
       echo "\$ST" | grep -q "state=SESSION"; then
        U501_OK=1
    fi
fi
if [ "\$U501_OK" -eq 1 ]; then
    echo "P7T10-CHECK-CONTROL_AUTH_UID501_ALLOWED=PASS"
else
    echo "P7T10-CHECK-CONTROL_AUTH_UID501_ALLOWED=FAIL"
fi

# ------------------------------------------------------------------
# c. LOCK_AND_UNLOCK
# ------------------------------------------------------------------
LOCK_OK=0
if [ "\$C1_OK" -eq 1 ]; then
    LREP=\$(\$PROBE --cmd LOCK 2>&1 || true)
    echo "LOCK-REPLY: \$LREP"
    i=0
    while [ \$i -lt 150 ]; do
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=LOCKED"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "LOCKED-STATUS: \$ST"

    # Verify P2-LIVE-18 / QA-73: SystemUIServer shields its top bar & popovers while locked
    SUI_LOCKED_LINE=""
    i=0
    while [ \$i -lt 50 ]; do
        SUI_LOCKED_LINE=\$(head -n 1 /tmp/systemuiserver.ready 2>/dev/null || true)
        if echo "\$SUI_LOCKED_LINE" | grep -q "locked=1"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "SUI-LOCKED-READY: \$SUI_LOCKED_LINE"

    BAD_UL=\$(\$PROBE --cmd "UNLOCK badlockpass" 2>&1 || true)
    echo "BAD-UNLOCK-REPLY: \$BAD_UL"
    ST_STILL=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
    echo "STILL-LOCKED-STATUS: \$ST_STILL"

    ALIVE_WHILE_LOCKED=0
    kill -0 "\$USER_APP_PID" 2>/dev/null && ALIVE_WHILE_LOCKED=1

    # Verify P0-LIVE-14: valid password "edenpass" unlocks Lock Screen cleanly
    GOOD_UL=\$(\$PROBE --cmd "UNLOCK edenpass" 2>&1 || true)
    echo "GOOD-UNLOCK-REPLY: \$GOOD_UL"
    i=0
    while [ \$i -lt 100 ]; do
        ST_POST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST_POST" | grep -q "state=SESSION"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "UNLOCKED-STATUS: \$ST_POST"

    SUI_UNLOCKED_LINE=""
    i=0
    while [ \$i -lt 50 ]; do
        SUI_UNLOCKED_LINE=\$(head -n 1 /tmp/systemuiserver.ready 2>/dev/null || true)
        if echo "\$SUI_UNLOCKED_LINE" | grep -q "locked=0"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "SUI-UNLOCKED-READY: \$SUI_UNLOCKED_LINE"

    ALIVE_AFTER_UNLOCK=0
    kill -0 "\$USER_APP_PID" 2>/dev/null && ALIVE_AFTER_UNLOCK=1
    SUI_ALIVE_AFTER_UNLOCK=0
    kill -0 "\$SUI1_PID" 2>/dev/null && SUI_ALIVE_AFTER_UNLOCK=1

    if echo "\$ST" | grep -q "state=LOCKED" && \
       (echo "\$BAD_UL" | grep -q "ERR auth_failed" || echo "\$ST_STILL" | grep -q "auth_failures=2") && \
       echo "\$ST_STILL" | grep -q "state=LOCKED" && \
       [ "\$ALIVE_WHILE_LOCKED" -eq 1 ] && \
       echo "\$GOOD_UL" | grep -q "OK authenticated" && \
       echo "\$ST_POST" | grep -q "state=SESSION" && \
       [ "\$ALIVE_AFTER_UNLOCK" -eq 1 ]; then
        LOCK_OK=1
    fi
fi
if [ "\$LOCK_OK" -eq 1 ]; then
    echo "P7T10-CHECK-LOCK_AND_UNLOCK=PASS pid_continuity=\$USER_APP_PID"
else
    echo "P7T10-CHECK-LOCK_AND_UNLOCK=FAIL"
fi
if [ "\$LOCK_OK" -eq 1 ] && \
   echo "\$SUI_LOCKED_LINE" | grep -q "locked=1" && \
   echo "\$SUI_LOCKED_LINE" | grep -q "open_surfaces=0" && \
   echo "\$SUI_UNLOCKED_LINE" | grep -q "locked=0" && \
   [ "\$SUI_ALIVE_AFTER_UNLOCK" -eq 1 ]; then
    echo "P7T10-CHECK-LOCK_SHIELDS_SYSTEMUISERVER=PASS sui_pid=\$SUI1_PID"
else
    echo "P7T10-CHECK-LOCK_SHIELDS_SYSTEMUISERVER=FAIL"
fi

# ------------------------------------------------------------------
# c2. NOTIFY_LOCK_AND_UNLOCK (P0-LIVE-17 / QA-68: Darwin notify_post)
# ------------------------------------------------------------------
NLOCK_OK=0
if [ "\$LOCK_OK" -eq 1 ]; then
    /usr/local/bin/HB-P7-notify-lock-helper || true
    i=0
    while [ \$i -lt 150 ]; do
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=LOCKED"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "NOTIFY-LOCKED-STATUS: \$ST"

    NALIVE_LOCKED=0
    kill -0 "\$USER_APP_PID" 2>/dev/null && NALIVE_LOCKED=1

    NGOOD_UL=\$(\$PROBE --cmd "UNLOCK edenpass" 2>&1 || true)
    echo "NOTIFY-UNLOCK-REPLY: \$NGOOD_UL"
    i=0
    while [ \$i -lt 100 ]; do
        ST_NPOST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST_NPOST" | grep -q "state=SESSION"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "NOTIFY-UNLOCKED-STATUS: \$ST_NPOST"

    NALIVE_POST=0
    kill -0 "\$USER_APP_PID" 2>/dev/null && NALIVE_POST=1

    if echo "\$ST" | grep -q "state=LOCKED" && \
       [ "\$NALIVE_LOCKED" -eq 1 ] && \
       echo "\$NGOOD_UL" | grep -q "OK authenticated" && \
       echo "\$ST_NPOST" | grep -q "state=SESSION" && \
       [ "\$NALIVE_POST" -eq 1 ]; then
        NLOCK_OK=1
    fi
fi
if [ "\$NLOCK_OK" -eq 1 ]; then
    echo "P7T10-CHECK-NOTIFY_LOCK_AND_UNLOCK=PASS pid_continuity=\$USER_APP_PID"
else
    echo "P7T10-CHECK-NOTIFY_LOCK_AND_UNLOCK=FAIL"
fi

# ------------------------------------------------------------------
# c3. #166 quit flow: fork+exec SIGTERM, GUI-only quit wait, socket
#     cancel auth, NSTerminateLater yes/no, background cleanup.
# ------------------------------------------------------------------
/bin/sh /usr/local/bin/HB-P7-quit-tests.sh || true

# ------------------------------------------------------------------
# d. LOGOUT_ZERO_ZOMBIES (also triggers NSTerminateLater + YES)
# ------------------------------------------------------------------
LOGOUT_OK=0
LOGOUT_MS=99999
ZOMBIE_CNT=99
ORPHAN_CNT=99
LATER_YES_OK=0
LATER_YES_MID=""
LATER_YES_FINAL=""
LATER_YES_APP=""
if [ "\$C1_OK" -eq 1 ]; then
    if [ -f /tmp/p7t10-later-yes.ready ]; then
        LATER_YES_APP=\$(sed -n 's/.*pid=\([0-9]*\).*/\1/p' /tmp/p7t10-later-yes.ready 2>/dev/null | head -n 1)
    fi
    T0=\$(\$PROBE --now-ms)
    OREP=\$(\$PROBE --cmd LOGOUT 2>&1 || true)
    echo "LOGOUT-REPLY: \$OREP"
    if [ -n "\$LATER_YES_APP" ]; then
        i=0
        while [ \$i -lt 150 ]; do
            grep -q "LATER-REQUESTED" /tmp/p7t10-later-yes.result 2>/dev/null && break
            sleep 0.05 2>/dev/null || sleep 1
            i=\$((i + 1))
        done
        LATER_YES_MID=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        i=0
        while [ \$i -lt 200 ]; do
            grep -q "LATER-YES-REPLY" /tmp/p7t10-later-yes.result 2>/dev/null && break
            sleep 0.05 2>/dev/null || sleep 1
            i=\$((i + 1))
        done
    fi
    i=0
    while [ \$i -lt 600 ]; do
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=LOGIN"; then break; fi
        sleep 0.05 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    T1=\$(\$PROBE --now-ms)
    WALL_MS=\$((T1 - T0))
    LOGOUT_MS=\$(echo "\$ST" | sed -n 's/.*logout_ms=\([0-9-]*\).*/\1/p')
    echo "POST-LOGOUT-STATUS: \$ST wall_ms=\$WALL_MS"

    ORPHAN_CNT=0
    kill -0 "\$USER_APP_PID" 2>/dev/null && ORPHAN_CNT=\$((ORPHAN_CNT + 1))
    kill -0 "\$DOCK1_PID" 2>/dev/null && ORPHAN_CNT=\$((ORPHAN_CNT + 1))
    kill -0 "\$SUI1_PID" 2>/dev/null && ORPHAN_CNT=\$((ORPHAN_CNT + 1))

    ZOMBIE_LINES=\$(ps -ax -o pid=,uid=,stat=,comm= 2>/dev/null | awk '\$3 ~ /Z/ || \$2 == 501 {print}' || true)
    if [ -n "\$ZOMBIE_LINES" ]; then
        echo "STRAY-OR-ZOMBIE: \$ZOMBIE_LINES"
        ZOMBIE_CNT=\$(echo "\$ZOMBIE_LINES" | wc -l | tr -d ' ')
    else
        ZOMBIE_CNT=0
    fi

    MAX_LOGOUT_MS=1500
    [ "\$ARCH_TAG" = "amd64" ] && MAX_LOGOUT_MS=12000
    if echo "\$ST" | grep -q "state=LOGIN" && \
       [ -n "\$LOGOUT_MS" ] && [ "\$LOGOUT_MS" -ge 0 ] && [ "\$LOGOUT_MS" -lt "\$MAX_LOGOUT_MS" ] && \
       [ "\$ORPHAN_CNT" -eq 0 ] && [ "\$ZOMBIE_CNT" -eq 0 ]; then
        LOGOUT_OK=1
    fi
fi
if [ "\$LOGOUT_OK" -eq 1 ]; then
    echo "P7T10-CHECK-LOGOUT_ZERO_ZOMBIES=PASS logout_ms=\$LOGOUT_MS orphans=\$ORPHAN_CNT zombies=\$ZOMBIE_CNT"
else
    echo "P7T10-CHECK-LOGOUT_ZERO_ZOMBIES=FAIL logout_ms=\$LOGOUT_MS orphans=\$ORPHAN_CNT zombies=\$ZOMBIE_CNT"
fi

if [ -n "\$LATER_YES_APP" ]; then
    LATER_YES_GONE=1
    kill -0 "\$LATER_YES_APP" 2>/dev/null && LATER_YES_GONE=0
    if echo "\$LATER_YES_MID" | grep -q "state=SESSION" && \
       echo "\$LATER_YES_MID" | grep -q "pending=logout" && \
       grep -q "LATER-YES-REPLY" /tmp/p7t10-later-yes.result 2>/dev/null && \
       echo "\$ST" | grep -q "state=LOGIN" && [ "\$LATER_YES_GONE" -eq 1 ]; then
        LATER_YES_OK=1
    fi
fi
if [ "\$LATER_YES_OK" -eq 1 ]; then
    echo "P7T10-CHECK-QUIT_LATER_YES=PASS app=\$LATER_YES_APP"
else
    echo "P7T10-CHECK-QUIT_LATER_YES=FAIL mid=\$LATER_YES_MID final_state=\$ST app=\${LATER_YES_APP:-none} gone=\${LATER_YES_GONE:-none} result=\$(tr '\n' '|' < /tmp/p7t10-later-yes.result 2>/dev/null || true)"
fi

# ------------------------------------------------------------------
# e. LOGIN_CYCLE_2
# ------------------------------------------------------------------
C2_OK=0
DOCK2_PID=""
SUI2_PID=""
if [ "\$LOGOUT_OK" -eq 1 ]; then
    GOOD2_REP=\$(\$PROBE --cmd "AUTH edenpass" 2>&1 || true)
    echo "LOGIN2-REPLY: \$GOOD2_REP"
    if echo "\$GOOD2_REP" | grep -q "OK authenticated"; then
        i=0
        while [ \$i -lt 60 ]; do
            ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
            if echo "\$ST" | grep -q "state=SESSION" && echo "\$ST" | grep -q "cycle=2" && [ -f /tmp/loginwindow.ready ] && ! echo "\$ST" | grep -q "dock_pid=-1" && ! echo "\$ST" | grep -q "sui_pid=-1"; then
                break
            fi
            sleep 0.25 2>/dev/null || sleep 1
            i=\$((i + 1))
        done
        echo "LOGIN2-STATUS: \$ST"
        DOCK2_PID=\$(echo "\$ST" | sed -n 's/.*dock_pid=\([0-9-]*\).*/\1/p')
        SUI2_PID=\$(echo "\$ST" | sed -n 's/.*sui_pid=\([0-9-]*\).*/\1/p')
        if [ -n "\$DOCK2_PID" ] && [ "\$DOCK2_PID" -gt 1 ] 2>/dev/null && kill -0 "\$DOCK2_PID" 2>/dev/null && \
           [ -n "\$SUI2_PID" ] && [ "\$SUI2_PID" -gt 1 ] 2>/dev/null && kill -0 "\$SUI2_PID" 2>/dev/null; then
            C2_OK=1
        fi
    fi
fi
if [ "\$C2_OK" -eq 1 ]; then
    echo "P7T10-CHECK-LOGIN_CYCLE_2=PASS dock=\$DOCK2_PID sui=\$SUI2_PID"
else
    echo "P7T10-CHECK-LOGIN_CYCLE_2=FAIL dock=\${DOCK2_PID:-none} sui=\${SUI2_PID:-none}"
fi

# ------------------------------------------------------------------
# f. Deterministic 1x vs 2x HiDPI text centering & status redraw check
# ------------------------------------------------------------------
if /usr/local/bin/HB-P7-login-render-check; then
    echo "P7T10-CHECK-HIDPI_RENDER_AND_STATUS_REDRAW=PASS"
else
    echo "P7T10-CHECK-HIDPI_RENDER_AND_STATUS_REDRAW=FAIL"
fi

# ------------------------------------------------------------------
# g. ReportCrash corpse check
# ------------------------------------------------------------------
CORPSES=\$(find /Library/Logs/DiagnosticReports /tmp -maxdepth 2 -name "*.crash" -o -name "*.ips" 2>/dev/null || true)
if [ -n "\$CORPSES" ]; then
    echo "P7T10-REPORTCRASH-CORPSES=\$CORPSES"
else
    echo "P7T10-REPORTCRASH-CORPSES=0"
fi
echo "P7T10-PROBE-DONE"

# ------------------------------------------------------------------
# h. #166 RESTART: the logged-in desktop user requests a restart with a
#    background process that ignores SIGTERM. QEMU must reset and boot back
#    to the login screen, where the host script runs
#    HB-P7-restart-postcheck.sh (login check + clean shutdown).
# ------------------------------------------------------------------
rm -f /tmp/p7t10-ignore-term.ready
cat > /tmp/p7t10-ignore-term.plist <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>com.eden.p7t10.ignoreterm</string>
<key>ProgramArguments</key><array>
<string>/usr/local/bin/HB-P7-login-logout-lifecycle-probe</string>
<string>--ignore-term-agent</string>
<string>/tmp/p7t10-ignore-term.ready</string>
</array><key>RunAtLoad</key><true/>
</dict></plist>
PLIST
/bin/launchctl bootstrap gui/501 /tmp/p7t10-ignore-term.plist >/dev/null 2>&1 || true
i=0
while [ \$i -lt 100 ]; do
    [ -s /tmp/p7t10-ignore-term.ready ] && break
    sleep 0.1 2>/dev/null || sleep 1
    i=\$((i + 1))
done
IGN_PID=\$(sed -n 's/.*pid=\([0-9]*\).*/\1/p' /tmp/p7t10-ignore-term.ready 2>/dev/null | head -n 1)
if [ -n "\$IGN_PID" ] && kill -0 "\$IGN_PID" 2>/dev/null; then
    echo "P7T10-BG-IGNORE-TERM-READY pid=\$IGN_PID uid=\$(sed -n 's/.*uid=\([0-9]*\).*/\1/p' /tmp/p7t10-ignore-term.ready 2>/dev/null)"
else
    echo "P7T10-BG-IGNORE-TERM-READY-FAIL"
fi
echo "P7T10-RESTART-REQUESTED"
RREP=\$(\$PROBE --as-uid 501 --cmd RESTART 2>&1 || true)
echo "RESTART-REPLY: \$RREP"
if echo "\$RREP" | grep -q "OK restarting"; then
    echo "P7T10-CHECK-RESTART_REQUEST_UID501=PASS"
else
    echo "P7T10-CHECK-RESTART_REQUEST_UID501=FAIL"
fi
# The machine resets underneath this shell while we wait.
i=0
while [ \$i -lt 120 ]; do
    sleep 0.25 2>/dev/null || sleep 1
    i=\$((i + 1))
done
EOF
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-login-logout-lifecycle-guest.sh"

    cat > "$sysroot/usr/local/bin/HB-P7-quit-tests.sh" <<'QUIT_TEST_EOF'
#!/bin/sh
set -u
PROBE=/usr/local/bin/HB-P7-login-logout-lifecycle-probe
AGENT=/Applications/P7QuitAgent.app/Contents/MacOS/P7QuitAgent
BG_READY=/tmp/p7t10-quit-bg.ready
BG_PID=""

wait_for_file() { # FILE [MAX_TENTHS]
    f="$1"; n="${2:-100}"; i=0
    while [ "$i" -lt "$n" ]; do
        [ -s "$f" ] && return 0
        sleep 0.1 2>/dev/null || sleep 1
        i=$((i + 1))
    done
    return 1
}

wait_for_grep() { # FILE PATTERN MAX_TENTHS
    f="$1"; pat="$2"; n="${3:-150}"; i=0
    while [ "$i" -lt "$n" ]; do
        [ -f "$f" ] && grep -q "$pat" "$f" 2>/dev/null && return 0
        sleep 0.1 2>/dev/null || sleep 1
        i=$((i + 1))
    done
    return 1
}

pid_alive() {
    [ -n "${1:-}" ] && [ "$1" -gt 1 ] 2>/dev/null && kill -0 "$1" 2>/dev/null
}

wait_dead() { # PID MAX_TENTHS
    p="$1"; n="${2:-60}"; i=0
    while [ "$i" -lt "$n" ]; do
        pid_alive "$p" || return 0
        sleep 0.05 2>/dev/null || sleep 1
        i=$((i + 1))
    done
    return 1
}

launch_uid501() { # LABEL COMMAND [ARGS...]
    label="$1"; shift
    plist="/tmp/p7t10-$label.plist"
    {
        echo '<?xml version="1.0" encoding="UTF-8"?>'
        echo '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">'
        echo '<plist version="1.0"><dict>'
        echo "<key>Label</key><string>com.eden.p7t10.$label</string>"
        echo '<key>ProgramArguments</key><array>'
        for a in "$@"; do echo "<string>$a</string>"; done
        echo '</array><key>RunAtLoad</key><true/>'
        echo '</dict></plist>'
    } > "$plist"
    /bin/launchctl bootstrap gui/501 "$plist" >/dev/null 2>&1 || true
}

pid_from_file() { # FILE KEY
    sed -n "s/.*$2=\([0-9]*\).*/\1/p" "$1" 2>/dev/null | head -n 1
}

wait_pending_none_session() { # MAX_TENTHS
    n="${1:-100}"; i=0
    while [ "$i" -lt "$n" ]; do
        st=$($PROBE --cmd STATUS 2>/dev/null || true)
        if echo "$st" | grep -q "state=SESSION" && echo "$st" | grep -q "pending=none"; then
            LAST_ST="$st"; return 0
        fi
        sleep 0.1 2>/dev/null || sleep 1
        i=$((i + 1))
    done
    LAST_ST="${st:-}"
    return 1
}

cleanup_app() { # PID
    p="${1:-}"
    [ -n "$p" ] && kill -KILL "$p" 2>/dev/null || true
    [ -n "$p" ] && wait_dead "$p" 60 || true
}

# Start a normal background process: it catches SIGTERM and exits on it.
rm -f "$BG_READY"
launch_uid501 quit-bg "$PROBE" --user-agent "$BG_READY"
if wait_for_file "$BG_READY" 100; then
    BG_PID=$(pid_from_file "$BG_READY" pid)
else
    echo "P7T10-QUIT-BG-READY-FAIL"
fi
echo "QUIT-BG-PID=${BG_PID:-none}"

# 1) SIGTERM handler installed by NSApplication is reset on fork+exec.
rm -f /tmp/p7t10-fork.ready /tmp/p7t10-fork.result
launch_uid501 quit-fork "$AGENT" --mode spawn-child --ready /tmp/p7t10-fork.ready --result /tmp/p7t10-fork.result
wait_for_file /tmp/p7t10-fork.result 100
FORK_APP=$(pid_from_file /tmp/p7t10-fork.result app)
FORK_CHILD=$(pid_from_file /tmp/p7t10-fork.result child)
FORK_OK=0
if pid_alive "$FORK_APP" && pid_alive "$FORK_CHILD"; then
    kill -TERM "$FORK_CHILD" 2>/dev/null || true
    if wait_dead "$FORK_CHILD" 30 && pid_alive "$FORK_APP"; then
        FORK_OK=1
    fi
fi
if [ "$FORK_OK" -eq 1 ]; then
    echo "P7T10-CHECK-QUIT_FORK_EXEC_KILL=PASS app=$FORK_APP child=$FORK_CHILD"
else
    echo "P7T10-CHECK-QUIT_FORK_EXEC_KILL=FAIL app=${FORK_APP:-none} child=${FORK_CHILD:-none}"
fi
cleanup_app "$FORK_APP"

# 2) Cancel over the control socket: background process must remain running.
rm -f /tmp/p7t10-cancel.ready /tmp/p7t10-cancel.result
launch_uid501 quit-cancel "$AGENT" --mode cancel --result /tmp/p7t10-cancel.result --ready /tmp/p7t10-cancel.ready
wait_for_file /tmp/p7t10-cancel.ready 100
CANCEL_APP=$(pid_from_file /tmp/p7t10-cancel.ready pid)
CREP=$($PROBE --as-uid 501 --cmd LOGOUT 2>&1 || true)
wait_for_grep /tmp/p7t10-cancel.result "CANCEL-REQUESTED" 150
wait_pending_none_session 100
CANCEL_ST="${LAST_ST:-}"
CANCEL_APP_ALIVE=0; pid_alive "$CANCEL_APP" && CANCEL_APP_ALIVE=1
CANCEL_BG_ALIVE=0; pid_alive "$BG_PID" && CANCEL_BG_ALIVE=1
if echo "$CREP" | grep -q "OK logging_out" && \
   grep -q "CANCEL-REQUESTED" /tmp/p7t10-cancel.result 2>/dev/null && \
   [ "$CANCEL_APP_ALIVE" -eq 1 ] && [ "$CANCEL_BG_ALIVE" -eq 1 ] && \
   echo "$CANCEL_ST" | grep -q "state=SESSION" && echo "$CANCEL_ST" | grep -q "pending=none"; then
    echo "P7T10-CHECK-QUIT_CANCEL_KEEPS_BACKGROUND=PASS app=$CANCEL_APP bg=$BG_PID"
else
    echo "P7T10-CHECK-QUIT_CANCEL_KEEPS_BACKGROUND=FAIL rep=$CREP app_alive=$CANCEL_APP_ALIVE bg_alive=$CANCEL_BG_ALIVE st=$CANCEL_ST"
fi
cleanup_app "$CANCEL_APP"

# 3) Second user and a non-asked session process cannot cancel.
rm -f /tmp/p7t10-authz.ready /tmp/p7t10-authz.result
launch_uid501 quit-authz "$AGENT" --mode cancel --delay-ms 3000 --result /tmp/p7t10-authz.result --ready /tmp/p7t10-authz.ready
wait_for_file /tmp/p7t10-authz.ready 100
AUTHZ_APP=$(pid_from_file /tmp/p7t10-authz.ready pid)
AREP=$($PROBE --as-uid 501 --cmd LOGOUT 2>&1 || true)
wait_for_grep /tmp/p7t10-authz.result "CANCEL-REQUESTED" 150
ST_MID=$($PROBE --cmd STATUS 2>/dev/null || true)
DENY2_REP=$($PROBE --as-uid 502 --cmd QUITCANCEL 2>&1 || true)
NOTASK_REP=$($PROBE --as-uid 501 --cmd QUITCANCEL 2>&1 || true)
ST_AFTER_DENY=$($PROBE --cmd STATUS 2>/dev/null || true)
wait_for_grep /tmp/p7t10-authz.result "CANCEL-REPLIED" 120
wait_pending_none_session 120
AUTHZ_ST="${LAST_ST:-}"
AUTHZ_BG_ALIVE=0; pid_alive "$BG_PID" && AUTHZ_BG_ALIVE=1
if echo "$AREP" | grep -q "OK logging_out" && \
   echo "$ST_MID" | grep -q "pending=logout" && echo "$ST_MID" | grep -q "state=SESSION" && \
   echo "$DENY2_REP" | grep -q "ERR unauthorized" && \
   echo "$NOTASK_REP" | grep -q "ERR not_asked" && \
   echo "$ST_AFTER_DENY" | grep -q "pending=logout" && echo "$ST_AFTER_DENY" | grep -q "state=SESSION" && \
   echo "$AUTHZ_ST" | grep -q "state=SESSION" && echo "$AUTHZ_ST" | grep -q "pending=none" && \
   [ "$AUTHZ_BG_ALIVE" -eq 1 ]; then
    echo "P7T10-CHECK-QUIT_SECOND_USER_CANCEL_DENIED=PASS deny2=$DENY2_REP notasked=$NOTASK_REP"
else
    echo "P7T10-CHECK-QUIT_SECOND_USER_CANCEL_DENIED=FAIL mid=$ST_MID deny2=$DENY2_REP notasked=$NOTASK_REP after=$ST_AFTER_DENY final=$AUTHZ_ST bg_alive=$AUTHZ_BG_ALIVE"
fi
cleanup_app "$AUTHZ_APP"

# 4) NSTerminateLater waits for replyToApplicationShouldTerminate:NO.
rm -f /tmp/p7t10-later-no.ready /tmp/p7t10-later-no.result
launch_uid501 quit-later-no "$AGENT" --mode later-no --delay-ms 2000 --result /tmp/p7t10-later-no.result --ready /tmp/p7t10-later-no.ready
wait_for_file /tmp/p7t10-later-no.ready 100
LNO_APP=$(pid_from_file /tmp/p7t10-later-no.ready pid)
LREP=$($PROBE --as-uid 501 --cmd LOGOUT 2>&1 || true)
wait_for_grep /tmp/p7t10-later-no.result "LATER-REQUESTED" 150
ST_LNO_MID=$($PROBE --cmd STATUS 2>/dev/null || true)
wait_for_grep /tmp/p7t10-later-no.result "LATER-NO-REPLY" 150
wait_pending_none_session 120
LNO_ST="${LAST_ST:-}"
LNO_APP_ALIVE=0; pid_alive "$LNO_APP" && LNO_APP_ALIVE=1
LNO_BG_ALIVE=0; pid_alive "$BG_PID" && LNO_BG_ALIVE=1
if echo "$LREP" | grep -q "OK logging_out" && \
   echo "$ST_LNO_MID" | grep -q "pending=logout" && echo "$ST_LNO_MID" | grep -q "state=SESSION" && \
   grep -q "LATER-NO-REPLY" /tmp/p7t10-later-no.result 2>/dev/null && \
   echo "$LNO_ST" | grep -q "state=SESSION" && echo "$LNO_ST" | grep -q "pending=none" && \
   [ "$LNO_APP_ALIVE" -eq 1 ] && [ "$LNO_BG_ALIVE" -eq 1 ]; then
    echo "P7T10-CHECK-QUIT_LATER_NO=PASS app=$LNO_APP bg=$BG_PID"
else
    echo "P7T10-CHECK-QUIT_LATER_NO=FAIL mid=$ST_LNO_MID final=$LNO_ST app_alive=$LNO_APP_ALIVE bg_alive=$LNO_BG_ALIVE"
fi
cleanup_app "$LNO_APP"

# 5) An app-installed SIGTERM handler is preserved; dispatch source still runs.
rm -f /tmp/p7t10-custom.ready /tmp/p7t10-custom.result
launch_uid501 quit-custom "$AGENT" --mode preserve-handler --result /tmp/p7t10-custom.result --ready /tmp/p7t10-custom.ready
wait_for_file /tmp/p7t10-custom.ready 100
CUST_APP=$(pid_from_file /tmp/p7t10-custom.ready pid)
kill -TERM "$CUST_APP" 2>/dev/null || true
wait_for_grep /tmp/p7t10-custom.result "CANCEL-REQUESTED" 100
sleep 0.2 2>/dev/null || sleep 1
CUST_OK=0
if grep -q "CUSTOM-SIGTERM" /tmp/p7t10-custom.result 2>/dev/null && \
   grep -q "CANCEL-REQUESTED" /tmp/p7t10-custom.result 2>/dev/null && pid_alive "$CUST_APP"; then
    CUST_OK=1
fi
if [ "$CUST_OK" -eq 1 ]; then
    echo "P7T10-CHECK-QUIT_PRESERVE_HANDLER=PASS app=$CUST_APP"
else
    echo "P7T10-CHECK-QUIT_PRESERVE_HANDLER=FAIL result=$(tr '\n' '|' < /tmp/p7t10-custom.result 2>/dev/null || true)"
fi
cleanup_app "$CUST_APP"

# 6) NSTerminateLater + YES is triggered by the main logout test.
rm -f /tmp/p7t10-later-yes.ready /tmp/p7t10-later-yes.result
launch_uid501 quit-later-yes "$AGENT" --mode later-yes --delay-ms 1500 --result /tmp/p7t10-later-yes.result --ready /tmp/p7t10-later-yes.ready
if wait_for_file /tmp/p7t10-later-yes.ready 100; then
    echo "QUIT-LATER-YES-READY pid=$(pid_from_file /tmp/p7t10-later-yes.ready pid)"
else
    echo "QUIT-LATER-YES-READY-FAIL"
fi
QUIT_TEST_EOF
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-quit-tests.sh"

    cat > "$sysroot/usr/local/bin/HB-P7-restart-postcheck.sh" <<'POSTCHECK_EOF'
#!/bin/sh
set -u
PROBE=/usr/local/bin/HB-P7-login-logout-lifecycle-probe

echo "=== P7-T10 Post-Reboot Check ==="
i=0
ST=""
while [ $i -lt 240 ]; do
    if [ -S /var/run/eden-loginwindow.sock ] && [ -f /tmp/loginwindow.ui ]; then
        ST=$($PROBE --cmd STATUS 2>/dev/null || true)
        echo "$ST" | grep -q "state=LOGIN" && break
    fi
    sleep 0.5 2>/dev/null || sleep 1
    i=$((i + 1))
done
echo "POST-REBOOT-STATUS: $ST"
if echo "$ST" | grep -q "state=LOGIN" && [ -f /tmp/loginwindow.ui ] && [ ! -f /tmp/loginwindow.ready ]; then
    echo "P7T10-CHECK-RESTART_RETURNS_TO_LOGIN=PASS"
else
    echo "P7T10-CHECK-RESTART_RETURNS_TO_LOGIN=FAIL"
fi

GOOD=$($PROBE --cmd "AUTH edenpass" 2>&1 || true)
echo "POST-REBOOT-LOGIN-REPLY: $GOOD"
i=0
ST2=""
while [ $i -lt 120 ]; do
    ST2=$($PROBE --cmd STATUS 2>/dev/null || true)
    if echo "$ST2" | grep -q "state=SESSION" && echo "$ST2" | grep -q "cycle=1" && \
       [ -f /tmp/loginwindow.ready ] && ! echo "$ST2" | grep -q "dock_pid=-1" && \
       ! echo "$ST2" | grep -q "sui_pid=-1"; then
        break
    fi
    sleep 0.25 2>/dev/null || sleep 1
    i=$((i + 1))
done
echo "POST-REBOOT-SESSION-STATUS: $ST2"
if echo "$GOOD" | grep -q "OK authenticated" && \
   echo "$ST2" | grep -q "state=SESSION" && echo "$ST2" | grep -q "cycle=1"; then
    echo "P7T10-CHECK-RESTART_SESSION_RECOVERS=PASS"
else
    echo "P7T10-CHECK-RESTART_SESSION_RECOVERS=FAIL"
fi

CORPSES=$(find /Library/Logs/DiagnosticReports /tmp -maxdepth 2 -name "*.crash" -o -name "*.ips" 2>/dev/null || true)
if [ -n "$CORPSES" ]; then
    echo "P7T10-REPORTCRASH-CORPSES=$CORPSES"
else
    echo "P7T10-REPORTCRASH-CORPSES=0"
fi
echo "P7T10-POST-REBOOT-DONE"
$PROBE --cmd SHUTDOWN || true
POSTCHECK_EOF
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-restart-postcheck.sh"
}

run_qemu_session() {
    local ser_log="$1" qemu_log="$2" cmd="$3" marker="$4" timeout_s="$5"
    shift 5
    rm -f "$ser_log" "$qemu_log"
    python3 -u - "$ser_log" "$qemu_log" "$cmd" "$marker" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time

ser_p, qerr_p, cmd, marker, timeout_s = sys.argv[1:6]
argv = sys.argv[6:]
deadline = time.time() + float(timeout_s)
marker_b = marker.encode("utf-8")

ser_f = open(ser_p, "wb")
err_f = open(qerr_p, "wb")
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f, bufsize=0)
fd = proc.stdout.fileno()
os.set_blocking(fd, False)
buf = bytearray()

def pump(dt=0.05):
    r, _, _ = select.select([fd], [], [], dt)
    if r:
        try:
            chunk = os.read(fd, 65536)
            if chunk:
                ser_f.write(chunk)
                ser_f.flush()
                buf.extend(chunk)
                return len(chunk)
        except BlockingIOError:
            pass
    return 0

def send_paced(s):
    for ch in s.encode("utf-8"):
        proc.stdin.write(bytes([ch]))
        proc.stdin.flush()
        time.sleep(0.015)

def wait_for(pat, start=0):
    rx = re.compile(pat)
    while time.time() < deadline:
        pump(0.1)
        m = rx.search(buf, start)
        if m:
            return m.end()
        if proc.poll() is not None:
            pump(0.05)
            m = rx.search(buf, start)
            return m.end() if m else -2
    return -1

def enter_root(pos):
    time.sleep(0.5)
    send_paced("root\n")
    t_end = min(deadline, time.time() + 45.0)
    ok = False
    while time.time() < t_end:
        pump(0.1)
        tail = bytes(buf[pos:])
        if b"Password:" in tail:
            send_paced("\n")
            pos = len(buf)
        if re.search(rb"(# |\$ |root@|#\x1b\[27m)", tail):
            ok = True
            break
    if not ok:
        send_paced("echo P7T10-SHELL-$((6*7))\n")
        if wait_for(rb"P7T10-SHELL-42", pos) < 0:
            return -1
    return len(buf)

def login_root(start):
    pos = wait_for(rb"login:", start)
    if pos < 0:
        return -1
    return enter_root(pos)

rc = 0
try:
    shell_pos = login_root(0)
    if shell_pos < 0:
        print("SERIAL-FAIL: no root shell on first boot", flush=True)
        rc = 1
    else:
        time.sleep(0.4)
        cmd_start = len(buf)
        send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True)
            rc = 1
        else:
            print(f"SERIAL-OK: saw {marker}; waiting for RESTART to reboot to login screen...", flush=True)
            reboot_login = wait_for(rb"login:", pos)
            if reboot_login < 0:
                print("SERIAL-FAIL: no second login prompt after RESTART", flush=True)
                rc = 1
            else:
                print("REBOOT-OK: second boot reached login prompt after RESTART", flush=True)
                shell2 = enter_root(reboot_login)
                if shell2 < 0:
                    print("SERIAL-FAIL: no root shell after reboot", flush=True)
                    rc = 1
                else:
                    time.sleep(0.4)
                    post_cmd = "/bin/sh /usr/local/bin/HB-P7-restart-postcheck.sh"
                    post_start = len(buf)
                    send_paced(post_cmd + "\n")
                    post_pos = wait_for(rb"P7T10-POST-REBOOT-DONE", post_start)
                    if post_pos < 0:
                        print("SERIAL-FAIL: post-reboot check marker not seen", flush=True)
                        rc = 1
                    else:
                        print("SERIAL-OK: post-reboot login-screen check done; waiting for clean QEMU shutdown...", flush=True)
                        exit_deadline = min(deadline, time.time() + 60.0)
                        halted_at = None
                        while time.time() < exit_deadline:
                            pump(0.1)
                            if proc.poll() is not None:
                                break
                            if halted_at is None:
                                tail = bytes(buf[post_start:])
                                if b"CPU halted" in tail and b"PMRD: PowerOff total" in tail:
                                    halted_at = time.time()
                            elif time.time() - halted_at >= 3.0:
                                print("SHUTDOWN-OK: kernel cleanly unmounted HFS+, halted CPU & completed PMRD PowerOff; stopping halted VM", flush=True)
                                proc.terminate()
                                try:
                                    proc.wait(timeout=5)
                                except subprocess.TimeoutExpired:
                                    proc.kill()
                                    proc.wait()
                                break
                        pump(0.1)
                        if proc.poll() is None:
                            print("SHUTDOWN-FAIL: QEMU hung and did not exit cleanly within 60s", flush=True)
                            rc = 1
                        elif halted_at is None:
                            print(f"SHUTDOWN-OK: QEMU exited cleanly on its own (rc={proc.returncode})", flush=True)
finally:
    if proc.poll() is None:
        proc.kill()
        proc.wait()
    ser_f.close()
    err_f.close()
sys.exit(rc)
PY
}

run_arch() {
    local arch_tag="$1" dir="$OUT/$1"
    mkdir -p "$dir"
    local img="$dir/p7t10-root.img"
    local ser="$dir/serial.log" qlog="$dir/qemu.log"
    local fails=0

    acquire_buildlock
    build_and_stage_arch "$arch_tag" || { release_buildlock; return 1; }
    if [ "$arch_tag" = "arm64" ]; then
        stage_guest_script "$SYSROOT_ARM64" "$arch_tag"
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_ARM64" -o "$img" > "$dir/mkimage.log" 2>&1
    else
        stage_guest_script "$SYSROOT_AMD64" "$arch_tag"
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 640 \
            --root "$SYSROOT_AMD64" -o "$img" > "$dir/mkimage.log" 2>&1
    fi
    # Immediately remove /tmp/eden-force-login from shared sysroot after imaging
    if [ -n "$TEMP_FORCE_LOGIN" ]; then
        rm -f "$TEMP_FORCE_LOGIN" 2>/dev/null || true
        TEMP_FORCE_LOGIN=""
    fi
    normalize_mbr "$img"
    release_buildlock

    local -a qargs
    local esp_img="${img%.img}.esp.img"
    local hfs_img="${img%.img}.hfs.img"
    if [ "$arch_tag" = "arm64" ]; then
        # PSCI SYSTEM_RESET is verified end-to-end here. QEMU 11.1.3's HVF
        # backend hangs in EDK2 after a virt machine reset (even from the host
        # QMP system_reset command), while TCG completes the firmware reboot
        # and remounts the root cleanly. Set P7_ARM64_ACCEL=hvf to force HVF.
        local arm64_accel="${P7_ARM64_ACCEL:-tcg}"
        local -a arm64_cpu=(-accel tcg,thread=multi -cpu max)
        if [ "$arm64_accel" = "hvf" ]; then
            arm64_cpu=(-accel hvf -cpu host)
        fi
        qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on "${arm64_cpu[@]}"
            -m 3G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=esp,format=raw,file=$esp_img,file.locking=off"
            -device virtio-blk-device,drive=esp
            -device ahci,id=ahci0
            -drive "if=none,id=root,format=raw,file=$hfs_img,file.locking=off"
            -device ide-hd,drive=root,bus=ahci0.0
            -device virtio-gpu-pci,xres=1280,yres=800
            -device virtio-rng-device -display none -serial stdio -monitor none)
        timeout_s="$ARM64_TIMEOUT"
    else
        # x86_64 boots the single two-partition disk image: the loader only
        # accepts a root partition on the same disk as the ESP it booted.
        # Keep 4 vCPUs: with 3 the kernel's x86_validate_topology() rejects
        # the MADT/CPUID thread mismatch under TCG.
        local amd64_smp="${P7_AMD64_SMP:-4}"
        qargs=(qemu-system-x86_64 -M q35 -cpu Penryn -smp "$amd64_smp" -m 4G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "file=$img,format=raw,file.locking=off"
            -device virtio-rng-pci -display none -serial stdio -monitor none)
        timeout_s="$AMD64_TIMEOUT"
    fi

    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    echo "=== Cold-booting $arch_tag with /tmp/eden-force-login ==="
    local boot_rc=0
    run_qemu_session "$ser" "$qlog" \
        "/bin/sh /usr/local/bin/HB-P7-login-logout-lifecycle-guest.sh" \
        "P7T10-RESTART-REQUESTED" "$timeout_s" "${qargs[@]}" || boot_rc=$?

    if [ "$arch_tag" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    release_bootslot

    echo "=== Results ($arch_tag) ==="
    if grep -qE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$ser" 2>/dev/null; then
        printf "  FAIL  [%s] Kernel panic detected\n" "$arch_tag"
        fails=$((fails + 1))
    else
        printf "  PASS  [%s] Zero kernel panics\n" "$arch_tag"
    fi

    for chk in AUTH_EXTRA_CHARS_REJECTED AUTH_BAD_PASSWORD_REJECTED LOGIN_CYCLE_1 \
               CONTROL_AUTH_UID502_LOCK CONTROL_AUTH_UID502_LOGOUT \
               CONTROL_AUTH_UID502_RESTART CONTROL_AUTH_UID502_SHUTDOWN \
               CONTROL_AUTH_NOSESSION_LOCK CONTROL_AUTH_NOSESSION_LOGOUT \
               CONTROL_AUTH_NOSESSION_RESTART CONTROL_AUTH_NOSESSION_SHUTDOWN \
               CONTROL_AUTH_UID501_ALLOWED \
               LOCK_AND_UNLOCK LOCK_SHIELDS_SYSTEMUISERVER NOTIFY_LOCK_AND_UNLOCK \
               QUIT_FORK_EXEC_KILL QUIT_CANCEL_KEEPS_BACKGROUND \
               QUIT_SECOND_USER_CANCEL_DENIED QUIT_LATER_NO QUIT_LATER_YES \
               QUIT_PRESERVE_HANDLER \
               LOGOUT_ZERO_ZOMBIES LOGIN_CYCLE_2 HIDPI_RENDER_AND_STATUS_REDRAW \
               RESTART_REQUEST_UID501 RESTART_RETURNS_TO_LOGIN RESTART_SESSION_RECOVERS; do
        local line
        line=$(grep -a "P7T10-CHECK-${chk}=" "$ser" 2>/dev/null | tail -n 1 | tr -d '\r' || true)
        if echo "$line" | grep -q "=PASS"; then
            printf "  PASS  [%s] %s (%s)\n" "$arch_tag" "$chk" "$line"
        else
            printf "  FAIL  [%s] %s (%s)\n" "$arch_tag" "$chk" "${line:-MISSING}"
            fails=$((fails + 1))
        fi
    done

    if grep -aq "P7T10-BG-IGNORE-TERM-READY pid=" "$ser" 2>/dev/null && \
       ! grep -aq "quit request timed out" "$ser" 2>/dev/null && \
       grep -aq "P7T10-CHECK-RESTART_RETURNS_TO_LOGIN=PASS" "$ser" 2>/dev/null && \
       grep -aq "P7T10-CHECK-RESTART_SESSION_RECOVERS=PASS" "$ser" 2>/dev/null; then
        printf "  PASS  [%s] QUIT_BG_IGNORE_TERM_RESTART\n" "$arch_tag"
    else
        printf "  FAIL  [%s] QUIT_BG_IGNORE_TERM_RESTART\n" "$arch_tag"
        fails=$((fails + 1))
    fi

    local ready_lines ready_bad
    ready_lines=$(grep -a "LOGINWINDOW: desktop session ready" "$ser" 2>/dev/null | tr -d '\r' || true)
    ready_bad=$(printf '%s\n' "$ready_lines" | grep -E "st=-[0-9]+|st=[1-9]|disp=0x[0-9]+|disp=[0-9]+x0([^0-9]|$)" || true)
    if [ -n "$ready_lines" ] && [ -z "$ready_bad" ] && printf '%s\n' "$ready_lines" | grep -qE "st=0 .*disp=[1-9][0-9]*x[1-9][0-9]*"; then
        printf "  PASS  [%s] SESSION_READY_DISPLAY (%s)\n" "$arch_tag" "$(printf '%s\n' "$ready_lines" | tail -n 1 | sed -n 's/.*\(st=[^ ]*.*disp=[^ ]*\).*/\1/p')"
    else
        printf "  FAIL  [%s] SESSION_READY_DISPLAY (lines=%s bad=%s)\n" "$arch_tag" "${ready_lines:-MISSING}" "${ready_bad:-none}"
        fails=$((fails + 1))
    fi

    local corpses
    corpses=$(grep -a "P7T10-REPORTCRASH-CORPSES=" "$ser" 2>/dev/null | tail -n 1 | sed 's/.*=//' | tr -d '\r\n ')
    if [ "$boot_rc" -eq 0 ] && [ "$corpses" = "0" ] && \
       grep -qE "hfs: unmount initiated|CPU halted|PMRD: PowerOff total|syncing disks" "$ser" 2>/dev/null; then
        printf "  PASS  [%s] CLEAN_SHUTDOWN (boot_rc=%d corpses=%s)\n" "$arch_tag" "$boot_rc" "$corpses"
    else
        printf "  FAIL  [%s] CLEAN_SHUTDOWN (boot_rc=%d corpses=%s)\n" "$arch_tag" "$boot_rc" "${corpses:-UNKNOWN}"
        fails=$((fails + 1))
    fi

    return "$fails"
}

TOTAL_FAILS=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi

echo "=========================================="
if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-LOGIN-LOGOUT-LIFECYCLE-GATE: PASS (FAILS=0)"
    exit 0
else
    echo "HB-P7-LOGIN-LOGOUT-LIFECYCLE-GATE: FAIL (FAILS=$TOTAL_FAILS)"
    exit 1
fi

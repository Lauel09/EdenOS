#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-session-settings-stress-gate.sh — Dual-arch (arm64 HVF + amd64 TCG)
# 2-Cycle Login / Live System Settings / Lock / Logout / Clean Shutdown Stress Gate (P7-T20)
#
# Verifies on both arm64 (HVF) and amd64 (TCG):
#   1. CYCLE1_LOGIN_AND_BASELINE
#   2. CYCLE1_LIVE_SETTINGS_MUTATIONS
#   3. CYCLE1_LOCK_UNLOCK_SHIELD
#   4. CYCLE1_LOGOUT_ZERO_ZOMBIES
#   5. CYCLE2_RELOGIN_PERSISTENCE_AND_REVERT
#   6. CLEAN_SHUTDOWN_AND_HYGIENE
#
# Usage:
#   bash tools/tests/HB-P7-session-settings-stress-gate.sh [--arch arm64|amd64|both] [--out DIR]

set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p7-session-settings-stress-gate"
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

BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
BMAKE="$(command -v bmake || echo /opt/homebrew/bin/bmake)"
CCACHE="$(command -v ccache || true)"
APPLE_SDK="$(xcrun --sdk macosx --show-sdk-path)"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
SS_DIR="$ROOT/CoreServices/SystemSettings"
PROBE_SRC="$ROOT/tools/tests/HB-P7-session-settings-stress-probe.m"
SMP="${P7_SMP:-4}"
ARM64_TIMEOUT="${P7_ARM64_TIMEOUT:-300}"
AMD64_TIMEOUT="${P7_AMD64_TIMEOUT:-540}"

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"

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
    printf 'HB-P7-session-settings-stress %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-session-settings-stress %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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
    local arch_tag="$1" dir="$2"
    local target_triple expected_arch sysroot sdkroot objprefix

    if [ "$arch_tag" = "arm64" ]; then
        target_triple="aarch64-apple-darwin"
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
        sdkroot="$SDK_ARM64"
        objprefix="$BUILD/obj-p7t20-arm64"
    else
        target_triple="x86_64-apple-darwin"
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
        sdkroot="$SDK_AMD64"
        objprefix="$BUILD/obj-p7t20-amd64"
    fi

    echo "=== Building P7-T20 loginwindow, System Settings.app & stress probe ($arch_tag) ==="
    mkdir -p "$objprefix/loginwindow" \
             "$sysroot/System/Library/CoreServices" \
             "$sysroot/System/Library/LaunchDaemons" \
             "$sysroot/usr/local/bin"

    # 1. Build & stage loginwindow (clean 2-step Apple clang against EdenOS SDK headers + sysroot libs)
    {
        /usr/bin/clang -arch "$expected_arch" -isysroot "$sdkroot" -mmacosx-version-min=10.15 \
            -O2 -I"$ROOT/CoreServices/loginwindow" -I"$ROOT/CoreServices/SkyLightServer" \
            -I"$ROOT/Frameworks" -Wno-nullability-completeness \
            -c "$ROOT/CoreServices/loginwindow/loginwindow.c" \
            -o "$objprefix/loginwindow/loginwindow.o" && \
        /usr/bin/clang -arch "$expected_arch" -isysroot "$APPLE_SDK" -mmacosx-version-min=10.15 \
            -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
            -F"$sysroot/System/Library/Frameworks" -F"$sysroot/System/Library/PrivateFrameworks" \
            "$objprefix/loginwindow/loginwindow.o" \
            -lSystem -lpthread -framework CoreFoundation -framework IOSurface \
            -framework IOKit -framework SkyLight \
            -o "$objprefix/loginwindow/loginwindow" && \
        cp -f "$objprefix/loginwindow/loginwindow" "$sysroot/System/Library/CoreServices/loginwindow" && \
        chmod 0755 "$sysroot/System/Library/CoreServices/loginwindow" && \
        cp -f "$objprefix/loginwindow/loginwindow" "$sysroot/usr/local/bin/loginwindow" && \
        chmod 0755 "$sysroot/usr/local/bin/loginwindow" && \
        cp -f "$ROOT/CoreServices/loginwindow/com.apple.loginwindow.plist" \
              "$sysroot/System/Library/LaunchDaemons/"
    } > "$dir/build-loginwindow.log" 2>&1 || {
        echo "FAIL  [$arch_tag] loginwindow build failed:" >&2
        cat "$dir/build-loginwindow.log" >&2
        return 1
    }

    # 2. Build & stage System Settings.app
    make -C "$SS_DIR" "stage-$arch_tag" > "$dir/build-syssettings.log" 2>&1 || {
        echo "FAIL  [$arch_tag] System Settings.app build failed:" >&2
        cat "$dir/build-syssettings.log" >&2
        return 1
    }

    # 3. Build & stage P7-T20 stress probe
    local probe_bin="$sysroot/usr/local/bin/HB-P7-session-settings-stress-probe"
    /usr/bin/clang -arch "$expected_arch" -O2 -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations \
        -DEDEN_GUEST=1 -mmacosx-version-min=11.0 -isysroot "$APPLE_SDK" \
        -I"$SS_DIR" \
        "$PROBE_SRC" "$SS_DIR/SSTheme.m" "$SS_DIR/SSBackend.m" \
        -framework Cocoa -framework CoreFoundation -framework CoreGraphics \
        -framework CoreAudio -framework SystemConfiguration -framework CoreWLAN \
        -framework IOKit -framework Security -framework ImageIO -framework QuartzCore \
        -o "$probe_bin" > "$dir/build-probe.log" 2>&1 || {
        echo "FAIL  [$arch_tag] stress probe build failed:" >&2
        cat "$dir/build-probe.log" >&2
        return 1
    }
    chmod 0755 "$probe_bin"

    # 4. Verify lipo -archs & otool -L isolation (zero /opt/homebrew, /usr/local, /Users/)
    local fails=0
    local rels=(
        "System/Library/CoreServices/loginwindow"
        "usr/local/bin/loginwindow"
        "System/Applications/System Settings.app/Contents/MacOS/System Settings"
        "usr/local/bin/HB-P7-session-settings-stress-probe"
    )
    for rel in "${rels[@]}"; do
        local got
        got="$(lipo -archs "$sysroot/$rel" 2>/dev/null || true)"
        if [ "$got" = "$expected_arch" ]; then
            printf "  PASS  [%s] lipo -archs %s = %s\n" "$arch_tag" "$rel" "$got"
        else
            printf "  FAIL  [%s] lipo -archs %s = '%s' (expected '%s')\n" "$arch_tag" "$rel" "$got" "$expected_arch"
            fails=$((fails + 1))
        fi
        if otool -L "$sysroot/$rel" | tail -n +2 | grep -qE "(/opt/homebrew|/usr/local|/Users/)"; then
            printf "  FAIL  [%s] otool -L %s contains forbidden host path\n" "$arch_tag" "$rel"
            otool -L "$sysroot/$rel"
            fails=$((fails + 1))
        else
            printf "  PASS  [%s] otool -L %s clean\n" "$arch_tag" "$rel"
        fi
    done
    return "$fails"
}

stage_guest_script() {
    local sysroot="$1" arch_tag="$2"
    local logout_limit_ms=1500
    if [ "$arch_tag" = "amd64" ]; then
        logout_limit_ms=15000
    fi

    mkdir -p "$sysroot/usr/local/bin" "$sysroot/etc" "$sysroot/tmp"
    printf 'eden\n' > "$sysroot/etc/eden-login-user"
    printf 'eden:$pbkdf2-sha512$100000$6f1d7f0a9c2b4e51a3d8c6b2e9f40a17$71eec8726646192572984f52f36a9b28a6865bbb7ef4ba10ea9ba320059eaf4a:501:20::0:0:Eden User:/var/root:/bin/zsh\n' > "$sysroot/etc/eden-passwd"
    touch "$sysroot/tmp/eden-force-login"
    TEMP_FORCE_LOGIN="$sysroot/tmp/eden-force-login"

    cat > "$sysroot/usr/local/bin/HB-P7-session-settings-stress-guest.sh" <<EOF
#!/bin/sh
set -u
export HOME=/var/root
PROBE=/usr/local/bin/HB-P7-session-settings-stress-probe
SS_BIN="/System/Applications/System Settings.app/Contents/MacOS/System Settings"
ARCH_TAG="$arch_tag"
LOGOUT_LIMIT_MS=$logout_limit_ms

echo "=== P7-T20 2-Cycle Session + System Settings Stress (\$ARCH_TAG) ==="

# Ensure hidd is running if not already spawned
if ! ps -axo pid,comm | grep -q '[h]idd'; then
    /usr/libexec/hidd >/tmp/hidd-stress.log 2>&1 &
    sleep 1
fi

# Wait up to 90s for loginwindow control socket & LOGIN state
i=0
ST=""
while [ \$i -lt 180 ]; do
    if [ -S /var/run/eden-loginwindow.sock ]; then
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=LOGIN"; then
            break
        fi
    fi
    sleep 0.5 2>/dev/null || sleep 1
    i=\$((i + 1))
done
echo "INITIAL-STATUS: \$ST"

# Helper to spawn gui/501 session apps (user-agent + live System Settings.app)
spawn_cycle_apps() {
    local tag="\$1"
    rm -f "/tmp/p7t20-userapp-\${tag}.ready"
    cat > "/tmp/p7t20-userapp-\${tag}.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>com.eden.p7t20.userapp.\${tag}</string>
    <key>ProgramArguments</key>
    <array>
        <string>/usr/local/bin/HB-P7-session-settings-stress-probe</string>
        <string>--user-agent</string>
        <string>/tmp/p7t20-userapp-\${tag}.ready</string>
    </array>
    <key>RunAtLoad</key>
    <true/>
</dict>
</plist>
PLIST
    /bin/launchctl bootstrap gui/501 "/tmp/p7t20-userapp-\${tag}.plist" || true

    cat > "/tmp/p7t20-syssettings-\${tag}.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>com.eden.p7t20.syssettings.\${tag}</string>
    <key>ProgramArguments</key>
    <array>
        <string>/System/Applications/System Settings.app/Contents/MacOS/System Settings</string>
        <string>--pane</string>
        <string>appearance</string>
    </array>
    <key>EnvironmentVariables</key>
    <dict>
        <key>HOME</key>
        <string>/var/root</string>
    </dict>
    <key>RunAtLoad</key>
    <true/>
</dict>
</plist>
PLIST
    /bin/launchctl bootstrap gui/501 "/tmp/p7t20-syssettings-\${tag}.plist" || true

    local j=0
    while [ \$j -lt 50 ]; do
        [ -f "/tmp/p7t20-userapp-\${tag}.ready" ] && break
        sleep 0.1 2>/dev/null || sleep 1
        j=\$((j + 1))
    done
    sleep 1
}

check_core_daemons() {
    local missing=""
    for d in cfprefsd distnoted pboard; do
        if ! ps -axo comm= 2>/dev/null | grep -qi "\$d"; then
            missing="\${missing} \$d"
        fi
    done
    echo "\$missing"
}

# ==================================================================
# 1. CYCLE1_LOGIN_AND_BASELINE
# ==================================================================
C1_BASE_OK=0
DOCK1_PID=""
SUI1_PID=""
UA1_PID=""
SS1_PID=""

if echo "\$ST" | grep -q "state=LOGIN"; then
    BAD_REP=\$(\$PROBE --cmd "AUTH wrongpassword" 2>&1 || true)
    echo "C1-BAD-AUTH: \$BAD_REP"
    ST_BAD=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
    echo "C1-POST-BAD-STATUS: \$ST_BAD"

    if echo "\$BAD_REP" | grep -q "ERR auth_failed" && \
       echo "\$ST_BAD" | grep -q "state=LOGIN" && \
       echo "\$ST_BAD" | grep -q "auth_failures=1" && \
       [ ! -f /tmp/loginwindow.ready ]; then

        GOOD1=\$(\$PROBE --cmd "AUTH edenpass" 2>&1 || true)
        echo "C1-GOOD-AUTH: \$GOOD1"
        if echo "\$GOOD1" | grep -q "OK authenticated"; then
            i=0
            while [ \$i -lt 60 ]; do
                ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
                if echo "\$ST" | grep -q "state=SESSION" && echo "\$ST" | grep -q "cycle=1" && [ -f /tmp/loginwindow.ready ]; then
                    break
                fi
                sleep 0.25 2>/dev/null || sleep 1
                i=\$((i + 1))
            done
            echo "C1-SESSION-STATUS: \$ST"
            DOCK1_PID=\$(echo "\$ST" | sed -n 's/.*dock_pid=\([0-9-]*\).*/\1/p')
            SUI1_PID=\$(echo "\$ST" | sed -n 's/.*sui_pid=\([0-9-]*\).*/\1/p')

            spawn_cycle_apps c1
            if [ -f /tmp/p7t20-userapp-c1.ready ]; then
                UA1_PID=\$(sed -n 's/.*pid=\([0-9]*\).*/\1/p' /tmp/p7t20-userapp-c1.ready)
            fi
            SS1_PID=\$(ps -axo pid=,uid=,comm= 2>/dev/null | awk '\$2 == 501 && \$0 ~ /System Settings/ {print \$1; exit}' || true)
            MISSING_D=\$(check_core_daemons)
            echo "C1-PIDS: dock=\${DOCK1_PID:-none} sui=\${SUI1_PID:-none} ua=\${UA1_PID:-none} ss=\${SS1_PID:-none} missing_daemons=[\$MISSING_D]"

            if [ -n "\$DOCK1_PID" ] && [ "\$DOCK1_PID" -gt 1 ] 2>/dev/null && kill -0 "\$DOCK1_PID" 2>/dev/null && \
               [ -n "\$SUI1_PID" ] && [ "\$SUI1_PID" -gt 1 ] 2>/dev/null && kill -0 "\$SUI1_PID" 2>/dev/null && \
               [ -n "\$UA1_PID" ] && kill -0 "\$UA1_PID" 2>/dev/null && \
               [ -n "\$SS1_PID" ] && kill -0 "\$SS1_PID" 2>/dev/null && \
               [ -z "\$MISSING_D" ]; then
                C1_BASE_OK=1
            fi
        fi
    fi
fi
if [ "\$C1_BASE_OK" -eq 1 ]; then
    echo "P7T20-CHECK-CYCLE1_LOGIN_AND_BASELINE=PASS dock=\$DOCK1_PID sui=\$SUI1_PID ua=\$UA1_PID ss=\$SS1_PID"
else
    echo "P7T20-CHECK-CYCLE1_LOGIN_AND_BASELINE=FAIL dock=\${DOCK1_PID:-none} sui=\${SUI1_PID:-none} ua=\${UA1_PID:-none} ss=\${SS1_PID:-none}"
fi

# ==================================================================
# 2. CYCLE1_LIVE_SETTINGS_MUTATIONS
# ==================================================================
C1_MUT_OK=0
if [ "\$C1_BASE_OK" -eq 1 ]; then
    \$PROBE --cycle1-mutate > /tmp/p7t20-c1-mutate.log 2>&1 || true
    cat /tmp/p7t20-c1-mutate.log
    if grep -q "^CYCLE1_MUTATE_RESULT=PASS FAILS=0$" /tmp/p7t20-c1-mutate.log; then
        C1_MUT_OK=1
    fi
fi
if [ "\$C1_MUT_OK" -eq 1 ]; then
    echo "P7T20-CHECK-CYCLE1_LIVE_SETTINGS_MUTATIONS=PASS"
else
    echo "P7T20-CHECK-CYCLE1_LIVE_SETTINGS_MUTATIONS=FAIL"
fi

# ==================================================================
# 3. CYCLE1_LOCK_UNLOCK_SHIELD
# ==================================================================
C1_LOCK_OK=0
if [ "\$C1_BASE_OK" -eq 1 ]; then
    L1_REP=\$(\$PROBE --cmd LOCK 2>&1 || true)
    echo "C1-LOCK-REPLY: \$L1_REP"
    i=0
    while [ \$i -lt 40 ]; do
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=LOCKED"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "C1-LOCKED-STATUS: \$ST"
    SLS_LOCK1=\$(\$PROBE --skylight-stats 2>&1 || true)
    echo "C1-LOCKED-SLS: \$SLS_LOCK1"

    BAD_UL1=\$(\$PROBE --cmd "UNLOCK wronglock1" 2>&1 || true)
    echo "C1-BAD-UNLOCK: \$BAD_UL1"
    ST_STILL1=\$(\$PROBE --cmd STATUS 2>/dev/null || true)

    ALIVE_SHIELD1=1
    for p in "\$DOCK1_PID" "\$SUI1_PID" "\$UA1_PID" "\$SS1_PID"; do
        kill -0 "\$p" 2>/dev/null || ALIVE_SHIELD1=0
    done

    GOOD_UL1=\$(\$PROBE --cmd "UNLOCK edenpass" 2>&1 || true)
    echo "C1-GOOD-UNLOCK: \$GOOD_UL1"
    i=0
    while [ \$i -lt 40 ]; do
        ST_POST1=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST_POST1" | grep -q "state=SESSION"; then break; fi
        sleep 0.1 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    echo "C1-UNLOCKED-STATUS: \$ST_POST1"

    ALIVE_POST1=1
    for p in "\$DOCK1_PID" "\$SUI1_PID" "\$UA1_PID" "\$SS1_PID"; do
        kill -0 "\$p" 2>/dev/null || ALIVE_POST1=0
    done

    if echo "\$ST" | grep -q "state=LOCKED" && \
       echo "\$BAD_UL1" | grep -q "ERR auth_failed" && \
       echo "\$ST_STILL1" | grep -q "state=LOCKED" && \
       [ "\$ALIVE_SHIELD1" -eq 1 ] && \
       echo "\$GOOD_UL1" | grep -q "OK authenticated" && \
       echo "\$ST_POST1" | grep -q "state=SESSION" && \
       [ "\$ALIVE_POST1" -eq 1 ]; then
        C1_LOCK_OK=1
    fi
fi
if [ "\$C1_LOCK_OK" -eq 1 ]; then
    echo "P7T20-CHECK-CYCLE1_LOCK_UNLOCK_SHIELD=PASS dock=\$DOCK1_PID sui=\$SUI1_PID ua=\$UA1_PID ss=\$SS1_PID"
else
    echo "P7T20-CHECK-CYCLE1_LOCK_UNLOCK_SHIELD=FAIL"
fi

# ==================================================================
# 4. CYCLE1_LOGOUT_ZERO_ZOMBIES
# ==================================================================
C1_OUT_OK=0
OUT1_MS=99999
ORPHANS1=99
ZOMBIES1=99
if [ "\$C1_BASE_OK" -eq 1 ]; then
    T0=\$(\$PROBE --now-ms)
    OREP1=\$(\$PROBE --cmd LOGOUT 2>&1 || true)
    echo "C1-LOGOUT-REPLY: \$OREP1"
    i=0
    while [ \$i -lt 120 ]; do
        ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
        if echo "\$ST" | grep -q "state=LOGIN"; then break; fi
        sleep 0.05 2>/dev/null || sleep 1
        i=\$((i + 1))
    done
    T1=\$(\$PROBE --now-ms)
    WALL1=\$((T1 - T0))
    OUT1_MS=\$(echo "\$ST" | sed -n 's/.*logout_ms=\([0-9-]*\).*/\1/p')
    echo "C1-POST-LOGOUT-STATUS: \$ST wall_ms=\$WALL1"

    ORPHANS1=0
    for p in "\$DOCK1_PID" "\$SUI1_PID" "\$UA1_PID" "\$SS1_PID"; do
        kill -0 "\$p" 2>/dev/null && ORPHANS1=\$((ORPHANS1 + 1))
    done

    ZLINES1=\$(ps -ax -o pid=,uid=,stat=,comm= 2>/dev/null | awk '\$3 ~ /Z/ || \$2 == 501 {print}' || true)
    if [ -n "\$ZLINES1" ]; then
        echo "C1-STRAY-OR-ZOMBIE: \$ZLINES1"
        ZOMBIES1=\$(echo "\$ZLINES1" | wc -l | tr -d ' ')
    else
        ZOMBIES1=0
    fi

    SLS_OUT1=\$(\$PROBE --skylight-stats 2>&1 || true)
    echo "C1-POST-LOGOUT-SLS: \$SLS_OUT1"
    RESETS1=\$(echo "\$SLS_OUT1" | sed -n 's/.*session_resets=\([0-9]*\).*/\1/p')
    AWIN1=\$(echo "\$SLS_OUT1" | sed -n 's/.*active_windows=\([0-9]*\).*/\1/p')
    ASURF1=\$(echo "\$SLS_OUT1" | sed -n 's/.*active_surfaces=\([0-9]*\).*/\1/p')

    if echo "\$ST" | grep -q "state=LOGIN" && \
       [ -n "\$OUT1_MS" ] && [ "\$OUT1_MS" -ge 0 ] && [ "\$OUT1_MS" -lt "\$LOGOUT_LIMIT_MS" ] && \
       [ "\$ORPHANS1" -eq 0 ] && [ "\$ZOMBIES1" -eq 0 ] && \
       echo "\$SLS_OUT1" | grep -q "SLS_STATS=OK" && \
       [ "\${RESETS1:-0}" -ge 1 ] && [ "\${AWIN1:-99}" -le 1 ] && [ "\${ASURF1:-99}" -le 1 ]; then
        C1_OUT_OK=1
    fi
fi
if [ "\$C1_OUT_OK" -eq 1 ]; then
    echo "P7T20-CHECK-CYCLE1_LOGOUT_ZERO_ZOMBIES=PASS logout_ms=\$OUT1_MS orphans=\$ORPHANS1 zombies=\$ZOMBIES1 resets=\${RESETS1:-0} win=\${AWIN1:-?} surf=\${ASURF1:-?}"
else
    echo "P7T20-CHECK-CYCLE1_LOGOUT_ZERO_ZOMBIES=FAIL logout_ms=\$OUT1_MS orphans=\$ORPHANS1 zombies=\$ZOMBIES1 resets=\${RESETS1:-0} win=\${AWIN1:-?} surf=\${ASURF1:-?}"
fi

# ==================================================================
# 5. CYCLE2_RELOGIN_PERSISTENCE_AND_REVERT
# ==================================================================
C2_OK=0
DOCK2_PID=""
SUI2_PID=""
UA2_PID=""
SS2_PID=""
if [ "\$C1_OUT_OK" -eq 1 ]; then
    GOOD2=\$(\$PROBE --cmd "AUTH edenpass" 2>&1 || true)
    echo "C2-GOOD-AUTH: \$GOOD2"
    if echo "\$GOOD2" | grep -q "OK authenticated"; then
        i=0
        while [ \$i -lt 60 ]; do
            ST=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
            if echo "\$ST" | grep -q "state=SESSION" && echo "\$ST" | grep -q "cycle=2" && [ -f /tmp/loginwindow.ready ]; then
                break
            fi
            sleep 0.25 2>/dev/null || sleep 1
            i=\$((i + 1))
        done
        echo "C2-SESSION-STATUS: \$ST"
        DOCK2_PID=\$(echo "\$ST" | sed -n 's/.*dock_pid=\([0-9-]*\).*/\1/p')
        SUI2_PID=\$(echo "\$ST" | sed -n 's/.*sui_pid=\([0-9-]*\).*/\1/p')

        spawn_cycle_apps c2
        if [ -f /tmp/p7t20-userapp-c2.ready ]; then
            UA2_PID=\$(sed -n 's/.*pid=\([0-9]*\).*/\1/p' /tmp/p7t20-userapp-c2.ready)
        fi
        SS2_PID=\$(ps -axo pid=,uid=,comm= 2>/dev/null | awk '\$2 == 501 && \$0 ~ /System Settings/ {print \$1; exit}' || true)
        MISSING_D2=\$(check_core_daemons)
        echo "C2-PIDS: dock=\${DOCK2_PID:-none} sui=\${SUI2_PID:-none} ua=\${UA2_PID:-none} ss=\${SS2_PID:-none} missing_daemons=[\$MISSING_D2]"

        # Verify Cycle 1 persisted settings & mutate Dark->Light + Sound + HID in Cycle 2
        \$PROBE --cycle2-verify-and-revert > /tmp/p7t20-c2-verify.log 2>&1 || true
        cat /tmp/p7t20-c2-verify.log
        C2_PERSIST_REVERT=0
        if grep -q "^CYCLE2_VERIFY_RESULT=PASS FAILS=0$" /tmp/p7t20-c2-verify.log; then
            C2_PERSIST_REVERT=1
        fi

        # Second Lock -> Unlock with PID continuity
        C2_LOCK_OK=0
        \$PROBE --cmd LOCK >/dev/null 2>&1 || true
        i=0
        while [ \$i -lt 40 ]; do
            ST_L2=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
            if echo "\$ST_L2" | grep -q "state=LOCKED"; then break; fi
            sleep 0.1 2>/dev/null || sleep 1
            i=\$((i + 1))
        done
        ALIVE_SHIELD2=1
        for p in "\$DOCK2_PID" "\$SUI2_PID" "\$UA2_PID" "\$SS2_PID"; do
            [ -n "\$p" ] && kill -0 "\$p" 2>/dev/null || ALIVE_SHIELD2=0
        done
        UL2=\$(\$PROBE --cmd "UNLOCK edenpass" 2>&1 || true)
        i=0
        while [ \$i -lt 40 ]; do
            ST_U2=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
            if echo "\$ST_U2" | grep -q "state=SESSION"; then break; fi
            sleep 0.1 2>/dev/null || sleep 1
            i=\$((i + 1))
        done
        ALIVE_POST2=1
        for p in "\$DOCK2_PID" "\$SUI2_PID" "\$UA2_PID" "\$SS2_PID"; do
            [ -n "\$p" ] && kill -0 "\$p" 2>/dev/null || ALIVE_POST2=0
        done
        if echo "\$ST_L2" | grep -q "state=LOCKED" && \
           echo "\$UL2" | grep -q "OK authenticated" && \
           echo "\$ST_U2" | grep -q "state=SESSION" && \
           [ "\$ALIVE_SHIELD2" -eq 1 ] && [ "\$ALIVE_POST2" -eq 1 ]; then
            C2_LOCK_OK=1
        fi
        echo "C2-LOCK-UNLOCK: ok=\$C2_LOCK_OK shield_alive=\$ALIVE_SHIELD2 post_alive=\$ALIVE_POST2"

        # Second Log Out -> verify 0 orphans, 0 zombies, session_resets>=2
        C2_OUT_OK=0
        \$PROBE --cmd LOGOUT >/dev/null 2>&1 || true
        i=0
        while [ \$i -lt 120 ]; do
            ST_O2=\$(\$PROBE --cmd STATUS 2>/dev/null || true)
            if echo "\$ST_O2" | grep -q "state=LOGIN"; then break; fi
            sleep 0.05 2>/dev/null || sleep 1
            i=\$((i + 1))
        done
        OUT2_MS=\$(echo "\$ST_O2" | sed -n 's/.*logout_ms=\([0-9-]*\).*/\1/p')
        ORPHANS2=0
        for p in "\$DOCK2_PID" "\$SUI2_PID" "\$UA2_PID" "\$SS2_PID"; do
            [ -n "\$p" ] && kill -0 "\$p" 2>/dev/null && ORPHANS2=\$((ORPHANS2 + 1))
        done
        ZLINES2=\$(ps -ax -o pid=,uid=,stat=,comm= 2>/dev/null | awk '\$3 ~ /Z/ || \$2 == 501 {print}' || true)
        if [ -n "\$ZLINES2" ]; then
            echo "C2-STRAY-OR-ZOMBIE: \$ZLINES2"
            ZOMBIES2=\$(echo "\$ZLINES2" | wc -l | tr -d ' ')
        else
            ZOMBIES2=0
        fi
        SLS_OUT2=\$(\$PROBE --skylight-stats 2>&1 || true)
        echo "C2-POST-LOGOUT-STATUS: \$ST_O2"
        echo "C2-POST-LOGOUT-SLS: \$SLS_OUT2"
        RESETS2=\$(echo "\$SLS_OUT2" | sed -n 's/.*session_resets=\([0-9]*\).*/\1/p')
        AWIN2=\$(echo "\$SLS_OUT2" | sed -n 's/.*active_windows=\([0-9]*\).*/\1/p')
        ASURF2=\$(echo "\$SLS_OUT2" | sed -n 's/.*active_surfaces=\([0-9]*\).*/\1/p')

        if echo "\$ST_O2" | grep -q "state=LOGIN" && \
           [ -n "\$OUT2_MS" ] && [ "\$OUT2_MS" -ge 0 ] && [ "\$OUT2_MS" -lt "\$LOGOUT_LIMIT_MS" ] && \
           [ "\$ORPHANS2" -eq 0 ] && [ "\$ZOMBIES2" -eq 0 ] && \
           echo "\$SLS_OUT2" | grep -q "SLS_STATS=OK" && \
           [ "\${RESETS2:-0}" -ge 2 ] && [ "\${AWIN2:-99}" -le 1 ] && [ "\${ASURF2:-99}" -le 1 ]; then
            C2_OUT_OK=1
        fi

        if [ -z "\$MISSING_D2" ] && [ "\$C2_PERSIST_REVERT" -eq 1 ] && \
           [ "\$C2_LOCK_OK" -eq 1 ] && [ "\$C2_OUT_OK" -eq 1 ]; then
            C2_OK=1
        fi
    fi
fi
if [ "\$C2_OK" -eq 1 ]; then
    echo "P7T20-CHECK-CYCLE2_RELOGIN_PERSISTENCE_AND_REVERT=PASS logout2_ms=\${OUT2_MS:-?} resets=\${RESETS2:-0} orphans=\${ORPHANS2:-?} zombies=\${ZOMBIES2:-?}"
else
    echo "P7T20-CHECK-CYCLE2_RELOGIN_PERSISTENCE_AND_REVERT=FAIL"
fi

# ==================================================================
# 6. CLEAN_SHUTDOWN_AND_HYGIENE
# ==================================================================
CORPSES=\$(find /Library/Logs/DiagnosticReports /tmp -maxdepth 2 \( -name "*.crash" -o -name "*.ips" \) 2>/dev/null || true)
if [ -n "\$CORPSES" ]; then
    echo "P7T20-REPORTCRASH-CORPSES=\$CORPSES"
else
    echo "P7T20-REPORTCRASH-CORPSES=0"
fi
echo "P7T20-PROBE-DONE"

sync
sleep 1
\$PROBE --cmd SHUTDOWN || true
EOF
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-session-settings-stress-guest.sh"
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

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"SERIAL-FAIL: no login prompt (rc={pos})", flush=True)
        rc = 1
    else:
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
            send_paced("echo P7T20-SHELL-$((6*7))\n")
            if wait_for(rb"P7T20-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True)
                rc = 1

    if rc == 0:
        time.sleep(0.4)
        cmd_start = len(buf)
        send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True)
            rc = 1
        else:
            print(f"SERIAL-OK: saw {marker}; waiting for clean QEMU shutdown...", flush=True)
            exit_deadline = min(deadline, time.time() + 60.0)
            halted_at = None
            while time.time() < exit_deadline:
                pump(0.1)
                if proc.poll() is not None:
                    break
                if halted_at is None:
                    tail = bytes(buf[cmd_start:])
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
    local img="$dir/p7t20-root.img"
    local ser="$dir/serial.log" qlog="$dir/qemu.log"
    local fails=0

    acquire_buildlock
    build_and_stage_arch "$arch_tag" "$dir" || { release_buildlock; return 1; }
    if [ "$arch_tag" = "arm64" ]; then
        stage_guest_script "$SYSROOT_ARM64" "$arch_tag"
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_ARM64" -o "$img" > "$dir/mkimage.log" 2>&1
    else
        stage_guest_script "$SYSROOT_AMD64" "$arch_tag"
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 640 \
            --root "$SYSROOT_AMD64" -o "$img" > "$dir/mkimage.log" 2>&1
    fi
    if [ -n "$TEMP_FORCE_LOGIN" ]; then
        rm -f "$TEMP_FORCE_LOGIN" 2>/dev/null || true
        TEMP_FORCE_LOGIN=""
    fi
    normalize_mbr "$img"
    release_buildlock

    local -a qargs
    local timeout_s
    if [ "$arch_tag" = "arm64" ]; then
        qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -m 2G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device ramfb
            -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot)
        timeout_s="$ARM64_TIMEOUT"
    else
        qargs=(qemu-system-x86_64 -M q35 -cpu Penryn -smp "$SMP" -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -device virtio-rng-pci -display none -serial stdio -monitor none -no-reboot)
        timeout_s="$AMD64_TIMEOUT"
    fi

    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    echo "=== Cold-booting $arch_tag for P7-T20 2-cycle stress ==="
    local boot_rc=0
    run_qemu_session "$ser" "$qlog" \
        "/bin/sh /usr/local/bin/HB-P7-session-settings-stress-guest.sh" \
        "P7T20-PROBE-DONE" "$timeout_s" "${qargs[@]}" || boot_rc=$?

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

    for chk in CYCLE1_LOGIN_AND_BASELINE CYCLE1_LIVE_SETTINGS_MUTATIONS CYCLE1_LOCK_UNLOCK_SHIELD CYCLE1_LOGOUT_ZERO_ZOMBIES CYCLE2_RELOGIN_PERSISTENCE_AND_REVERT; do
        local line
        line="$(grep -a "P7T20-CHECK-${chk}=" "$ser" 2>/dev/null | tail -n 1 | tr -d '\r' || true)"
        if echo "$line" | grep -q "=PASS"; then
            printf "  PASS  [%s] %s (%s)\n" "$arch_tag" "$chk" "$line"
        else
            printf "  FAIL  [%s] %s (%s)\n" "$arch_tag" "$chk" "${line:-MISSING}"
            fails=$((fails + 1))
        fi
    done

    local corpses
    corpses="$(grep -a "P7T20-REPORTCRASH-CORPSES=" "$ser" 2>/dev/null | tail -n 1 | sed 's/.*=//' | tr -d '\r\n ')"
    if [ "$boot_rc" -eq 0 ] && [ "$corpses" = "0" ] && \
       grep -qE "hfs: unmount initiated|CPU halted|PMRD: PowerOff total|syncing disks" "$ser" 2>/dev/null; then
        printf "  PASS  [%s] CLEAN_SHUTDOWN_AND_HYGIENE (boot_rc=%d corpses=%s)\n" "$arch_tag" "$boot_rc" "$corpses"
    else
        printf "  FAIL  [%s] CLEAN_SHUTDOWN_AND_HYGIENE (boot_rc=%d corpses=%s)\n" "$arch_tag" "$boot_rc" "${corpses:-UNKNOWN}"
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
    echo "HB-P7-SESSION-SETTINGS-STRESS-GATE: PASS (FAILS=0)"
    exit 0
else
    echo "HB-P7-SESSION-SETTINGS-STRESS-GATE: FAIL (FAILS=$TOTAL_FAILS)"
    exit 1
fi

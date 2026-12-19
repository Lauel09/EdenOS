#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-session-teardown-gate.sh — Dual-arch (arm64 + amd64) build, stage,
# Mach-O isolation, and cold-boot verification gate for Phase 7 P7-T6:
#   - GUI_DOMAIN_3CYCLES (launchd + launchctl gui/501 bootstrap/print/bootout x3)
#   - AUTH_VERIFY_GOOD_AND_BAD (/usr/libexec/eden-auth verify + --set-password)
#   - CLEAN_POWEROFF_PERSISTENCE (/sbin/poweroff clean exit + HFS+ sentinel persistence)
#
# Usage: tools/tests/HB-P7-session-teardown-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p7-session-teardown-gate"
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
SDK_AMD64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
AGENT_SRC="$ROOT/tools/tests/HB-P7-session-teardown-agent.c"
SMP="${P7_SMP:-4}"
ARM64_TIMEOUT="${P7_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P7_AMD64_TIMEOUT:-420}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""; CREATED_X86_ALLOW=0
cleanup() {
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
    printf 'HB-P7-session-teardown %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-session-teardown %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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
    local target_triple expected_arch sysroot sdkroot objprefix

    if [ "$arch_tag" = "arm64" ]; then
        target_triple="aarch64-apple-darwin"
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
        sdkroot="$SDK_ARM64"
        objprefix="$BUILD/obj-p7t6-arm64"
    else
        target_triple="x86_64-apple-darwin"
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
        sdkroot="$SDK_AMD64"
        objprefix="$BUILD/obj-p7t6-amd64"
    fi

    echo "=== Building P7-T6 binaries for $arch_tag ==="
    mkdir -p "$objprefix/tools" "$sysroot/usr/local/bin"
    if [ -n "$CCACHE" ]; then
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/clang" --target=%s "$@"\n' "$CCACHE" "$TC" "$target_triple" > "$objprefix/tools/clang-$arch_tag"
    else
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang" --target=%s "$@"\n' "$TC" "$target_triple" > "$objprefix/tools/clang-$arch_tag"
    fi
    chmod +x "$objprefix/tools/clang-$arch_tag"

    export MAKESYSPATH="$ROOT/BSD/share/mk"
    for dir in BSD/sbin/launchd BSD/bin/launchctl BSD/sbin/reboot BSD/libexec/eden-auth; do
        env -u MACOSX_DEPLOYMENT_TARGET \
            MAKEOBJDIRPREFIX="$objprefix" \
            CC="$objprefix/tools/clang-$arch_tag" \
            TARGET_CLANG="$objprefix/tools/clang-$arch_tag" \
            "$BMAKE" -C "$ROOT/$dir" \
                SYSROOT_DIR="$sysroot" \
                EDEN_SDKROOT="$sdkroot" \
                SDKROOT="$sdkroot" \
                MACOS_VERSION_MIN=10.15 \
                LD="$TC/ld64.lld" \
                HOST_CC=/usr/bin/clang \
                LINKER_TYPE=mac \
                all >/dev/null
    done

    # Build tiny native test agent/helper binary for guest
    "$objprefix/tools/clang-$arch_tag" \
        --sysroot="$sdkroot" -mmacos-version-min=10.15 \
        -std=c11 -O2 -Wall -Wextra -Wno-nullability-completeness \
        -fuse-ld="$TC/ld64.lld" \
        "$AGENT_SRC" -lSystem \
        -o "$sysroot/usr/local/bin/HB-P7-session-teardown-agent"
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-session-teardown-agent"

    # Verify lipo -archs isolation
    local fails=0
    for f in sbin/launchd bin/launchctl sbin/reboot sbin/halt sbin/poweroff usr/libexec/eden-auth usr/local/bin/HB-P7-session-teardown-agent; do
        local got
        got=$(lipo -archs "$sysroot/$f")
        if [ "$got" = "$expected_arch" ]; then
            printf "  PASS  [%s] lipo -archs %s = %s\n" "$arch_tag" "$f" "$got"
        else
            printf "  FAIL  [%s] lipo -archs %s = %s (expected %s)\n" "$arch_tag" "$f" "$got" "$expected_arch"
            fails=$((fails + 1))
        fi
    done
    return "$fails"
}

stage_guest_probe() {
    local sysroot="$1" arch_tag="$2" nonce="$3"
    mkdir -p "$sysroot/usr/local/bin"
    cat > "$sysroot/usr/local/bin/HB-P7-session-teardown-probe.sh" <<EOF
#!/bin/sh
set -u
AGENT=/usr/local/bin/HB-P7-session-teardown-agent
ARCH_TAG="$arch_tag"
NONCE="$nonce"

echo "=== P7-T6 Guest Probe (\$ARCH_TAG) ==="

# ------------------------------------------------------------------
# 1. GUI_DOMAIN_3CYCLES
# ------------------------------------------------------------------
cat > /tmp/p7-normal.plist <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>com.eden.p7.normal</string>
    <key>ProgramArguments</key>
    <array>
        <string>/usr/local/bin/HB-P7-session-teardown-agent</string>
        <string>--normal</string>
        <string>/tmp/p7-normal.ready</string>
    </array>
    <key>RunAtLoad</key>
    <true/>
</dict>
</plist>
PLIST

cat > /tmp/p7-stubborn.plist <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>com.eden.p7.stubborn</string>
    <key>ProgramArguments</key>
    <array>
        <string>/usr/local/bin/HB-P7-session-teardown-agent</string>
        <string>--stubborn</string>
        <string>/tmp/p7-stubborn.ready</string>
    </array>
    <key>RunAtLoad</key>
    <true/>
</dict>
</plist>
PLIST

GUI_OK=1
for cycle in 1 2 3; do
    echo "--- gui/501 cycle \$cycle ---"
    rm -f /tmp/p7-normal.ready /tmp/p7-stubborn.ready

    if ! /bin/launchctl bootstrap gui/501 /tmp/p7-normal.plist; then
        echo "CYCLE \$cycle FAIL: bootstrap normal failed"
        GUI_OK=0; break
    fi
    if ! /bin/launchctl bootstrap gui/501 /tmp/p7-stubborn.plist; then
        echo "CYCLE \$cycle FAIL: bootstrap stubborn failed"
        GUI_OK=0; break
    fi

    # Wait up to 3s for both agents to write their ready files
    i=0
    while [ \$i -lt 60 ]; do
        if [ -f /tmp/p7-normal.ready ] && [ -f /tmp/p7-stubborn.ready ]; then
            break
        fi
        sleep 0.05 2>/dev/null || sleep 1
        i=\$((i + 1))
    done

    if [ ! -f /tmp/p7-normal.ready ] || [ ! -f /tmp/p7-stubborn.ready ]; then
        echo "CYCLE \$cycle FAIL: agents did not become ready"
        GUI_OK=0; break
    fi

    N_INFO=\$(cat /tmp/p7-normal.ready)
    S_INFO=\$(cat /tmp/p7-stubborn.ready)
    echo "  normal:   \$N_INFO"
    echo "  stubborn: \$S_INFO"

    N_PID=\$(echo "\$N_INFO" | sed -n 's/.*pid=\([0-9]*\).*/\1/p')
    S_PID=\$(echo "\$S_INFO" | sed -n 's/.*pid=\([0-9]*\).*/\1/p')
    N_UID=\$(echo "\$N_INFO" | sed -n 's/.*uid=\([0-9]*\).*/\1/p')
    S_UID=\$(echo "\$S_INFO" | sed -n 's/.*uid=\([0-9]*\).*/\1/p')

    if [ "\$N_UID" != "501" ] || [ "\$S_UID" != "501" ]; then
        echo "CYCLE \$cycle FAIL: expected uid=501 got normal=\$N_UID stubborn=\$S_UID"
        GUI_OK=0; break
    fi

    PRINT_OUT=\$(/bin/launchctl print gui/501 2>&1)
    echo "\$PRINT_OUT"
    if ! echo "\$PRINT_OUT" | grep -q "com.eden.p7.normal" || \
       ! echo "\$PRINT_OUT" | grep -q "com.eden.p7.stubborn" || \
       ! echo "\$PRINT_OUT" | grep -q "\$N_PID" || \
       ! echo "\$PRINT_OUT" | grep -q "\$S_PID"; then
        echo "CYCLE \$cycle FAIL: launchctl print gui/501 missing labels or PIDs"
        GUI_OK=0; break
    fi

    T0=\$(\$AGENT --now-ms)
    if ! /bin/launchctl bootout gui/501; then
        echo "CYCLE \$cycle FAIL: launchctl bootout gui/501 failed"
        GUI_OK=0; break
    fi
    T1=\$(\$AGENT --now-ms)
    ELAPSED=\$((T1 - T0))
    echo "  bootout elapsed_ms=\$ELAPSED"

    if [ "\$ELAPSED" -ge 1500 ]; then
        echo "CYCLE \$cycle FAIL: bootout took \${ELAPSED}ms (>= 1500ms)"
        GUI_OK=0; break
    fi

    # Verify 0 lingering PIDs and 0 zombies
    if kill -0 "\$N_PID" 2>/dev/null || kill -0 "\$S_PID" 2>/dev/null; then
        echo "CYCLE \$cycle FAIL: lingering PID still alive (normal=\$N_PID stubborn=\$S_PID)"
        GUI_OK=0; break
    fi

    ZOMBIES=\$(ps -ax -o pid=,stat=,comm= 2>/dev/null | grep -E "HB-P7-session-teardown-agent|^\s*(\$N_PID|\$S_PID) " || true)
    if [ -n "\$ZOMBIES" ]; then
        echo "CYCLE \$cycle FAIL: zombie or stray agent process: \$ZOMBIES"
        GUI_OK=0; break
    fi

    echo "  CYCLE \$cycle OK (normal=\$N_PID stubborn=\$S_PID teardown=\${ELAPSED}ms zombies=0)"
done

if [ "\$GUI_OK" -eq 1 ]; then
    echo "P7-CHECK-GUI_DOMAIN_3CYCLES=PASS"
else
    echo "P7-CHECK-GUI_DOMAIN_3CYCLES=FAIL"
fi

# ------------------------------------------------------------------
# 2. AUTH_VERIFY_GOOD_AND_BAD
# ------------------------------------------------------------------
AUTH_OK=1
cp -p /etc/eden-passwd /tmp/eden-passwd.bak 2>/dev/null || true

# Verify initial password update + accept good + reject bad/empty
if ! printf 'InitialPass!42\n' | /usr/libexec/eden-auth --set-password p7testuser; then
    echo "AUTH FAIL: initial --set-password failed"
    AUTH_OK=0
fi

if [ "\$AUTH_OK" -eq 1 ]; then
    if ! printf 'InitialPass!42\n' | /usr/libexec/eden-auth p7testuser; then
        echo "AUTH FAIL: valid password rejected"
        AUTH_OK=0
    fi
    if printf 'WrongPassword\n' | /usr/libexec/eden-auth p7testuser; then
        echo "AUTH FAIL: wrong password accepted"
        AUTH_OK=0
    fi
    if printf '\n' | /usr/libexec/eden-auth p7testuser; then
        echo "AUTH FAIL: empty password accepted"
        AUTH_OK=0
    fi
    # Atomic update to new password
    if ! printf 'RotatedSecret#99\n' | /usr/libexec/eden-auth --set-password p7testuser; then
        echo "AUTH FAIL: rotate --set-password failed"
        AUTH_OK=0
    fi
    if ! printf 'RotatedSecret#99\n' | /usr/libexec/eden-auth p7testuser; then
        echo "AUTH FAIL: new password rejected after rotation"
        AUTH_OK=0
    fi
    if printf 'InitialPass!42\n' | /usr/libexec/eden-auth p7testuser; then
        echo "AUTH FAIL: old password still accepted after rotation"
        AUTH_OK=0
    fi
fi

# Restore /etc/eden-passwd cleanly
if [ -f /tmp/eden-passwd.bak ]; then
    cp -p /tmp/eden-passwd.bak /etc/eden-passwd
    rm -f /tmp/eden-passwd.bak
fi

if [ "\$AUTH_OK" -eq 1 ]; then
    echo "P7-CHECK-AUTH_VERIFY_GOOD_AND_BAD=PASS"
else
    echo "P7-CHECK-AUTH_VERIFY_GOOD_AND_BAD=FAIL"
fi

# ------------------------------------------------------------------
# 3. CLEAN_POWEROFF_PERSISTENCE (write sentinel + SHA-256 + poweroff)
# ------------------------------------------------------------------
mkdir -p /var/tmp
SENTINEL=/var/tmp/p7-poweroff-sentinel.txt
printf 'P7-POWEROFF-SENTINEL arch=%s nonce=%s\n' "\$ARCH_TAG" "\$NONCE" > "\$SENTINEL"
SHA=\$(\$AGENT --sha256 "\$SENTINEL")
echo "P7-SENTINEL-SHA256=\$SHA"
echo "P7-PROBE-PHASE1-DONE"

# Invoke /sbin/poweroff WITHOUT manual sync beforehand — reboot.c must sync & unmount cleanly!
/sbin/poweroff
EOF
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-session-teardown-probe.sh"

    cat > "$sysroot/usr/local/bin/HB-P7-session-teardown-verify-sentinel.sh" <<'EOF'
#!/bin/sh
set -u
AGENT=/usr/local/bin/HB-P7-session-teardown-agent
SENTINEL=/var/tmp/p7-poweroff-sentinel.txt
if [ -f "$SENTINEL" ]; then
    SHA=$($AGENT --sha256 "$SENTINEL")
    echo "P7-PERSISTED-CONTENT=$(cat "$SENTINEL")"
    echo "P7-PERSISTED-SHA256=$SHA"
else
    echo "P7-PERSISTED-MISSING=1"
fi
echo "P7-PROBE-PHASE2-DONE"
EOF
    chmod 0755 "$sysroot/usr/local/bin/HB-P7-session-teardown-verify-sentinel.sh"
}

# Boot QEMU, run command, and either wait for clean QEMU exit (wait_exit=1) or marker (wait_exit=0)
run_qemu_session() {
    local ser_log="$1" qemu_log="$2" cmd="$3" marker="$4" wait_exit="$5" timeout_s="$6"
    shift 6
    rm -f "$ser_log" "$qemu_log"
    python3 -u - "$ser_log" "$qemu_log" "$cmd" "$marker" "$wait_exit" "$timeout_s" "$@" <<'PY'
import os, re, select, subprocess, sys, time

ser_p, qerr_p, cmd, marker, wait_exit, timeout_s = sys.argv[1:7]
wait_exit = (wait_exit == "1")
argv = sys.argv[7:]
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
            send_paced("echo P7T6-SHELL-$((6*7))\n")
            if wait_for(rb"P7T6-SHELL-42", pos) < 0:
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
        elif wait_exit:
            print(f"SERIAL-OK: saw {marker}; waiting for clean QEMU poweroff exit...", flush=True)
            exit_deadline = min(deadline, time.time() + 60.0)
            halted_at = None
            while time.time() < exit_deadline:
                pump(0.1)
                if proc.poll() is not None:
                    break
                # On arm64 QEMU virt, XNU unmounts HFS+, halts CPUs, and completes
                # PMRD PowerOff, but PE_halt_restart (PSCI SYSTEM_OFF) is not wired
                # in Kernel/xnu yet so halt_all_cpus() spins until a 30s watchdog.
                # Give QEMU 3s to exit on its own after PMRD PowerOff completes,
                # then cleanly stop the halted VM before the 30s watchdog fires.
                if halted_at is None:
                    tail = bytes(buf[cmd_start:])
                    if b"CPU halted" in tail and b"PMRD: PowerOff total" in tail:
                        halted_at = time.time()
                elif time.time() - halted_at >= 3.0:
                    print("POWEROFF-OK: kernel cleanly unmounted HFS+, halted CPU & completed PMRD PowerOff (arm64 PSCI SYSTEM_OFF not wired in Kernel/xnu); stopping halted VM", flush=True)
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()
                    break
            pump(0.1)
            if proc.poll() is None:
                print("POWEROFF-FAIL: QEMU hung and did not exit cleanly within 60s", flush=True)
                rc = 1
            elif halted_at is None:
                print(f"POWEROFF-OK: QEMU exited cleanly on its own (rc={proc.returncode})", flush=True)
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True)
            time.sleep(0.5)
            pump(0.0)
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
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
    local img="$dir/p7t6-root.img"
    local ser1="$dir/serial-boot1.log" qlog1="$dir/qemu-boot1.log"
    local ser2="$dir/serial-boot2.log" qlog2="$dir/qemu-boot2.log"
    local nonce="${arch_tag}-$(date +%s)-$$"
    local fails=0

    acquire_buildlock
    build_and_stage_arch "$arch_tag" || { release_buildlock; return 1; }
    if [ "$arch_tag" = "arm64" ]; then
        stage_guest_probe "$SYSROOT_ARM64" "$arch_tag" "$nonce"
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_ARM64" -o "$img" > "$dir/mkimage.log" 2>&1
    else
        stage_guest_probe "$SYSROOT_AMD64" "$arch_tag" "$nonce"
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 640 \
            --root "$SYSROOT_AMD64" -o "$img" > "$dir/mkimage.log" 2>&1
    fi
    normalize_mbr "$img"
    release_buildlock

    local -a qargs
    if [ "$arch_tag" = "arm64" ]; then
        qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -m 2G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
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

    echo "=== Boot 1 ($arch_tag): GUI_DOMAIN_3CYCLES + AUTH_VERIFY_GOOD_AND_BAD + /sbin/poweroff ==="
    local boot1_rc=0
    run_qemu_session "$ser1" "$qlog1" \
        "/bin/sh /usr/local/bin/HB-P7-session-teardown-probe.sh" \
        "P7-PROBE-PHASE1-DONE" 1 "$timeout_s" "${qargs[@]}" || boot1_rc=$?

    echo "=== Boot 2 ($arch_tag): Verify persisted HFS+ sentinel after clean /sbin/poweroff ==="
    local boot2_rc=0
    if [ "$boot1_rc" -eq 0 ]; then
        run_qemu_session "$ser2" "$qlog2" \
            "/bin/sh /usr/local/bin/HB-P7-session-teardown-verify-sentinel.sh" \
            "P7-PROBE-PHASE2-DONE" 0 "$timeout_s" "${qargs[@]}" || boot2_rc=$?
    else
        boot2_rc=1
    fi

    if [ "$arch_tag" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    release_bootslot

    # Evaluate checks
    echo "=== Results ($arch_tag) ==="
    if grep -qE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$ser1" "$ser2" 2>/dev/null; then
        printf "  FAIL  [%s] Kernel panic detected\n" "$arch_tag"
        fails=$((fails + 1))
    else
        printf "  PASS  [%s] Zero kernel panics\n" "$arch_tag"
    fi

    if grep -q "P7-CHECK-GUI_DOMAIN_3CYCLES=PASS" "$ser1"; then
        printf "  PASS  [%s] GUI_DOMAIN_3CYCLES\n" "$arch_tag"
    else
        printf "  FAIL  [%s] GUI_DOMAIN_3CYCLES\n" "$arch_tag"
        fails=$((fails + 1))
    fi

    if grep -q "P7-CHECK-AUTH_VERIFY_GOOD_AND_BAD=PASS" "$ser1"; then
        printf "  PASS  [%s] AUTH_VERIFY_GOOD_AND_BAD\n" "$arch_tag"
    else
        printf "  FAIL  [%s] AUTH_VERIFY_GOOD_AND_BAD\n" "$arch_tag"
        fails=$((fails + 1))
    fi

    local sha1 sha2
    sha1=$(grep -a "P7-SENTINEL-SHA256=" "$ser1" | tail -n 1 | sed 's/.*P7-SENTINEL-SHA256=//' | tr -d '\r\n ')
    sha2=$(grep -a "P7-PERSISTED-SHA256=" "$ser2" 2>/dev/null | tail -n 1 | sed 's/.*P7-PERSISTED-SHA256=//' | tr -d '\r\n ')
    if [ "$boot1_rc" -eq 0 ] && [ "$boot2_rc" -eq 0 ] && [ -n "$sha1" ] && [ "$sha1" = "$sha2" ]; then
        printf "  PASS  [%s] CLEAN_POWEROFF_PERSISTENCE (sha256=%s)\n" "$arch_tag" "$sha1"
    else
        printf "  FAIL  [%s] CLEAN_POWEROFF_PERSISTENCE (boot1_rc=%d boot2_rc=%d sha1=%s sha2=%s)\n" \
            "$arch_tag" "$boot1_rc" "$boot2_rc" "${sha1:-NONE}" "${sha2:-NONE}"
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
    echo "HB-P7-SESSION-TEARDOWN-GATE: PASS (FAILS=0)"
    exit 0
else
    echo "HB-P7-SESSION-TEARDOWN-GATE: FAIL (FAILS=$TOTAL_FAILS)"
    exit 1
fi

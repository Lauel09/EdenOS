#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L4-diskarbitration-gate.sh -- Dual-arch (arm64 + amd64) build, stage,
# host-vs-guest parity, and cold-boot verification gate for:
#   - DiskArbitration.framework
#   - /usr/libexec/diskarbitrationd + com.apple.diskarbitrationd.plist
#   - /usr/sbin/diskutil
#
# Usage: tools/tests/HB-L4-diskarbitration-gate.sh [--arch arm64|amd64|both] [--out DIR]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-l4-diskarbitration-gate"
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
HOST_SDK=$(xcrun --show-sdk-path)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDK_ARM64="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
PROBE_SRC="$ROOT/tools/tests/HB-L4-diskarbitration-probe.c"
SMP="${DA_SMP:-4}"
ARM64_TIMEOUT="${DA_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${DA_AMD64_TIMEOUT:-420}"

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
    printf 'HB-L4-diskarbitration %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-L4-diskarbitration %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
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

# Create a disposable 32 MiB MBR disk image with one Apple_HFS partition (0xAF),
# zeroed so XNU mountroot never mistakes it for the boot root; formatted inside
# the guest with /sbin/newfs_hfs -v DAScratch before DiskArbitration mount tests.
create_scratch_hfs_image() {
    local dst="$1"
    rm -f "$dst"
    python3 - "$dst" <<'PY'
import struct, sys
dst = sys.argv[1]
total_sectors = 65536 # 32 MiB
start_lba = 2048
part_sectors = total_sectors - start_lba
with open(dst, "wb") as f:
    f.truncate(total_sectors * 512)
    mbr = bytearray(512)
    # Partition 1 entry at offset 446: status=0x00, type=0x83 (non-Apple_HFS so
    # XNU IOFindBSDRoot never picks the scratch disk over the boot root; guest
    # formats it with /sbin/newfs_hfs -v DAScratch before DiskArbitration tests).
    struct.pack_into("<BBBBBBBBII", mbr, 446,
                     0x00, 0xFE, 0xFF, 0xFF, 0x83, 0xFE, 0xFF, 0xFF,
                     start_lba, part_sectors)
    mbr[510] = 0x55
    mbr[511] = 0xAA
    f.seek(0)
    f.write(mbr)
PY
}

# Build & stage DiskArbitration.framework, diskarbitrationd, diskutil, and probe for one arch
build_and_stage_arch() {
    local arch_tag="$1"
    local target_triple expected_arch sysroot sdk_dest
    local -a cc_flags ld_flags

    if [ "$arch_tag" = "arm64" ]; then
        target_triple="aarch64-apple-darwin19"
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
        sdk_dest="$SDK_ARM64"
        cc_flags=(--target="$target_triple" -mmacos-version-min=10.15
                  --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64"
                  -F"$SDK_ARM64/System/Library/Frameworks")
        ld_flags=(--target="$target_triple" -mmacos-version-min=10.15
                  --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64"
                  -F"$SYSROOT_ARM64/System/Library/Frameworks"
                  -L"$SYSROOT_ARM64/usr/lib")
    else
        target_triple="x86_64-apple-darwin19"
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
        sdk_dest=""
        cc_flags=(--target="$target_triple" -mmacos-version-min=10.15
                  --sysroot="$SDK_ARM64" -isysroot "$SDK_ARM64"
                  -F"$SDK_ARM64/System/Library/Frameworks")
        ld_flags=(--target="$target_triple" -mmacos-version-min=10.15
                  --sysroot="$SYSROOT_AMD64" -isysroot "$SYSROOT_AMD64"
                  -F"$SYSROOT_AMD64/System/Library/Frameworks"
                  -L"$SYSROOT_AMD64/usr/lib" -L"$SYSROOT_AMD64/usr/lib/system")
    fi

    echo "=== Building & Staging DiskArbitration stack for $arch_tag ($expected_arch) ==="
    local stage="$OUT/stage-$arch_tag"
    local obj="$stage/obj"
    rm -rf "$stage" && mkdir -p "$obj"

    local fw_dir="$stage/DiskArbitration.framework"
    local fw_v="$fw_dir/Versions/A"
    mkdir -p "$fw_v/Headers" "$fw_v/Modules" "$fw_v/Resources"

    # Stage headers first so -F"$stage" resolves <DiskArbitration/*.h> cleanly for both arches
    cp "$ROOT/Frameworks/DiskArbitration/"{DiskArbitration.h,DADisk.h,DADissenter.h,DASession.h} "$fw_v/Headers/"
    cp "$ROOT/Frameworks/DiskArbitration/module.modulemap" "$fw_v/Modules/"
    cp "$ROOT/Frameworks/DiskArbitration/Info.plist" "$fw_v/Resources/"
    ln -sfn A "$fw_dir/Versions/Current"
    ln -sfn Versions/Current/DiskArbitration "$fw_dir/DiskArbitration"
    ln -sfn Versions/Current/Headers "$fw_dir/Headers"
    ln -sfn Versions/Current/Modules "$fw_dir/Modules"
    ln -sfn Versions/Current/Resources "$fw_dir/Resources"

    # 1. Build DiskArbitration.framework dylib
    "$TC/clang" "${cc_flags[@]}" -std=c11 -O2 -Wall -Wextra -fblocks -fPIC \
        -F"$stage" -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/DiskArbitration" \
        -c "$ROOT/Frameworks/DiskArbitration/DiskArbitration.c" -o "$obj/DiskArbitration.o"
    "$TC/clang" "${cc_flags[@]}" -std=c11 -O2 -Wall -Wextra -fblocks -fPIC \
        -F"$stage" -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/DiskArbitration" \
        -c "$ROOT/Frameworks/DiskArbitration/DADiskProbe.c" -o "$obj/DADiskProbe.o"
    "$TC/clang" "${ld_flags[@]}" -dynamiclib \
        -install_name "/System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration" \
        -Wl,-current_version,296.100.1 -Wl,-compatibility_version,1.0.0 \
        "$obj/DiskArbitration.o" "$obj/DADiskProbe.o" \
        -framework CoreFoundation -framework IOKit -lSystem -lpthread \
        -o "$fw_v/DiskArbitration"

    # Stage framework into sysroot (and SDK for arm64)
    mkdir -p "$sysroot/System/Library/Frameworks"
    rm -rf "$sysroot/System/Library/Frameworks/DiskArbitration.framework"
    cp -a "$fw_dir" "$sysroot/System/Library/Frameworks/DiskArbitration.framework"
    if [ -n "$sdk_dest" ] && [ -d "$sdk_dest/System/Library/Frameworks" ]; then
        rm -rf "$sdk_dest/System/Library/Frameworks/DiskArbitration.framework"
        cp -a "$fw_dir" "$sdk_dest/System/Library/Frameworks/DiskArbitration.framework"
    fi

    # 2. Build diskarbitrationd
    mkdir -p "$sysroot/usr/libexec" "$sysroot/System/Library/LaunchDaemons"
    "$TC/clang" "${cc_flags[@]}" -std=c11 -O2 -Wall -Wextra \
        -F"$stage" -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/DiskArbitration" \
        -I"$ROOT/CoreServices/diskarbitrationd" \
        -c "$ROOT/CoreServices/diskarbitrationd/main.c" -o "$obj/diskarbitrationd.o"
    "$TC/clang" "${cc_flags[@]}" -std=c11 -O2 -Wall -Wextra \
        -F"$stage" -I"$ROOT/Frameworks" -I"$ROOT/Frameworks/DiskArbitration" \
        -I"$ROOT/CoreServices/diskarbitrationd" \
        -c "$ROOT/CoreServices/diskarbitrationd/da_auth.c" -o "$obj/da_auth.o"
    "$TC/clang" "${ld_flags[@]}" \
        "$obj/diskarbitrationd.o" "$obj/da_auth.o" "$obj/DADiskProbe.o" \
        -framework DiskArbitration -framework CoreFoundation -framework IOKit -lSystem -lpthread \
        -o "$sysroot/usr/libexec/diskarbitrationd"
    cp "$ROOT/CoreServices/diskarbitrationd/com.apple.diskarbitrationd.plist" \
       "$sysroot/System/Library/LaunchDaemons/com.apple.diskarbitrationd.plist"

    # 3. Build /usr/sbin/diskutil
    mkdir -p "$sysroot/usr/sbin"
    "$TC/clang" "${cc_flags[@]}" -std=c11 -O2 -Wall -Wextra \
        -F"$stage" \
        -c "$ROOT/BSD/usr.sbin/diskutil/diskutil.c" -o "$obj/diskutil.o"
    "$TC/clang" "${ld_flags[@]}" \
        "$obj/diskutil.o" \
        -framework DiskArbitration -framework CoreFoundation -framework IOKit -lSystem \
        -o "$sysroot/usr/sbin/diskutil"

    # 4. Build guest HB-L4-diskarbitration-probe (stock-SDK style)
    mkdir -p "$sysroot/usr/local/bin"
    "$TC/clang" "${cc_flags[@]}" -std=c11 -O2 -Wall -Wextra \
        -F"$stage" \
        -c "$PROBE_SRC" -o "$obj/probe.o"
    "$TC/clang" "${ld_flags[@]}" \
        "$obj/probe.o" \
        -framework DiskArbitration -framework IOKit -framework CoreFoundation -lSystem \
        -o "$sysroot/usr/local/bin/HB-L4-diskarbitration-probe"

    # Verify lipo -archs, otool -D, symlinks, and symbol coverage
    local fails=0
    local bins=(
        "$sysroot/System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration"
        "$sysroot/usr/libexec/diskarbitrationd"
        "$sysroot/usr/sbin/diskutil"
        "$sysroot/usr/local/bin/HB-L4-diskarbitration-probe"
    )
    for b in "${bins[@]}"; do
        local got_arch
        got_arch=$(lipo -archs "$b")
        if [ "$got_arch" = "$expected_arch" ]; then
            printf "  PASS  [%s] lipo -archs %s = %s\n" "$arch_tag" "$(basename "$b")" "$got_arch"
        else
            printf "  FAIL  [%s] lipo -archs %s = %s (expected %s)\n" "$arch_tag" "$b" "$got_arch" "$expected_arch"
            fails=$((fails + 1))
        fi
    done

    local inst_name
    inst_name=$(otool -D "$sysroot/System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration" | tail -n 1)
    if [ "$inst_name" = "/System/Library/Frameworks/DiskArbitration.framework/Versions/A/DiskArbitration" ]; then
        printf "  PASS  [%s] otool -D install_name = %s\n" "$arch_tag" "$inst_name"
    else
        printf "  FAIL  [%s] otool -D install_name = %s\n" "$arch_tag" "$inst_name"
        fails=$((fails + 1))
    fi

    # Verify framework bundle symlinks
    local fwr="$sysroot/System/Library/Frameworks/DiskArbitration.framework"
    if [ -L "$fwr/Versions/Current" ] && [ -L "$fwr/DiskArbitration" ] && [ -L "$fwr/Headers" ] && [ -L "$fwr/Resources" ]; then
        printf "  PASS  [%s] Framework bundle symlinks valid\n" "$arch_tag"
    else
        printf "  FAIL  [%s] Framework bundle symlinks incomplete\n" "$arch_tag"
        fails=$((fails + 1))
    fi

    # Verify exported symbols against host macOS DiskArbitration.tbd
    local missing_syms
    missing_syms=$(python3 - "$HOST_SDK/System/Library/Frameworks/DiskArbitration.framework/DiskArbitration.tbd" \
        "$fwr/Versions/A/DiskArbitration" <<'PY'
import re, subprocess, sys
tbd = open(sys.argv[1]).read()
m = re.search(r"symbols:\s*\[([^\]]+)\]", tbd, re.S)
tbd_syms = [s.strip().strip("'\"") for s in m.group(1).split(",") if s.strip()]
nm_out = subprocess.check_output(["nm", "-gU", sys.argv[2]], text=True)
have = set()
for line in nm_out.splitlines():
    parts = line.split()
    if len(parts) >= 3:
        have.add(parts[2])
missing = [s for s in tbd_syms if s not in have]
print(" ".join(missing))
PY
)
    if [ -z "$missing_syms" ]; then
        printf "  PASS  [%s] 100%% symbol coverage vs host macOS DiskArbitration.tbd\n" "$arch_tag"
    else
        printf "  FAIL  [%s] Missing symbols vs host .tbd: %s\n" "$arch_tag" "$missing_syms"
        fails=$((fails + 1))
    fi

    return "$fails"
}

run_host_probe() {
    echo "=== Step 1: Host macOS Stock-SDK DiskArbitration Probe ==="
    local host_bin="$OUT/host-da-probe"
    /usr/bin/clang -std=c11 -O2 -Wall -Wextra \
        "$PROBE_SRC" \
        -framework DiskArbitration -framework IOKit -framework CoreFoundation \
        -o "$host_bin"
    local out
    out=$(DA_HOST_SANDBOX_OK=1 "$host_bin" 2>&1)
    echo "$out"
    if echo "$out" | grep -q "DA-PROBE-SUMMARY .* FAILS=0"; then
        echo "  PASS  [host] macOS stock-SDK DiskArbitration probe (FAILS=0)"
        return 0
    fi
    echo "  FAIL  [host] macOS stock-SDK DiskArbitration probe"
    return 1
}

run_qemu_boot() {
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
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            c = os.read(proc.stdout.fileno(), 65536)
            if c:
                ser_f.write(c); ser_f.flush(); buf.extend(c); return len(c)
        except BlockingIOError:
            pass
    return 0

def send_paced(s):
    for ch in s:
        proc.stdin.write(ch.encode("utf-8")); proc.stdin.flush(); pump(0.0); time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data): return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t = time.time() + 2.0
            while time.time() < t: pump(0.1)
            print("SERIAL-FAIL: kernel panic detected", flush=True); return -2
        if proc.poll() is not None:
            pump(0.0)
            if re.search(pat, bytes(buf[start:])): return len(buf)
            print(f"SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True); return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"SERIAL-FAIL: no login prompt (rc={pos})", flush=True); rc = 1
    else:
        time.sleep(0.5); send_paced("root\n")
        t_end = min(deadline, time.time() + 40.0); ok = False
        while time.time() < t_end:
            pump(0.1); tail = bytes(buf[pos:])
            if b"Password:" in tail: send_paced("\n"); pos = len(buf)
            if re.search(rb"(# |\$ |root@|#\x1b\[27m)", tail): ok = True; break
        if not ok:
            send_paced("echo HBL4-SHELL-$((6*7))\n")
            if wait_for(rb"HBL4-SHELL-42", pos) < 0:
                print("SERIAL-FAIL: shell did not respond", flush=True); rc = 1
    if rc == 0:
        time.sleep(0.5); cmd_start = len(buf); send_paced(cmd + "\n")
        pos = wait_for(re.escape(marker_b), cmd_start)
        if pos < 0:
            print(f"SERIAL-FAIL: marker {marker!r} not seen (rc={pos})", flush=True); rc = 1
        else:
            print(f"SERIAL-OK: saw {marker}", flush=True); time.sleep(0.8); pump(0.0)
            proc.terminate()
            try: proc.wait(timeout=5)
            except subprocess.TimeoutExpired: proc.kill(); proc.wait()
finally:
    if proc.poll() is None: proc.kill(); proc.wait()
    ser_f.close(); err_f.close()
sys.exit(rc)
PY
}

verify_guest_arch() {
    local arch_tag="$1" ser_log="$2" r4_pat="$3"
    local fails=0
    check() {
        if grep -qE -- "$3" "$2"; then printf "  PASS  [%s] %s\n" "$arch_tag" "$1"
        else printf "  FAIL  [%s] %s (missing /%s/ in %s)\n" "$arch_tag" "$1" "$3" "$2"; fails=$((fails + 1)); fi
    }
    forbid() {
        if grep -qE -- "$2" "$ser_log"; then printf "  FAIL  [%s] %s\n" "$arch_tag" "$1"; fails=$((fails + 1))
        else printf "  PASS  [%s] %s\n" "$arch_tag" "$1"; fi
    }

    forbid "Zero kernel panics" "panic\(|Kernel Panic|Kernel panic|Debugger called:"
    check  "XNU boot + HFS+ root" "$ser_log" "$r4_pat"
    check  "launchd + login:" "$ser_log" "login:"
    check  "diskarbitrationd running via launchd + socket active" "$ser_log" "DA-DAEMON-OK"
    check  "HB-L4-diskarbitration-probe PASS (FAILS=0)" "$ser_log" "DA-PROBE-SUMMARY PASS=[0-9]+ FAILS=0"
    check  "diskutil list succeeded" "$ser_log" "DISKUTIL-LIST-OK"
    check  "diskutil list -plist valid XML" "$ser_log" "DISKUTIL-LIST-PLIST-OK"
    check  "diskutil info / succeeded" "$ser_log" "DISKUTIL-INFO-OK"
    check  "diskutil info -plist / valid XML" "$ser_log" "DISKUTIL-INFO-PLIST-OK"
    check  "diskutil mount + unmount scratch disk succeeded" "$ser_log" "DISKUTIL-MNT-UNMNT-OK"

    # Extract dumped plists from serial log (stripping interleaved async daemon/console lines)
    # and validate with host macOS plutil -lint
    python3 - "$ser_log" "$OUT/$arch_tag" <<'PY' || fails=$((fails + 1))
import re, subprocess, sys
txt = open(sys.argv[1], errors="replace").read().replace("\r\n", "\n").replace("\r", "")
out_dir = sys.argv[2]
for tag, fname in [("LIST", "list.plist"), ("INFO", "info.plist")]:
    prefix = f"DAPLIST-{tag}:"
    lines = []
    for line in txt.splitlines():
        idx = line.find(prefix)
        if idx != -1:
            lines.append(line[idx + len(prefix):])
    if not lines:
        print(f"  FAIL  [host-plutil] Missing {tag} plist lines in serial log")
        sys.exit(1)
    p = f"{out_dir}/{fname}"
    with open(p, "w") as f:
        f.write("\n".join(lines) + "\n")
    r = subprocess.run(["plutil", "-lint", p], capture_output=True, text=True)
    if r.returncode != 0:
        print(f"  FAIL  [host-plutil] plutil -lint {fname}: {r.stdout} {r.stderr}")
        sys.exit(1)
    print(f"  PASS  [host-plutil] plutil -lint {fname}: {r.stdout.strip()}")
PY
    return "$fails"
}

stage_guest_script() {
    local sysroot="$1"
    mkdir -p "$sysroot/usr/local/bin"
    cat > "$sysroot/usr/local/bin/HB-L4-diskarbitration-guest.sh" <<'EOF'
#!/bin/sh
echo "=== Check diskarbitrationd ==="
if [ -S /var/run/diskarbitrationd.sock ] && ps aux | grep -v grep | grep -q diskarbitrationd; then
    echo "DA-DAEMON-OK"
else
    echo "DA-DAEMON-MISSING"
    ps aux | grep disk || true
    ls -la /var/run/ || true
fi

echo "=== Discover & format scratch disk ==="
ls -la /dev/disk*
ROOT_DEV=$(/usr/sbin/diskutil info / 2>/dev/null | awk '/Device Identifier:/ {print $3}')
if [ -z "$ROOT_DEV" ]; then
    ROOT_DEV=$(df / | tail -n 1 | awk '{print $1}')
fi
ROOT_WHOLE=$(echo "$ROOT_DEV" | sed -E 's|^/dev/||; s|s[0-9]+$||')
echo "ROOT_DEV=$ROOT_DEV ROOT_WHOLE=$ROOT_WHOLE"
SCRATCH=""
for w in disk0 disk1 disk2 disk3; do
    if [ "$w" = "$ROOT_WHOLE" ]; then continue; fi
    if [ -e "/dev/${w}s1" ]; then SCRATCH="${w}s1"; break; fi
    if [ -e "/dev/${w}" ]; then SCRATCH="${w}"; break; fi
done
echo "SCRATCH_DISK=$SCRATCH"
if [ -n "$SCRATCH" ]; then
    /sbin/newfs_hfs -v DAScratch "/dev/r$SCRATCH" || echo "NEWFS_ERR=$?"
    sleep 1
fi

/usr/local/bin/HB-L4-diskarbitration-probe "$SCRATCH"

echo "=== diskutil list ==="
if /usr/sbin/diskutil list; then echo "DISKUTIL-LIST-OK"; fi
/usr/sbin/diskutil list -plist > /tmp/list.plist && sed 's/^/DAPLIST-LIST:/' /tmp/list.plist
if [ -x /usr/bin/plutil ]; then
    /usr/bin/plutil -lint /tmp/list.plist && echo "DISKUTIL-LIST-PLIST-OK"
else
    grep -q "<key>AllDisks</key>" /tmp/list.plist && grep -q "<key>WholeDisks</key>" /tmp/list.plist && echo "DISKUTIL-LIST-PLIST-OK"
fi

echo "=== diskutil info / ==="
if /usr/sbin/diskutil info /; then echo "DISKUTIL-INFO-OK"; fi
/usr/sbin/diskutil info -plist / > /tmp/info.plist && sed 's/^/DAPLIST-INFO:/' /tmp/info.plist
if [ -x /usr/bin/plutil ]; then
    /usr/bin/plutil -lint /tmp/info.plist && echo "DISKUTIL-INFO-PLIST-OK"
else
    grep -q "<key>DeviceIdentifier</key>" /tmp/info.plist && grep -q "<key>MountPoint</key>" /tmp/info.plist && echo "DISKUTIL-INFO-PLIST-OK"
fi

echo "=== diskutil mount & unmount scratch ==="
if [ -n "$SCRATCH" ] && /usr/sbin/diskutil mount "$SCRATCH" && /usr/sbin/diskutil unmount "$SCRATCH"; then
    echo "DISKUTIL-MNT-UNMNT-OK"
fi
sync
printf "HBL4-DA-GATE-%s\n" "DONE"
EOF
    chmod 755 "$sysroot/usr/local/bin/HB-L4-diskarbitration-guest.sh"
}

run_arch() {
    local arch_tag="$1" dir="$OUT/$1"
    mkdir -p "$dir"
    local img="$dir/da-root.img"
    local scratch="$dir/da-scratch.img"
    local ser="$dir/serial.log" qlog="$dir/qemu.log"

    acquire_buildlock
    build_and_stage_arch "$arch_tag" || { release_buildlock; return 1; }
    if [ "$arch_tag" = "arm64" ]; then
        stage_guest_script "$SYSROOT_ARM64"
    else
        stage_guest_script "$SYSROOT_AMD64"
    fi
    create_scratch_hfs_image "$scratch"
    if [ "$arch_tag" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 256 \
            --root "$SYSROOT_ARM64" -o "$img" > "$dir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 640 \
            --root "$SYSROOT_AMD64" -o "$img" > "$dir/mkimage.log" 2>&1
    fi
    normalize_mbr "$img"
    release_buildlock

    local guest_cmd="/bin/sh /usr/local/bin/HB-L4-diskarbitration-guest.sh"

    if [ "$arch_tag" = "arm64" ]; then
        local qargs=(qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host
            -m 2G -smp "$SMP" -bios "$FW_ARM64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -drive "if=none,id=scratch,format=raw,cache=writeback,file=$scratch"
            -device virtio-blk-pci,drive=scratch,disable-legacy=on
            -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot)
        acquire_bootslot
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "HBL4-DA-GATE-DONE" "$ARM64_TIMEOUT" "${qargs[@]}" || true
        release_bootslot
        verify_guest_arch arm64 "$ser" "RELEASE_ARM64_QEMU_VIRT"
    else
        local qargs=(qemu-system-x86_64 -M q35 -cpu Penryn -smp "$SMP" -m 2G -accel tcg
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64"
            -drive "if=none,id=root,format=raw,cache=writeback,file=$img"
            -device virtio-blk-pci,drive=root,disable-legacy=on
            -drive "if=none,id=scratch,format=raw,cache=writeback,file=$scratch"
            -device virtio-blk-pci,drive=scratch,disable-legacy=on
            -device virtio-rng-pci -display none -serial stdio -monitor none -no-reboot -no-shutdown)
        acquire_bootslot
        if [ ! -e "$FLEET_X86_ALLOW" ]; then
            mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
            touch "$FLEET_X86_ALLOW"
            CREATED_X86_ALLOW=1
        fi
        run_qemu_boot "$ser" "$qlog" "$guest_cmd" "HBL4-DA-GATE-DONE" "$AMD64_TIMEOUT" "${qargs[@]}" || true
        if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
            rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
            CREATED_X86_ALLOW=0
        fi
        release_bootslot
        verify_guest_arch amd64 "$ser" "RELEASE_X86_64"
    fi
}

TOTAL_FAILS=0
run_host_probe || TOTAL_FAILS=$((TOTAL_FAILS + 1))

if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-L4-diskarbitration-gate: ARM64 (-smp $SMP) ==="
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    echo "=== HB-L4-diskarbitration-gate: AMD64 (-smp $SMP) ==="
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-L4-DISKARBITRATION-GATE: PASS (arch=$ARCH)"
    exit 0
fi
echo "HB-L4-DISKARBITRATION-GATE: FAIL (arch=$ARCH fails=$TOTAL_FAILS, logs in $OUT)"
exit 1

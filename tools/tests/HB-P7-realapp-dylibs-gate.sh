#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-realapp-dylibs-gate.sh -- Host macOS + Dual-Arch QEMU (arm64 HVF + amd64 TCG)
# verification gate for P7-T17a real-app dylib closure:
#   - ServiceManagement.framework
#   - libcompression.dylib
#   - libxar.1.dylib
#   - Tcl.framework (8.5)
#
# Usage: tools/tests/HB-P7-realapp-dylibs-gate.sh [--arch arm64|amd64|both] [--out DIR]

set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
cd "$ROOT"

ARCH="both"
OUT="/tmp/hb-p7-realapp-dylibs-gate"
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
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"
HOST_SDK="${HOST_SDK:-$(xcrun --show-sdk-path)}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${P7_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P7_AMD64_TIMEOUT:-420}"

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"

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
    printf 'HB-P7-realapp-dylibs %s build\n' "$$" > "$COORD/buildlock/owner"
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
    printf 'HB-P7-realapp-dylibs %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() {
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}

run_host_probe() {
    echo "=========================================="
    echo "=== P7-T17a Host macOS Parity Probe ==="
    echo "=========================================="
    local host_bin="$OUT/hb-p7-realapp-dylibs-probe-host"
    clang -fobjc-arc -isysroot "$HOST_SDK" -O2 \
        "$ROOT/tools/tests/HB-P7-realapp-dylibs-probe.m" \
        -framework Foundation -framework CoreFoundation -framework ServiceManagement -framework Tcl \
        -lcompression -lxar \
        -o "$host_bin"
    local host_out
    host_out=$("$host_bin")
    echo "$host_out"
    rm -f "$host_bin"
    if echo "$host_out" | grep -q "PROBE_SUMMARY .*FAILS=0"; then
        echo "  PASS  [host] Host macOS probe (FAILS=0)"
        return 0
    else
        echo "  FAIL  [host] Host macOS probe failed"
        return 1
    fi
}

verify_staged_arch() {
    local arch_tag="$1"
    local expected_arch sysroot
    if [ "$arch_tag" = "arm64" ]; then
        expected_arch="arm64"
        sysroot="$SYSROOT_ARM64"
    else
        expected_arch="x86_64"
        sysroot="$SYSROOT_AMD64"
    fi

    local ok=1
    local pairs=(
        "System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement|/System/Library/Frameworks/ServiceManagement.framework/Versions/A/ServiceManagement"
        "usr/lib/libcompression.dylib|/usr/lib/libcompression.dylib"
        "usr/lib/libxar.1.dylib|/usr/lib/libxar.1.dylib"
        "System/Library/Frameworks/Tcl.framework/Versions/8.5/Tcl|/System/Library/Frameworks/Tcl.framework/Versions/8.5/Tcl"
    )
    for pair in "${pairs[@]}"; do
        local rel="${pair%%|*}"
        local want_id="${pair##*|}"
        local bin="$sysroot/$rel"
        if [ ! -f "$bin" ]; then
            echo "  FAIL  [$arch_tag] missing binary: $rel"
            ok=0; continue
        fi
        local got_arch got_id
        got_arch="$(lipo -archs "$bin")"
        got_id="$(otool -D "$bin" | tail -n 1)"
        if [ "$got_arch" != "$expected_arch" ]; then
            echo "  FAIL  [$arch_tag] $rel lipo=$got_arch expected=$expected_arch"
            ok=0
        fi
        if [ "$got_id" != "$want_id" ]; then
            echo "  FAIL  [$arch_tag] $rel id=$got_id expected=$want_id"
            ok=0
        fi
        if otool -L "$bin" | grep -qE '/opt/homebrew|/usr/local'; then
            echo "  FAIL  [$arch_tag] $rel links /opt/homebrew or /usr/local"
            ok=0
        fi
    done

    if [ "$ok" -eq 1 ]; then
        echo "  PASS  [$arch_tag] STAGED_ARCH_AND_LINKAGE"
        return 0
    else
        echo "  FAIL  [$arch_tag] STAGED_ARCH_AND_LINKAGE"
        return 1
    fi
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmds="$3" timeout_s="$4" done_marker="$5"
    shift 5
    python3 - "$serial" "$qerr" "$cmds" "$timeout_s" "$done_marker" "$@" <<'PY'
import os, re, select, subprocess, sys, time

serial_path, qerr_path, cmd_path, timeout_s, done_marker = sys.argv[1:6]
argv = sys.argv[6:]
timeout = float(timeout_s)

cmds = [ln.rstrip("\r\n") for ln in open(cmd_path, encoding="utf-8") if ln.strip()]
logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "").replace("\x00", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
cmd_idx = 0
last_send = 0.0
t0 = time.time()
rc = 1
reason = "timeout"

try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(rf"^{re.escape(done_marker)}$", txt, re.M):
            rc = 0
            reason = "gate commands completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode())
            proc.stdin.flush()
            cmd_idx = 1
            last_send = time.time()
        elif sent_login and cmd_idx < len(cmds):
            prev = cmds[cmd_idx - 1]
            if "HB-P7-realapp-dylibs-probe" in prev and "PROBE_SUMMARY" not in txt:
                if (time.time() - last_send) < 120.0:
                    continue
            tail = txt[-120:]
            if (time.time() - last_send) >= 2.0 and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
                proc.stdin.write((cmds[cmd_idx] + "\n").encode())
                proc.stdin.flush()
                cmd_idx += 1
                last_send = time.time()
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2)
        except Exception:
            pass
    logf.close()
    errf.close()

print(f"  QEMU_RUN rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

verify_symbol_audit() {
    local arch_tag="$1"
    /usr/bin/python3 "$ROOT/tools/tests/desktop-e2e/audit_real_apps.py" --arch "$arch_tag" >/dev/null
    /usr/bin/python3 - "$arch_tag" "$BUILD/desktop-e2e-cache/symbol-audit-${arch_tag}.json" <<'PY'
import json, sys
arch, path = sys.argv[1], sys.argv[2]
d = json.load(open(path))
ok = True
for app in d.get("apps", []):
    name = app.get("name")
    md = app.get("missing_dylibs") or []
    ms = app.get("missing_symbols_by_framework") or {}
    if name == "MacVim":
        if md:
            print(f"  FAIL  [{arch}] MacVim missing_dylibs={md}")
            ok = False
        else:
            print(f"  PASS  [{arch}] AUDIT MacVim missing_dylibs=[]")
    elif name == "Hex Fiend":
        bad_dylibs = [x for x in md if any(k in x for k in ("ServiceManagement", "libxar", "Tcl.framework"))]
        bad_syms = {k: ms[k] for k in ("ServiceManagement", "libxar", "Tcl") if k in ms and ms[k]}
        if bad_dylibs or bad_syms:
            print(f"  FAIL  [{arch}] Hex Fiend bad_dylibs={bad_dylibs} bad_syms={bad_syms}")
            ok = False
        else:
            print(f"  PASS  [{arch}] AUDIT Hex Fiend ServiceManagement/libxar/Tcl 0 missing dylibs & 0 missing symbols")
sys.exit(0 if ok else 1)
PY
}

run_arch() {
    local arch_tag="$1"
    local dir="$OUT/$arch_tag"
    mkdir -p "$dir"
    local fails=0

    echo "=========================================="
    echo "=== P7-T17a Guest Gate: $arch_tag ==="
    echo "=========================================="

    verify_staged_arch "$arch_tag" || fails=$((fails + 1))

    local clang_arch extra_flags sysroot base
    if [ "$arch_tag" = "arm64" ]; then
        clang_arch="arm64"
        extra_flags=""
        sysroot="$SYSROOT_ARM64"
        base="$BUILD/sysroot-arm64-good"
        [ -d "$base" ] || base="$sysroot"
    else
        clang_arch="x86_64"
        extra_flags="-mno-avx -mno-avx2"
        sysroot="$SYSROOT_AMD64"
        base="$sysroot"
    fi

    # Compile guest probe against sysroot deliverables
    local probe_bin="$dir/HB-P7-realapp-dylibs-probe"
    clang -arch "$clang_arch" -isysroot "$HOST_SDK" -mmacosx-version-min=10.15 \
        -fobjc-arc -O2 -Wno-nullability-completeness -Wno-deprecated-declarations $extra_flags \
        -I"$sysroot/usr/include" \
        -F"$sysroot/System/Library/Frameworks" \
        "$ROOT/tools/tests/HB-P7-realapp-dylibs-probe.m" \
        -framework Foundation -framework CoreFoundation \
        -framework ServiceManagement -framework Tcl \
        "$sysroot/usr/lib/libcompression.dylib" \
        "$sysroot/usr/lib/libxar.1.dylib" \
        -o "$probe_bin"
    codesign -s - --force "$probe_bin"

    acquire_buildlock
    local clone="$dir/sysroot-clone"
    rm -rf "$clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"

    # Overlay our 4 deliverables + shared deps + guest probe into clone
    mkdir -p "$clone/usr/lib" "$clone/usr/local/bin" "$clone/System/Library/Frameworks"
    cp -f "$sysroot/usr/lib/libcompression.dylib" "$clone/usr/lib/libcompression.dylib"
    cp -f "$sysroot/usr/lib/libxar.1.dylib" "$clone/usr/lib/libxar.1.dylib"
    ln -sf "libxar.1.dylib" "$clone/usr/lib/libxar.dylib"
    cp -f "$sysroot/usr/lib/liblzma.5.dylib" "$clone/usr/lib/liblzma.5.dylib"
    ln -sf "liblzma.5.dylib" "$clone/usr/lib/liblzma.dylib"
    cp -f "$sysroot/usr/lib/libz.1.dylib" "$clone/usr/lib/libz.1.dylib"
    rm -rf "$clone/System/Library/Frameworks/ServiceManagement.framework"
    cp -Rf "$sysroot/System/Library/Frameworks/ServiceManagement.framework" \
           "$clone/System/Library/Frameworks/ServiceManagement.framework"
    rm -rf "$clone/System/Library/Frameworks/Tcl.framework"
    cp -Rf "$sysroot/System/Library/Frameworks/Tcl.framework" \
           "$clone/System/Library/Frameworks/Tcl.framework"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-P7-realapp-dylibs-probe"
    chmod 0755 "$clone/usr/local/bin/HB-P7-realapp-dylibs-probe"

    local img_base="$dir/eden-$arch_tag"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [$arch_tag] Building boot image..."
    if [ "$arch_tag" = "arm64" ]; then
        sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 128 \
            --root "$clone" --boot-args "serial=3" -o "${img_base}.img" > "$dir/mkimage.log" 2>&1
    else
        sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 128 \
            --root "$clone" -o "${img_base}.img" > "$dir/mkimage.log" 2>&1
    fi
    release_buildlock

    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$dir/serial.log"
    local qerr="$dir/qemu.stderr"
    local cmds="$dir/cmds.txt"

    cat > "$cmds" <<'CMDS'
root
uname -a
/usr/local/bin/HB-P7-realapp-dylibs-probe --guest
echo "CRASH_CORPSES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | wc -l | tr -d ' ')"
echo "P7_REALAPP_DYLIBS_GATE_DONE"
CMDS

    acquire_bootslot
    if [ "$arch_tag" = "amd64" ] && [ ! -e "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    if [ "$arch_tag" = "arm64" ]; then
        run_qemu_serial_gate "$serial" "$qerr" "$cmds" "$ARM64_TIMEOUT" "P7_REALAPP_DYLIBS_GATE_DONE" \
            /opt/homebrew/bin/qemu-system-aarch64 -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 2 \
            -bios "$FW_ARM64" \
            -drive "if=none,id=esp,format=raw,file=$esp" \
            -device virtio-blk-device,drive=esp \
            -device virtio-rng-device \
            -display none -monitor none -no-reboot -no-shutdown \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$hfs" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -snapshot -serial stdio || true
    else
        run_qemu_serial_gate "$serial" "$qerr" "$cmds" "$AMD64_TIMEOUT" "P7_REALAPP_DYLIBS_GATE_DONE" \
            /opt/homebrew/bin/qemu-system-x86_64 -M q35 -cpu Penryn -m 2G -smp 2 -accel tcg \
            -device virtio-rng-pci \
            -drive "file=$esp,format=raw,file.locking=off" \
            -drive "file=$hfs,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio || true
    fi

    if [ "$arch_tag" = "amd64" ] && [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    release_bootslot

    local clean_log="$dir/serial-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "").replace("\x00", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    echo "=== Guest Output ($arch_tag) ==="
    grep -aE "^(=== |  PASS  |  FAIL  |PROBE_SUMMARY|CRASH_CORPSES=|dyld:|Library not loaded:|  Reason:|Assertion failed)" "$clean_log" | sed "s/^/  [$arch_tag] /" || true

    echo "=== Results ($arch_tag) ==="
    if grep -aqE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$clean_log" 2>/dev/null; then
        echo "  FAIL  [$arch_tag] Kernel panic detected"
        fails=$((fails + 1))
    else
        echo "  PASS  [$arch_tag] Zero kernel panics"
    fi

    if grep -aq "^CRASH_CORPSES=0$" "$clean_log"; then
        echo "  PASS  [$arch_tag] Zero ReportCrash corpses"
    else
        echo "  FAIL  [$arch_tag] ReportCrash corpses non-zero or missing"
        fails=$((fails + 1))
    fi

    if grep -aq "^PROBE_SUMMARY .*FAILS=0$" "$clean_log"; then
        echo "  PASS  [$arch_tag] Guest probe (FAILS=0)"
    else
        echo "  FAIL  [$arch_tag] Guest probe failed"
        fails=$((fails + 1))
    fi

    verify_symbol_audit "$arch_tag" || fails=$((fails + 1))

    # Clean up heavy clone & disk images
    rm -rf "$clone" "${img_base}.img" "${img_base}.esp.img" "${img_base}.hfs.img"
    return "$fails"
}

TOTAL_FAILS=0
run_host_probe || TOTAL_FAILS=$((TOTAL_FAILS + 1))
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch arm64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch amd64 || TOTAL_FAILS=$((TOTAL_FAILS + $?))
fi

echo "=========================================="
if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "GATE RESULT: PASS (TOTAL_FAILS=0)"
    exit 0
else
    echo "GATE RESULT: FAIL (TOTAL_FAILS=$TOTAL_FAILS)"
    exit 1
fi

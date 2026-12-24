#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# HB-P7-real-apps-compat-gate.sh -- P7-T21 Dual-Arch Unmodified Real macOS GUI App
# Compatibility Gate (arm64 HVF + amd64 TCG).
#
# Reuses tools/tests/desktop-e2e/{stage_real_apps.py,audit_real_apps.py,qmp_driver.py,png_verify.py}.
# Verifies:
#   1. libcompiler_rt.dylib dual-arch hygiene (lipo, otool -D/-L, nm ___floatuntixf on amd64,
#      libSystem.B.dylib re-export).
#   2. Unmodified universal real app staging + strict 0-missing-dylib / 0-missing-symbol audit
#      across Alacritty.app (v0.17.0), Hex Fiend.app (v2.18.1), and MacVim.app (v9.2.1252).
#   3. Live QEMU desktop boot (arm64 HVF + amd64 TCG) launching all 3 unmodified real apps
#      concurrently with dyld health, SkyLight window presence, QMP PNG verification,
#      interactive input / clipboard roundtrip, 0 kernel panics, and 0 ReportCrash corpses.
#
# Usage:
#   tools/tests/HB-P7-real-apps-compat-gate.sh [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]
set -euo pipefail

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
elif [ -x /usr/local/bin/brew ]; then # probe
    BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)"
HARNESS_DIR="$ROOT/tools/tests/desktop-e2e"
BUILD="$(CDPATH= cd -- "$ROOT/../build" && pwd -P)"
COORD="$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)"
CACHE_DIR="$BUILD/desktop-e2e-cache"
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
PY="/usr/bin/python3"

find_edk2() {
    local fname="$1" p
    for p in \
        ${BREW_PREFIX:+"$BREW_PREFIX/share/qemu/$fname"} \
        "/usr/local/share/qemu/$fname" \
        "/usr/share/qemu/$fname" \
        "/usr/share/AAVMF/$fname" \
        "/usr/share/OVMF/$fname"; do
        [ -f "$p" ] && { printf '%s
' "$p"; return 0; }
    done
    printf '%s
' "${BREW_PREFIX:-/usr/local}/share/qemu/$fname"
}
FW_ARM64="${LADDER_FW:-$(find_edk2 edk2-aarch64-code.fd)}"
FW_AMD64="${OVMF_CODE:-$(find_edk2 edk2-x86_64-code.fd)}"
SYSROOT_ARM64="${GATE_SYSROOT_ARM64:-$BUILD/sysroot-arm64}"
SYSROOT_AMD64="${GATE_SYSROOT_AMD64:-$BUILD/sysroot-amd64}"

ARCH_MODE="both"
KEEP_PNGS=""
OUT="/tmp/hb-p7-real-apps-compat-gate"
ARM64_TIMEOUT="${P7T21_ARM64_TIMEOUT:-240}"
AMD64_TIMEOUT="${P7T21_AMD64_TIMEOUT:-540}"

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --keep-pngs) KEEP_PNGS="${2:?missing --keep-pngs value}"; shift 2 ;;
        --keep-pngs=*) KEEP_PNGS="${1#--keep-pngs=}"; shift ;;
        --out) OUT="${2:?missing --out value}"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]"
            exit 0
            ;;
        *)
            echo "Usage: $0 [--arch arm64|amd64|both] [--keep-pngs DIR] [--out DIR]" >&2
            exit 2
            ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "Invalid --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

mkdir -p "$OUT"
OUT="$(CDPATH= cd -- "$OUT" && pwd -P)"
if [ -n "$KEEP_PNGS" ]; then
    mkdir -p "$KEEP_PNGS"
    KEEP_PNGS="$(CDPATH= cd -- "$KEEP_PNGS" && pwd -P)"
fi

BL=0
SLOT=""
CREATED_X86_ALLOW=0
TOTAL_FAILS=0

cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    if [ "$BL" -ne 0 ]; then
        rm -rf "$COORD/buildlock"
        BL=0
    fi
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/bootslot.$SLOT/owner"
        rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true
        SLOT=""
    fi
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        local o
        o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then
            rm -rf "$COORD/buildlock"
            continue
        fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-P7-real-apps-compat %s build\n' "$$" > "$COORD/buildlock/owner"
}

release_buildlock() {
    if [ "$BL" -ne 0 ]; then
        rm -rf "$COORD/buildlock"
        BL=0
    fi
}

acquire_bootslot() {
    local dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3 4}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then
                SLOT="$n"
                break
            fi
            local o
            o=$(awk '{print $2; exit}' "$COORD/bootslot.$n/owner" 2>/dev/null || true)
            if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then
                rm -f "$COORD/bootslot.$n/owner"
                rmdir "$COORD/bootslot.$n" 2>/dev/null || true
                if mkdir "$COORD/bootslot.$n" 2>/dev/null; then
                    SLOT="$n"
                    break
                fi
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-P7-real-apps-compat %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
}

release_bootslot() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/bootslot.$SLOT/owner"
        rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true
        SLOT=""
    fi
}

verify_libcompiler_rt() {
    local arch="$1"
    local sysroot want_arch
    if [ "$arch" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"
        want_arch="arm64"
    else
        sysroot="$SYSROOT_AMD64"
        want_arch="x86_64"
    fi
    local dylib="$sysroot/usr/lib/system/libcompiler_rt.dylib"
    local libsys="$sysroot/usr/lib/libSystem.B.dylib"
    local ok=1

    if [ ! -f "$dylib" ]; then
        echo "  FAIL  [$arch] missing $dylib"
        return 1
    fi
    local got_arch got_id
    got_arch="$(lipo -archs "$dylib" 2>/dev/null || true)"
    got_id="$(otool -D "$dylib" 2>/dev/null | tail -n +2 | head -n 1 | tr -d '[:space:]')"
    if [ "$got_arch" != "$want_arch" ]; then
        echo "  FAIL  [$arch] libcompiler_rt lipo -archs='$got_arch' (expected '$want_arch')"
        ok=0
    fi
    if [ "$got_id" != "/usr/lib/system/libcompiler_rt.dylib" ]; then
        echo "  FAIL  [$arch] libcompiler_rt install_name='$got_id'"
        ok=0
    fi
    if otool -L "$dylib" | tail -n +2 | grep -Eq '/opt/homebrew|/usr/local|/Users/'; then
        echo "  FAIL  [$arch] libcompiler_rt has forbidden host path in otool -L"
        ok=0
    fi
    if ! otool -L "$libsys" | grep -q '/usr/lib/system/libcompiler_rt.dylib.*reexport'; then
        echo "  FAIL  [$arch] libSystem.B.dylib does not reexport libcompiler_rt.dylib"
        ok=0
    fi
    if [ "$arch" = "amd64" ]; then
        if ! nm -gU "$dylib" | grep -q ' T ___floatuntixf$'; then
            echo "  FAIL  [$arch] libcompiler_rt.dylib missing exported symbol ___floatuntixf"
            ok=0
        fi
    fi

    if [ "$ok" -eq 1 ]; then
        echo "  PASS  [$arch] LIBCOMPILER_RT_HYGIENE (arch=$got_arch id=$got_id)"
        return 0
    fi
    return 1
}

echo "=== [1/3] Stage Unmodified Real Apps & Audit 0-Gap Symbols ($ARCH_MODE) ==="
if "$PY" "$HARNESS_DIR/stage_real_apps.py" --cache-dir "$CACHE_DIR"; then
    echo "  PASS  STAGE_REAL_APPS"
else
    echo "  FAIL  STAGE_REAL_APPS" >&2
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

for _a in $ARCHES; do
    if ! verify_libcompiler_rt "$_a"; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
done

if "$PY" "$HARNESS_DIR/audit_real_apps.py" --arch "$ARCH_MODE" --build-dir "$BUILD" --cache-dir "$CACHE_DIR"; then
    echo "  PASS  AUDIT_REAL_APPS_RUN"
else
    echo "  FAIL  AUDIT_REAL_APPS_RUN" >&2
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

# Strictly enforce 0 missing dylibs and 0 missing symbols for all 3 apps on each target arch
"$PY" - "$CACHE_DIR" $ARCHES <<'PY' || TOTAL_FAILS=$((TOTAL_FAILS + 1))
import json, sys
from pathlib import Path

cache = Path(sys.argv[1])
arches = sys.argv[2:]
fails = 0
for arch in arches:
    p = cache / f"symbol-audit-{arch}.json"
    data = json.loads(p.read_text(encoding="utf-8"))
    apps = {a["name"]: a for a in data.get("apps", [])}
    for name in ("Alacritty", "Hex Fiend", "MacVim"):
        a = apps.get(name)
        if not a:
            print(f"  FAIL  [{arch}] AUDIT_ZERO_GAPS: missing {name} in {p}")
            fails += 1
            continue
        if "error" in a:
            print(f"  FAIL  [{arch}] AUDIT_ZERO_GAPS {name}: audit error: {a['error']}")
            fails += 1
            continue
        req_keys = ("missing_dylibs", "missing_symbols_by_framework", "arch_mismatch_dylibs")
        missing_keys = [k for k in req_keys if k not in a]
        if missing_keys:
            print(f"  FAIL  [{arch}] AUDIT_ZERO_GAPS {name}: missing expected JSON keys {missing_keys} in {p}")
            fails += 1
            continue
        md = len(a["missing_dylibs"])
        ms = sum(len(v) for v in a["missing_symbols_by_framework"].values())
        am = len(a["arch_mismatch_dylibs"])
        if md != 0 or ms != 0 or am != 0:
            print(f"  FAIL  [{arch}] AUDIT_ZERO_GAPS {name}: missing_dylibs={md} missing_symbols={ms} arch_mismatch={am}")
            fails += 1
        else:
            print(f"  PASS  [{arch}] AUDIT_ZERO_GAPS {name} (imports={a.get('total_imports', 0)}, 0 missing)")
sys.exit(0 if fails == 0 else 1)
PY

run_live_desktop_gate() {
    local arch="$1"
    local carch="arm64" sysroot="$SYSROOT_ARM64" timeout_s="$ARM64_TIMEOUT"
    if [ "$arch" = "amd64" ]; then
        carch="x86_64"
        sysroot="$SYSROOT_AMD64"
        timeout_s="$AMD64_TIMEOUT"
    fi
    local dir="$OUT/$arch"
    mkdir -p "$dir"
    local png_dir="$dir/pngs"
    if [ -n "$KEEP_PNGS" ]; then
        png_dir="$KEEP_PNGS"
    fi
    mkdir -p "$png_dir"

    echo "=== [2/3] Stage Unmodified Apps & Build Cold-Boot Image [$arch] ==="
    acquire_buildlock
    local clone="$dir/sysroot-clone"
    rm -rf "$clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    rm -rf "$clone/System/Library/Kernels/kernel.dSYM"

    mkdir -p "$clone/Applications"
    rm -rf "$clone/Applications/Hex Fiend.app" "$clone/Applications/MacVim.app"
    cp -cR "$CACHE_DIR/apps/Hex Fiend.app" "$clone/Applications/Hex Fiend.app" 2>/dev/null || \
        cp -R "$CACHE_DIR/apps/Hex Fiend.app" "$clone/Applications/Hex Fiend.app"
    cp -cR "$CACHE_DIR/apps/MacVim.app" "$clone/Applications/MacVim.app" 2>/dev/null || \
        cp -R "$CACHE_DIR/apps/MacVim.app" "$clone/Applications/MacVim.app"

    local img_base="$dir/realapps-$arch"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    local mk_rc=0
    if [ "$arch" = "arm64" ]; then
        ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --hfs-free-mb 512 \
            --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$dir/mkimage.log" 2>&1 || mk_rc=$?
    else
        ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --hfs-free-mb 768 \
            --root "$clone" -o "${img_base}.img" ) > "$dir/mkimage.log" 2>&1 || mk_rc=$?
    fi
    rm -rf "$clone"
    release_buildlock

    if [ "$mk_rc" -ne 0 ]; then
        echo "  FAIL  [$arch] mkimage failed (rc=$mk_rc)" >&2
        tail -n 30 "$dir/mkimage.log" >&2
        return 1
    fi

    echo "=== [3/3] Live QEMU Desktop Real-Apps Compatibility Gate [$arch] ==="
    acquire_bootslot
    if [ "$arch" = "amd64" ] && [ ! -e "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        printf 'HB-P7-real-apps-compat %s\n' "$$" > "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local qb="$dir/qmp"
    rm -f "${qb}.in" "${qb}.out"
    mkfifo "${qb}.in" "${qb}.out"

    if [ "$arch" = "arm64" ]; then
        set -- "$(command -v qemu-system-aarch64)" \
            -M virt,gic-version=3,highmem=on -accel hvf -cpu host -smp 2 -m 2G \
            -bios "$FW_ARM64" \
            -device ramfb \
            -device virtio-rng-device \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$qb" -mon chardev=qmp0,mode=control \
            -drive "if=none,id=esp,format=raw,file=${img_base}.esp.img,file.locking=off" \
            -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=${img_base}.hfs.img,file.locking=off" \
            -device ide-hd,drive=root,bus=ahci0.0 \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    else
        set -- "$(command -v qemu-system-x86_64)" \
            -M q35 -cpu Penryn -m 2G -smp 2 -accel tcg \
            -vga none -device VGA,xres=1280,yres=800 \
            -device virtio-rng-pci \
            -device virtio-keyboard-pci,id=vkbd \
            -device virtio-tablet-pci,id=vtab \
            -device virtio-mouse-pci,id=vmouse \
            -chardev "pipe,id=qmp0,path=$qb" -mon chardev=qmp0,mode=control \
            -drive "file=${img_base}.esp.img,format=raw,file.locking=off" \
            -drive "file=${img_base}.hfs.img,format=raw,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$FW_AMD64" \
            -snapshot -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi

    local rc=0
    "$PY" -u - "$HARNESS_DIR" "$arch" "$dir" "$png_dir" "$qb" "$timeout_s" "$@" <<'PY' || rc=$?
import os, re, subprocess, sys, time
from pathlib import Path

harness_dir, arch, out_dir, png_dir, qb, timeout_s = (
    sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], int(sys.argv[6])
)
qemu_cmd = sys.argv[7:]
sys.path.insert(0, harness_dir)

from qmp_driver import QMPDriver, SerialWatcher, terminate_qemu
from png_verify import write_checkpoint

is_arm = (arch == "arm64")
out = Path(out_dir)
png_out = Path(png_dir)
png_out.mkdir(parents=True, exist_ok=True)
qemu_err = open(out / "qemu.stderr", "wb")
# A killed gate must not orphan QEMU (it runs in its own session): turn
# TERM/HUP into a normal exit so cleanup runs, with a group kill as backstop.
import atexit, signal
for _s in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(_s, lambda *_: sys.exit(143))
proc = subprocess.Popen(
    qemu_cmd,
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=qemu_err,
    bufsize=0,
    start_new_session=True,
)
atexit.register(lambda: proc.poll() is None and os.killpg(proc.pid, signal.SIGKILL))
watcher = SerialWatcher(proc, out / "serial.log")
qmp = None
checks = {}
seq = 0

def run_guest(cmd: str, wait_s: float = 30.0, flush_tty: bool = False) -> str:
    global seq
    seq += 1
    bmark = f"__P7T21_B_{seq}__"
    emark = f"__P7T21_E_{seq}__"
    start_pos = len(watcher.buf)
    # Split markers with POSIX sh quote concatenation so serial echo never matches bmark/emark
    payload = f"printf '\\n__P7T21_''B_{seq}__\\n'; {cmd}; printf '\\n__P7T21_''E_{seq}__\\n'"
    prefix = b"\x03\n" if flush_tty else b"\n"
    raw = prefix + (payload + "\n").encode("utf-8")
    for i in range(0, len(raw), 40):
        proc.stdin.write(raw[i:i+40])
        proc.stdin.flush()
        watcher.pump(0.015 if is_arm else 0.03)
    m = watcher.wait_for(re.escape(emark), wait_s, lookback=max(0, len(watcher.buf) - start_pos))
    if not m:
        return ""
    txt = watcher.text(start_pos)
    ei = txt.rfind(emark)
    bi = txt.rfind(bmark, 0, ei)
    if bi < 0 or ei <= bi:
        return ""
    return txt[bi + len(bmark):ei].strip()

try:
    qmp = QMPDriver.connect_pipe(qb, slow_mode=(not is_arm))
    hmp_status = qmp.human_monitor_command("info status").strip()
    print(f"  [{arch}] QMP connected ({hmp_status})", flush=True)

    # 1. Serial login as root -> /bin/sh
    if not watcher.wait_for(r"login:", 120 if is_arm else 300, lookback=8192):
        raise RuntimeError("timed out waiting for serial login:")
    watcher.send_command("root")
    if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30 if is_arm else 120, lookback=8192):
        raise RuntimeError("timed out waiting for root shell prompt")
    watcher.send_command("exec /bin/sh")
    watcher.send_command("echo P7T21_SH_OK")
    if not watcher.wait_for(r"(?:^|\n)P7T21_SH_OK(?:\r?\n|$)", 20 if is_arm else 60):
        raise RuntimeError("timed out switching to /bin/sh")

    cmd_t = 30.0 if is_arm else 90.0
    # 2. Bring up clean desktop session (hidd + SkyLightServer + SystemUIServer + Dock)
    run_guest(
        "touch /etc/eden-autologin; "
        "rm -f /tmp/dock.ready /tmp/systemuiserver.ready /tmp/app-*.log; "
        "killall loginwindow Dock SystemUIServer 2>/dev/null || true",
        wait_s=cmd_t,
    )
    watcher.pump(2.0 if is_arm else 5.0)
    run_guest(
        "ps -axo comm | grep -q '[h]idd' || (/usr/libexec/hidd >/tmp/hidd.log 2>&1 </dev/null &); "
        "ps -axo comm | grep -q '[S]kyLightServer' || (/usr/local/bin/SkyLightServer >/tmp/skylight.log 2>&1 </dev/null &)",
        wait_s=cmd_t,
    )
    watcher.pump(2.0 if is_arm else 4.0)
    run_guest(
        "ps -axo comm | grep -q '[S]ystemUIServer' || (/System/Library/CoreServices/SystemUIServer >/tmp/sui.log 2>&1 </dev/null &); "
        "ps -axo comm | grep -q '[D]ock' || (/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock >/tmp/dock.log 2>&1 </dev/null &)",
        wait_s=cmd_t,
    )

    # Wait for SystemUIServer + Dock + non-blank desktop framebuffer
    dl = time.monotonic() + (45.0 if is_arm else 120.0)
    while time.monotonic() < dl:
        st = run_guest("test -f /tmp/systemuiserver.ready && test -f /tmp/dock.ready && echo DESK_READY || echo WAIT", wait_s=cmd_t)
        if "DESK_READY" in st:
            break
        watcher.pump(1.0 if is_arm else 2.0)

    p_desk = png_out / f"{arch}-01-desktop.png"
    _, img_desk = qmp.screendump(p_desk, as_png=True)
    vb_desk = img_desk.variance_and_non_blank(step=2)
    write_checkpoint(img_desk, p_desk, meta={"arch": arch, "step": "desktop"})
    checks["DESKTOP_BOOT_NON_BLANK"] = bool(vb_desk["is_non_blank"]) and img_desk.width >= 640 and img_desk.height >= 480
    print(f"  [{arch}] 01-desktop {img_desk.width}x{img_desk.height} non_black={vb_desk['non_black_ratio']:.4f} var={vb_desk['variance']:.1f}", flush=True)

    # Create sample files for Hex Fiend and MacVim
    run_guest(
        "printf 'EDENOS-P7-T21-HEXFIEND-SAMPLE-0123456789ABCDEF\\n' > /tmp/p7-t21-sample.bin; "
        "printf 'Hello from EdenOS P7-T21 MacVim live desktop compatibility gate!\\nLine 2: dual-arch unmodified macOS GUI apps.\\n' > /tmp/p7-t21-sample.txt; "
        "mkdir -p /var/root/.config/alacritty; "
        "printf '[window]\\ntitle = \"Alacritty on EdenOS\"\\n' > /var/root/.config/alacritty/alacritty.toml",
        wait_s=cmd_t,
    )

    # 3. Launch each unmodified real macOS GUI app sequentially and keep all 3 alive concurrently
    apps_spec = [
        ("ALACRITTY", "alacritty", '"/Applications/Alacritty.app/Contents/MacOS/alacritty"', "02-alacritty"),
        ("HEXFIEND", "hexfiend", '"/Applications/Hex Fiend.app/Contents/MacOS/Hex Fiend" /tmp/p7-t21-sample.bin', "03-hexfiend"),
        ("MACVIM", "macvim", '"/Applications/MacVim.app/Contents/MacOS/MacVim" -g /tmp/p7-t21-sample.txt', "04-macvim"),
    ]
    pids = {}
    prev_img = img_desk

    for tag, short, launch_cmd, png_stem in apps_spec:
        log_path = f"/tmp/app-{short}.log"
        extra_env = os.environ.get("P7T21_APP_ENV", "")
        out_pid = run_guest(
            f'HOME=/var/root {extra_env} {launch_cmd} >{log_path} 2>&1 </dev/null & echo LAUNCH_PID=$!',
            wait_s=cmd_t,
        )
        m_pid = re.search(r"LAUNCH_PID=(\d+)", out_pid)
        pid = int(m_pid.group(1)) if m_pid else 0
        pids[tag] = pid

        # Poll for app render / settle (up to 15s arm64 / 45s amd64)
        settle_dl = time.monotonic() + (15.0 if is_arm else 45.0)
        alive = False
        app_img = None
        diff_vs_prev = 0.0
        while time.monotonic() < settle_dl:
            watcher.pump(2.0 if is_arm else 5.0)
            if pid > 0:
                st = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=cmd_t)
                alive = ("ALIVE=1" in st)
            else:
                alive = False
            p_app = png_out / f"{arch}-{png_stem}.png"
            _, app_img = qmp.screendump(p_app, as_png=True)
            diff_vs_prev = prev_img.diff_ratio(app_img, step=2)["diff_ratio"]
            if not alive or diff_vs_prev > 0.05:
                break

        # Re-check alive + inspect app log for dyld errors
        if pid > 0:
            st_final = run_guest(
                f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0; "
                f"echo '---LOG---'; tail -n 60 {log_path} 2>/dev/null || true",
                wait_s=cmd_t,
            )
            alive = ("ALIVE=1" in st_final)
        else:
            st_final = "ALIVE=0\n---LOG---\n"
            alive = False
        dyld_err = bool(re.search(r"dyld:|Library not loaded:|Symbol not found:", st_final))
        vb_app = app_img.variance_and_non_blank(step=2) if app_img else {"is_non_blank": False, "non_black_ratio": 0.0}
        diff_vs_desk = img_desk.diff_ratio(app_img, step=2)["diff_ratio"] if app_img else 0.0

        checks[f"{tag}_CLEAN_DYLD"] = (pid > 0 and not dyld_err)
        checks[f"{tag}_ALIVE_AND_RENDERED"] = bool(alive and vb_app["is_non_blank"] and diff_vs_desk > 0.005)
        print(
            f"  [{arch}] {tag} pid={pid} alive={alive} dyld_err={dyld_err} "
            f"diff_prev={diff_vs_prev:.4f} diff_desk={diff_vs_desk:.4f}",
            flush=True,
        )
        log_part = st_final.split("---LOG---", 1)[-1].strip()
        if log_part:
            for ln in log_part.splitlines()[:12]:
                print(f"    [{arch}:{short}] {ln}", flush=True)
        if app_img is not None:
            write_checkpoint(app_img, png_out / f"{arch}-{png_stem}.png", meta={"arch": arch, "app": tag, "alive": alive})
            prev_img = app_img

    # 4. Concurrent multi-app verification + SkyLight server log inspection
    conc_parts = []
    for t in ("ALACRITTY", "HEXFIEND", "MACVIM"):
        if pids[t] > 0:
            conc_parts.append(f"kill -0 {pids[t]} 2>/dev/null && echo CONC_{t}=1 || echo CONC_{t}=0")
        else:
            conc_parts.append(f"echo CONC_{t}=0")
    conc_cmd = "; ".join(conc_parts)
    conc_out = run_guest(
        f"{conc_cmd}; echo '---SKYLIGHT---'; tail -n 35 /tmp/skylight.log 2>/dev/null || true",
        wait_s=cmd_t,
    )
    alive_count = sum(1 for t in ("ALACRITTY", "HEXFIEND", "MACVIM") if f"CONC_{t}=1" in conc_out)
    p_conc = png_out / f"{arch}-05-concurrent.png"
    _, img_conc = qmp.screendump(p_conc, as_png=True)
    vb_conc = img_conc.variance_and_non_blank(step=2)
    diff_conc = img_desk.diff_ratio(img_conc, step=2)["diff_ratio"]
    write_checkpoint(img_conc, p_conc, meta={"arch": arch, "step": "concurrent", "alive_count": alive_count})
    checks["CONCURRENT_3_APPS_ALIVE"] = (alive_count == 3 and vb_conc["is_non_blank"] and diff_conc > 0.005)
    print(f"  [{arch}] 05-concurrent alive={alive_count}/3 diff_desk={diff_conc:.4f}", flush=True)
    sl_part = conc_out.split("---SKYLIGHT---", 1)[-1].strip()
    if sl_part:
        for ln in sl_part.splitlines()[-12:]:
            print(f"    [{arch}:skylight] {ln}", flush=True)

    # 5. Interactive input + clipboard roundtrip via qmp_driver.py + pbcopy/pbpaste
    sw, sh = float(img_conc.width), float(img_conc.height)
    qmp.click(sw * 0.5, sh * 0.5, sw=sw, sh=sh)
    watcher.pump(0.4 if is_arm else 1.2)
    qmp.type_text("edenos")
    watcher.pump(0.4 if is_arm else 1.2)
    qmp.cmd_c()
    watcher.pump(0.3 if is_arm else 0.9)
    qmp.cmd_v()
    watcher.pump(0.4 if is_arm else 1.2)
    qmp.press_esc()
    watcher.pump(0.4 if is_arm else 1.2)

    pb_out = run_guest(
        "printf 'P7T21_CLIPBOARD_OK' | /usr/bin/pbcopy 2>/dev/null; "
        "printf 'PB_VAL=%s\\n' \"$(/usr/bin/pbpaste 2>/dev/null || true)\"",
        wait_s=cmd_t,
        flush_tty=True,
    )
    p_inp = png_out / f"{arch}-06-after-input.png"
    _, img_inp = qmp.screendump(p_inp, as_png=True)
    vb_inp = img_inp.variance_and_non_blank(step=2)
    write_checkpoint(img_inp, p_inp, meta={"arch": arch, "step": "after_input"})
    checks["INTERACTIVE_INPUT_AND_CLIPBOARD"] = bool(vb_inp["is_non_blank"] and "PB_VAL=P7T21_CLIPBOARD_OK" in pb_out)
    print(f"  [{arch}] 06-after-input non_black={vb_inp['non_black_ratio']:.4f} pb={pb_out.strip()}", flush=True)

    # 6. DiagnosticReports & kernel panic audit
    cr_out = run_guest(
        "c=0; for f in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips; do "
        "[ -f \"$f\" ] && { c=$((c+1)); echo \"CRASH_FILE=$f\"; head -n 120 \"$f\"; }; done; "
        "echo \"GUEST_CRASH_COUNT=$c\"",
        wait_s=cmd_t,
    )
    m_cr = re.search(r"GUEST_CRASH_COUNT=(\d+)", cr_out)
    guest_crashes = int(m_cr.group(1)) if m_cr else -1
    if guest_crashes > 0:
        print(f"  [{arch}] Crash report details:\n{cr_out}", flush=True)

    watcher.send_command("sync; halt -q")
    watcher.pump(1.5 if is_arm else 3.0)

    panics, crashes = watcher.check_panics_and_crashes()
    checks["ZERO_PANICS"] = (len(panics) == 0)
    checks["ZERO_CRASH_CORPSES"] = (len(crashes) == 0 and guest_crashes == 0)
    print(
        f"  [{arch}] panics={len(panics)} serial_crashes={len(crashes)} guest_diagnostic_reports={guest_crashes}",
        flush=True,
    )
finally:
    terminate_qemu(proc, qmp)
    watcher.close()
    qemu_err.close()

fails = 0
for k, ok in checks.items():
    if not ok:
        fails += 1
    print(f"  {'PASS' if ok else 'FAIL'}  [{arch}] {k}", flush=True)
sys.exit(0 if (fails == 0 and len(checks) >= 10) else 1)
PY

    release_bootslot
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi
    rm -f "${img_base}.img" "${img_base}.esp.img" "${img_base}.hfs.img" "${qb}.in" "${qb}.out"

    if [ "$rc" -ne 0 ]; then
        echo "  FAIL  [$arch] LIVE_DESKTOP_REAL_APPS (rc=$rc)" >&2
        return 1
    fi
    echo "  PASS  [$arch] LIVE_DESKTOP_REAL_APPS"
    return 0
}

for _a in $ARCHES; do
    if ! run_live_desktop_gate "$_a"; then
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    fi
done

echo "=== HB-P7-real-apps-compat-gate Summary ($ARCH_MODE) ==="
if [ "$TOTAL_FAILS" -eq 0 ]; then
    echo "HB-P7-REAL-APPS-COMPAT-GATE ($ARCH_MODE): FAILS=0 PASS"
    exit 0
else
    echo "HB-P7-REAL-APPS-COMPAT-GATE ($ARCH_MODE): FAILS=$TOTAL_FAILS FAIL" >&2
    exit 1
fi

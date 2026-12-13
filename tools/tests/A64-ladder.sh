#!/bin/sh
if [ -z "${GATE_SNAPSHOT:-}" ]; then
    GATE_SNAPSHOT=$(mktemp "${TMPDIR:-/tmp}/gate-snap.XXXXXX") && cp "$0" "$GATE_SNAPSHOT" && export GATE_SNAPSHOT GATE_SELF="$0" \
        && exec sh "$GATE_SNAPSHOT" "$@"
fi
GATE_SELF=${GATE_SELF:-$0}; rm -f "$GATE_SNAPSHOT"; unset GATE_SNAPSHOT
# A64-ladder: the arm64 end-to-end gate ladder (lane A4b).
#
# Builds the arm64 image from whatever exists in ../build/sysroot-arm64
# (tools/mkimage.sh --arch arm64 --format real; loader-only ESP when no
# kernel artifact exists yet), boots it ONCE under HVF, and reports each
# rung PASS / FAIL / NOT-YET in order:
#
#   R1 loader OK64 marker        RAVYNOS-LOADER-OK64 on PL011
#   R2 loader.log on ESP         \ravyn\loader.log extracted from the ESP
#   R3 kernel handoff            RAVYNOS-KERNEL-LOAD64 (loader -> kernel jump)
#   R4 XNU first kprintf on PL011  Darwin Kernel Version / kernel_bootstrap:
#   R5 interrupts/timer alive    pe_arm_map_interrupt_controller: found interrupt-controller
#   R6 kexts loaded              corecrypto loaded / Starting pthread kext
#   R7 root mounted              BSD root: ... + hfs: mounted ...
#   R8 launchd started           launchd[1] has started up
#   R9 login:                    ^login:
#   R11 login + shell (A3e)      interactive only (below): root login at
#                                getty, shell executes a computed sentinel
#   R12 command set (A3e)        interactive only: uname/id/ls/echo/hosts/
#                                procs/mount/sysctl/date/pipe+redir, exit,
#                                re-login (per-command terminator sentinels)
#
# A rung whose artifacts are absent is NOT-YET (kernel: sysroot-arm64
# System/Library/Kernels/kernel; kexts: Extensions/*.kext; launchd:
# sbin/launchd; login: usr/libexec/getty + usr/bin/login).  A rung whose
# artifacts are present but whose marker never appeared is FAIL.  Exit 0
# iff no present-artifact rung FAILs.  The boot poll fast-fails on panic /
# kext-load / root-wait signatures, QEMU exit, or serial silence, so while
# rungs are missing the ladder finishes in seconds (loader-only boot).
#
# Builds run under coord/buildlock, the boot under a coord bootslot
# (both bounded).  Guest: qemu-system-aarch64 -M virt,gic-version=3,
# highmem=on -accel hvf -cpu host -m 2G, edk2-aarch64-code.fd.
#
# Usage: tools/tests/A64-ladder.sh [--out-prefix DIR]
# Env: LADDER_TIMEOUT_S (boot deadline, default 120),
#      LADDER_SILENCE_S (serial-silence hang limit, default 15),
#      LADDER_FW (firmware path override),
#      LADDER_SMP (guest vCPU count, default 1, lane A2g; >1 adds the
#        conditional R10 SMP-online rung, R1-R9 unchanged),
#      LADDER_BOOT_ARGS (extra ESP \boot-args tokens, lane A1f; empty = none,
#        loader defaults "-v debug=0x8" always apply),
#      LADDER_INTERACTIVE (lane A3e; default 0 = today's file: serial,
#        R1-R10 only).  1 = socket chardev (QEMU logfile still writes
#        $SERIAL) driven by tools/tests/A64-interactive.py, boot-args
#        auto-append serial=3 (SERIALMODE_OUTPUT|INPUT, the token the
#        x86_64 loader supplies by default; without it XNU starts no
#        serial-input poll thread and typed input never reaches getty),
#        R11/R12 reported.  LADDER_INTERACTIVE_TIMEOUT_S bounds the
#        driver session (default 240); pair with a large
#        LADDER_TIMEOUT_S.
set -u

ROOT=$(CDPATH= cd -- "$(dirname -- "$GATE_SELF")/../.." && pwd)
cd "$ROOT"
COORD="$ROOT/../coord"
SYSROOT_ARM64="$ROOT/../build/sysroot-arm64"
P=out/arm64-ladder
[ "${1:-}" = --out-prefix ] && P=$2
mkdir -p "$P"
TIMEOUT_S=${LADDER_TIMEOUT_S:-120}
SILENCE_S=${LADDER_SILENCE_S:-15}
SMP=${LADDER_SMP:-1}
case "$SMP" in ''|*[!0-9]*) SMP=1 ;; esac
[ "$SMP" -ge 1 ] || SMP=1
INTERACTIVE=${LADDER_INTERACTIVE:-0}
case "$INTERACTIVE" in 1) ;; *) INTERACTIVE=0 ;; esac
ITIMEOUT_S=${LADDER_INTERACTIVE_TIMEOUT_S:-240}
case "$ITIMEOUT_S" in ''|*[!0-9]*) ITIMEOUT_S=240 ;; esac
[ "$ITIMEOUT_S" -ge 30 ] || ITIMEOUT_S=240
FW=${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}
SERIAL="$P/serial.log"
QEMU_LOG="$P/qemu.log"
LOADER_LOG="$P/loader.log"
LOADER_EFI="$ROOT/tools/bootloader/BOOTAA64.EFI"

note() { printf '%s\n' "$*"; }
# shellcheck disable=SC2034  # counters/evidence read after the boot
FAILS=0
HIGHEST=none
HIGHEST_N=0

BL=0; SLOT=
INTERACTIVE_PID=; SER_SOCK=
release_locks() {
    [ -n "$INTERACTIVE_PID" ] && { kill "$INTERACTIVE_PID" 2>/dev/null || true; INTERACTIVE_PID=; }
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=; }
}
trap release_locks EXIT INT TERM

acquire_buildlock() {
    _deadline=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { note "A64-LADDER FAIL: buildlock busy >600s"; exit 1; }
        sleep 2
    done
    BL=1
    printf 'A4b %s A64-ladder build\n' "$$" > "$COORD/buildlock/owner"
}
acquire_bootslot() {
    _deadline=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_deadline" ] || { note "A64-LADDER FAIL: no bootslot in 600s"; exit 1; }
        sleep 2
    done
    printf 'A4b %s A64-ladder boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    note "A64-ladder: took bootslot.$SLOT"
}

command -v qemu-system-aarch64 >/dev/null 2>&1 || { note "A64-LADDER FAIL: qemu-system-aarch64 missing"; exit 1; }
command -v mcopy >/dev/null 2>&1 || { note "A64-LADDER FAIL: mcopy (mtools) missing, needed to read loader.log off the ESP"; exit 1; }
[ -f "$FW" ] || { note "A64-LADDER FAIL: firmware missing: $FW (set LADDER_FW)"; exit 1; }

# Same staleness rule as tools/mkimage.sh ensure_arm64_loader and
# tools/xnu-boot.sh: canonical BOOTAA64.EFI rebuilt when missing or older
# than uefi_stub_arm64.c / xnu_handoff_arm64.S / build-arm64.sh.
ensure_loader() {
    _stale=0
    [ -f "$LOADER_EFI" ] || _stale=1
    if [ "$_stale" = 0 ]; then
        for _src in "$ROOT/tools/bootloader/uefi_stub_arm64.c" \
                    "$ROOT/tools/bootloader/xnu_handoff_arm64.S" \
                    "$ROOT/tools/bootloader/build-arm64.sh"; do
            [ "$LOADER_EFI" -ot "$_src" ] && _stale=1
        done
    fi
    [ "$_stale" = 0 ] && return 0
    sh "$ROOT/tools/bootloader/build-arm64.sh" -q > "$P/build-loader.log" 2>&1 || return 1
    [ -f "$LOADER_EFI" ]
}

grepq() { grep -aqE -- "$1" "$SERIAL" 2>/dev/null; }

# --- inventory + image build (buildlock held) -------------------------------
acquire_buildlock
LOADER_BUILD_OK=0
if ensure_loader; then LOADER_BUILD_OK=1; fi

KERNEL_PATH="$SYSROOT_ARM64/System/Library/Kernels/kernel"
KERNEL_PRESENT=0; KERNEL_BAD=0
if [ -f "$KERNEL_PATH" ]; then
    KERNEL_PRESENT=1
    _magic=$(od -An -tx1 -N4 "$KERNEL_PATH" 2>/dev/null | tr -d ' \n')
    [ "$_magic" = cffaedfe ] || KERNEL_BAD=1
fi
# Kernelcache (kcgen output, Docs/arm64/A6b.md): prelinked kexts live inside
# it, so R6 evidence is only expected when it is staged (mkimage prefers it
# at the loader aliases when present).
KC_PATH="$SYSROOT_ARM64/System/Library/Kernels/kernelcache"
KC_PRESENT=0; KC_BAD=0
if [ -f "$KC_PATH" ]; then
    KC_PRESENT=1
    _kcmagic=$(od -An -tx1 -N4 "$KC_PATH" 2>/dev/null | tr -d ' \n')
    [ "$_kcmagic" = cffaedfe ] || KC_BAD=1
fi
KEXT_COUNT=$(ls -d "$SYSROOT_ARM64/System/Library/Extensions"/*.kext 2>/dev/null | wc -l | tr -d ' ')
[ -f "$SYSROOT_ARM64/sbin/launchd" ] && LAUNCHD_PRESENT=1 || LAUNCHD_PRESENT=0
if [ -f "$SYSROOT_ARM64/usr/libexec/getty" ] && [ -f "$SYSROOT_ARM64/usr/bin/login" ]; then
    LOGIN_PRESENT=1
else
    LOGIN_PRESENT=0
fi

note "A64-ladder: sysroot-arm64=$SYSROOT_ARM64"
note "A64-ladder: loader=$LOADER_EFI build_ok=$LOADER_BUILD_OK"
note "A64-ladder: kernel present=$KERNEL_PRESENT bad_magic=$KERNEL_BAD kernelcache present=$KC_PRESENT bad_magic=$KC_BAD kexts=$KEXT_COUNT launchd=$LAUNCHD_PRESENT login_artifacts=$LOGIN_PRESENT"

IMAGE_RC=0
BOOT_MODE=none
ESP_IMG=
HFS_IMG=
if [ "$LOADER_BUILD_OK" = 0 ]; then
    IMAGE_RC=1
    note "A64-ladder: loader build failed (see $P/build-loader.log)"
elif [ "$KERNEL_PRESENT" = 1 ] && [ "$KERNEL_BAD" = 0 ]; then
    BOOT_MODE=real
    _ba=${LADDER_BOOT_ARGS:-}
    # serial=3 (OUTPUT|INPUT) is the arm64 loader default since lane
    # A2h (mirrors the x86_64 loader), so interactive mode no longer
    # appends it here (that duplicated the token; harmless — boot-arg
    # parsing takes the last occurrence — but untidy). An explicit
    # serial= in LADDER_BOOT_ARGS still wins (appended after the
    # loader default); R11 then fails strict if INPUT is off, which
    # is the honest verdict.
    if [ -n "$_ba" ]; then
        _mk_bootargs="--boot-args $_ba"
    else
        _mk_bootargs=""
    fi
    # shellcheck disable=SC2086  # _mk_bootargs is a fixed flag + token string
    if sh tools/mkimage.sh --arch arm64 --format real --root "$SYSROOT_ARM64" \
            $_mk_bootargs \
            -o "$P/ladder.img" --verify > "$P/mkimage.log" 2>&1; then
        ESP_IMG="$P/ladder.esp.img"
        HFS_IMG="$P/ladder.hfs.img"
    else
        IMAGE_RC=1
        note "A64-ladder: mkimage --format real failed (see $P/mkimage.log)"
    fi
elif [ "$KERNEL_PRESENT" = 1 ]; then
    IMAGE_RC=1
    note "A64-ladder: kernel present but not Mach-O 64-bit (magic $_magic): $KERNEL_PATH"
else
    # No kernel artifact yet: loader-only ESP (raw FAT, same writer mkimage
    # uses for the real ESP sidecar) proves R1/R2; R3+ report NOT-YET.
    BOOT_MODE=loader-only
    rm -rf "$P/stage-loaderonly"
    mkdir -p "$P/stage-loaderonly/EFI/BOOT"
    cp "$LOADER_EFI" "$P/stage-loaderonly/EFI/BOOT/BOOTAA64.EFI"
    if python3 tools/image/fat.py build "$P/stage-loaderonly" \
            -o "$P/ladder-loaderonly.esp.img" --no-gpt --label EFIBOOT \
            --timestamp 0 > "$P/mkimage.log" 2>&1; then
        ESP_IMG="$P/ladder-loaderonly.esp.img"
    else
        IMAGE_RC=1
        note "A64-ladder: loader-only ESP build failed (see $P/mkimage.log)"
    fi
fi
release_locks

# --- one HVF boot ------------------------------------------------------------
STOP_REASON=not-booted
ELAPSED=0
# A failed image build must never let rungs match a previous boot's transcript.
: > "$SERIAL"
if [ "$IMAGE_RC" = 0 ]; then
    acquire_bootslot
    : > "$SERIAL"; : > "$QEMU_LOG"
    if [ "$INTERACTIVE" = 1 ]; then
        # Socket chardev with QEMU-side logfile (tools/xnu-boot.sh mechanism):
        # $SERIAL stays the authoritative transcript the rungs grep, the
        # socket carries typed input from A64-interactive.py.
        SER_SOCK="$P/serial.sock"
        rm -f "$SER_SOCK" "$P/interactive.done"
        set -- -M "${LADDER_MACHINE:-virt,gic-version=3,highmem=on}" -accel hvf -cpu host -m 2G -smp "$SMP" \
            -bios "$FW" \
            -drive "if=none,id=esp,format=raw,file=$ESP_IMG" \
            -device virtio-blk-device,drive=esp \
            -device virtio-rng-device -display none \
            -chardev "socket,id=ser0,path=$SER_SOCK,server=on,wait=off,logfile=$SERIAL" \
            -serial chardev:ser0 -monitor none -no-reboot
    else
        set -- -M "${LADDER_MACHINE:-virt,gic-version=3,highmem=on}" -accel hvf -cpu host -m 2G -smp "$SMP" \
            -bios "$FW" \
            -drive "if=none,id=esp,format=raw,file=$ESP_IMG" \
            -device virtio-blk-device,drive=esp \
            -device virtio-rng-device -display none \
            -serial "file:$SERIAL" -monitor none -no-reboot
    fi
    if [ "$BOOT_MODE" = real ]; then
        # Lane A7: HFS root on AHCI over PCIe (RavynAHCIPort, class
        # 0x010601); ESP stays virtio-blk so EDK2 still boots it.
        set -- "$@" -device ahci,id=ahci0 \
            -drive "if=none,id=root,format=raw,file=$HFS_IMG" \
            -device ide-hd,drive=root,bus=ahci0.0
    fi
    # LADDER_QEMU_EXTRA: extra qemu args (word-split, e.g. -dtb FILE; X6)
    # shellcheck disable=SC2086
    set -- "$@" ${LADDER_QEMU_EXTRA:-}
    qemu-system-aarch64 "$@" > "$QEMU_LOG" 2>&1 &
    QPID=$!
    if [ "$INTERACTIVE" = 1 ]; then
        python3 -u "$ROOT/tools/tests/A64-interactive.py" "$SER_SOCK" "$SERIAL" \
            "$P/interactive.done" "$SMP" "$ITIMEOUT_S" \
            > "$P/interactive.log" 2>&1 &
        INTERACTIVE_PID=$!
    fi
    guest_running() {
        _state=$(ps -p "$QPID" -o stat= 2>/dev/null | tr -d ' ')
        [ -n "$_state" ] || return 1
        case $_state in Z*) return 1 ;; esac
        return 0
    }
    _t0=$(date +%s); _last_size=0; _last_change=$_t0
    while :; do
        _now=$(date +%s)
        ELAPSED=$((_now - _t0))
        if ! guest_running; then STOP_REASON="qemu exited"; break; fi
        _size=$(wc -c < "$SERIAL" 2>/dev/null | tr -d ' '); _size=${_size:-0}
        if [ "$_size" != "$_last_size" ]; then _last_size=$_size; _last_change=$_now; fi
        if _ff=$(grep -a -m1 -E 'panic\(|Debugger called:|Kernel trap|Fatal trap|double fault|Triple fault|kxld:.*[Ff]ailed|[Kk]ext.*[Ff]ailed to load|[Ff]ailed to load kext' "$SERIAL" 2>/dev/null); then
            STOP_REASON="fast-fail signature: $_ff"; break
        fi
        if [ "$INTERACTIVE" = 1 ]; then
            if [ -f "$P/interactive.done" ]; then
                STOP_REASON="interactive session complete"; break
            fi
            if [ -n "$INTERACTIVE_PID" ]; then
                _dst=$(ps -p "$INTERACTIVE_PID" -o stat= 2>/dev/null | tr -d ' ')
                case $_dst in
                    Z*|'') STOP_REASON="interactive driver exited (see $P/interactive.log)"; break ;;
                esac
            fi
        fi
        if [ "$INTERACTIVE" != 1 ] && { grep -aq '^login: ' "$SERIAL" 2>/dev/null || grep -aq '^login:$' "$SERIAL" 2>/dev/null; }; then
            STOP_REASON="login: reached"; break
        fi
        if [ "$BOOT_MODE" = loader-only ] && grep -aq 'RAVYNOS-LOADER-OK64' "$SERIAL" 2>/dev/null &&
           grep -aq 'blackbox:.*bytes appended to the ESP' "$SERIAL" 2>/dev/null; then
            STOP_REASON="loader-only complete (OK64 + blackbox flushed)"; break
        fi
        _still=$(grep -ac 'Still waiting for root device' "$SERIAL" 2>/dev/null || true)
        if [ "${_still:-0}" -ge 3 ] && ! grep -aq '^BSD root: ' "$SERIAL" 2>/dev/null; then
            STOP_REASON="fast-fail root-wait: Still waiting for root device x$_still with no BSD root"; break
        fi
        _fl=$(tail -c 65536 "$SERIAL" 2>/dev/null | tr '\r' '\n' | grep -v '^$' | tail -30)
        _fl_first=$(printf '%s\n' "$_fl" | head -1)
        if [ -n "$_fl_first" ] && [ "${#_fl_first}" -gt 20 ] && [ "$(printf '%s\n' "$_fl" | wc -l | tr -d ' ')" -ge 30 ] && [ "$(printf '%s\n' "$_fl" | grep -acF -- "$_fl_first")" -ge 30 ]; then
            STOP_REASON="serial flood: identical line x30 consecutively: $_fl_first"; break
        fi
        if [ "$_size" -gt 0 ] && [ $((_now - _last_change)) -ge "$SILENCE_S" ]; then
            STOP_REASON="hang: no serial output for ${SILENCE_S}s"; break
        fi
        if [ "$ELAPSED" -ge "$TIMEOUT_S" ]; then STOP_REASON="timeout after ${TIMEOUT_S}s"; break; fi
        sleep 1
    done
    if guest_running; then
        kill "$QPID" 2>/dev/null || true
        _n=0
        while guest_running && [ "$_n" -lt 10 ]; do sleep 0.5; _n=$((_n + 1)); done
        guest_running && kill -9 "$QPID" 2>/dev/null || true
    fi
    wait "$QPID" 2>/dev/null || true
    if [ -n "$INTERACTIVE_PID" ]; then
        kill "$INTERACTIVE_PID" 2>/dev/null || true
        wait "$INTERACTIVE_PID" 2>/dev/null || true
        INTERACTIVE_PID=
    fi
    [ -z "$SER_SOCK" ] || rm -f "$SER_SOCK"
    # loader.log black box off the ESP (flushed before EBS / return)
    rm -f "$LOADER_LOG"
    mcopy -i "$ESP_IMG" ::/ravyn/loader.log "$LOADER_LOG" >/dev/null 2>&1 || true
    release_locks
fi

# --- rung verdicts -----------------------------------------------------------
report() {  # NUM NAME STATUS EVIDENCE
    printf '%s  R%s %-28s %s\n' "$3" "$1" "$2" "$4"
    [ "$3" = FAIL ] && FAILS=$((FAILS + 1))
    if [ "$3" = PASS ]; then HIGHEST="R$1 $2"; HIGHEST_N=$1; fi
}

if [ "$LOADER_BUILD_OK" = 0 ]; then
    report 1 "loader OK64" FAIL "loader build failed (see $P/build-loader.log)"
elif grepq 'RAVYNOS-LOADER-OK64'; then
    report 1 "loader OK64" PASS "RAVYNOS-LOADER-OK64 on PL011"
else
    report 1 "loader OK64" FAIL "no OK64 marker in serial (stop: $STOP_REASON; see $SERIAL)"
fi

if [ "$LOADER_BUILD_OK" = 0 ]; then
    report 2 "loader.log on ESP" FAIL "no boot (loader build failed)"
elif [ -s "$LOADER_LOG" ]; then
    report 2 "loader.log on ESP" PASS "$(wc -c < "$LOADER_LOG" | tr -d ' ') bytes at \\ravyn\\loader.log"
else
    _bb=$(grep -a -m1 'blackbox:' "$SERIAL" 2>/dev/null || true)
    report 2 "loader.log on ESP" FAIL "loader.log missing/empty on ESP (serial: ${_bb:-no blackbox line})"
fi

if [ "$KERNEL_PRESENT" = 0 ]; then
    report 3 "kernel handoff" NOT-YET "kernel artifact absent: $KERNEL_PATH"
elif grepq 'RAVYNOS-KERNEL-LOAD64'; then
    report 3 "kernel handoff" PASS "RAVYNOS-KERNEL-LOAD64 on PL011"
else
    report 3 "kernel handoff" FAIL "no KERNEL-LOAD64 handoff line (stop: $STOP_REASON)"
fi

if [ "$KERNEL_PRESENT" = 0 ]; then
    report 4 "XNU first kprintf" NOT-YET "kernel artifact absent"
elif grepq 'Darwin Kernel Version'; then
    report 4 "XNU first kprintf" PASS "Darwin Kernel Version on PL011"
elif grepq 'kernel_bootstrap:'; then
    report 4 "XNU first kprintf" PASS "kernel_bootstrap: on PL011"
else
    report 4 "XNU first kprintf" FAIL "no XNU kprintf on PL011 (stop: $STOP_REASON)"
fi

if [ "$KERNEL_PRESENT" = 0 ]; then
    report 5 "interrupts/timer" NOT-YET "kernel artifact absent"
elif grepq 'pe_arm_map_interrupt_controller: found interrupt-controller'; then
    report 5 "interrupts/timer" PASS "GICv3 mapped (pe_arm_map_interrupt_controller)"
elif grepq 'pe_arm_map_interrupt_controller: soc_phys: +0x0'; then
    report 5 "interrupts/timer" FAIL "interrupt init bailed on soc_phys 0x0; GICv3/timer map not landed (BOOT-CONTRACT §7)"
else
    report 5 "interrupts/timer" FAIL "no GIC/timer init evidence in serial (stop: $STOP_REASON)"
fi

if [ "$KERNEL_PRESENT" = 0 ]; then
    report 6 "kexts loaded" NOT-YET "kernel artifact absent (kexts=$KEXT_COUNT in sysroot-arm64)"
elif [ "$KEXT_COUNT" = 0 ]; then
    report 6 "kexts loaded" NOT-YET "no kexts in $SYSROOT_ARM64/System/Library/Extensions"
elif grepq 'corecrypto loaded'; then
    report 6 "kexts loaded" PASS "corecrypto loaded"
elif grepq 'Starting pthread kext'; then
    report 6 "kexts loaded" PASS "Starting pthread kext"
elif [ "$KC_BAD" = 1 ]; then
    report 6 "kexts loaded" FAIL "kernelcache present but not Mach-O 64-bit (magic $_kcmagic): $KC_PATH"
elif [ "$KC_PRESENT" = 0 ]; then
    report 6 "kexts loaded" NOT-YET "kernelcache absent (plain kernel carries no prelinked kexts; kexts=$KEXT_COUNT in sysroot-arm64)"
else
    report 6 "kexts loaded" FAIL "kernelcache staged but no kext-load evidence (stop: $STOP_REASON)"
fi

if [ "$KERNEL_PRESENT" = 0 ]; then
    report 7 "root mounted" NOT-YET "kernel artifact absent"
elif [ "$KEXT_COUNT" = 0 ]; then
    report 7 "root mounted" NOT-YET "no kexts (no HFS root driver staged)"
else
    _bsd=0; _hfs=0
    grepq '^BSD root: ' && _bsd=1
    grepq 'hfs: mounted' && _hfs=1
    if [ "$_bsd" = 1 ] && [ "$_hfs" = 1 ]; then
        report 7 "root mounted" PASS "BSD root + hfs: mounted"
    else
        report 7 "root mounted" FAIL "BSDroot=$_bsd hfs_mounted=$_hfs (stop: $STOP_REASON)"
    fi
fi

if [ "$LAUNCHD_PRESENT" = 0 ]; then
    report 8 "launchd started" NOT-YET "launchd artifact absent: $SYSROOT_ARM64/sbin/launchd"
elif grepq 'launchd\[1\] has started up'; then
    report 8 "launchd started" PASS "launchd[1] has started up"
else
    report 8 "launchd started" FAIL "launchd present but no start marker (stop: $STOP_REASON)"
fi

if [ "$KERNEL_PRESENT" = 0 ] || [ "$LAUNCHD_PRESENT" = 0 ] || [ "$LOGIN_PRESENT" = 0 ]; then
    report 9 "login:" NOT-YET "artifacts absent (kernel=$KERNEL_PRESENT launchd=$LAUNCHD_PRESENT login=$LOGIN_PRESENT in sysroot-arm64)"
elif grepq '^login:( |$)'; then
    report 9 "login:" PASS "login prompt on PL011"
else
    report 9 "login:" FAIL "getty/login present but no login prompt (stop: $STOP_REASON)"
fi

# R10 (lane A2g, conditional on LADDER_SMP>1): every vCPU online with
# IPI delivery proven. Evidence is the boot CPU's readback lines
# (`RavynDTPlatformExpert: cpu N online=1 sgi=1`), not arm_init_cpu's
# secondary kprintf: the boot CPU never calls arm_init_cpu (it enters
# via arm_init, start.s start_first_cpu) so cpu0 could never print it,
# and secondary copies interleaved byte-wise with boot prints in
# cycle224. The readback is stricter than the original pattern: it
# requires the per-CPU online flag set at the end of arm_init_cpu
# plus a delivered SGI0 echoed by pe_gicv3's per-CPU counter.
# R1-R9 verdicts above are unchanged.
if [ "$SMP" -gt 1 ]; then
    _smp_ok=1; _smp_missing=""
    _i=0
    while [ "$_i" -lt "$SMP" ]; do
        if ! grepq "RavynDTPlatformExpert: cpu $_i online=1"; then
            _smp_ok=0; _smp_missing="$_smp_missing cpu$_i"
        fi
        _i=$((_i + 1))
    done
    _i=1
    while [ "$_i" -lt "$SMP" ]; do
        if ! grepq "RavynDTPlatformExpert: cpu $_i online=1 sgi=1"; then
            _smp_ok=0; _smp_missing="$_smp_missing cpu$_i(sgi)"
        fi
        _i=$((_i + 1))
    done
    if [ "$_smp_ok" = 1 ]; then
        report 10 "SMP CPUs online" PASS "cpu 0-$((SMP - 1)) online flag + SGI echo readback"
    else
        report 10 "SMP CPUs online" FAIL "missing online lines:$_smp_missing (stop: $STOP_REASON)"
    fi
fi

# R11/R12 (lane A3e, conditional on LADDER_INTERACTIVE=1): interactive
# login + shell proven from the serial transcript itself, not the driver
# alone. R11 needs serial INPUT proven: `Serial mode specified: 00000003`
# (printed single-CPU in arm_init.c:511 before SMP starts; bits
# OUTPUT|INPUT, serial_protos.h) AND the computed sentinel executed by
# the shell (input echo shows $((6*7)), only execution prints 42 — typed
# input can only arrive via the serial_keyboard_init poll thread,
# serial_general.c:52-61). Lane A2h serializes kprintf against the
# console ring drain (console_out_lock), so the literal
# "Serial keyboard started" line must survive intact on -smp 4 too
# (cycles 309/310 had it garbled away by concurrent-CPU interleave);
# R11 gates on the literal again, in addition to mode-3 + alive42.
# R12 needs every per-command terminator sentinel in the transcript
# plus the driver's all-checks verdict; output contents (uid, ncpu,
# hosts, ...) are regex-validated by the driver per output slice.
if [ "$INTERACTIVE" = 1 ]; then
    _ilog="$P/interactive.log"
    _kb=0; grepq 'Serial keyboard started' && _kb=1
    _mode3=0; grepq 'Serial mode specified: 00000003' && _mode3=1
    _alive=0; grepq 'A3E-R11-ALIVE-42' && _alive=1
    _drv11=$(grep -a -m1 '^A3E R11 ' "$_ilog" 2>/dev/null || echo none)
    if [ "$_kb" = 1 ] && [ "$_mode3" = 1 ] && [ "$_alive" = 1 ] && grep -aq 'A3E-CHECK shell-alive PASS' "$_ilog" 2>/dev/null; then
        report 11 "login + shell" PASS "root login; shell executed A3E-R11-ALIVE-42; serial mode 3 (INPUT) up; literal 'Serial keyboard started' intact (A2h console serialization)"
    else
        report 11 "login + shell" FAIL "serialmode3=$_mode3 keyboard_started=$_kb alive42=$_alive driver=$_drv11 (stop: $STOP_REASON; see $_ilog)"
    fi
    _r12miss=""
    _need() { grepq "$1" || _r12miss="$_r12miss $2"; }
    grepq '^arm64' || _r12miss="$_r12miss uname-arm64"
    _need 'A3E-END-UNAME-81' uname-term
    grep -aqF 'uid=0(root)' "$SERIAL" 2>/dev/null || _r12miss="$_r12miss id-uid0"
    _need 'A3E-END-ID-81' id-term
    _need 'A3E-END-LS-81' ls-term
    _need 'A3E-ECHO-56' echo56
    _need 'broadcasthost' hosts
    _need 'A3E-END-HOSTS-81' hosts-term
    _need 'com.apple.getty' launchctl-getty
    _need 'A3E-END-LC-81' launchctl-term
    _need 'A3E-END-PS-81' ps-term
    _need 'A3E-END-MOUNT-81' mount-term
    grep -aqF "hw.ncpu: $SMP" "$SERIAL" 2>/dev/null || _r12miss="$_r12miss ncpu=$SMP"
    _need 'A3E-END-NCPU-81' ncpu-term
    _need 'A3E-END-DATE-81' date-term
    _need 'A3E-PIPE-MAGIC' pipe
    _need 'A3E-END-PIPE-81' pipe-term
    _need 'A3E-RELOGIN-36' relogin
    _drv12=$(grep -a -m1 '^A3E R12 ' "$_ilog" 2>/dev/null || echo none)
    if [ -z "$_r12miss" ] && [ "$_drv12" = 'A3E R12 PASS' ]; then
        report 12 "shell commands" PASS "uname/id/ls/echo/hosts/procs/mount/sysctl/date/pipe+redir/exit+relogin all terminated; driver PASS"
    else
        report 12 "shell commands" FAIL "missing:$_r12miss driver=$_drv12 (stop: $STOP_REASON; see $_ilog)"
    fi
    note "interactive log: $_ilog  done: $P/interactive.done"
else
    note "R11/R12 skipped (LADDER_INTERACTIVE=0)"
fi

note "highest rung reached: $HIGHEST"
note "boot mode=$BOOT_MODE smp=$SMP stop=\"$STOP_REASON\" elapsed=${ELAPSED}s timeout=${TIMEOUT_S}s silence=${SILENCE_S}s"
note "serial: $SERIAL"
note "loader.log: $LOADER_LOG ($(wc -c < "$LOADER_LOG" 2>/dev/null | tr -d ' ') bytes)"
note "image log: $P/mkimage.log  qemu log: $QEMU_LOG"
if [ "$FAILS" = 0 ]; then
    echo "A64-LADDER PASS: every artifact-present rung passed; highest=$HIGHEST"
    exit 0
fi
echo "A64-LADDER FAIL: $FAILS rung(s) FAIL; highest=$HIGHEST"
exit 1

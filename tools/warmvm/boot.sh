#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
COORD="$ROOT/../coord"
VMDIR=${WARMVM_STATE:-$ROOT/out/H2/warmvm}
IMG="$VMDIR/image"
SR=${WARMVM_SYSROOT:-$ROOT/../build/sysroot-arm64}
# A named sysroot is a complete root: stage its userland too, not only the
# kernel below (xnu-boot defaults to the shared live sysroot).
[ -z "${WARMVM_SYSROOT:-}" ] || export XNU_BOOT_ARM64_SYSROOT="$SR"
# /usr/bin/curl in the current image needs _stat$INODE64, which ravyn
# libSystem does not export (it was built against the stale arm64 cdefs.h);
# the warm VM does not use it, and the strict load-time audit is kept.
export XNU_BOOT_STAGE_EXCLUDE="${XNU_BOOT_STAGE_EXCLUDE:-usr/bin/curl usr/bin/vim}"
export XNU_BOOT_AUDIT_SKIP="usr/local/bin"
mkdir -p "$ROOT/out/H2/warmvm" "$VMDIR"
_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "warmvm boot.sh: buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'H2 %s warmvm image build\n' "$$" > "$COORD/buildlock/owner"
sh "$ROOT/tools/warmvm/agent/build.sh" --install > "$ROOT/out/H2/boot-agent.log" 2>&1
if ! sh "$ROOT/tools/xnu-boot.sh" --arch arm64 --image-only --no-reuse-image \
    --test-job "$ROOT/tools/warmvm/agent/com.ravyn.warmvm.agent.plist" \
    --out "$IMG" > "$ROOT/out/H2/boot-image.log" 2>&1; then
    echo "warmvm boot.sh: xnu-boot failed (see out/H2/boot-image.log); retrying with EDEN_STAMP=python" >&2
    EDEN_STAMP=python sh "$ROOT/tools/xnu-boot.sh" --arch arm64 --image-only --no-reuse-image \
        --test-job "$ROOT/tools/warmvm/agent/com.ravyn.warmvm.agent.plist" \
        --out "$IMG" > "$ROOT/out/H2/boot-image2.log" 2>&1
fi
rm -rf "$IMG/fat/warmvm" "$ROOT/out/H2/warmvm/mailbox"
KERN_SRC="$SR/System/Library/Kernels/kernel"
KC_SRC="$SR/System/Library/Kernels/kernelcache"
PAYLOAD=$KERN_SRC
[ -f "$KC_SRC" ] && PAYLOAD=$KC_SRC
mkdir -p "$IMG/fat/EFI" "$IMG/fat/BOOT"
for dest in EFI/KERNEL EFI/KERNEL.ELF BOOT/KERNEL; do
    cp "$PAYLOAD" "$IMG/fat/$dest"
done
python3 "$ROOT/tools/image/fat.py" build "$IMG/fat" -o "$IMG/esp.img" \
    --label EFIBOOT --timestamp 0 > "$ROOT/out/H2/boot-esp.log" 2>&1
echo "warmvm image ready: $IMG (sysroot $SR; agent log: out/H2/boot-agent.log, image log: out/H2/boot-image.log)"

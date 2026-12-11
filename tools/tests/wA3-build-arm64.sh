#!/bin/sh
# wA3: arm64 userland products are arm64 Mach-O and the x86_64 sysroot
# stays x86_64.
#
# Verifies the lane A3/A3b products in ../build/sysroot-arm64: the key
# executables/dylibs (dyld, libSystem.B.dylib, launchd, sh, login) and
# the dylibs libSystem re-exports, each exactly arm64, with the right
# install name and a libSystem dependency where it is a normal program.
# A3b additions: sbin/fsck_hfs + sbin/newfs_hfs (link the arm64
# libIOKit.a), the IOKit.framework binary + libIOKit.a archive, the
# getty LaunchDaemon, /private/etc login files and SystemVersion.plist
# the x86 root carries. Then checks the x86_64 ../build/sysroot copies
# of the same products are still exactly x86_64: an arm64 build must
# never write there.
#
# A3c additions: the arm64 CoreFoundation.framework (sysroot + SDK
# copies; arm64, Apple install name), its __UNICODE,__data section
# byte-identical to CFUnicodeData-L.mapping (little-endian data), the
# IOKit.framework -> CoreFoundation dependency, and per-binary checks
# that every undefined public CF symbol (_CF*, _kCF*) in IOKit /
# fsck_hfs / newfs_hfs is defined by the arm64 CoreFoundation. (Four
# CF-private SPI symbols and 28 IOKit-internal HID symbols remain
# undefined on both arches — pre-existing, see Docs/arm64/A3b.md.)
#
# A3d additions: bin/launchctl arch plus its IOKit/CoreFoundation
# dependencies (full boot-path closure: tools/tests/wA3d-bootpath-arm64.py).
#
# Usage: tools/tests/wA3-build-arm64.sh
# Exit: 0 = all pass, 1 = a check failed, 2 = prerequisites missing.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
X86SYSROOT=$BUILD/sysroot

KEY="usr/lib/libSystem.B.dylib usr/lib/dyld sbin/launchd bin/launchctl bin/sh usr/bin/login"
# A3b: HFS utilities + IOKitUser products (Kernel/IOKitUser lane).
B3BKEY="sbin/fsck_hfs sbin/newfs_hfs"
IOKITBIN="System/Library/Frameworks/IOKit.framework/Versions/A/IOKit"
# A3c: arm64 CoreFoundation in sysroot + SDK (SDK under $BUILD).
CFBIN="System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
SDKCF="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk/$CFBIN"
# The static archive BSD/sbin links (objdir under MAKEOBJDIRPREFIX).
LIBIOKIT="$BUILD/out/arm64-obj$ROOT/Kernel/IOKitUser/libIOKit.a"
# Root-volume text files the x86 image carries (login/boot path).
ROOTFILES="System/Library/LaunchDaemons/com.apple.getty.plist \
    private/etc/gettytab private/etc/paths \
    System/Library/CoreServices/SystemVersion.plist"
SYSLIBS="usr/lib/system/libdispatch.dylib usr/lib/system/libdyld.dylib \
    usr/lib/system/libsystem_c.dylib usr/lib/system/libsystem_kernel.dylib \
    usr/lib/system/libsystem_m.dylib usr/lib/system/libsystem_platform.dylib \
    usr/lib/system/libsystem_pthread.dylib usr/lib/system/libxpc.dylib"

[ -d "$SYSROOT/usr/lib/system" ] || {
    echo "SKIP: no arm64 sysroot at $SYSROOT (run tools/macbuild.sh --target-arch arm64 --stage Libraries)"; exit 2; }
for p in $KEY; do
    [ -e "$SYSROOT/$p" ] || {
        echo "SKIP: missing $SYSROOT/$p (arm64 Libraries/BSD stages not complete)"; exit 2; }
done

FAILS=0
archs() { lipo -archs "$1" 2>/dev/null; }
pass() { printf '%-46s PASS %s\n' "$1" "$2"; }
fail() { printf '%-46s FAIL %s\n' "$1" "$2"; FAILS=$((FAILS+1)); }

check_arch() { # label path expected
    if [ ! -e "$2" ]; then fail "$1" "missing $2"; return; fi
    got=$(archs "$2")
    if [ "$got" = "$3" ]; then pass "$1" "$got"; else fail "$1" "archs '$got', want '$3'"; fi
}

check_id() { # label path expected-id
    got=$(otool -D "$2" 2>/dev/null | sed -n '2p')
    if [ "$got" = "$3" ]; then pass "$1" "$got"; else fail "$1" "id '$got', want '$3'"; fi
}

check_dep() { # label path dep
    if otool -L "$2" 2>/dev/null | grep -qF "$3"; then
        pass "$1" "$3"
    else
        fail "$1" "no $3 in otool -L"
    fi
}

check_file() { # label path
    if [ -f "$2" ]; then pass "$1" "$2"; else fail "$1" "missing $2"; fi
}

check_cf_symbols() { # label binary: undefined public CF symbols resolve in arm64 CF
    _defs=$(mktemp) || { fail "$1" "mktemp failed"; return; }
    nm -g "$SYSROOT/$CFBIN" 2>/dev/null | awk '$2 ~ /^[TDS]$/{print $3}' | sort -u > "$_defs"
    _missing=$(nm -u "$2" 2>/dev/null | awk '{print $NF}' | grep -E '^(_CF|_kCF)' | sort -u \
        | comm -23 - "$_defs" | tr '\n' ' ')
    rm -f "$_defs"
    if [ -n "$_missing" ]; then
        fail "$1" "unresolved CF symbols: $_missing"
    else
        pass "$1" "all public CF symbols defined in arm64 CoreFoundation"
    fi
}

check_unidata() { # label: __UNICODE,__data == CFUnicodeData-L.mapping (LE)
    if python3 - "$SYSROOT/$CFBIN" "$ROOT/Frameworks/CoreFoundation/CFUnicodeData-L.mapping" <<'EOF'
import subprocess, sys
out = subprocess.run(["otool", "-s", "__UNICODE", "__data", sys.argv[1]],
                     capture_output=True, text=True).stdout
hexparts = []
for line in out.splitlines():
    toks = line.split()
    if len(toks) > 1 and len(toks[0]) >= 12 and all(c in "0123456789abcdef" for c in toks[0]):
        hexparts.extend(toks[1:])
raw = bytes.fromhex("".join(hexparts))
# otool -s prints host-endian words; swap each 4-byte group back.
unswapped = b"".join(raw[i:i+4][::-1] for i in range(0, len(raw) - 3, 4))
unswapped += raw[len(raw) // 4 * 4:]
sys.exit(0 if unswapped == open(sys.argv[2], "rb").read() else 1)
EOF
    then
        pass "$1" "__UNICODE,__data == CFUnicodeData-L.mapping"
    else
        fail "$1" "__UNICODE,__data != CFUnicodeData-L.mapping (wrong-endian data?)"
    fi
}

for p in $KEY $SYSLIBS $B3BKEY; do
    check_arch "arm64-arch-$p" "$SYSROOT/$p" arm64
done
check_arch "arm64-arch-$IOKITBIN" "$SYSROOT/$IOKITBIN" arm64
check_file "arm64-libIOKit.a" "$LIBIOKIT"
for p in $ROOTFILES; do
    check_file "arm64-file-$p" "$SYSROOT/$p"
done

check_id "arm64-id-libSystem" "$SYSROOT/usr/lib/libSystem.B.dylib" /usr/lib/libSystem.B.dylib
check_id "arm64-id-libdispatch" "$SYSROOT/usr/lib/system/libdispatch.dylib" /usr/lib/system/libdispatch.dylib
check_id "arm64-id-libsystem_c" "$SYSROOT/usr/lib/system/libsystem_c.dylib" /usr/lib/system/libsystem_c.dylib
for p in sbin/launchd bin/sh usr/bin/login; do
    check_dep "arm64-dep-$p" "$SYSROOT/$p" /usr/lib/libSystem.B.dylib
done
# A3d: launchctl must load IOKit + CoreFoundation (regression: the first
# arm64 build silently dropped the IOKit load command when the arm64 SDK
# IOKit was still an x86_64 copy the linker ignored; see Docs/arm64/A3b.md).
check_dep "arm64-dep-bin/launchctl" "$SYSROOT/bin/launchctl" \
    /System/Library/Frameworks/IOKit.framework/Versions/A/IOKit
check_dep "arm64-dep-bin/launchctl" "$SYSROOT/bin/launchctl" \
    /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
check_dep "arm64-dep-sbin/fsck_hfs" "$SYSROOT/sbin/fsck_hfs" \
    /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
check_dep "arm64-dep-sbin/newfs_hfs" "$SYSROOT/sbin/newfs_hfs" \
    /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
check_id "arm64-id-IOKit" "$SYSROOT/$IOKITBIN" \
    /System/Library/Frameworks/IOKit.framework/Versions/A/IOKit

# A3c: arm64 CoreFoundation (sysroot + SDK), LE unicode data, deps and
# symbol resolution against the real framework.
check_arch "arm64-arch-$CFBIN" "$SYSROOT/$CFBIN" arm64
check_arch "arm64-sdk-arch-$CFBIN" "$SDKCF" arm64
check_id "arm64-id-CoreFoundation" "$SYSROOT/$CFBIN" \
    /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
check_dep "arm64-dep-$IOKITBIN" "$SYSROOT/$IOKITBIN" \
    /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
check_unidata "arm64-cfunicode-data-L"
check_cf_symbols "arm64-cfsyms-$IOKITBIN" "$SYSROOT/$IOKITBIN"
check_cf_symbols "arm64-cfsyms-sbin/fsck_hfs" "$SYSROOT/sbin/fsck_hfs"
check_cf_symbols "arm64-cfsyms-sbin/newfs_hfs" "$SYSROOT/sbin/newfs_hfs"

# The x86_64 sysroot products must keep their x86_64-only slices.
if [ -d "$X86SYSROOT" ]; then
    for p in $KEY sbin/fsck_hfs; do
        check_arch "x86_64-arch-$p" "$X86SYSROOT/$p" x86_64
    done
    check_arch "x86_64-arch-$CFBIN" "$X86SYSROOT/$CFBIN" x86_64
else
    fail "x86_64-sysroot" "missing $X86SYSROOT"
fi

if [ "$FAILS" -eq 0 ]; then echo "wA3-build-arm64: PASS"; exit 0; fi
echo "wA3-build-arm64: FAIL ($FAILS checks)"
exit 1

#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-PKG-1-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) cold-boot verification gate
# for P8-PKG-1:
#   - libxar.1.dylib + /usr/bin/xar (with liblzma.5.dylib + libcrypto.3.dylib)
#   - libbom.dylib + /usr/bin/lsbom + /usr/bin/mkbom
#   - /usr/bin/xattr + /usr/bin/ditto (-c -k --keepParent / -x -k + xattrs/symlinks/hardlinks)
#   - /usr/bin/pkgbuild + /usr/bin/productbuild + streaming pbzx+xz (< 32 MiB RSS)
#   - Real host-macOS pbzx+xz .pkg extraction in-guest
#   - lipo/otool hygiene (exact arch isolation, 0 /opt/homebrew, /usr/local/Cellar, /Users/ leaks)
#
# Usage:
#   sh tools/tests/HB-P8-PKG-1-gate.sh [--arch arm64|amd64|both]
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "Unknown --arch: $ARCH_MODE" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
CLANG="$TC/usr/bin/clang"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-PKG-1}"
HOST_PKG="$OUT_BASE/p8-pkg-1-host.pkg"
HOST_REF="$ROOT/tools/tests/HB-P8-PKG-1-host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-PKG-1 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# Build real host-macOS pbzx+xz .pkg fixture + save host reference output
build_host_fixture() {
    echo "=== [host] Building real macOS pbzx+xz .pkg fixture ==="
    _froot="$OUT_BASE/host-fixture-root"
    rm -rf "$_froot" "$HOST_PKG"
    mkdir -p "$_froot/usr/local/bin" "$_froot/usr/local/share"
    printf '#!/bin/sh\necho apple-pbzx-ok\n' > "$_froot/usr/local/bin/apple-demo"
    chmod 755 "$_froot/usr/local/bin/apple-demo"
    ln "$_froot/usr/local/bin/apple-demo" "$_froot/usr/local/bin/apple-demo-hl"
    ln -s apple-demo "$_froot/usr/local/bin/apple-demo-sl"
    dd if=/dev/zero of="$_froot/usr/local/share/apple-blob.bin" bs=1024 count=512 2>/dev/null

    /usr/bin/pkgbuild \
        --root "$_froot" \
        --identifier org.edenos.host.pbzx.fixture \
        --version 1.0 \
        --install-location / \
        --min-os-version 11.0 \
        --compression latest \
        "$HOST_PKG" > "$OUT_BASE/host-pkgbuild.log" 2>&1

    # Verify host fixture is genuinely pbzx
    _fchk="$OUT_BASE/host-fixture-chk"
    rm -rf "$_fchk" && mkdir -p "$_fchk"
    (cd "$_fchk" && /usr/bin/xar -xf "$HOST_PKG")
    _magic=$(head -c 4 "$_fchk/Payload")
    if [ "$_magic" != "pbzx" ]; then
        echo "FAIL [host] expected pbzx magic in host fixture Payload, got: $_magic" >&2
        exit 1
    fi
    {
        echo "# HB-P8-PKG-1 host macOS reference output ($(date -u '+%Y-%m-%dT%H:%M:%SZ'))"
        echo "## xar -tf p8-pkg-1-host.pkg"
        /usr/bin/xar -tf "$HOST_PKG"
        echo "## lsbom -fls Bom"
        /usr/bin/lsbom -fls "$_fchk/Bom"
        echo "## lsbom -p fMUGs Bom"
        /usr/bin/lsbom -p fMUGs "$_fchk/Bom"
    } > "$HOST_REF"
    echo "PASS [host] real macOS pbzx+xz fixture ready ($HOST_PKG, magic=pbzx)"
}

check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    echo "=== [$_arch] Binary hygiene check (lipo / otool -D / otool -L) ==="
    for rel in \
        usr/lib/libxar.1.dylib \
        usr/lib/libbom.dylib \
        usr/bin/xar \
        usr/bin/lsbom \
        usr/bin/mkbom \
        usr/bin/xattr \
        usr/bin/ditto \
        usr/bin/pkgbuild \
        usr/bin/productbuild \
        usr/local/bin/HB-P8-PKG-1-probe; do
        f="$_sys/$rel"
        if [ ! -f "$f" ]; then
            echo "FAIL [$_arch] missing $f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_want)" >&2
            exit 1
        fi
        _leaks=$( { otool -D "$f" | tail -n +2; otool -L "$f" | tail -n +2; } | grep -E "/opt/homebrew|/usr/local/Cellar|/Users/" || true )
        if [ -n "$_leaks" ]; then
            echo "FAIL [$_arch] host path leak in $f: $_leaks" >&2
            exit 1
        fi
    done

    # Verify libxar.1.dylib links liblzma.5.dylib and libcrypto.3.dylib directly
    _xdeps=$(otool -L "$_sys/usr/lib/libxar.1.dylib")
    for req in /usr/lib/liblzma.5.dylib /usr/lib/libcrypto.3.dylib /usr/lib/libz.1.dylib /usr/lib/libbz2.1.0.dylib /usr/lib/libxml2.2.dylib; do
        if ! echo "$_xdeps" | grep -q "$req"; then
            echo "FAIL [$_arch] libxar.1.dylib missing direct link to $req" >&2
            exit 1
        fi
    done
    echo "PASS [$_arch] hygiene.all_10_binaries_clean (arch=$_want, 0 host leaks)"
}

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"; _extra=""
        _sys="$BUILD/sysroot-arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"; _extra="-mno-avx -mno-avx2"
        _sys="$BUILD/sysroot-amd64"
        _sdk="$ROOT/out/amd64-sdk"
    fi

    echo "=== [$_arch] Building libxar + xar ==="
    bash "$ROOT/tools/build-xar.sh" --arch "$_arch" > "$OUT_BASE/build-xar-$_arch.log" 2>&1

    echo "=== [$_arch] Building libbom + lsbom + mkbom + xattr + ditto + pkgbuild + productbuild + probe ==="
    _tmp="$OUT_BASE/build-$_arch"
    rm -rf "$_tmp" && mkdir -p "$_tmp"
    _cc="-target $_tr --sysroot=$_sdk -I$_sys/usr/include -O2 -Wall -Wno-deprecated-declarations $_extra"
    _ld="-target $_tr --sysroot=$_sdk -L$_sys/usr/lib -L$_sdk/usr/lib $_extra"

    _xc="$ROOT/Developer/Default.xctoolchain/xcbuild/Libraries"
    for src in "$_xc/libbom/Sources/bom.c" "$_xc/libbom/Sources/bom_memory.c" \
               "$_xc/libbom/Sources/bom_tree.c" "$ROOT/Libraries/libbom/bom_paths.c"; do
        _b=$(basename "$src" .c)
        "$CLANG" $_cc -fPIC -I"$_xc/libbom/Headers" -I"$_xc/libutil/Headers" -I"$ROOT/Libraries/libbom" \
            -c "$src" -o "$_tmp/$_b.o"
    done
    "$CLANG" $_ld -dynamiclib -install_name /usr/lib/libbom.dylib \
        -compatibility_version 1.0.0 -current_version 1.0.0 \
        "$_tmp/bom.o" "$_tmp/bom_memory.o" "$_tmp/bom_tree.o" "$_tmp/bom_paths.o" \
        -o "$_tmp/libbom.dylib"

    install -d "$_sys/usr/lib" "$_sys/usr/include/bom" "$_sdk/usr/lib" "$_sdk/usr/include/bom" \
               "$_sys/usr/bin" "$_sys/usr/local/bin" "$_sys/usr/local/share"
    install -m 755 "$_tmp/libbom.dylib" "$_sys/usr/lib/libbom.dylib"
    install -m 755 "$_tmp/libbom.dylib" "$_sdk/usr/lib/libbom.dylib"
    install -m 644 "$_xc/libbom/Headers/bom/"*.h "$ROOT/Libraries/libbom/bom_paths.h" "$_sys/usr/include/bom/"
    install -m 644 "$_xc/libbom/Headers/bom/"*.h "$ROOT/Libraries/libbom/bom_paths.h" "$_sdk/usr/include/bom/"

    "$CLANG" $_cc -o "$_sys/usr/bin/lsbom" "$ROOT/BSD/usr.bin/lsbom/lsbom.c" $_ld -lbom
    "$CLANG" $_cc -o "$_sys/usr/bin/mkbom" "$ROOT/BSD/usr.bin/mkbom/mkbom.c" $_ld -lbom
    "$CLANG" $_cc -o "$_sys/usr/bin/xattr" "$ROOT/BSD/usr.bin/xattr/xattr.c" $_ld
    "$CLANG" $_cc -I"$ROOT/contrib/libarchive/libarchive" -o "$_sys/usr/bin/ditto" \
        "$ROOT/BSD/usr.bin/ditto/ditto.c" $_ld -larchive
    "$CLANG" $_cc -I"$ROOT/contrib/libarchive/libarchive" -I"$ROOT/Libraries/zlib" \
        -o "$_sys/usr/bin/pkgbuild" \
        "$ROOT/BSD/usr.bin/pkgbuild/pkgbuild.c" "$ROOT/BSD/usr.bin/pkgbuild/pbzx.c" \
        $_ld -lxar -lbom -larchive -llzma -lz -lcrypto
    "$CLANG" $_cc -o "$_sys/usr/bin/productbuild" \
        "$ROOT/BSD/usr.bin/productbuild/productbuild.c" $_ld -lxar -lcrypto
    "$CLANG" $_cc -I"$ROOT/BSD/usr.bin/pkgbuild" -I"$ROOT/contrib/libarchive/libarchive" -I"$ROOT/Libraries/zlib" \
        -o "$_sys/usr/local/bin/HB-P8-PKG-1-probe" \
        "$ROOT/tools/tests/HB-P8-PKG-1-probe.c" "$ROOT/BSD/usr.bin/pkgbuild/pbzx.c" \
        $_ld -lxar -larchive -llzma -lz

    chmod 755 "$_sys/usr/bin/lsbom" "$_sys/usr/bin/mkbom" "$_sys/usr/bin/xattr" \
              "$_sys/usr/bin/ditto" "$_sys/usr/bin/pkgbuild" "$_sys/usr/bin/productbuild" \
              "$_sys/usr/local/bin/HB-P8-PKG-1-probe"

    check_hygiene "$_arch" "$_sys" "$_want"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share"
    cp "$HOST_PKG" "$_sys/usr/local/share/p8-pkg-1-host.pkg"
    cat > "$_sys/usr/local/share/p8-pkg-1-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; FAILS=$((FAILS + 1)); }

W=/tmp/p8-pkg-1-guest
rm -rf "$W" && mkdir -p "$W"

echo "=== P8-PKG-1-GUEST: 1. xattr tests ==="
mkdir -p "$W/xdir/sub"
touch "$W/xdir/a" "$W/xdir/sub/b"
xattr -w com.apple.quarantine "0081;654321;Safari;" "$W/xdir/a" \
    && xattr -w com.eden.tag "p8pkg1" "$W/xdir/a" \
    && xattr -w com.eden.sub "subval" "$W/xdir/sub/b" \
    && pass "xattr.write" || fail "xattr.write"

XL=$(xattr -l "$W/xdir/a")
echo "$XL" | grep -q "com.apple.quarantine: 0081;654321;Safari;" \
    && echo "$XL" | grep -q "com.eden.tag: p8pkg1" \
    && pass "xattr.list_long" || fail "xattr.list_long"

XP=$(xattr -p com.eden.tag "$W/xdir/a")
[ "$XP" = "p8pkg1" ] && pass "xattr.print" || fail "xattr.print (got=$XP)"

xattr -d com.apple.quarantine "$W/xdir/a" \
    && ! xattr -p com.apple.quarantine "$W/xdir/a" >/dev/null 2>&1 \
    && pass "xattr.delete_quarantine" || fail "xattr.delete_quarantine"

xattr -r -c "$W/xdir" \
    && [ -z "$(xattr "$W/xdir/a")" ] \
    && [ -z "$(xattr "$W/xdir/sub/b")" ] \
    && pass "xattr.recursive_clear" || fail "xattr.recursive_clear"

echo "=== P8-PKG-1-GUEST: 2. ditto -c -k --keepParent / -x -k .app round-trip ==="
mkdir -p "$W/Demo.app/Contents/MacOS" "$W/Demo.app/Contents/Resources"
printf '#!/bin/sh\necho demo-app\n' > "$W/Demo.app/Contents/MacOS/Demo"
chmod 755 "$W/Demo.app/Contents/MacOS/Demo"
ln "$W/Demo.app/Contents/MacOS/Demo" "$W/Demo.app/Contents/MacOS/DemoHard"
ln -s MacOS/Demo "$W/Demo.app/Contents/CurrentBin"
echo "icon-data" > "$W/Demo.app/Contents/Resources/app.txt"
xattr -w com.eden.app "harmony" "$W/Demo.app/Contents/MacOS/Demo"

ditto -c -k --keepParent "$W/Demo.app" "$W/Demo.zip" \
    && mkdir -p "$W/ditto-out" \
    && ditto -x -k "$W/Demo.zip" "$W/ditto-out" \
    && pass "ditto.zip_keepParent_roundtrip_cmd" || fail "ditto.zip_keepParent_roundtrip_cmd"

[ -d "$W/ditto-out/Demo.app/Contents/MacOS" ] \
    && pass "ditto.keepParent_dir_preserved" || fail "ditto.keepParent_dir_preserved"
[ -x "$W/ditto-out/Demo.app/Contents/MacOS/Demo" ] \
    && pass "ditto.exec_perm_preserved" || fail "ditto.exec_perm_preserved"
[ "$(readlink "$W/ditto-out/Demo.app/Contents/CurrentBin" 2>/dev/null)" = "MacOS/Demo" ] \
    && pass "ditto.symlink_preserved" || fail "ditto.symlink_preserved"
[ -f "$W/ditto-out/Demo.app/Contents/MacOS/DemoHard" ] \
    && pass "ditto.hardlink_file_present" || fail "ditto.hardlink_file_present"
[ "$(xattr -p com.eden.app "$W/ditto-out/Demo.app/Contents/MacOS/Demo" 2>/dev/null)" = "harmony" ] \
    && pass "ditto.xattr_preserved" || fail "ditto.xattr_preserved"

# Also test ditto CPIO mode (preserves hardlink inodes)
ditto -c -z --keepParent "$W/Demo.app" "$W/Demo.cpio.gz" \
    && mkdir -p "$W/ditto-cpio" \
    && ditto -x -z "$W/Demo.cpio.gz" "$W/ditto-cpio" \
    && [ "$(stat -f %i "$W/ditto-cpio/Demo.app/Contents/MacOS/Demo")" = "$(stat -f %i "$W/ditto-cpio/Demo.app/Contents/MacOS/DemoHard")" ] \
    && pass "ditto.cpio_hardlink_inode_preserved" || fail "ditto.cpio_hardlink_inode_preserved"

echo "=== P8-PKG-1-GUEST: 3. pkgbuild + productbuild + xar + lsbom + mkbom ==="
mkdir -p "$W/root1/usr/local/bin" "$W/scripts1" "$W/root2/usr/local/share" "$W/res"
printf '#!/bin/sh\necho comp1\n' > "$W/root1/usr/local/bin/tool"
chmod 755 "$W/root1/usr/local/bin/tool"
ln "$W/root1/usr/local/bin/tool" "$W/root1/usr/local/bin/tool-hl"
ln -s tool "$W/root1/usr/local/bin/tool-sl"
xattr -w com.eden.tool "ok" "$W/root1/usr/local/bin/tool"
printf '#!/bin/sh\nexit 0\n' > "$W/scripts1/preinstall"
printf '#!/bin/sh\nexit 0\n' > "$W/scripts1/postinstall"
chmod 755 "$W/scripts1/preinstall" "$W/scripts1/postinstall"
echo "component-two-data" > "$W/root2/usr/local/share/comp2.txt"
echo "Welcome to EdenOS" > "$W/res/welcome.txt"

pkgbuild --root "$W/root1" --identifier org.edenos.comp1 --version 1.2.3 \
    --install-location / --scripts "$W/scripts1" --compression latest "$W/comp1.pkg" \
    && pass "pkgbuild.comp1_latest_pbzx" || fail "pkgbuild.comp1_latest_pbzx"

pkgbuild --root "$W/root2" --identifier org.edenos.comp2 --version 1.2.3 \
    --install-location / --compression legacy "$W/comp2.pkg" \
    && pass "pkgbuild.comp2_legacy_gzip" || fail "pkgbuild.comp2_legacy_gzip"

productbuild --package "$W/comp1.pkg" --package "$W/comp2.pkg" \
    --resources "$W/res" "$W/product.pkg" \
    && pass "productbuild.dist_pkg" || fail "productbuild.dist_pkg"

# Verify xar --dump-toc produces valid XML TOC for both component and distribution pkgs
xar --dump-toc="$W/comp1-toc.xml" -f "$W/comp1.pkg" \
    && grep -q "<name>Bom</name>" "$W/comp1-toc.xml" \
    && grep -q "<name>Payload</name>" "$W/comp1-toc.xml" \
    && grep -q "<name>PackageInfo</name>" "$W/comp1-toc.xml" \
    && grep -q "<name>Scripts</name>" "$W/comp1-toc.xml" \
    && pass "xar.dump_toc_component_pkg" || fail "xar.dump_toc_component_pkg"

xar --dump-toc="$W/product-toc.xml" -f "$W/product.pkg" \
    && grep -q "<name>Distribution</name>" "$W/product-toc.xml" \
    && grep -q "<name>comp1.pkg</name>" "$W/product-toc.xml" \
    && grep -q "<name>comp2.pkg</name>" "$W/product-toc.xml" \
    && grep -q "<name>welcome.txt</name>" "$W/product-toc.xml" \
    && pass "xar.dump_toc_product_pkg" || fail "xar.dump_toc_product_pkg"

# Extract comp1.pkg via xar and verify Bom via lsbom -fls and lsbom -p fMUGs
mkdir -p "$W/comp1-xar"
(cd "$W/comp1-xar" && xar -xf "$W/comp1.pkg") \
    && [ -f "$W/comp1-xar/Bom" ] \
    && pass "xar.extract_comp1_pkg" || fail "xar.extract_comp1_pkg"

FLS=$(lsbom -fls "$W/comp1-xar/Bom")
echo "$FLS" | grep -q "./usr/local/bin/tool" \
    && echo "$FLS" | grep -q "./usr/local/bin/tool-hl" \
    && echo "$FLS" | grep -q "./usr/local/bin/tool-sl" \
    && pass "lsbom.fls_exact_paths" || fail "lsbom.fls_exact_paths"

FMUGS=$(lsbom -p fMUGs "$W/comp1-xar/Bom")
echo "$FMUGS" | grep -q "./usr/local/bin/tool	-rwxr-xr-x" \
    && echo "$FMUGS" | grep -q "./usr/local/bin/tool-sl	lrwxr-xr-x" \
    && pass "lsbom.p_fMUGs_modes_sizes" || fail "lsbom.p_fMUGs_modes_sizes"

# Verify CRC-32 matches exact POSIX cksum of "#!/bin/sh\necho comp1\n" (1514343211)
BOM_CRC=$(lsbom -p fc "$W/comp1-xar/Bom" | awk '$1=="./usr/local/bin/tool"{print $2}')
REF_CRC="1514343211"
[ -n "$BOM_CRC" ] && [ "$BOM_CRC" = "$REF_CRC" ] \
    && pass "lsbom.crc32_matches_cksum ($BOM_CRC)" || fail "lsbom.crc32_matches_cksum (bom=$BOM_CRC ref=$REF_CRC)"

# Standalone mkbom round-trip
mkbom -u 0 -g 0 "$W/root2" "$W/root2.bom" \
    && lsbom -fls "$W/root2.bom" | grep -q "./usr/local/share/comp2.txt" \
    && pass "mkbom.standalone_roundtrip" || fail "mkbom.standalone_roundtrip"

echo "=== P8-PKG-1-GUEST: 4. Streaming pbzx+xz extraction of real macOS .pkg (< 32 MiB RSS) ==="
/usr/local/bin/HB-P8-PKG-1-probe /usr/local/share/p8-pkg-1-host.pkg
PRC=$?
if [ "$PRC" -ne 0 ]; then
    fail "probe.rc=$PRC"
fi

# Check zero crash corpses
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-PKG-1-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" != "0" ]; then
    FAILS=$((FAILS + 1))
fi

echo "P8-PKG-1-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-PKG-1-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-pkg-1-gate.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"
    mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    stage_guest_cmds "$_sys"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_sys" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    release_lock

    echo "=== [$_arch] Cold-booting QEMU ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
    ]

argv += [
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
timeout_s = 240 if arch == "arm64" else 480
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
                p.stdin.write(b"sh /usr/local/share/p8-pkg-1-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-PKG-1-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    grep -E "PASS:|FAIL:|P8-PKG-1-GUEST|GATE-OK|=== HB-P8-PKG-1-probe" "$_out/serial.log" || true

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-PKG-1-GATE PASS ==="
}

build_host_fixture

for a in $ARCHES; do
    build_arch "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-PKG-1-GATE-ALL-PASS"

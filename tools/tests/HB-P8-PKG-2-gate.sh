#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-PKG-2-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) cold-boot verification gate
# for P8-PKG-2:
#   - LaunchServices UTI registration (pkg/mpkg) rebuilt & staged dual-arch
#   - PrivateFrameworks/PackageKit.framework (arm64 + amd64, isolated sysroots)
#   - /usr/sbin/installer + /usr/sbin/pkgutil (+ /usr/bin/pkgutil -> ../sbin/pkgutil)
#   - Distribution JS (JavaScriptCore) + ChoiceChangesXML + preinstall/postinstall env + LSRegisterURL
#   - Atomic rollback on preinstall/mid-install failure (original file restored, 0 receipts)
#   - FREEDOM + OpenSSL 3.5 CMS signature verification (unsigned + self-signed)
#   - Homebrew Cask compatibility sequence (--pkgs, --pkg-info-plist, --files, --expand-full, --uninstall, --forget)
#   - Sparkle auto-update compatibility probe (ditto -x -k, tar -xJf, xattr -d, atomic .app swap, installer)
#
# Usage:
#   sh tools/tests/HB-P8-PKG-2-gate.sh [--arch arm64|amd64|both]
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
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-PKG-2}"
HOST_REF="$ROOT/tools/tests/HB-P8-PKG-2-host-ref.txt"
mkdir -p "$OUT_BASE" "$COORD"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-PKG-2 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

capture_host_ref() {
    echo "=== [host] Capturing real macOS /usr/sbin/pkgutil reference schemas ==="
    _sample_id=$(/usr/sbin/pkgutil --pkgs | head -n 1 || true)
    _hroot="$OUT_BASE/host-sig-root"
    _hpkg="$OUT_BASE/host-unsigned.pkg"
    rm -rf "$_hroot" "$_hpkg"
    mkdir -p "$_hroot/usr/local/bin"
    printf '#!/bin/sh\necho hi\n' > "$_hroot/usr/local/bin/hello"
    chmod 755 "$_hroot/usr/local/bin/hello"
    /usr/bin/pkgbuild --root "$_hroot" --identifier org.edenos.host.ref --version 1.0 \
        --install-location / "$_hpkg" > /dev/null 2>&1 || true
    {
        echo "# HB-P8-PKG-2 host macOS reference output ($(date -u '+%Y-%m-%dT%H:%M:%SZ'))"
        if [ -n "$_sample_id" ]; then
            echo "## /usr/sbin/pkgutil --pkg-info $_sample_id"
            /usr/sbin/pkgutil --pkg-info "$_sample_id"
            echo "## /usr/sbin/pkgutil --pkg-info-plist $_sample_id"
            /usr/sbin/pkgutil --pkg-info-plist "$_sample_id"
        fi
        if [ -f "$_hpkg" ]; then
            echo "## /usr/sbin/pkgutil --check-signature host-unsigned.pkg"
            /usr/sbin/pkgutil --check-signature "$_hpkg" || true
        fi
    } > "$HOST_REF"
    echo "PASS [host] saved $HOST_REF"
}

check_hygiene() {
    _arch="$1"
    _sys="$2"
    _want="$3"
    echo "=== [$_arch] Binary hygiene check (lipo / otool -D / otool -L) ==="
    for rel in \
        System/Library/PrivateFrameworks/PackageKit.framework/Versions/A/PackageKit \
        usr/sbin/installer \
        usr/sbin/pkgutil \
        System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices \
        System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices \
        usr/local/bin/HB-P8-PKG-2-probe; do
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
        _leaks=$( { otool -D "$f" | tail -n +2; otool -L "$f" | tail -n +2; } | grep -E "/opt/homebrew|/usr/local|/Users/" || true )
        if [ -n "$_leaks" ]; then
            echo "FAIL [$_arch] host/local path leak in $f: $_leaks" >&2
            exit 1
        fi
    done

    _pkid=$(otool -D "$_sys/System/Library/PrivateFrameworks/PackageKit.framework/Versions/A/PackageKit" | tail -n 1)
    if [ "$_pkid" != "/System/Library/PrivateFrameworks/PackageKit.framework/Versions/A/PackageKit" ]; then
        echo "FAIL [$_arch] PackageKit install_name=$_pkid" >&2
        exit 1
    fi

    _lsid=$(otool -D "$_sys/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices" | tail -n 1)
    if [ "$_lsid" != "/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices" ]; then
        echo "FAIL [$_arch] LaunchServices install_name=$_lsid" >&2
        exit 1
    fi

    if [ ! -L "$_sys/usr/bin/pkgutil" ]; then
        echo "FAIL [$_arch] /usr/bin/pkgutil is not a symlink" >&2
        exit 1
    fi
    _link=$(readlink "$_sys/usr/bin/pkgutil")
    if [ "$_link" != "../sbin/pkgutil" ]; then
        echo "FAIL [$_arch] /usr/bin/pkgutil -> $_link (want ../sbin/pkgutil)" >&2
        exit 1
    fi

    echo "PASS [$_arch] hygiene.all_binaries_clean (arch=$_want, 0 leaks, /usr/bin/pkgutil -> ../sbin/pkgutil)"
}

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _tr="aarch64-apple-darwin19"; _want="arm64"; _extra=""
        _sys="$BUILD/sysroot-arm64"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        [ -d "$_sdk" ] || _sdk="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        _tr="x86_64-apple-darwin19"; _want="x86_64"; _extra="-mno-avx -mno-avx2"
        _sys="$BUILD/sysroot-amd64"
        _sdk="$ROOT/out/amd64-sdk"
    fi

    _tmp="$OUT_BASE/build-$_arch"
    rm -rf "$_tmp" && mkdir -p "$_tmp"

    _cc="-target $_tr --sysroot=$_sdk -I$_sys/usr/include -O2 -Wall -Wno-deprecated-declarations -Wno-unused-parameter -Wno-nullability-completeness $_extra"
    _ld="-target $_tr --sysroot=$_sdk -L$_sys/usr/lib -L$_sdk/usr/lib -F$_sys/System/Library/Frameworks -F$_sys/System/Library/PrivateFrameworks $_extra"

    echo "=== [$_arch] Rebuilding LaunchServices (LSRegistry.c + LSIconCache.c) ==="
    _ls_dir="$ROOT/Frameworks/CoreServices/LaunchServices"
    "$CLANG" $_cc -fPIC -I"$_ls_dir" -I"$ROOT/Frameworks/CoreServices" \
        -F"$_sys/System/Library/Frameworks" \
        -c "$_ls_dir/LSRegistry.c" -o "$_tmp/LSRegistry.o"
    "$CLANG" $_cc -fPIC -I"$_ls_dir" -I"$ROOT/Frameworks/CoreServices" \
        -F"$_sys/System/Library/Frameworks" \
        -c "$_ls_dir/LSIconCache.c" -o "$_tmp/LSIconCache.o"
    "$CLANG" $_ld -dynamiclib \
        -install_name /System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices \
        -compatibility_version 1.0.0 -current_version 1141.1.0 \
        "$_tmp/LSRegistry.o" "$_tmp/LSIconCache.o" \
        -framework CoreFoundation -lSystem \
        -o "$_tmp/LaunchServices"

    _ls_dst_sys="$_sys/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"
    _ls_dst_sdk="$_sdk/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"
    install -d "$(dirname "$_ls_dst_sys")"
    install -m 755 "$_tmp/LaunchServices" "$_ls_dst_sys"
    if [ -d "$(dirname "$_ls_dst_sdk")" ]; then
        install -m 755 "$_tmp/LaunchServices" "$_ls_dst_sdk"
    fi

    echo "=== [$_arch] Building PrivateFrameworks/PackageKit.framework ==="
    _pk_src="$ROOT/PrivateFrameworks/PackageKit"
    _pk_objs=""
    for m in PKArchive.m PKPayloadStreamer.m PKSignatureVerifier.m PKDistribution.m PKReceipt.m PKInstallClient.m; do
        _b=$(basename "$m" .m)
        "$CLANG" $_cc -fPIC -fobjc-arc -fblocks \
            -I"$_pk_src" \
            -I"$ROOT/Frameworks/CoreServices/LaunchServices" \
            -I"$ROOT/Libraries/libxml2/include" \
            -I"$ROOT/contrib/libarchive/libarchive" \
            -I"$ROOT/Libraries/zlib" \
            -F"$_sys/System/Library/Frameworks" \
            -c "$_pk_src/$m" -o "$_tmp/$_b.o"
        _pk_objs="$_pk_objs $_tmp/$_b.o"
    done

    _fw="$_tmp/PackageKit.framework"
    mkdir -p "$_fw/Versions/A/Headers" "$_fw/Versions/A/Resources"
    "$CLANG" $_ld -dynamiclib \
        -install_name /System/Library/PrivateFrameworks/PackageKit.framework/Versions/A/PackageKit \
        -compatibility_version 1.0.0 -current_version 1.0.0 \
        $_pk_objs \
        -L"$_sys/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Libraries" \
        -framework Foundation -framework CoreFoundation -framework CoreServices -framework JavaScriptCore \
        -lJavaScriptCore -lxar -lbom -larchive -lxml2 -llzma -lz -lcrypto -lobjc -lSystem \
        -o "$_fw/Versions/A/PackageKit"

    cp -f "$_pk_src/"*.h "$_fw/Versions/A/Headers/"
    cp -f "$_pk_src/Info.plist" "$_fw/Versions/A/Resources/Info.plist"
    ln -sfn A "$_fw/Versions/Current"
    ln -sfn Versions/Current/PackageKit "$_fw/PackageKit"
    ln -sfn Versions/Current/Headers "$_fw/Headers"
    ln -sfn Versions/Current/Resources "$_fw/Resources"

    for _base in "$_sys" "$_sdk"; do
        mkdir -p "$_base/System/Library/PrivateFrameworks"
        rm -rf "$_base/System/Library/PrivateFrameworks/PackageKit.framework"
        cp -Rf "$_fw" "$_base/System/Library/PrivateFrameworks/PackageKit.framework"
    done

    echo "=== [$_arch] Building /usr/sbin/installer, /usr/sbin/pkgutil (+ /usr/bin/pkgutil symlink), probe ==="
    install -d "$_sys/usr/sbin" "$_sys/usr/bin" "$_sys/usr/local/bin" "$_sys/usr/local/share" "$_sys/var/db/receipts"

    "$CLANG" $_cc -fobjc-arc -fblocks \
        -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
        -o "$_sys/usr/sbin/installer" "$ROOT/BSD/usr.sbin/installer/installer.m" \
        $_ld -framework PackageKit -framework Foundation -framework CoreFoundation -lobjc

    "$CLANG" $_cc -fobjc-arc -fblocks \
        -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
        -o "$_sys/usr/sbin/pkgutil" "$ROOT/BSD/usr.sbin/pkgutil/pkgutil.m" \
        $_ld -framework PackageKit -framework Foundation -framework CoreFoundation -lxar -lbom -lobjc

    ln -sfn ../sbin/pkgutil "$_sys/usr/bin/pkgutil"

    "$CLANG" $_cc -fobjc-arc -fblocks \
        -F"$_sys/System/Library/Frameworks" -F"$_sys/System/Library/PrivateFrameworks" \
        -I"$ROOT/Frameworks/CoreServices/LaunchServices" \
        -o "$_sys/usr/local/bin/HB-P8-PKG-2-probe" "$ROOT/tools/tests/HB-P8-PKG-2-probe.m" \
        $_ld -framework PackageKit -framework CoreServices -framework Foundation -framework CoreFoundation -lxar -lcrypto -lobjc

    chmod 755 "$_sys/usr/sbin/installer" "$_sys/usr/sbin/pkgutil" "$_sys/usr/local/bin/HB-P8-PKG-2-probe"

    check_hygiene "$_arch" "$_sys" "$_want"
}

stage_guest_cmds() {
    _sys="$1"
    mkdir -p "$_sys/usr/local/share" "$_sys/var/db/receipts"
    openssl req -x509 -newkey rsa:2048 -nodes \
        -keyout "$_sys/usr/local/share/p8-pkg-2-dev.key" \
        -out "$_sys/usr/local/share/p8-pkg-2-dev.crt" -days 365 \
        -subj "/CN=EdenOS Test Developer/O=EdenOS Project/OU=PKG2TEAM" >/dev/null 2>&1
    openssl x509 -in "$_sys/usr/local/share/p8-pkg-2-dev.crt" -noout -fingerprint -sha256 \
        | sed 's/^.*=//; s/:/ /g' > "$_sys/usr/local/share/p8-pkg-2-dev.fp"
    cat > "$_sys/usr/local/share/p8-pkg-2-gate.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; FAILS=$((FAILS + 1)); }

W=/tmp/p8-pkg-2-guest
rm -rf "$W" && mkdir -p "$W"
mkdir -p /var/db/receipts /Applications /usr/local/bin

echo "=== P8-PKG-2-GUEST: 1. Distribution JS + ChoiceChangesXML + Scripts + LSRegisterURL ==="
# Component 1: installs /Applications/Pkg2Demo.app + /usr/local/bin/pkg2-c1 + preinstall/postinstall
mkdir -p "$W/c1root/Applications/Pkg2Demo.app/Contents/MacOS" "$W/c1root/usr/local/bin" "$W/c1scripts"
cat > "$W/c1root/Applications/Pkg2Demo.app/Contents/Info.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleIdentifier</key><string>org.edenos.pkg2.demoapp</string>
  <key>CFBundleName</key><string>Pkg2Demo</string>
  <key>CFBundleExecutable</key><string>Pkg2Demo</string>
  <key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
PLIST
printf '#!/bin/sh\necho demo-app-ok\n' > "$W/c1root/Applications/Pkg2Demo.app/Contents/MacOS/Pkg2Demo"
chmod 755 "$W/c1root/Applications/Pkg2Demo.app/Contents/MacOS/Pkg2Demo"
printf '#!/bin/sh\necho comp1-ok\n' > "$W/c1root/usr/local/bin/pkg2-c1"
chmod 755 "$W/c1root/usr/local/bin/pkg2-c1"

cat > "$W/c1scripts/preinstall" << 'SH'
#!/bin/sh
{
  echo "SCRIPT=preinstall"
  echo "ARG1=$1"
  echo "ARG2=$2"
  echo "ARG3=$3"
  echo "ARG4=$4"
  echo "PACKAGE_PATH=$PACKAGE_PATH"
  echo "INSTALLER_TEMP=$INSTALLER_TEMP"
  echo "DSTROOT=$DSTROOT"
  echo "DSTVOLUME=$DSTVOLUME"
  echo "TARGET_VOLUME=$TARGET_VOLUME"
  echo "COMMAND_LINE_INSTALL=$COMMAND_LINE_INSTALL"
} > /tmp/p8-pkg-2-guest/preinstall.env
exit 0
SH
cat > "$W/c1scripts/postinstall" << 'SH'
#!/bin/sh
echo "postinstall-ran:$DSTROOT:$COMMAND_LINE_INSTALL" > /tmp/p8-pkg-2-guest/postinstall.env
exit 0
SH
chmod 755 "$W/c1scripts/preinstall" "$W/c1scripts/postinstall"

# Component 2: optional component that we will deselect via ChoiceChangesXML
mkdir -p "$W/c2root/usr/local/bin"
printf '#!/bin/sh\necho comp2-should-not-install\n' > "$W/c2root/usr/local/bin/pkg2-c2"
chmod 755 "$W/c2root/usr/local/bin/pkg2-c2"

pkgbuild --root "$W/c1root" --identifier org.edenos.pkg2.comp1 --version 2.1.0 \
    --install-location / --scripts "$W/c1scripts" "$W/comp1.pkg" \
    && pkgbuild --root "$W/c2root" --identifier org.edenos.pkg2.comp2 --version 2.1.0 \
    --install-location / "$W/comp2.pkg" \
    && pass "build.two_component_pkgs" || fail "build.two_component_pkgs"

cat > "$W/Distribution.xml" << 'XML'
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="1">
    <title>EdenOS Pkg2 Suite</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <installation-check script="pm_install_check();"/>
    <script>
    function pm_install_check() {
        var ver = system.version.ProductVersion;
        var mach = system.sysctl("hw.machine");
        var cmp = system.compareVersions(ver, "10.0");
        var kb = my.target.availableKilobytes;
        if (!ver || !mach || cmp &lt; 0 || kb &lt;= 0) {
            my.result.type = "Fatal";
            my.result.title = "Incompatible";
            my.result.message = "ver=" + ver + " mach=" + mach + " cmp=" + cmp + " kb=" + kb;
            return false;
        }
        return true;
    }
    </script>
    <choices-outline>
        <line choice="choice_comp1"/>
        <line choice="choice_comp2"/>
    </choices-outline>
    <choice id="choice_comp1" title="Core Component" visible="true" start_selected="true">
        <pkg-ref id="org.edenos.pkg2.comp1"/>
    </choice>
    <choice id="choice_comp2" title="Optional Component" visible="true" start_selected="true">
        <pkg-ref id="org.edenos.pkg2.comp2"/>
    </choice>
    <pkg-ref id="org.edenos.pkg2.comp1" version="2.1.0" auth="root">#comp1.pkg</pkg-ref>
    <pkg-ref id="org.edenos.pkg2.comp2" version="2.1.0" auth="root">#comp2.pkg</pkg-ref>
</installer-gui-script>
XML

productbuild --distribution "$W/Distribution.xml" \
    --package "$W/comp1.pkg" --package "$W/comp2.pkg" \
    "$W/suite.pkg" \
    && pass "build.distribution_pkg_with_js" || fail "build.distribution_pkg_with_js"

# Show ChoiceChangesXML
/usr/sbin/installer -pkg "$W/suite.pkg" -target / -showChoiceChangesXML > "$W/shown-choices.plist" \
    && grep -q "choice_comp1" "$W/shown-choices.plist" \
    && grep -q "choice_comp2" "$W/shown-choices.plist" \
    && pass "installer.showChoiceChangesXML" || fail "installer.showChoiceChangesXML"

# Deselect choice_comp2 via ChoiceChangesXML
cat > "$W/deselect-c2.plist" << 'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<array>
    <dict>
        <key>choiceIdentifier</key><string>choice_comp2</string>
        <key>choiceAttribute</key><string>selected</string>
        <key>attributeSetting</key><integer>0</integer>
    </dict>
</array>
</plist>
PLIST

rm -f /usr/local/bin/pkg2-c1 /usr/local/bin/pkg2-c2
rm -rf /Applications/Pkg2Demo.app

/usr/sbin/installer -pkg "$W/suite.pkg" -target / -verboseR -applyChoiceChangesXML "$W/deselect-c2.plist" > "$W/inst.out" 2>&1 \
    && grep -q "installer:PHASE:" "$W/inst.out" \
    && grep -q "installer:%" "$W/inst.out" \
    && pass "installer.dist_js_verboseR_applyChoiceChanges" || fail "installer.dist_js_verboseR_applyChoiceChanges"

[ -x /usr/local/bin/pkg2-c1 ] && [ ! -e /usr/local/bin/pkg2-c2 ] \
    && pass "installer.only_selected_component_installed" || fail "installer.only_selected_component_installed"

# Verify preinstall/postinstall argv & env vars
grep -q "ARG1=$W/suite.pkg" "$W/preinstall.env" \
    && grep -q "ARG2=/" "$W/preinstall.env" \
    && grep -q "ARG3=/" "$W/preinstall.env" \
    && grep -q "ARG4=/" "$W/preinstall.env" \
    && grep -q "PACKAGE_PATH=$W/suite.pkg" "$W/preinstall.env" \
    && grep -q "INSTALLER_TEMP=" "$W/preinstall.env" \
    && grep -q "DSTROOT=/" "$W/preinstall.env" \
    && grep -q "DSTVOLUME=/" "$W/preinstall.env" \
    && grep -q "TARGET_VOLUME=/" "$W/preinstall.env" \
    && grep -q "COMMAND_LINE_INSTALL=1" "$W/preinstall.env" \
    && grep -q "postinstall-ran:/:1" "$W/postinstall.env" \
    && pass "installer.scripts_exact_argv_and_env" || fail "installer.scripts_exact_argv_and_env"

# Verify LSRegisterURL + pkg/mpkg UTI via probe
/usr/local/bin/HB-P8-PKG-2-probe org.edenos.pkg2.demoapp || fail "probe.launchservices_uti"

echo "=== P8-PKG-2-GUEST: 2. Atomic Rollback Test (preinstall exit 1 + postinstall exit 1) ==="
echo "ORIGINAL-SENTINEL-CONTENT" > /usr/local/bin/rollback-target.txt
mkdir -p "$W/rbroot/usr/local/bin" "$W/rbscripts"
echo "OVERWRITTEN-BAD-CONTENT" > "$W/rbroot/usr/local/bin/rollback-target.txt"
echo "NEW-BAD-FILE" > "$W/rbroot/usr/local/bin/rollback-new.txt"
printf '#!/bin/sh\nexit 1\n' > "$W/rbscripts/preinstall"
chmod 755 "$W/rbscripts/preinstall"
pkgbuild --root "$W/rbroot" --identifier org.edenos.pkg2.rollback.pre --version 1.0 \
    --install-location / --scripts "$W/rbscripts" "$W/rb-pre.pkg" >/dev/null

if /usr/sbin/installer -pkg "$W/rb-pre.pkg" -target / >/dev/null 2>&1; then
    fail "rollback.preinstall_should_fail"
else
    [ "$(cat /usr/local/bin/rollback-target.txt)" = "ORIGINAL-SENTINEL-CONTENT" ] \
        && [ ! -e /usr/local/bin/rollback-new.txt ] \
        && [ ! -e /var/db/receipts/org.edenos.pkg2.rollback.pre.plist ] \
        && pass "rollback.preinstall_restored_and_zero_receipts" || fail "rollback.preinstall_restored_and_zero_receipts"
fi

# Also test mid-install/postinstall failure rollback (after overwriting file!)
mkdir -p "$W/rbscripts2"
printf '#!/bin/sh\nexit 1\n' > "$W/rbscripts2/postinstall"
chmod 755 "$W/rbscripts2/postinstall"
pkgbuild --root "$W/rbroot" --identifier org.edenos.pkg2.rollback.post --version 1.0 \
    --install-location / --scripts "$W/rbscripts2" "$W/rb-post.pkg" >/dev/null

if /usr/sbin/installer -pkg "$W/rb-post.pkg" -target / >/dev/null 2>&1; then
    fail "rollback.postinstall_should_fail"
else
    [ "$(cat /usr/local/bin/rollback-target.txt)" = "ORIGINAL-SENTINEL-CONTENT" ] \
        && [ ! -e /usr/local/bin/rollback-new.txt ] \
        && [ ! -e /var/db/receipts/org.edenos.pkg2.rollback.post.plist ] \
        && pass "rollback.overwrite_restored_and_zero_receipts" || fail "rollback.overwrite_restored_and_zero_receipts"
fi
rm -f /usr/local/bin/rollback-target.txt

echo "=== P8-PKG-2-GUEST: 3. FREEDOM + OpenSSL 3.5 CMS Signature Test ==="
mkdir -p "$W/unsroot/usr/local/bin"
printf '#!/bin/sh\necho unsigned-ok\n' > "$W/unsroot/usr/local/bin/pkg2-unsigned"
chmod 755 "$W/unsroot/usr/local/bin/pkg2-unsigned"
pkgbuild --root "$W/unsroot" --identifier org.edenos.pkg2.unsigned --version 1.0 \
    --install-location / "$W/unsigned.pkg" >/dev/null

/usr/sbin/pkgutil --check-signature "$W/unsigned.pkg" > "$W/sig-uns.txt" \
    && grep -q "package is unsigned" "$W/sig-uns.txt" \
    && pass "sig.unsigned_reported" || fail "sig.unsigned_reported"

# Install unsigned pkg WITHOUT -allowUntrusted (FREEDOM invariant)
/usr/sbin/installer -pkg "$W/unsigned.pkg" -target / >/dev/null 2>&1 \
    && [ -x /usr/local/bin/pkg2-unsigned ] \
    && pass "freedom.unsigned_installs_without_allowUntrusted" || fail "freedom.unsigned_installs_without_allowUntrusted"

# Sign via productbuild --cert/--key using staged RSA-2048 self-signed cert/key
REF_FP=$(cat /usr/local/share/p8-pkg-2-dev.fp)

mkdir -p "$W/sigroot/usr/local/bin"
printf '#!/bin/sh\necho signed-ok\n' > "$W/sigroot/usr/local/bin/pkg2-signed"
chmod 755 "$W/sigroot/usr/local/bin/pkg2-signed"
pkgbuild --root "$W/sigroot" --identifier org.edenos.pkg2.signed --version 1.0 \
    --install-location / "$W/signed-comp.pkg" >/dev/null
productbuild --package "$W/signed-comp.pkg" "$W/signed-unsigned.pkg" >/dev/null
/usr/sbin/pkgutil --expand "$W/signed-unsigned.pkg" "$W/signed-exp" >/dev/null
/usr/local/bin/HB-P8-PKG-2-probe --sign-dir "$W/signed-exp" /usr/local/share/p8-pkg-2-dev.crt /usr/local/share/p8-pkg-2-dev.key "$W/signed.pkg"

/usr/sbin/pkgutil --check-signature "$W/signed.pkg" > "$W/sig-cms.txt" \
    && grep -q "EdenOS Test Developer" "$W/sig-cms.txt" \
    && grep -q "$REF_FP" "$W/sig-cms.txt" \
    && pass "sig.cms_cn_and_sha256_verified" || fail "sig.cms_cn_and_sha256_verified"

/usr/sbin/installer -pkg "$W/signed.pkg" -target / >/dev/null 2>&1 \
    && [ -x /usr/local/bin/pkg2-signed ] \
    && pass "freedom.self_signed_cms_installs_cleanly" || fail "freedom.self_signed_cms_installs_cleanly"

echo "=== P8-PKG-2-GUEST: 4. Homebrew Cask Compatibility Sequence ==="
mkdir -p "$W/hb1root/usr/local/bin" "$W/hb2root/usr/local/bin"
printf '#!/bin/sh\necho hb1\n' > "$W/hb1root/usr/local/bin/hb-tool-1"
printf '#!/bin/sh\necho hb2\n' > "$W/hb2root/usr/local/bin/hb-tool-2"
chmod 755 "$W/hb1root/usr/local/bin/hb-tool-1" "$W/hb2root/usr/local/bin/hb-tool-2"

pkgbuild --root "$W/hb1root" --identifier org.edenos.hb.one --version 3.1.4 \
    --install-location / "$W/hb1.pkg" >/dev/null
pkgbuild --root "$W/hb2root" --identifier org.edenos.hb.two --version 3.1.5 \
    --install-location / "$W/hb2.pkg" >/dev/null

/usr/sbin/installer -pkg "$W/hb1.pkg" -target / >/dev/null \
    && /usr/sbin/installer -pkg "$W/hb2.pkg" -target / >/dev/null \
    && pass "homebrew.install_two_shared_dir_pkgs" || fail "homebrew.install_two_shared_dir_pkgs"

# Check /usr/bin/pkgutil symlink works identically to /usr/sbin/pkgutil
/usr/bin/pkgutil --pkgs='org\.edenos\.hb\..*' > "$W/hb-pkgs.txt" \
    && grep -q "org.edenos.hb.one" "$W/hb-pkgs.txt" \
    && grep -q "org.edenos.hb.two" "$W/hb-pkgs.txt" \
    && pass "homebrew.pkgutil_pkgs_regex_via_symlink" || fail "homebrew.pkgutil_pkgs_regex_via_symlink"

/usr/sbin/pkgutil --pkg-info-plist org.edenos.hb.one > "$W/hb1-info.plist" \
    && grep -q "<key>pkgid</key>" "$W/hb1-info.plist" \
    && grep -q "<key>pkg-version</key>" "$W/hb1-info.plist" \
    && grep -q "<key>volume</key>" "$W/hb1-info.plist" \
    && grep -q "<key>install-location</key>" "$W/hb1-info.plist" \
    && grep -q "<key>install-time</key>" "$W/hb1-info.plist" \
    && pass "homebrew.pkg_info_plist_exact_keys" || fail "homebrew.pkg_info_plist_exact_keys"

/usr/sbin/pkgutil --files org.edenos.hb.one | grep -q "usr/local/bin/hb-tool-1" \
    && /usr/sbin/pkgutil --only-files --files org.edenos.hb.one | grep -q "usr/local/bin/hb-tool-1" \
    && pass "homebrew.pkgutil_files_and_only_files" || fail "homebrew.pkgutil_files_and_only_files"

/usr/sbin/pkgutil --expand-full "$W/hb1.pkg" "$W/hb1-expanded" \
    && [ -x "$W/hb1-expanded/Payload/usr/local/bin/hb-tool-1" ] \
    && pass "homebrew.pkgutil_expand_full" || fail "homebrew.pkgutil_expand_full"

# Safe uninstall hb1: must remove hb-tool-1, keep /usr/local/bin and hb-tool-2 intact!
/usr/sbin/pkgutil --uninstall org.edenos.hb.one >/dev/null \
    && [ ! -e /usr/local/bin/hb-tool-1 ] \
    && [ -d /usr/local/bin ] \
    && [ -x /usr/local/bin/hb-tool-2 ] \
    && [ ! -e /var/db/receipts/org.edenos.hb.one.plist ] \
    && pass "homebrew.pkgutil_safe_uninstall_preserves_shared_dir" || fail "homebrew.pkgutil_safe_uninstall_preserves_shared_dir"

# Forget hb2: must remove receipt while keeping hb-tool-2 intact!
/usr/sbin/pkgutil --forget org.edenos.hb.two >/dev/null \
    && [ -x /usr/local/bin/hb-tool-2 ] \
    && [ ! -e /var/db/receipts/org.edenos.hb.two.plist ] \
    && pass "homebrew.pkgutil_forget_leaves_files" || fail "homebrew.pkgutil_forget_leaves_files"

echo "=== P8-PKG-2-GUEST: 5. Sparkle Auto-Update Compatibility Probe ==="
mkdir -p "$W/sparkle/Old.app/Contents/MacOS" "$W/sparkle/New.app/Contents/MacOS"
printf '#!/bin/sh\necho v1\n' > "$W/sparkle/Old.app/Contents/MacOS/App"
printf '#!/bin/sh\necho v2\n' > "$W/sparkle/New.app/Contents/MacOS/App"
chmod 755 "$W/sparkle/Old.app/Contents/MacOS/App" "$W/sparkle/New.app/Contents/MacOS/App"

# ditto -c -k / -x -k + xattr -d com.apple.quarantine
ditto -c -k --keepParent "$W/sparkle/New.app" "$W/sparkle/New.zip" \
    && xattr -w com.apple.quarantine "0081;12345;Sparkle;" "$W/sparkle/New.zip" \
    && xattr -d com.apple.quarantine "$W/sparkle/New.zip" \
    && mkdir -p "$W/sparkle/unzipped" \
    && ditto -x -k "$W/sparkle/New.zip" "$W/sparkle/unzipped" \
    && [ "$("$W/sparkle/unzipped/New.app/Contents/MacOS/App")" = "v2" ] \
    && pass "sparkle.ditto_zip_and_quarantine_clear" || fail "sparkle.ditto_zip_and_quarantine_clear"

# tar -cJf / -xJf
tar -cJf "$W/sparkle/New.tar.xz" -C "$W/sparkle" New.app \
    && mkdir -p "$W/sparkle/untarred" \
    && tar -xJf "$W/sparkle/New.tar.xz" -C "$W/sparkle/untarred" \
    && [ "$("$W/sparkle/untarred/New.app/Contents/MacOS/App")" = "v2" ] \
    && pass "sparkle.tar_xJf_roundtrip" || fail "sparkle.tar_xJf_roundtrip"

# Atomic .app swap
mv "$W/sparkle/Old.app" "$W/sparkle/Old.app.bak" \
    && mv "$W/sparkle/untarred/New.app" "$W/sparkle/Old.app" \
    && rm -rf "$W/sparkle/Old.app.bak" \
    && [ "$("$W/sparkle/Old.app/Contents/MacOS/App")" = "v2" ] \
    && pass "sparkle.atomic_app_swap" || fail "sparkle.atomic_app_swap"

# Clean up test artifacts & check zero crash corpses
CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-PKG-2-GUEST crash_corpses=$CORPSES"
if [ "$CORPSES" != "0" ]; then
    FAILS=$((FAILS + 1))
fi

echo "P8-PKG-2-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-PKG-2-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_sys/usr/local/share/p8-pkg-2-gate.sh"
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
                p.stdin.write(b"sh /usr/local/share/p8-pkg-2-gate.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-PKG-2-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    echo "=== [$_arch] Guest Gate Output ==="
    grep -E "PASS:|FAIL:|P8-PKG-2-GUEST|GATE-OK|=== HB-P8-PKG-2-probe" "$_out/serial.log" || true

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
    echo "=== [$_arch] HB-P8-PKG-2-GATE PASS ==="
}

capture_host_ref

for a in $ARCHES; do
    build_arch "$a"
done

for a in $ARCHES; do
    run_gate "$a"
done

echo "HB-P8-PKG-2-GATE-ALL-PASS"

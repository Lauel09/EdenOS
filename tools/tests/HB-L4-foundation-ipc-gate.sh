#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L4-foundation-ipc-gate.sh -- Build/promote Foundation.framework under ../coord/buildlock
# and run a cold-boot BULKTEST 2-process Objective-C probe for NSDistributedNotificationCenter
# (live distnoted) and NSUserDefaults (live cfprefsd).
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BASE=$(CDPATH= cd -- "$ROOT/.." && pwd)
BUILD="$BASE/build"
COORD="$BASE/coord"
OUT="$BASE/out/HB-L4-foundation-ipc"
SYSROOT="$BUILD/sysroot-arm64"
OBJDIR="$BUILD/out/arm64-obj"
SDK="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"

mkdir -p "$OUT/stage" "$COORD" "$OBJDIR/tools"

BL=0
cleanup() {
	[ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
	_dl=$(( $(date +%s) + 600 ))
	until mkdir "$COORD/buildlock" 2>/dev/null; do
		_o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
		if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
			rm -rf "$COORD/buildlock"; continue
		fi
		[ "$(date +%s)" -lt "$_dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
		sleep 2
	done
	BL=1
	printf 'HB-L4-foundation-ipc %s %s\n' "$$" "$(date)" > "$COORD/buildlock/owner"
}

sha() { shasum -a 256 "$1" | awk '{print $1}'; }

# 1. Build & promote Foundation.framework into sysroot-arm64 and ravynOS-arm64.sdk
acquire_buildlock

_wrapdir="$OBJDIR/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin -isysroot "%s" -D__EDENOS__ -D__RAVYNOS__ -include os/availability.h -I"%s/Frameworks/Security/header_symlinks" -I"%s/Frameworks/Security/header_symlinks/macOS" "$@"\n' "$TC" "$SDK" "$ROOT" "$ROOT" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin -isysroot "%s" -D__EDENOS__ -D__RAVYNOS__ -include os/availability.h -I"%s/Frameworks/Security/header_symlinks" -I"%s/Frameworks/Security/header_symlinks/macOS" "$@"\n' "$TC" "$SDK" "$ROOT" "$ROOT" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
EDEN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"

RUN_MODE="${1:-}"
set --
export SUBDIR=""
for v in $VARS; do
	val=$(cd "$ROOT" && env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
	[ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" EDEN_SDKROOT="$SDK" \
	MAKEOBJDIRPREFIX="$OBJDIR" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
	TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" LD="$TC/usr/bin/ld64"

export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJDIR"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" EDEN_SDKROOT="$SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
unset MACOSX_DEPLOYMENT_TARGET

echo "HB-L4-foundation-ipc: 1/3 building & promoting Foundation.framework"
bmake -C "$ROOT/Frameworks/Foundation" -j4 "$@" all > "$OUT/build-Foundation.log" 2>&1 || {
	echo "FAIL: bmake Frameworks/Foundation failed (see $OUT/build-Foundation.log)" >&2
	tail -n 40 "$OUT/build-Foundation.log" >&2
	exit 1
}

F_SYS="$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
F_SDK="$SDK/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
WANT_ID="/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
GOT_ID=$(otool -D "$F_SYS" | tail -n 1)
[ "$GOT_ID" = "$WANT_ID" ] || { echo "FAIL: Foundation install_name=$GOT_ID want=$WANT_ID" >&2; exit 1; }
[ -f "$F_SDK" ] || { echo "FAIL: Foundation missing in SDK" >&2; exit 1; }
F_SHA=$(sha "$F_SYS")
[ "$F_SHA" = "$(sha "$F_SDK")" ] || { echo "FAIL: sysroot/SDK Foundation SHA mismatch" >&2; exit 1; }
echo "PROMOTED Foundation SHA-256: $F_SHA"

# 2. Compile 2-process Objective-C probe for arm64
echo "HB-L4-foundation-ipc: 2/3 compiling 2-process Objective-C probe"
"$_wrapdir/clang-arm64" -O2 -fobjc-arc -Wall -Wextra -Werror \
	-Wno-unused-parameter -Wno-nullability-completeness \
	-Wno-incompatible-sysroot -Wno-missing-method-return-type \
	--sysroot="$SDK" -mmacos-version-min=11.0 \
	--ld-path="$TC/usr/bin/ld64.lld" \
	-L"$SDK/usr/lib/system" -L"$SYSROOT/usr/lib" \
	-F"$SYSROOT/System/Library/Frameworks" \
	"$HERE/HB-L4-foundation-ipc-probe.m" \
	-o "$OUT/stage/HB-L4-foundation-ipc-probe" \
	-framework Foundation -framework CoreFoundation -lobjc -lSystem \
	> "$OUT/probe-build.log" 2>&1 || {
	echo "FAIL: probe compile failed (see $OUT/probe-build.log)" >&2
	cat "$OUT/probe-build.log" >&2
	exit 1
}
chmod 755 "$OUT/stage/HB-L4-foundation-ipc-probe"

rm -rf "$COORD/buildlock"; BL=0

# 3. Guest wrapper: confirm cfprefsd & distnoted live, then run 2-process probe
cat > "$OUT/stage/HB-L4-foundation-ipc-guest.sh" << 'EOF'
#!/bin/sh
set -eu
for d in cfprefsd distnoted; do
	i=0
	while [ $i -lt 40 ]; do
		if ps auxww 2>/dev/null | grep -v grep | grep -q "/usr/libexec/$d"; then
			break
		fi
		sleep 0.2
		i=$((i + 1))
	done
	if ! ps auxww 2>/dev/null | grep -v grep | grep -q "/usr/libexec/$d"; then
		echo "FAIL: daemon $d not live under launchd" >&2
		ps auxww >&2 || true
		exit 1
	fi
	echo "LIVE: /usr/libexec/$d"
done
exec /usr/local/bin/HB-L4-foundation-ipc-probe
EOF
chmod 755 "$OUT/stage/HB-L4-foundation-ipc-guest.sh"

# 4. Stage cold-boot BULKTEST request (warm: no)
REQ="$BASE/fleet/test-requests/HB-L4-foundation-ipc.md"
cat > "$REQ" << EOF
# HB-L4-foundation-ipc: NSDistributedNotificationCenter (distnoted) + NSUserDefaults (cfprefsd)

\`\`\`req
ready: yes
mode: serial
warm: no
timeout_s: 600
artifacts:
  System/Library/Frameworks/Foundation.framework/Versions/C/Foundation $F_SHA
  usr/local/bin/HB-L4-foundation-ipc-probe $(sha "$OUT/stage/HB-L4-foundation-ipc-probe") $OUT/stage/HB-L4-foundation-ipc-probe
  usr/local/bin/HB-L4-foundation-ipc-guest.sh $(sha "$OUT/stage/HB-L4-foundation-ipc-guest.sh") $OUT/stage/HB-L4-foundation-ipc-guest.sh
probes:
  /usr/local/bin/HB-L4-foundation-ipc-guest.sh => HB-L4-FOUNDATION-IPC-GATE ALL-PASS
\`\`\`
EOF

echo "HB-L4-foundation-ipc: 3/3 staged req=$REQ"
if [ "$RUN_MODE" = "--run" ]; then
	"$ROOT/tools/tests/req-run.sh" HB-L4-foundation-ipc --force
elif [ "$RUN_MODE" = "--dry" ]; then
	exec "$ROOT/tools/tests/req-run.sh" HB-L4-foundation-ipc --dry --force
fi

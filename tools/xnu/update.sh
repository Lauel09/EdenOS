#!/bin/sh
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=${XNU_BUILD_DIR:-$ROOT/../build}
URL=https://github.com/apple-oss-distributions/xnu
TAG=${1:?usage: update.sh <tag> [--rebase] [--no-build] [--file-req]}
shift
REBASE=0
DO_BUILD=1
FILE_REQ=0
for a in "$@"; do
  case "$a" in
    --rebase) REBASE=1 ;;
    --no-build) DO_BUILD=0 ;;
    --file-req) FILE_REQ=1 ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done
VENDOR=$BUILD/xnu-$TAG/src
WORK=$BUILD/xnu-$TAG/work
OBJ=$BUILD/xnu-$TAG/obj
if [ ! -d "$VENDOR/.git" ]; then
  mkdir -p "$BUILD/xnu-$TAG"
  git clone --depth 1 --branch "$TAG" "$URL" "$VENDOR"
fi
SHA=$(git -C "$VENDOR" rev-parse HEAD)
printf '%s %s\n' "$TAG" "$SHA" > "$ROOT/tools/xnu/base.txt"
if [ ! -d "$WORK/.git" ]; then
  git clone -q "$VENDOR" "$WORK"
fi
git -C "$WORK" checkout -q -f "$SHA"
git -C "$WORK" clean -q -fdx
SERIES=$ROOT/tools/xnu/patches/series
if [ -f "$SERIES" ]; then
  while read -r name; do
    [ -n "$name" ] || continue
    case "$name" in \#*) continue ;; esac
    dir=$ROOT/tools/xnu/patches/$name
    [ -d "$dir" ] || { echo "missing patch dir: $name" >&2; exit 1; }
    for p in "$dir"/*.patch; do
      [ -e "$p" ] || continue
      if ! git -C "$WORK" apply --3way "$p"; then
        echo "PATCH-FAILED $name $p" >&2
        [ "$REBASE" = 1 ] && exit 3
        exit 1
      fi
    done
  done < "$SERIES"
fi
if [ "$DO_BUILD" = 1 ]; then
  SDK=$(xcrun --show-sdk-path)
  TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr
  IIG=$TC/bin/iig
  [ -x "$IIG" ] || IIG=$(command -v iig || echo /bin/true)
  AVAIL=$ROOT/Developer/ravynOS.sdk/usr/local/libexec/availability.pl
  mkdir -p "$OBJ"
  VERSION=${TAG#xnu-}
  cd "$WORK"
  RC_DARWIN_KERNEL_VERSION="$VERSION" nice -n 10 gmake -j"${JOBS:-4}" \
    SDKROOT="$SDK" PLATFORM=MacOSX ARCH_CONFIGS=ARM64 KERNEL_CONFIGS=RELEASE \
    BUILD_LTO=0 BUILD_WERROR=0 DO_CTFMERGE=0 VERBOSE=NO \
    MIGCOM=/Library/Developer/CommandLineTools/usr/libexec/migcom MIG=/usr/bin/mig \
    IIG="$IIG" MIGCC=clang MAKE_SYMBOL_ALIASING="$ROOT/tools/xnu/symalias.sh" \
    AVAILABILITY_PL="$AVAIL" AVAILABILITY_PL_PATH="$AVAIL" \
    SRCROOT="$WORK" OBJROOT="$OBJ" DSTROOT="$BUILD/xnu-$TAG/dst" SYMROOT="$BUILD/xnu-$TAG/sym"
fi
if [ "$FILE_REQ" = 1 ]; then
  KERNEL=$OBJ/RELEASE_ARM64_VMAPPLE/kernel.release.vmapple
  [ -e "$KERNEL" ] || { echo "no kernel at $KERNEL" >&2; exit 1; }
  SHAK=$(shasum -a 256 "$KERNEL" | cut -d' ' -f1)
  mkdir -p "$ROOT/../fleet/test-requests"
  cat >> "$ROOT/../fleet/test-requests/K1.md" <<EOF

\`\`\`req
ready: yes
artifacts:
  System/Library/Kernels/kernel.release.vmapple $SHAK ../build/xnu-$TAG/obj/RELEASE_ARM64_VMAPPLE/kernel.release.vmapple
probes:
  uname -a => Darwin
\`\`\`
EOF
  echo "request appended: $SHAK"
fi

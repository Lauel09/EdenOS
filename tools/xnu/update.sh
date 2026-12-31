#!/bin/sh
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=${XNU_BUILD_DIR:-$ROOT/../build}
URL=https://github.com/apple-oss-distributions/xnu
TAG=${1:?usage: update.sh <tag> [--rebase] [--no-build] [--arch=ARCH] [--file-req] [--headers=SDKDIR]}
shift
REBASE=0
DO_BUILD=1
FILE_REQ=0
HEADERS=
ARCH=arm64
for a in "$@"; do
  case "$a" in
    --rebase) REBASE=1 ;;
    --no-build) DO_BUILD=0 ;;
    --arch=arm64 | --arch=x86_64) ARCH=${a#--arch=} ;;
    --file-req) FILE_REQ=1 ;;
    --headers=*) HEADERS=${a#--headers=} ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done
VENDOR=$BUILD/$TAG/src
WORK=$BUILD/$TAG/work
OBJ=$BUILD/$TAG/obj
DST=$BUILD/$TAG/dst
SYM=$BUILD/$TAG/sym
ARCH_VARS="ARCH_CONFIGS=ARM64 MACHINE_CONFIGS=QEMU_VIRT"
if [ "$ARCH" = x86_64 ]; then
  OBJ=$OBJ-x86_64 DST=$DST-x86_64 SYM=$SYM-x86_64
  ARCH_VARS="ARCH_CONFIGS=X86_64 MACHINE_CONFIGS=NONE"
fi
if [ ! -d "$VENDOR/.git" ]; then
  mkdir -p "$BUILD/$TAG"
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
  TC=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr
  IIG=$TC/bin/iig
  [ -x "$IIG" ] || IIG=$(command -v iig || echo /bin/true)
  AVAIL=$ROOT/Developer/EdenOS.sdk/usr/local/libexec/availability.pl
  mkdir -p "$OBJ"
  # The Darwin version that userland and the kext KPI dependencies compare
  # against: the one the present kernel reports.
  VERSION=$(sed -n 1p "$ROOT/Kernel/xnu/config/MasterVersion")
  cd "$WORK"
  xnu_make() { # DSTROOT [gmake target]
    dst=$1
    shift
    XNU_WORK="$WORK" EDEN_SDKROOT="$ROOT/Developer/EdenOS.sdk" \
    RC_DARWIN_KERNEL_VERSION="$VERSION" \
    KEXT_SYMBOLTOOL_REAL="$OBJ/SETUP/kextsymboltool/kextsymboltool" nice -n 10 gmake \
      MAKEJOBS=--jobs="${JOBS:-3}" \
      SDKROOT="$SDK" PLATFORM=MacOSX $ARCH_VARS KERNEL_CONFIGS=RELEASE \
      KEXT_CREATE_SYMBOL_SET="$ROOT/tools/xnu/kextsymboltool-filter.sh" \
      EDEN_EXPORT_FILTER="python3 -I $ROOT/tools/xnu/filter-exp.py $(xcrun -f nm)" \
      BUILD_LTO=0 BUILD_WERROR=0 DO_CTFMERGE=0 VERBOSE=NO \
      MIGCOM=/Library/Developer/CommandLineTools/usr/libexec/migcom MIG=/usr/bin/mig \
      IIG="$IIG" MIGCC=clang MAKE_SYMBOL_ALIASING="$ROOT/tools/xnu/symalias.sh" \
      AVAILABILITY_PL="$AVAIL" AVAILABILITY_PL_PATH="$AVAIL" \
      SRCROOT="$WORK" OBJROOT="$OBJ" DSTROOT="$dst" SYMROOT="$SYM" "$@"
  }
  xnu_make "$DST"
  # The installed headers, for building kexts against this kernel.
  [ -z "$HEADERS" ] || xnu_make "$HEADERS" installhdrs
fi
if [ "$FILE_REQ" = 1 ]; then
  KERNEL=$OBJ/RELEASE_ARM64_QEMU_VIRT/kernel.release.qemu_virt
  [ -e "$KERNEL" ] || { echo "no kernel at $KERNEL" >&2; exit 1; }
  SHAK=$(shasum -a 256 "$KERNEL" | cut -d' ' -f1)
  mkdir -p "$ROOT/../fleet/test-requests"
  cat >> "$ROOT/../fleet/test-requests/K1.md" <<EOF

\`\`\`req
ready: yes
artifacts:
  System/Library/Kernels/kernel.release.qemu_virt $SHAK ../build/xnu-$TAG/obj/RELEASE_ARM64_QEMU_VIRT/kernel.release.qemu_virt
probes:
  uname -a => Darwin
\`\`\`
EOF
  echo "request appended: $SHAK"
fi

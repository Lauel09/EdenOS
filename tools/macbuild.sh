#!/bin/sh
# macOS-aware driver for the BSD-make world build.
#
# `bmake world` works, but on a developer Mac it fails in ways that need
# context: a missing Homebrew tool, a stale toolchain from the wrong target
# arch, a case-insensitive filesystem, or six hours of LLVM that then dies in
# cctools.  This wrapper adds the preflight checks, logging, per-stage resume
# and a one-line summary that make the Phase 1 loop bearable.  It never
# changes what is built: it runs exactly `bmake <stage>`.
#
# Usage:
#   tools/macbuild.sh [options]
#
# Options:
#   --stage NAME        version | Developer | Kernel | Libraries | BSD | world
#                       (default world)
#   --target-arch ARCH  x86_64 (default) or arm64
#   --jobs N            pass -j N (default: number of CPUs)
#   --log PATH          tee the build into PATH (default ../build-<stage>.log)
#   --dry-run           bmake -n only; parses the makefiles, builds nothing
#   --fresh             ignore the recorded stage state and start over
#   --audit             run the portability audit first and fail on findings
#   --keep-going        pass -k to bmake
#   --no-preflight      skip the host checks (for CI images that lack a tool)
#   -q                  quiet (no progress chatter; build output still shown)
#
# Environment:
#   EDEN_TOOLCHAIN_BASE_URL  bundle download base (fetch-toolchain.sh)
#   NO_COLOR / QUIET          pipeline output controls (tools/lib/common.sh)
#   TMPDIR                    keep it short; long paths break CMake steps
#   SOURCE_DATE_EPOCH         reproducible pipeline timestamps
#
# Build knobs (full table in Docs/BUILDING.md): TARGET_ARCH comes from
# --target-arch; ROOT_BINARY_DIR is fixed at ../build by this driver
# (per-arch build dirs need bmake directly); MK_TOOLCHAIN=no engages
# automatically when a toolchain bundle is present in the build tree.
#
# State is kept in <build dir>/.macbuild-state as "stage <epoch>" lines so an
# interrupted run can resume with `--stage` and an operator can see how long
# each stage took.
#
# Exit status: bmake's status; 2 for usage/preflight errors.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$SCRIPT_DIR/lib/common.sh"

ROOT=$(repo_root)
STAGE=world
ARCH=x86_64
JOBS=
LOG=
DRY_RUN=0
FRESH=0
AUDIT=0
KEEP_GOING=0
PREFLIGHT=1
QUIET=${QUIET:-0}

while [ $# -gt 0 ]; do
    case "$1" in
        --stage)         STAGE=$2; shift ;;
        --target-arch)   ARCH=$2; shift ;;
        --jobs|-j)       JOBS=$2; shift ;;
        --log)           LOG=$2; shift ;;
        --dry-run|-n)    DRY_RUN=1 ;;
        --fresh)         FRESH=1 ;;
        --audit)         AUDIT=1 ;;
        --keep-going|-k) KEEP_GOING=1 ;;
        --no-preflight)  PREFLIGHT=0 ;;
        -q|--quiet)      QUIET=1 ;;
        -h|--help)       sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown option: $1 (try --help)" 2 ;;
    esac
    shift
done

case $STAGE in
    version|Developer|Kernel|Libraries|liblzma|Frameworks|BSD|kernel-qemu|kernelcache|world) ;;
    *) die "unknown stage: $STAGE (version|Developer|Kernel|Libraries|liblzma|Frameworks|BSD|kernel-qemu|kernelcache|world)" 2 ;;
esac
case $ARCH in
    x86_64|arm64|aarch64) ;;
    *) die "unsupported --target-arch: $ARCH (x86_64|arm64)" 2 ;;
esac
[ "$ARCH" = aarch64 ] && ARCH=arm64

BUILD_DIR=${EDEN_BUILD_DIR:-$ROOT/../build}
mkdir -p "$BUILD_DIR"
BUILD_DIR=$(CDPATH= cd -- "$BUILD_DIR" && pwd -P)
STATE=$BUILD_DIR/.macbuild-state-$ARCH
[ -n "$LOG" ] || LOG="$(dirname "$ROOT")/build-$STAGE.log"

if [ "$ARCH" = x86_64 ]; then
    _AMD64_SDKROOT=${EDEN_SDKROOT:-$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk}
    # Symlinked, arm64 and stale SDK paths are refused for every stage,
    # including version/Developer/world which are allowed to create the SDK.
    case "$_AMD64_SDKROOT" in
        */ravynOS-arm64.sdk|*/EdenOS-arm64.sdk|*/EdenOS.sdk|*/out/amd64-sdk)
            die "amd64 SDK must be EdenOS-amd64.sdk, not $_AMD64_SDKROOT (refusing to fall back to arm64)" 2
            ;;
    esac
    if [ -L "$_AMD64_SDKROOT" ]; then
        die "amd64 SDK path is a symlink ($_AMD64_SDKROOT); refusing to fall back to arm64" 2
    fi
    _mb_sdk_base=$(basename "$_AMD64_SDKROOT")
    case "$_mb_sdk_base" in
        *arm64*|*aarch64*|EdenOS.sdk)
            die "amd64 SDK must be EdenOS-amd64.sdk, not $_AMD64_SDKROOT (refusing to fall back to arm64)" 2
            ;;
    esac
    if [ -d "$_AMD64_SDKROOT" ]; then
        for _mb_sdk_lib in "$_AMD64_SDKROOT/usr/lib/libSystem.B.dylib" "$_AMD64_SDKROOT/usr/lib/libSystem.dylib"; do
            [ -f "$_mb_sdk_lib" ] || continue
            _mb_lipo=$(command -v lipo 2>/dev/null || true)
            if [ -z "$_mb_lipo" ] && [ -x /usr/bin/lipo ]; then _mb_lipo=/usr/bin/lipo; fi
            if [ -n "$_mb_lipo" ]; then
                _mb_archs=$("$_mb_lipo" -archs "$_mb_sdk_lib" 2>/dev/null || true)
                case " $_mb_archs " in
                    *" x86_64 "*) ;;
                    *)
                        die "amd64 SDK $_mb_sdk_lib is not x86_64 (archs: ${_mb_archs:-unknown}; refusing to fall back to arm64)" 2
                        ;;
                esac
            fi
            break
        done
    fi
    if [ ! -d "$_AMD64_SDKROOT/usr/include" ]; then
        case "$STAGE" in
            version|Developer|world)
                # These stages create the SDK; missing is allowed here only.
                ;;
            *)
                die "amd64 SDK missing at $_AMD64_SDKROOT (refusing to fall back to arm64); stage it with: cmake --preset x86_64 && cmake --build --preset x86_64 --target eden-developer" 2
                ;;
        esac
    fi
fi

# Shared ccache across all fleet worktrees when ccache is installed.
CCACHE_BIN=
if [ "${EDEN_NO_CCACHE:-0}" != "1" ]; then
    CCACHE_BIN=$(command -v ccache 2>/dev/null || true)
    [ -z "$CCACHE_BIN" ] && [ -x /opt/homebrew/bin/ccache ] && CCACHE_BIN=/opt/homebrew/bin/ccache
fi
if [ -n "$CCACHE_BIN" ]; then
    CCACHE_DIR=${EDEN_CCACHE_DIR:-$BUILD_DIR/ccache}
    CCACHE_BASEDIR=${CCACHE_BASEDIR:-$(dirname "$BUILD_DIR")}
    CCACHE_NOHASHDIR=${CCACHE_NOHASHDIR:-1}
    CCACHE_SLOPPINESS=${CCACHE_SLOPPINESS:-time_macros,include_file_mtime,pch_defines,file_stat_matches}
    CCACHE_MAXSIZE=${EDEN_CCACHE_MAXSIZE:-20G}
    mkdir -p "$CCACHE_DIR"
    export CCACHE_DIR CCACHE_BASEDIR CCACHE_NOHASHDIR CCACHE_SLOPPINESS CCACHE_MAXSIZE
fi

# arm64 (lane A3): per-arch objdir/sysroot/SDK so an arm64 run never
# overwrites the x86_64 ../build/sysroot or EdenOS.sdk (top Makefile
# hardcodes both under ROOT_BINARY_DIR; command-line variables override
# its plain `=` assignments). ROOT_BINARY_DIR stays ../build so the
# shared dual-backend toolchain is reused (MK_TOOLCHAIN=no path).
# CC/CXX are wrapper scripts rather than "clang --target=..." so that
# recipes passing -DCMAKE_C_COMPILER=${CC} unquoted do not word-split;
# HOST_CC/HOST_CXX are the native host compiler (/usr/bin/clang): the
# toolchain clang's default triple is x86_64 and cannot link host
# executables on this arm64 host. See Docs/arm64/A3.md.
ARM64_BMAKE_ARGS=
if [ "$ARCH" = arm64 ]; then
    _tc="$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
    _ARM64_SYSROOT=${SYSROOT_DIR:-$BUILD_DIR/sysroot-arm64}
    _ARM64_SDKROOT=${EDEN_SDKROOT:-$( (CDPATH= cd -P -- "$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")}
    _ARM64_OBJDIR=${MAKEOBJDIRPREFIX:-$BUILD_DIR/out/arm64-obj}
    _wrapdir="$_ARM64_OBJDIR/tools"
    mkdir -p "$_wrapdir" "$_ARM64_SYSROOT" "$_ARM64_SDKROOT"
    # Unset MACOSX_DEPLOYMENT_TARGET: the top Makefile exports it (=10.15),
    # and clang errors "conflicting deployment targets ... present in
    # environment" when it is set but no -mmacos-version-min flag is given
    # (host probe; cf. BSD/sbin/launchd/Makefile). Components that need a
    # minimum version pass -mmacos-version-min explicitly.
    if [ -n "$CCACHE_BIN" ]; then
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$CCACHE_BIN" "$_tc" > "$_wrapdir/clang-arm64"
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$CCACHE_BIN" "$_tc" > "$_wrapdir/clang++-arm64"
    else
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$_tc" > "$_wrapdir/clang-arm64"
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$_tc" > "$_wrapdir/clang++-arm64"
    fi
    chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
    MAKEOBJDIRPREFIX="$_ARM64_OBJDIR"
    export MAKEOBJDIRPREFIX
    # CC/CXX go through the environment, NOT the bmake command line: a
    # command-line CC would override makefile `CC := ${HOST_CC}` in
    # host-tool subdirs (Developer mig/cctools/llvm bootstrap), making
    # them compile target-side. Environment origin loses to those
    # assignments, as intended, and reaches target subdirs via sys.mk.
    # Not exported for the Developer stage, which builds host tools
    # (and must not see the target wrapper at all).
    if [ "$STAGE" != Developer ] && [ "$STAGE" != world ]; then
        CC="$_wrapdir/clang-arm64"
        CXX="$_wrapdir/clang++-arm64"
        TARGET_CLANG="$_wrapdir/clang-arm64"
        export CC CXX TARGET_CLANG
    fi
    # Top Makefile derives LLVM_VERSION_* by grepping a relative path
    # (Makefile:150-154), which fails once auto.obj has chdir'ed into the
    # arm64 objdir ("No such file or directory" in the log; empty version
    # would reach libcompiler_rt's -current_version). Parse here, where
    # $ROOT is known, and pass the values on the command line.
    _cm="$ROOT/Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt"
    _lvmaj=$(grep 'set.LLVM_VERSION_MAJOR' "$_cm" 2>/dev/null | sed -E 's/^.* ([0-9]+).*$/\1/' | head -1)
    _lvmin=$(grep 'set.LLVM_VERSION_MINOR' "$_cm" 2>/dev/null | sed -E 's/^.* ([0-9]+).*$/\1/' | head -1)
    _lvpat=$(grep 'set.LLVM_VERSION_PATCH' "$_cm" 2>/dev/null | sed -E 's/^.* ([0-9]+).*$/\1/' | head -1)
fi

# The tree ships its own BSD make framework in BSD/share/mk (101 files, the
# full FreeBSD set).  The top-level Makefile adds it via `.SYSPATH:`, which is
# too late for sys.mk itself: without an explicit search path bmake reads a
# host sys.mk (or none) and then dies with
#     "Could not find bsd.mkopt.mk" / "bsd.opts.mk" / "bsd.init.mk"
#     "Fatal errors encountered -- cannot continue"
# which is exactly what `bmake world` did on both CI runners -- in five
# minutes, before it could build anything.  Setting MAKESYSPATH here also
# gives the preflight its answer, so a broken tree is reported as broken
# instead of as a host problem.
if [ -d "$ROOT/BSD/share/mk" ]; then
    MAKESYSPATH=$ROOT/BSD/share/mk
    export MAKESYSPATH
fi

# --------------------------------------------------------------------------
# Preflight
# --------------------------------------------------------------------------
preflight() {
    step "preflight ($(host_summary))"
    failures=0
    note() { printf '  %-34s %s\n' "$1" "$2"; }
    problem() { printf '  %-34s %s\n' "$1" "$2"; failures=$((failures + 1)); }

    if have bmake; then
        # 2>&1, not 2>/dev/null: "bmake: stopped in ..." with the reason
        # discarded is how a fatal makefile error looked like a missing tool.
        if bmake_version=$(bmake -V MAKE_VERSION 2>&1); then
            # Keep only the version number: the host's linker probe can emit
            # warnings on the same stream.
            note "bmake" "$(printf '%s\n' "$bmake_version" | tail -1)"
        else
            note "bmake" "present but cannot read this tree:"
            printf '%s\n' "$bmake_version" | head -6 | sed 's/^/        /'
            failures=$((failures + 1))
        fi
    fi
    if ! have bmake; then problem "bmake" "MISSING -- brew install bmake"; fi

    if have gmake; then note "gmake (GNU make)" "$(gmake --version 2>/dev/null | head -1)"
    else note "gmake (GNU make)" "missing (needed by the LLVM configure step)"; fi

    for tool in cmake ninja; do
        if have "$tool"; then note "$tool" "$("$tool" --version 2>/dev/null | head -1)"
        else note "$tool" "missing"; fi
    done

    if [ -n "$CCACHE_BIN" ]; then
        note "ccache" "$("$CCACHE_BIN" --version 2>/dev/null | head -1) (dir: $CCACHE_DIR)"
    else
        note "ccache" "not installed (brew install ccache for fast rebuilds)"
    fi

    py=$(find_python) || py=
    if [ -n "$py" ]; then note "python3" "$("$py" --version 2>&1)"
    else problem "python3" "MISSING"; fi

    # yacc/lex: Xcode's shims refuse to run with Command Line Tools only.
    if have bison && have flex; then
        note "bison/flex" "$(bison --version 2>/dev/null | head -1)"
    else
        note "bison/flex" "missing -- the yacc/lex shims will fail with CLT-only hosts"
    fi

    if [ "$(uname -s)" = Darwin ]; then
        if xcode-select -p >/dev/null 2>&1; then
            note "Xcode toolchain" "$(xcode-select -p)"
        else
            problem "Xcode toolchain" "no active developer directory"
        fi
    fi

    # Case-insensitive APFS collides with kernel/userland sources that differ
    # only by case; the build must live on a case-sensitive volume.
    probe="$ROOT/.case-probe-$$"
    if printf x > "$probe" 2>/dev/null; then
        if [ -e "$(printf '%s' "$probe" | tr 'a-z' 'A-Z')" ]; then
            warn "source tree is on a case-insensitive filesystem; a full world build may collide"
            note "filesystem" "case-insensitive (consider a case-sensitive sparse bundle)"
        else
            note "filesystem" "case-sensitive (good)"
        fi
        rm -f "$probe"
    fi

    if [ -d "$BUILD_DIR/Developer" ]; then
        size=$(du -sh "$BUILD_DIR/Developer" 2>/dev/null | cut -f1)
        note "cached toolchain" "$size in ${BUILD_DIR#"$ROOT"/}"
        _tc=$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
        if [ -x "$_tc/usr/bin/clang" ] && [ -e "$_tc/usr/libexec/migcom" ]; then
            note "toolchain bundle" "present (clang + migcom) -- LLVM will not be recompiled"
        fi
    else
        note "cached toolchain" "none (LLVM will be built: expect hours)"
    fi

    if [ "$(uname -s)" = Darwin ]; then
        avail=$(df -Pm "$(dirname "$BUILD_DIR")" 2>/dev/null | awk 'NR==2 {print $4}')
        if [ -n "${avail:-}" ] && [ "$avail" -lt 20480 ]; then
            warn "only ${avail} MiB free next to the build directory; LLVM needs ~20 GiB"
        else
            note "free space" "${avail:-unknown} MiB"
        fi
    fi

    if [ "$failures" -gt 0 ]; then
        die "$failures preflight check(s) failed; install the tools listed above" 2
    fi
}

# --------------------------------------------------------------------------
# State
# --------------------------------------------------------------------------
if [ "$FRESH" = 1 ] && [ -f "$STATE" ]; then
    log "clearing recorded stage state"
    rm -f "$STATE"
fi
if [ -f "$STATE" ] && [ "$DRY_RUN" = 0 ]; then
    log "previous stages:"
    sed 's/^/    /' "$STATE"
fi

record_stage() {
    mkdir -p "$BUILD_DIR" 2>/dev/null || true
    printf '%s %s\n' "$1" "$(date +%s)" >> "$STATE" 2>/dev/null || true
}

stage_sentinel_ok() {
    _sr=${SYSROOT_DIR:-$BUILD_DIR/sysroot}
    if [ "$ARCH" = arm64 ]; then
        _sr=$_ARM64_SYSROOT
        _sdk=$_ARM64_SDKROOT
    else
        _sdk=$_AMD64_SDKROOT
    fi
    _tc="$BUILD_DIR/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
    case "$1" in
        version)      [ -f "$_sr/System/Library/CoreServices/SystemVersion.plist" ] ;;
        Developer)    [ -x "$_tc/usr/bin/clang" ] && [ -f "$_sdk/usr/include/stdlib.h" ] ;;
        Kernel)       [ -f "$_sdk/usr/include/mach/mach.h" ] && [ -d "$_sr/System/Library/Extensions/System.kext" ] ;;
        Libraries)    [ -f "$_sr/usr/lib/libSystem.B.dylib" ] && [ -f "$_sr/usr/lib/dyld" ] ;;
        liblzma)      [ -f "$_sr/usr/lib/liblzma.5.dylib" ] ;;
        Frameworks)   [ -f "$_sr/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" ] ;;
        BSD)          [ -f "$_sr/sbin/launchd" ] && [ -f "$_sr/bin/sh" ] ;;
        world-extras) [ -f "$_sr/bin/zsh" ] && [ -f "$_sr/usr/local/bin/WindowServer" ] ;;
        kernel-qemu)  [ -f "$_sr/System/Library/Kernels/kernel" ] ;;
        kernelcache)  [ -f "$_sr/System/Library/Kernels/kernelcache" ] ;;
        *)            return 1 ;;
    esac
}

stage_is_done() {
    [ "$FRESH" = 0 ] || return 1
    [ -f "$STATE" ] || return 1
    grep -q "^$1 " "$STATE" 2>/dev/null || return 1
    stage_sentinel_ok "$1"
}

run_logged() {
    if ( set -o pipefail ) 2>/dev/null; then
        set -o pipefail
        "$@" 2>&1 | tee -a "$LOG"
        return $?
    else
        "$@" >> "$LOG" 2>&1
        _rc=$?
        tail -n 40 "$LOG"
        return "$_rc"
    fi
}

run_bmake_stage() {
    _st=$1; shift
    if [ "$ARCH" = arm64 ]; then
        if [ "$_st" = Developer ]; then
            ( unset CC CXX TARGET_CLANG; cd "$ROOT" && bmake "$@" )
        else
            ( CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64" TARGET_CLANG="$_wrapdir/clang-arm64" \
              export CC CXX TARGET_CLANG; cd "$ROOT" && bmake "$@" )
        fi
    else
        ( cd "$ROOT" && bmake "$@" )
    fi
}

run_kernel_qemu() {
    _jobs_num=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 2)}
    ( cd "$ROOT" && REPO="$ROOT" BUILD="$BUILD_DIR" JOBS="$_jobs_num" sh "$ROOT/tools/kbuild-arm64.sh" )
}

run_kernelcache() {
    _sr=${SYSROOT_DIR:-$BUILD_DIR/sysroot}
    [ "$ARCH" = arm64 ] && _sr=$_ARM64_SYSROOT
    ( cd "$ROOT" && sh "$ROOT/tools/tests/B1-kc.sh" "$_sr" )
}

JOBS_ARG=
if [ -n "$JOBS" ]; then
    JOBS_ARG="-j$JOBS"
else
    cpus=$( (sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 2) )
    JOBS_ARG="-j$cpus"
fi

# --------------------------------------------------------------------------
# Audit
# --------------------------------------------------------------------------
if [ "$AUDIT" = 1 ]; then
    step "portability audit"
    PY=$(find_python) || die "python3 is needed for --audit" 2
    "$PY" "$SCRIPT_DIR/macbuild-audit.py" --root "$ROOT" --severity high || {
        die "portability audit reported high-severity findings" 2
    }
fi

# --------------------------------------------------------------------------
# Preflight and build
# --------------------------------------------------------------------------
[ "$PREFLIGHT" = 0 ] || preflight

if [ "$ARCH" = arm64 ]; then
    set -- "TARGET_ARCH=$ARCH" \
        "SYSROOT_DIR=$_ARM64_SYSROOT" \
        "EDEN_SDKROOT=$_ARM64_SDKROOT" \
        "MAKEOBJDIRPREFIX=$_ARM64_OBJDIR" \
        "HOST_CC=/usr/bin/clang" \
        "HOST_CXX=/usr/bin/clang++" \
        "LLVM_VERSION_MAJOR=$_lvmaj" \
        "LLVM_VERSION_MINOR=$_lvmin" \
        "LLVM_VERSION_PATCH=$_lvpat" \
        "LLVM_VERSION=$_lvmaj.$_lvmin.$_lvpat"
else
    set -- "TARGET_ARCH=$ARCH"
fi
[ -n "${EDEN_BUILD_DIR:-}" ] && set -- "$@" "ROOT_BINARY_DIR=$BUILD_DIR"
[ "$KEEP_GOING" = 1 ] && set -- "$@" -k
[ "$DRY_RUN" = 1 ] && set -- "$@" -n
[ -n "$JOBS_ARG" ] && set -- "$@" "$JOBS_ARG"

start=$(date +%s)

if [ "$DRY_RUN" = 1 ]; then
    set -- "$@" "$STAGE"
    step "bmake $*"
    log "  log file: $LOG"
    ( cd "$ROOT" && bmake "$@" ) 2>&1 | tee "$LOG"
    rc=$?
    step "dry run finished (exit $rc)"
    exit "$rc"
fi

: > "$LOG"

if [ "$STAGE" = kernel-qemu ]; then
    step "kernel-qemu ($ARCH)"
    log "  log file: $LOG"
    record_stage "start-kernel-qemu"
    if run_logged run_kernel_qemu; then rc=0; else rc=$?; fi
elif [ "$STAGE" = kernelcache ]; then
    step "kernelcache ($ARCH)"
    log "  log file: $LOG"
    record_stage "start-kernelcache"
    if run_logged run_kernelcache; then rc=0; else rc=$?; fi
elif [ "$STAGE" = world ]; then
    step "world ($ARCH) staged build"
    log "  log file: $LOG"
    record_stage "start-world"
    rc=0
    _world_stages="version Developer Kernel Libraries liblzma Frameworks BSD world-extras"
    [ "$ARCH" = arm64 ] && _world_stages="$_world_stages kernel-qemu kernelcache"
    for _st in $_world_stages; do
        if stage_is_done "$_st"; then
            log "  skipping $_st (already completed; use --fresh to rebuild)"
            continue
        fi
        _st_start=$(date +%s)
        step "stage: $_st"
        record_stage "start-$_st"
        case "$_st" in
            Developer|Kernel|Libraries|Frameworks|BSD)
                if run_logged run_bmake_stage "$_st" "$@" SKIP_STAGE_DEPS=1 "TOP_SUBDIR=$_st" "$_st"; then
                    _st_rc=0
                else
                    _st_rc=$?
                fi
                ;;
            world-extras)
                if run_logged run_bmake_stage "$_st" "$@" SKIP_STAGE_DEPS=1 "TOP_SUBDIR=" \
                    zsh cftest rngtest xpctest mathtest fdntest d14fbtest d14drawtest d16fbprobe evdevtest d16appkit windowserver; then
                    _st_rc=0
                else
                    _st_rc=$?
                fi
                ;;
            kernel-qemu)
                if run_logged run_kernel_qemu; then _st_rc=0; else _st_rc=$?; fi
                ;;
            kernelcache)
                if run_logged run_kernelcache; then _st_rc=0; else _st_rc=$?; fi
                ;;
            *)
                if run_logged run_bmake_stage "$_st" "$@" SKIP_STAGE_DEPS=1 "TOP_SUBDIR=" "$_st"; then _st_rc=0; else _st_rc=$?; fi
                ;;
        esac
        _st_elapsed=$(( $(date +%s) - _st_start ))
        if [ "$_st_rc" != 0 ]; then
            record_stage "failed-$_st"
            STAGE="$_st"
            rc="$_st_rc"
            break
        fi
        record_stage "$_st"
        log "  stage $_st succeeded in ${_st_elapsed}s"
    done
else
    case "$STAGE" in
        Developer|Kernel|Libraries|Frameworks|BSD) set -- "$@" "TOP_SUBDIR=$STAGE" ;;
        *) set -- "$@" "TOP_SUBDIR=" ;;
    esac
    set -- "$@" "$STAGE"
    step "bmake $*"
    log "  log file: $LOG"
    record_stage "start-$STAGE"
    if run_logged run_bmake_stage "$STAGE" "$@"; then rc=0; else rc=$?; fi
fi

elapsed=$(( $(date +%s) - start ))
if [ "$rc" = 0 ]; then
    record_stage "$STAGE"
    if [ "$STAGE" = BSD ] || [ "$STAGE" = world ]; then
        _sr=${SYSROOT_DIR:-$BUILD_DIR/sysroot}
        [ "$ARCH" = arm64 ] && _sr=$_ARM64_SYSROOT
        [ -x "$ROOT/tools/tests/C27-stage.sh" ] && sh "$ROOT/tools/tests/C27-stage.sh" "$_sr" "$ARCH" --corpus >> "$LOG" 2>&1 || true
    fi
    if [ -n "$CCACHE_BIN" ]; then
        _cc_line=$("$CCACHE_BIN" -s 2>/dev/null | grep -E 'Hits:|Cache size' | tr '\n' '; ' || true)
        [ -n "$_cc_line" ] && log "  ccache: $_cc_line"
    fi
    step "bmake $STAGE succeeded in ${elapsed}s"
    [ "$STAGE" = world ] && printf '  artifacts under %s\n' "$BUILD_DIR"
    exit 0
fi

record_stage "failed-$STAGE"
step "bmake $STAGE failed after ${elapsed}s"
# The first error, not just the tail: a build that fails in several places
# ends with "stopped in" noise, and the message that explains it scrolls out
# of the last twenty lines.  This is also what the CI log courier copies, so
# the useful line survives even when the full log does not.
printf '\nFirst errors in %s:\n' "$LOG"
grep -n -m 8 -E 'error:|Error code [0-9]|stop(ped)? in .*|No such file|Fatal errors|cannot find' "$LOG" 2>/dev/null |
    head -10 | cut -c1-240 | sed 's/^/  /' || true
printf '\nLast 20 lines of %s:\n' "$LOG"
tail -20 "$LOG" | sed 's/^/  /'
cat <<EOF

Next steps:
  1. Find the first error in $LOG (search for "Stop." or "Error 1").
  2. Fix it behind a host guard (.if \${.MAKE.OS} == Darwin / uname) so the
     Linux build is unaffected.
  3. Prefix the commit 'macbuild:' and log the failure -> fix pair in
     PROGRESS.md (section 3.2).
  4. Resume with: tools/macbuild.sh --stage $STAGE
EOF
exit "$rc"

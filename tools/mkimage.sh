#!/bin/sh
# Portable image builder: macOS + Linux, root-free, mount-free.
#
# Replaces the FreeBSD-host-only ISO/build.sh for the boot-test pipeline.  It
# never calls mdconfig, zpool, gpart, makefs, mkimg, newfs_msdos, mount or
# chroot, and it refuses to run as root: everything is done with xorriso,
# mtools or the dependency-free Python backends in tools/image/.
#
# Modes (pick one):
#   --arch arm64|x86_64    target arch (real defaults to arm64; legacy formats
#                          to x86_64).  arm64 real: ESP EFI/BOOT/BOOTAA64.EFI.
#   --stub                 loader-only smoke-test image that writes a marker to
#                          COM1 (proves the xorriso -> QEMU -> verdict loop)
#   --stub-milestones      same, but emits a full boot-milestone sequence so
#                          the multi-marker verdict logic can be exercised
#   --root DIR             package a staged sysroot (kernel, loader, userland)
#                          exactly as it appears in DIR
#
# Output formats:
#   --format iso           El Torito hybrid ISO (default)
#   --format img           GPT disk with a FAT ESP (dd-able)
#   --format both          both of the above
#   --format real          bootable two-partition MBR disk for real XNU:
#                          partition 1 = FAT16 EFI system partition,
#                          partition 2 = Apple_HFS (0xAF) root built from the
#                          staged sysroot.  Symlinks are preserved.  This is
#                          the artifact milestone M2 needs; boot it with
#                          tools/bootcheck.sh --profile real.
#
# Examples:
#   tools/mkimage.sh --stub -o out/stub.iso
#   tools/mkimage.sh --root ../build/stage --boot-image BOOT/BOOTX64.BIN \
#                    --format both -o out/edenos.iso --verify
#   tools/mkimage.sh --root stage --efi-payload EFI/BOOT/BOOTX64.EFI \
#                    --kernel Kernel/edenkern/KERNEL.ELF \
#                    --shell tools/shell/SHELL.EFI --format both -o out/uefi
#
# Every output gets a sibling .manifest.txt (deterministic, one line per file)
# and a .sha256 unless --no-checksum is given; --json writes a machine-readable
# build record for CI.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$SCRIPT_DIR/lib/common.sh"
. "$SCRIPT_DIR/lib/denim.sh"

MODE=
ROOT_DIR=
OUT=
ARCH=${MKIMAGE_ARCH:-}
FORMAT=iso
HFS_ONLY=0
REAL=0
LOW_DISK_SIDECARS=0
BOOT_ARGS=
DTB=
HFS_FREE_MB=64
ESP_ROOT=
SIZE_MB=
BACKEND=auto
BOOT_IMAGE=
EFI_IMAGE=
EFI_PAYLOAD=
BOOT_LOAD_SIZE=4
EFI_LOAD_SIZE=auto
KERNEL=
SHELL=
EFI_INCLUDES=
VOLUME_ID=EdenOS
FAT_LABEL=EdenOS
TIMESTAMP_SPEC=git
MANIFEST=
JSON_OUT=
CHECKSUM=1
VERIFY=0
DRY_RUN=0
QUIET=${QUIET:-0}
STUB_MARKER=

usage() {
    sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'
    cat <<'EOF'

Options:
  --arch ARCH            target architecture: arm64 or x86_64.  Default:
                         arm64 for --format real, x86_64 otherwise (the BIOS
                         stub pipeline is x86-only).  arm64 real images stage
                         EFI/BOOT/BOOTAA64.EFI and fall back to
                         ../build/sysroot-arm64 for kernel/kexts.
  -o PATH                output path (default: edenos-<version>-<sha>.<ext>)
  --format iso|img|both|real|hfs
                         output format(s), default iso; 'real' builds the
                         two-partition ESP + Apple_HFS bootable disk; 'hfs'
                         builds only the MBR-wrapped Apple_HFS root image
                         (no loader needed -- used by w3-fsck.sh and CI)
  --size-mb N            .img size in MiB (default: computed, minimum 16)
  --hfs-free-mb N        free headroom for the HFS+ root in --format real
                         (default 64, what xnu-boot uses)
  --low-disk-sidecars    with --format real, emit only <base>.hfs.img and
                         <base>.esp.img (skip intermediate root.hfs and
                         combined <base>.img to save disk space)
  --boot-args STRING     write STRING to /boot-args on the ESP (real only)
  --dtb FILE             stage FILE as \EFI\DTB on the ESP (real only; the arm64 loader reads it after config/fw_cfg FDT)
  --esp-root DIR         use DIR verbatim as the ESP tree instead of
                         auto-staging loader, kernel and kexts (real only)
  --backend auto|xorriso|python|mtools
  --boot-image REL       staged path of the BIOS El Torito boot image
  --efi-image REL        staged path of a UEFI *boot image* (a FAT volume with
                         EFI/BOOT/BOOTX64.EFI inside, as firmware expects)
  --efi-payload REL      staged path of a PE32+ EFI application; wrapped into
                         such a FAT image automatically (use this unless the
                         tree already ships one)
  --boot-load-size N     BIOS load size in 512-byte sectors (default 4)
  --efi-load-size N      UEFI load size in 512-byte sectors (default: auto,
                         i.e. the whole .efi file; a smaller value is refused)
  --kernel PATH          stage PATH as EFI/KERNEL.ELF (where the loader looks
                         first) and as BOOT/KERNEL (the documented alias)
  --shell PATH           stage a PE32+ EFI application as EFI/SHELL.EFI, the
                         image the loader chain-loads when no kernel boots
  --efi-include REL      extra staged file to place inside the FAT volume that
                         wraps --efi-payload (repeatable; the kernel and shell
                         paths above are included automatically)
  --volume-id ID         ISO/HFS volume identifier (default EdenOS)
  --label ID             FAT volume label (default EdenOS)
  --timestamp SPEC       epoch seconds, "SOURCE_DATE_EPOCH", or "git"
                         (default: git -- the commit time, so rebuilds match)
  --manifest PATH        write the text manifest here
  --json PATH            write a machine-readable build record here
  --no-checksum          do not write .sha256 files
  --verify               structurally verify the artifact(s) after building
  --print-plan, --dry-run
                         print what would be done (including the Linux
                         command plan), build nothing
  --list-tools           print host tool availability and exit
  -q                     quiet
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --stub)            MODE=stub ;;
        --stub-milestones) MODE=stub-milestones ;;
        --arch)            ARCH=$2; shift ;;
        --root)            MODE=root; ROOT_DIR=$2; shift ;;
        -o|--output)       OUT=$2; shift ;;
        --format)          FORMAT=$2; shift ;;
        --size-mb)         SIZE_MB=$2; shift ;;
        --hfs-free-mb)     HFS_FREE_MB=$2; shift ;;
        --low-disk-sidecars) LOW_DISK_SIDECARS=1 ;;
        --boot-args)       BOOT_ARGS=$2; shift ;;
        --dtb)             DTB=$2; shift ;;
        --esp-root)        ESP_ROOT=$2; shift ;;
        --backend)         BACKEND=$2; shift ;;
        --boot-image)      BOOT_IMAGE=$2; shift ;;
        --efi-image)       EFI_IMAGE=$2; shift ;;
        --efi-payload)     EFI_PAYLOAD=$2; shift ;;
        --boot-load-size)  BOOT_LOAD_SIZE=$2; shift ;;
        --efi-load-size)   EFI_LOAD_SIZE=$2; shift ;;
        --kernel)          KERNEL=$2; shift ;;
        --shell)           SHELL=$2; shift ;;
        --efi-include)     EFI_INCLUDES="${EFI_INCLUDES:+$EFI_INCLUDES }$2"; shift ;;
        --volume-id)       VOLUME_ID=$2; shift ;;
        --label)           FAT_LABEL=$2; shift ;;
        --timestamp)       TIMESTAMP_SPEC=$2; shift ;;
        --manifest)        MANIFEST=$2; shift ;;
        --json)            JSON_OUT=$2; shift ;;
        --no-checksum)     CHECKSUM=0 ;;
        --verify)          VERIFY=1 ;;
        --print-plan|--dry-run) DRY_RUN=1 ;;
        -q|--quiet)        QUIET=1 ;;
        -h|--help)         usage; exit 0 ;;
        --list-tools)      MODE=list-tools ;;
        *)                 die "unknown option: $1 (try --help)" 2 ;;
    esac
    shift
done

# --------------------------------------------------------------------------
# Host survey
# --------------------------------------------------------------------------
print_tools() {
    step "host tools"
    printf '  %-22s %s\n' "host" "$(host_summary)"
    printf '  %-22s %s\n' "python3" "$(find_python || echo 'MISSING (required for the python backend)')"
    printf '  %-22s %s\n' "xorriso" "$(tool_version xorriso)"
    printf '  %-22s %s\n' "mformat (mtools)" "$(tool_version mformat)"
    printf '  %-22s %s\n' "nasm" "$(tool_version nasm)"
    printf '  %-22s %s\n' "qemu-system-x86_64" "$(tool_version qemu-system-x86_64)"
    printf '  %-22s %s\n' "qemu-system-aarch64" "$(tool_version qemu-system-aarch64)"
    printf '  %-22s %s\n' "git" "$(tool_version git)"
}

if [ "$MODE" = list-tools ]; then
    print_tools
    exit 0
fi

# Architecture derivation first: `mkimage --arch arm64 --format real` with no
# --root is a supported spelling (default root below), so it must precede the
# mode-required check.  Explicit --arch (or MKIMAGE_ARCH) wins; unset derives
# arm64 for the real boot image and x86_64 for the legacy stub/iso/img
# pipeline, whose BIOS stub is x86-only.
[ -n "$ARCH" ] || { [ "$FORMAT" = real ] && ARCH=arm64 || ARCH=x86_64; }
case $ARCH in
    arm64)  EFI_LOADER_NAME=BOOTAA64.EFI; SYSROOT_ARCH=arm64 ;;
    x86_64) EFI_LOADER_NAME=BOOTX64.EFI;  SYSROOT_ARCH=amd64 ;;
    *)      die "--arch must be arm64 or x86_64, got '$ARCH'" 2 ;;
esac
BUILD_DIR_DEFAULT="${EDEN_BUILD_DIR:-$SCRIPT_DIR/../../build}"
SYSROOT_FALLBACK="$BUILD_DIR_DEFAULT/sysroot-${SYSROOT_ARCH}"
if [ "$ARCH" = x86_64 ] && [ ! -d "$SYSROOT_FALLBACK" ] && [ -d "$BUILD_DIR_DEFAULT/sysroot" ]; then
    SYSROOT_FALLBACK="$BUILD_DIR_DEFAULT/sysroot"
fi
# `mkimage --arch arm64 --format real` with no --root packages the default
# sysroot for the selected arch.
if [ "$FORMAT" = real ] && [ -z "$MODE" ] && [ "$ARCH" = arm64 ]; then
    MODE=root
    ROOT_DIR="$SYSROOT_FALLBACK"
    [ -d "$ROOT_DIR" ] || die "no --root given and default ${ARCH} sysroot missing: $ROOT_DIR" 2
fi

[ -n "$MODE" ] || die "pick a mode: --stub, --stub-milestones or --root DIR" 2
[ -z "$EFI_PAYLOAD" ] || [ -z "$EFI_IMAGE" ] ||
    die "--efi-payload and --efi-image are different things; pass one" 2
[ -z "$EFI_PAYLOAD" ] || [ "$MODE" = root ] ||
    die "--efi-payload needs --root DIR (the payload is a staged file)" 2
for _opt in KERNEL SHELL; do
    eval "_val=\$$_opt"
    [ -z "$_val" ] || [ "$MODE" = root ] ||
        die "--$(printf '%s' "$_opt" | tr 'A-Z' 'a-z') needs --root DIR" 2
done
if [ "$FORMAT" = real ]; then
    REAL=1
    [ "$MODE" = root ] || die "--format real needs --root DIR" 2
    if [ -n "$ESP_ROOT" ] && [ ! -d "$ESP_ROOT" ]; then
        die "--esp-root must be a directory when given" 2
    fi
fi
if [ "$FORMAT" = hfs ]; then
    HFS_ONLY=1
    [ "$MODE" = root ] || die "--format hfs needs --root DIR" 2
fi
if [ -n "$BOOT_ARGS$ESP_ROOT$DTB" ]; then
    [ "$REAL" = 1 ] || die "--boot-args/--esp-root/--dtb are only valid with --format real" 2
fi
if [ "$LOW_DISK_SIDECARS" = 1 ]; then
    [ "$REAL" = 1 ] || die "--low-disk-sidecars is only valid with --format real" 2
fi
case $HFS_FREE_MB in ''|*[!0-9]*)
    die "--hfs-free-mb must be a whole number of MiB" 2 ;;
esac

# Root-free by construction: running as root hides permission bugs and would
# let a stray mount succeed, which the portable pipeline must never need.
if [ "$(id -u)" = "0" ] && [ "${EDENOS_ALLOW_ROOT:-${RAVYNOS_ALLOW_ROOT:-0}}" != "1" ]; then
    die "refusing to run as root; the pipeline is designed to need no privileges"
fi

PYTHON=$(find_python) || true
if { [ "$BACKEND" = python ] || [ "$BACKEND" = auto ] || [ "$VERIFY" = 1 ] || [ "$REAL" = 1 ]; } && [ -z "${PYTHON:-}" ]; then
    die "python3 is required for the selected backend/verification (or pass --backend xorriso)"
fi

# Plain case, not `$(case ... esac)`: the nested form parses under dash and
# bash 5 but not under the bash 3.2 that macOS ships as /bin/sh, where it
# fails at parse time with "syntax error near unexpected token `;;'".  That
# single line is why every macOS job in run 41058908780 died before doing any
# work.  `sh -n` on the same host accepts it, which is why the syntax layer
# did not catch it.
case $TIMESTAMP_SPEC in
    git|""|SOURCE_DATE_EPOCH|source-date-epoch) EPOCH=$(default_epoch) ;;
    *)                                          EPOCH=$TIMESTAMP_SPEC ;;
esac
case $EPOCH in ''|*[!0-9]*) die "--timestamp must be epoch seconds, 'git' or SOURCE_DATE_EPOCH" 2 ;; esac

VERSION=$(prod_version); [ -n "$VERSION" ] || VERSION=unknown
SHA=$(git_sha 7)

# --------------------------------------------------------------------------
# Staging
# --------------------------------------------------------------------------
STAGE=$(mktempdir edenos-stage)
register_tmpdir "$STAGE"
mkdir -p "$STAGE/root"

# Persistent dir for host tools this script compiles; worktrees share it.
host_tools_dir() {
    if [ -n "${EDEN_BUILD_DIR:-}" ]; then
        echo "$EDEN_BUILD_DIR/tools"
        return 0
    fi
    _p1=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
    if [ "$(basename "$_p1")" = "wt" ]; then
        echo "$(dirname "$_p1")/build/tools"
    else
        echo "$_p1/build/tools"
    fi
}

# denim_tool NAME CHOICE: build tools/image/NAME and set DENIM_TOOL to it.
# Returns 1 when the python version should run instead.
#   CHOICE empty   Denim, or python when Denim is missing or does not build
#   CHOICE denim   Denim, or stop with an error
#   CHOICE python  python
# Binaries are named by source checksum, so an image build compiles a tool
# only when its source changed.
denim_tool() {
    DENIM_TOOL=
    case $2 in
        ''|denim) ;;
        python) return 1 ;;
        *) die "unknown backend '$2' for the $1 image tool (use denim or python)" 2 ;;
    esac
    _pkg=$SCRIPT_DIR/image/$1
    _sum=$(cat "$_pkg/package.toml" "$_pkg"/src/*.den \
        "$SCRIPT_DIR"/denim/pkgs/*/src/*.den | cksum | tr ' ' '-')
    _dir=$(host_tools_dir)
    mkdir -p "$_dir" 2>/dev/null && [ -w "$_dir" ] || _dir=/tmp/eden-tools-$(id -u)
    _bin=$_dir/denim-$1-$_sum
    if [ ! -x "$_bin" ] && ! build_denim_tool "$1"; then
        [ "$2" = denim ] && die "could not build tools/image/$1 with Denim"
        warn "Denim $1 is unavailable; using $1.py"
        return 1
    fi
    DENIM_TOOL=$_bin
}

build_denim_tool() {
    [ -n "${_denim_tool_failed:-}" ] && return 1
    if [ -z "${_denim_tool_bin:-}" ]; then
        if ! eden_denim_select; then
            _denim_tool_failed=1
            return 1
        fi
        _denim_tool_bin=$EDEN_DENIM_BIN
    fi
    _denim=$_denim_tool_bin
    mkdir -p "$_dir" || return 1
    # Denim writes <package>/out, so builds of one package must not overlap.
    _waited=0
    until mkdir "$_bin.lock" 2>/dev/null; do
        # A killed build leaves its lock behind.
        [ "$_waited" -ne 180 ] || rmdir "$_bin.lock" 2>/dev/null || true
        [ "$_waited" -lt 360 ] || return 1
        _waited=$((_waited + 1))
        sleep 1
    done
    _rc=0
    if [ ! -x "$_bin" ]; then
        log "  building Denim $1 (once per source change)" >&2
        if "$_denim" build "$_pkg" -o "$_bin.tmp.$$" >"$_bin.log" 2>&1 &&
           mv -f "$_bin.tmp.$$" "$_bin"; then
            rm -rf "$_bin.log" "$_bin.tmp.$$.dSYM"
        else
            _rc=1
            warn "Denim build of $1 failed; see $_bin.log"
        fi
        rm -rf "$_pkg/out"
    fi
    rmdir "$_bin.lock" 2>/dev/null || true
    return "$_rc"
}

# need_backend NAME CHOICE WHAT: stop early if neither version can run.
need_backend() {
    denim_tool "$1" "$2" || [ -n "${PYTHON:-}" ] ||
        die "$3 needs the denim compiler or python3"
}

run_image_tool() {
    _name=$1
    _choice=$2
    shift 2
    if denim_tool "$_name" "$_choice"; then
        "$DENIM_TOOL" "$@"
    else
        [ -n "${PYTHON:-}" ] || die "$_name needs the denim compiler or python3"
        "$PYTHON" "$SCRIPT_DIR/image/$_name.py" "$@"
    fi
}

run_elf() { run_image_tool elf "${EDEN_ELF:-}" "$@"; }
run_pe() { run_image_tool pe "${EDEN_PE:-}" "$@"; }
run_verify() { run_image_tool verify "${EDEN_VERIFY:-}" "$@"; }
run_disk() { run_image_tool disk "${EDEN_DISK:-}" "$@"; }
run_fat() { run_image_tool fat "${EDEN_FAT:-}" "$@"; }
run_iso9660() { run_image_tool iso9660 "${EDEN_ISO9660:-}" "$@"; }


stage_stub() {
    if [ "$MODE" = stub-milestones ]; then
        STUB_MARKER=EDENOS-USERSPACE-OK
        marker_args="--marker EDENOS-LOADER-OK --marker RAVYNOS-KERNEL-OK --marker EDENOS-ROOT-MOUNT-OK --marker EDENOS-USERSPACE-OK"
    else
        STUB_MARKER=EDENOS-BOOTCHECK-STUB-OK
        marker_args="--marker EDENOS-BOOTCHECK-STUB-OK"
    fi
    mkdir -p "$STAGE/root/BOOT"
    [ -n "$BOOT_IMAGE" ] || BOOT_IMAGE=BOOT/BOOTSTUB.BIN
    _bs=${EDEN_BOOTSTUB:-auto}
    case $_bs in
        auto|denim|python) ;;
        *) die "unknown EDEN_BOOTSTUB '$_bs' (use auto, denim or python)" 2 ;;
    esac
    if { [ "$_bs" = denim ] && denim_tool bootstub denim; } ||
       { [ "$_bs" = auto ] && ! have nasm && denim_tool bootstub ''; }; then
        # shellcheck disable=SC2086 -- the marker list is intentionally split
        "$DENIM_TOOL" -o "$STAGE/root/$BOOT_IMAGE" $marker_args \
            || die "boot stub generation failed (Denim)"
        log "staged boot stub with the Denim generator"
    elif [ "$_bs" = auto ] && have nasm; then
        # Keep the readable .asm sources authoritative when an assembler
        # exists; the python generator is the fallback for bare hosts.
        case $MODE in
            stub)            asm=bootstub.asm ;;
            stub-milestones) asm=bootstub-milestones.asm ;;
        esac
        nasm -f bin -o "$STAGE/root/$BOOT_IMAGE" "$SCRIPT_DIR/bootstub/$asm" \
            || die "nasm failed on tools/bootstub/$asm"
        log "staged boot stub with nasm (tools/bootstub/$asm)"
    else
        [ -n "${PYTHON:-}" ] || die "need nasm or python3 to build the boot stub"
        # shellcheck disable=SC2086 -- the marker list is intentionally split
        "$PYTHON" "$SCRIPT_DIR/image/bootstub.py" -o "$STAGE/root/$BOOT_IMAGE" $marker_args \
            || die "boot stub generation failed"
        log "staged boot stub with the python generator"
    fi
    cat > "$STAGE/root/README.TXT" <<EOF
EdenOS boot smoke-test image
built-at $(epoch_iso8601 "$EPOCH")
version $VERSION
commit $SHA
This image carries no operating system; it exists to prove the portable
image pipeline (tools/mkimage.sh -> tools/bootcheck.sh) end to end.
EOF
}

# Symlinks in a staged root
#
# ISO 9660 as written here has no symlink type, and the FAT writer rejects
# them, but a real sysroot is full of them: this tree's own staging creates
# them itself (BSD/lib/bzip2/Makefile:53 `ln -sf bzdiff .../usr/bin/bzcmp`,
# BSD/lib/ncurses/Makefile:25 and friends).  So `mkimage --root` used to die
# on the first link, with "refusing to stage symlink".
#
# Policy, in order of safety:
#   * a relative link that resolves inside the staged root is replaced by a
#     copy of its target -- that is what the image should contain, and it is
#     the case the tree actually produces;
#   * anything else (absolute, escaping the root, dangling) is skipped with a
#     warning.  Following an absolute link would copy *host* files into the
#     image, which is a much worse failure than a missing convenience name.
dereference_symlinks() {
    _root=$1
    [ -d "$_root" ] || return 0
    _list="$_root/../.symlinks"
    find "$_root" -type l -print > "$_list" 2>/dev/null || return 0
    _rootreal=$(cd "$_root" && pwd -P) || return 0
    _deref=0
    _skipped=0
    while IFS= read -r _link; do
        [ -L "$_link" ] || continue
        _target=$(readlink "$_link" 2>/dev/null) || continue
        _ok=1
        case $_target in
            /*) _ok=0 ;;
        esac
        if [ "$_ok" = 1 ]; then
            _dir=$(dirname "$_link")
            _resolved=$(cd "$_dir" 2>/dev/null && cd "$(dirname "$_target")" 2>/dev/null &&
                printf '%s/%s' "$(pwd -P)" "$(basename "$_target")") || _ok=0
            if [ "$_ok" = 1 ]; then
                case $_resolved in
                    "$_rootreal"/*) ;;
                    *) _ok=0 ;;
                esac
            fi
            if [ "$_ok" = 1 ] && [ ! -e "$_resolved" ]; then _ok=0; fi
        fi
        if [ "$_ok" = 1 ]; then
            rm -f "$_link"
            if cp -RL "$_resolved" "$_link" 2>/dev/null; then
                _deref=$((_deref + 1))
                continue
            fi
            rm -rf "$_link"
            warn "could not dereference $_link (target $_target); skipping it"
            _skipped=$((_skipped + 1))
        else
            rm -f "$_link"
            warn "skipping symlink $_link -> $_target (absolute, dangling or outside the root)"
            _skipped=$((_skipped + 1))
        fi
    done < "$_list"
    rm -f "$_list"
    [ "$_deref" = 0 ] || log "dereferenced $_deref symlink(s); ISO/FAT have no symlink type"
    [ "$_skipped" = 0 ] || log "skipped $_skipped symlink(s) that pointed outside the staged root"
}

# Per-user /var/folders hash (matches dirhelper.c and BSD/libexec/eden-userdirs.c).
folder_hash_for_uid() {
    _fh_seed="ravyn-user-$1"
    if command -v shasum >/dev/null 2>&1; then
        printf '%s' "$_fh_seed" | shasum | cut -c1-20
    elif command -v sha1sum >/dev/null 2>&1; then
        printf '%s' "$_fh_seed" | sha1sum | cut -c1-20
    else
        "$PYTHON" -c 'import hashlib,sys; print(hashlib.sha1(sys.argv[1].encode()).hexdigest()[:20])' "$_fh_seed"
    fi
}

# A bare sysroot is not a bootable root volume: xnu-boot.sh adds the standard
# Darwin directory/symlink skeleton and the user databases before staging.
# --format real must do the same, or launchd starts but getty never appears
# and the guest halts (bootlog: "stalled after launchd").  Apple: the layout
# newfs_hfs/newfs and launchd/getty expect on a macOS root volume.
stage_minimal_root() {
    mkdir -p "$STAGE/root/dev" "$STAGE/root/sbin" "$STAGE/root/bin" \
        "$STAGE/root/usr/bin" "$STAGE/root/usr/sbin" "$STAGE/root/usr/libexec" \
        "$STAGE/root/usr/lib/system" "$STAGE/root/private/etc" \
        "$STAGE/root/private/var/run" "$STAGE/root/private/var/log/asl" \
        "$STAGE/root/private/var/vm" \
        "$STAGE/root/private/var/db" "$STAGE/root/private/var/root" \
        "$STAGE/root/private/var/db/launchd.db/com.apple.launchd" \
        "$STAGE/root/private/var/empty" "$STAGE/root/private/tmp" \
        "$STAGE/root/Users" "$STAGE/root/Applications" \
        "$STAGE/root/Library/Preferences" \
        "$STAGE/root/System/Library/CoreServices" \
        "$STAGE/root/System/Library/LaunchAgents" \
        "$STAGE/root/System/Library/LaunchDaemons" "$STAGE/root/Library"
    # Apple-faithful modes (host Mac `stat`, 20 Nov 2026): /private/tmp 1777,
    # /private/var/run 775, /Applications 775, launchd DB and /private/var/vm
    # 755.  launchd needs the DB dir for overrides.plist; the kernel creates
    # swapfile0 in /private/var/vm itself (xnu osfmk/vm/vm_compressor_backing_store.c).
    # The sysroot stores these under /private; the canonical paths are links,
    # exactly as on macOS (xnu-boot.sh stages the same three links).
    for pair in etc:private/etc var:private/var tmp:private/tmp; do
        link=${pair%%:*}; target=${pair#*:}
        if [ -d "$STAGE/root/$link" ] && [ ! -L "$STAGE/root/$link" ]; then
            mkdir -p "$STAGE/root/$target"
            cp -a "$STAGE/root/$link/." "$STAGE/root/$target/" || die "cannot stage $link into $target"
            rm -rf "$STAGE/root/$link"
        fi
        [ -e "$STAGE/root/$link" ] || ln -s "$target" "$STAGE/root/$link"
    done
    chmod 1777 "$STAGE/root/private/tmp"
    for f in passwd group master.passwd shells profile zprofile zshrc hosts services protocols resolv.conf; do
        [ -f "$SCRIPT_DIR/../BSD/etc/$f" ] &&
            cp -f "$SCRIPT_DIR/../BSD/etc/$f" "$STAGE/root/private/etc/$f"
    done
    chmod 600 "$STAGE/root/private/etc/master.passwd" 2>/dev/null || true
    # Apple /var/folders shape: root-owned 0755 base plus the shared 2-char
    # bucket directories (00..ff).  The buckets are root-owned sticky 01777:
    # macOS uses a root dirhelper service to create each user's 0700 subtree,
    # while EdenOS has no privileged dirhelper, so each user must be able to
    # create only its own 0700 hash/{0,T,C} subtree under the shared bucket.
    mkdir -p "$STAGE/root/private/var/folders" || die "cannot create /var/folders"
    chmod 755 "$STAGE/root/private/var/folders"
    for _vf_hi in 0 1 2 3 4 5 6 7 8 9 a b c d e f; do
        for _vf_lo in 0 1 2 3 4 5 6 7 8 9 a b c d e f; do
            _vf_dir="$STAGE/root/private/var/folders/$_vf_hi$_vf_lo"
            mkdir -p "$_vf_dir" || die "cannot create $_vf_dir"
            chmod 1777 "$_vf_dir"
        done
    done
    # Create root's and every existing user's 0700 tree as root (image
    # ownership comes from the owners manifest, since the HFS writer runs
    # unprivileged on the host) before any user can log in.
    : > "$STAGE/root-owners.txt"
    _vf_seen=" 0 "
    for _vf_pw in "$STAGE/root/private/etc/master.passwd" \
        "$STAGE/root/private/etc/passwd" \
        "$STAGE/root/private/etc/eden-passwd"; do
        [ -f "$_vf_pw" ] || continue
        while IFS=: read -r _vf_name _vf_pass _vf_uid _vf_gid _vf_rest; do
            case "$_vf_uid" in ''|*[!0-9]*) continue ;; esac
            case "$_vf_seen" in *" $_vf_uid "*) continue ;; esac
            _vf_seen="$_vf_seen$_vf_uid "
            case "$_vf_gid" in ''|*[!0-9]*) _vf_gid=0 ;; esac
            _vf_hash=$(folder_hash_for_uid "$_vf_uid")
            [ -n "$_vf_hash" ] || die "cannot hash uid $_vf_uid for /var/folders"
            _vf_sub=$(printf '%s' "$_vf_hash" | cut -c1-2)
            _vf_user="$STAGE/root/private/var/folders/$_vf_sub/$_vf_hash"
            mkdir -p "$_vf_user/0" "$_vf_user/T" "$_vf_user/C" ||
                die "cannot create /var/folders tree for uid $_vf_uid"
            chmod 0700 "$_vf_user" "$_vf_user/0" "$_vf_user/T" "$_vf_user/C"
            for _vf_leaf in "$_vf_user" "$_vf_user/0" "$_vf_user/T" "$_vf_user/C"; do
                _vf_rel=${_vf_leaf#"$STAGE/root/"}
                printf '%s %s %s\n' "$_vf_uid" "$_vf_gid" "$_vf_rel" >> "$STAGE/root-owners.txt"
            done
        done < "$_vf_pw"
    done
    chmod 775 "$STAGE/root/private/var/run" "$STAGE/root/Applications"
    chmod 755 "$STAGE/root/private/var/vm" "$STAGE/root/private/var/log" \
        "$STAGE/root/private/var/db/launchd.db" \
        "$STAGE/root/private/var/db/launchd.db/com.apple.launchd" \
        "$STAGE/root/Users" "$STAGE/root/Library/Preferences" \
        "$STAGE/root/System/Library/LaunchAgents"
    # Gate-only test jobs (W1's WindowServer draw proof, etc.) are installed
    # by xnu-boot --test-job for specific gates; they are not part of a
    # production root volume.  Leaving org.eden.d16ws-app in a real image
    # launches WindowServer and its D16 crash pollutes the boot verdict.
    rm -f "$STAGE/root/System/Library/LaunchDaemons"/org.eden.d16ws*.plist
    if [ "${EDEN_KEEP_TEST_APPS:-0}" != 1 ]; then
        rm -rf "$STAGE/root/Applications/Hex Fiend.app" "$STAGE/root/Applications/VLC.app" "$STAGE/root/Applications/Alacritty.app"
    fi
    if [ -d "$STAGE/root/System/Library/Frameworks/AppKit.framework" ] && \
       [ ! -s "$STAGE/root/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car" ]; then
        die "HarmonyTheme.car missing from staged desktop root (run tools/build-harmony-theme.py --arch $ARCH)"
    fi
    if [ -d "$STAGE/root/System/Applications/Pulse.app" ]; then
        if [ ! -x "$STAGE/root/usr/libexec/eden-sysmond" ] || \
           [ ! -s "$STAGE/root/System/Library/LaunchDaemons/org.edenos.sysmond.plist" ]; then
            die "eden-sysmond or org.edenos.sysmond.plist missing from staged desktop root"
        fi
    fi
}


stage_root() {
    [ -d "$ROOT_DIR" ] || die "staging root is not a directory: $ROOT_DIR"
    [ -n "$(ls -A "$ROOT_DIR" 2>/dev/null)" ] || die "staging root is empty: $ROOT_DIR"
    # Copy the tree so --kernel can add to it without touching the caller's
    # directory, and so a partially written root cannot produce a torn image.
    # Resolve ROOT_DIR first so a symlinked root is copied as a directory, not a link.
    # Use APFS copy-on-write (cp -cR) on the same volume, falling back to cp -R.
    _root_real=$(cd "$ROOT_DIR" && pwd -P) || die "cannot resolve staging root: $ROOT_DIR"
    rm -rf "$STAGE/root"
    if ! cp -cR "$_root_real" "$STAGE/root" 2>/dev/null; then
        rm -rf "$STAGE/root"
        mkdir -p "$STAGE/root"
        cp -R "$_root_real/." "$STAGE/root/" || die "failed to copy $ROOT_DIR"
    fi
    # macOS clonefile/cp strips setuid/setgid bits; restore them so setuid
    # utilities (su, etc.) remain privileged inside the built image.
    (cd "$_root_real" && find . -perm -4000 -print) | while IFS= read -r _sp; do
        chmod u+s "$STAGE/root/$_sp" 2>/dev/null || true
    done
    (cd "$_root_real" && find . -perm -2000 -print) | while IFS= read -r _sp; do
        chmod g+s "$STAGE/root/$_sp" 2>/dev/null || true
    done
    if [ "$REAL" = 1 ]; then stage_minimal_root; fi
    if [ -n "$KERNEL" ]; then
        [ -f "$KERNEL" ] || die "kernel not found: $KERNEL"
        # The loader searches EFI/KERNEL.ELF first and BOOT/KERNEL second
        # (see tools/bootloader/uefi_stub.c); stage both names so either
        # convention works and the shell's `kernel` builtin finds it.
        if [ "$REAL" = 1 ]; then
            kmagic=$(od -An -tx1 -N4 "$KERNEL" | tr -d ' \n') ||
                die "cannot read --kernel $KERNEL"
            [ "$kmagic" = cffaedfe ] ||
                die "--kernel $KERNEL is not a Mach-O 64-bit kernel (magic $kmagic)"
        elif [ "$ARCH" = arm64 ]; then
            # tools/image/elf.py validates EM_X86_64 only; arm64 kernels are
            # Mach-O and reach images through --format real.
            die "--kernel ELF validation is x86_64-only; for --arch arm64 use --format real with a Mach-O kernel" 2
        else
            run_elf "$KERNEL" --require-load \
                --min-vaddr 0x100000 --max-end 0x100000000 -q ||
                die "--kernel $KERNEL is not a loadable x86-64 kernel ELF"
            log "validated --kernel"
        fi
        mkdir -p "$STAGE/root/EFI" "$STAGE/root/BOOT"
        cp "$KERNEL" "$STAGE/root/EFI/KERNEL.ELF"
        cp "$KERNEL" "$STAGE/root/BOOT/KERNEL"
        log "staged $(human_size "$(file_size "$KERNEL")") kernel as EFI/KERNEL.ELF (and BOOT/KERNEL)"
    fi
    if [ -n "$SHELL" ]; then
        [ -f "$SHELL" ] || die "shell not found: $SHELL"
        need_backend pe "${EDEN_PE:-}" "validating --shell"
        run_pe "$SHELL" --require-subsystem 10 -q ||
            die "--shell $SHELL is not a PE32+ EFI application"
        mkdir -p "$STAGE/root/EFI"
        cp "$SHELL" "$STAGE/root/EFI/SHELL.EFI"
        log "staged $(human_size "$(file_size "$SHELL")") shell as EFI/SHELL.EFI"
    fi
    # BIOS and UEFI boot images are different programs: a PE32+ EFI
    # application cannot be an El Torito BIOS boot image and vice versa, so
    # they are detected separately and never fall back into each other.
    if [ -z "$BOOT_IMAGE" ]; then
        for candidate in BOOT/LOADER BOOT/BOOT.BIN BOOT/BOOTSTUB.BIN; do
            if [ -f "$STAGE/root/$candidate" ]; then BOOT_IMAGE=$candidate; break; fi
        done
    fi
    if [ -n "$EFI_PAYLOAD" ]; then
        # El Torito's UEFI entry is a *partition image*, not a program: EDK2's
        # PartitionDxe exposes it as a block device and BDS then looks for a
        # file system on it.  A bare PE has none, which is exactly how the
        # first OVMF ISO boot failed ("failed to load ... Not Found").  So
        # wrap the application in the FAT volume every UEFI ISO ships.
        [ -f "$STAGE/root/$EFI_PAYLOAD" ] ||
            die "--efi-payload $EFI_PAYLOAD is not present in the staged root"
        need_backend pe "${EDEN_PE:-}" "--efi-payload"
        if ! run_pe "$STAGE/root/$EFI_PAYLOAD" \
                --require-subsystem 10 -q; then
            die "--efi-payload $EFI_PAYLOAD is not a PE32+ EFI application (see above)"
        fi
        wrap="$STAGE/efiboot"
        rm -rf "$wrap"
        mkdir -p "$wrap/EFI/BOOT" || die "cannot create the EFI boot staging dir"
        case $EFI_PAYLOAD in
            *BOOTAA64.EFI) efifile=BOOTAA64.EFI ;;
            *BOOTX64.EFI)  efifile=BOOTX64.EFI ;;
            *)             efifile=$EFI_LOADER_NAME ;;
        esac
        cp "$STAGE/root/$EFI_PAYLOAD" "$wrap/EFI/BOOT/$efifile" ||
            die "cannot stage $EFI_PAYLOAD"
        # The loader inside this volume has to be able to find what it boots:
        # firmware only mounts the El Torito FAT image, so anything left
        # outside it (the kernel, the shell, the extras) is invisible to it.
        # Every such file is copied here as well.
        for rel in EFI/KERNEL.ELF BOOT/KERNEL EFI/SHELL.EFI $EFI_INCLUDES; do
            [ -f "$STAGE/root/$rel" ] || continue
            mkdir -p "$wrap/$(dirname "$rel")" || die "cannot create $wrap/$(dirname "$rel")"
            cp "$STAGE/root/$rel" "$wrap/$rel" || die "cannot stage $rel into the EFI volume"
            log "  efi volume: $rel"
        done
        # Let the writer size the volume from its contents.  A fixed 4 MiB is
        # the smallest legal FAT16 shape and works for a bare loader, but the
        # documented pipeline also puts the kernel and shell in this volume;
        # with a real payload the build then failed with "staged tree does not
        # fit" even though fat.py can grow the image.
        EFI_IMAGE=BOOT/EFIBOOT.IMG
        mkdir -p "$STAGE/root/BOOT"
        run_fat build "$wrap" \
            -o "$STAGE/root/$EFI_IMAGE" --no-gpt \
            --label EFIBOOT --timestamp "$EPOCH" >/dev/null ||
            die "could not build the FAT boot image for --efi-payload"
        log "  efi payload: $EFI_PAYLOAD -> $EFI_IMAGE ($(human_size "$(file_size "$STAGE/root/$EFI_IMAGE")"), FAT16)"
    fi
    # The El Torito UEFI entry only exists on ISO images.  Auto-detecting (and
    # rejecting a bare PE) for --format img/real would refuse the normal GPT
    # ESP layout, whose loader legitimately sits at EFI/BOOT/<name>.EFI inside
    # the FAT volume being written.
    case $FORMAT in iso|both) _want_efi_entry=1 ;; *) _want_efi_entry=0 ;; esac
    if [ -z "$EFI_IMAGE" ] && [ "$_want_efi_entry" = 1 ]; then
        if [ "$ARCH" = arm64 ]; then
            _efi_candidates="EFI/BOOT/BOOTAA64.EFI BOOT/BOOTAA64.EFI EFI/BOOT/BOOTX64.EFI"
        else
            _efi_candidates="EFI/BOOT/BOOTX64.EFI BOOT/BOOTX64.EFI EFI/BOOT/BOOTAA64.EFI"
        fi
        for candidate in $_efi_candidates; do
            if [ -f "$STAGE/root/$candidate" ]; then EFI_IMAGE=$candidate; break; fi
        done
    fi
    if [ -n "$BOOT_IMAGE" ] && [ ! -f "$STAGE/root/$BOOT_IMAGE" ]; then
        die "--boot-image $BOOT_IMAGE is not present in the staged root"
    fi
    if [ -n "$EFI_IMAGE" ] && [ ! -f "$STAGE/root/$EFI_IMAGE" ]; then
        die "--efi-image $EFI_IMAGE is not present in the staged root"
    fi
    # An El Torito UEFI entry must be a FAT volume containing an EFI
    # application; firmware mounts it as a partition.  A bare PE32+ file (the
    # old instruction) is caught here with an actionable message instead of
    # being discovered as a timeout.
    if [ -n "$EFI_IMAGE" ] && [ -z "$EFI_PAYLOAD" ] && [ "$_want_efi_entry" = 1 ]; then
        need_backend verify "${EDEN_VERIFY:-}" "validating --efi-image"
        need_backend pe "${EDEN_PE:-}" "validating --efi-image"
        if ! run_verify efiboot \
                "$STAGE/root/$EFI_IMAGE" -q 2>/dev/null; then
            if run_pe "$STAGE/root/$EFI_IMAGE" \
                    --require-subsystem 10 -q 2>/dev/null; then
                die "--efi-image $EFI_IMAGE is a bare PE file.  Firmware mounts \
the El Torito UEFI entry as a partition and needs a file system on it: pass \
--efi-payload $EFI_IMAGE instead, or a FAT image with EFI/BOOT/$EFI_LOADER_NAME"
            fi
            die "--efi-image $EFI_IMAGE is not a FAT volume with an EFI application"
        fi
        log "  efi image: $EFI_IMAGE is a FAT volume with an EFI application"
    fi
    # ISO 9660 and FAT have no symlink type, so the legacy formats flatten
    # links.  The real image uses HFS+ (which stores symlinks natively) and
    # must keep /etc -> private/etc and friends intact.
    if [ "$REAL" = 0 ]; then
        dereference_symlinks "$STAGE/root"
    else
        log "keeping symlinks for the Apple_HFS root (--format real)"
    fi
}

step "staging ($MODE)"
case $MODE in
    stub|stub-milestones) stage_stub ;;
    root)                 stage_root ;;
esac

# "Ship less": the shipped image (build-image.sh sets EDEN_SHIP_LESS=1 for both
# arm64 and amd64) drops debug/local symbols, build/dev/test artifacts, and the
# local-AI stack from the staged root before it is packed.  Gate and test
# images built with mkimage directly (or via eden-desktop.sh) leave the flag
# unset and keep their probes.
if [ "${EDEN_SHIP_LESS:-0}" = 1 ]; then
    sh "$SCRIPT_DIR/prune-stage-root.sh" "$STAGE/root"
fi

STAGED_FILES=$(find "$STAGE/root" -type f | wc -l | tr -d ' ')
STAGED_BYTES=$(find "$STAGE/root" -type f -exec cat {} + 2>/dev/null | wc -c | tr -d ' ')
log "  $STAGED_FILES file(s), $(human_size "$STAGED_BYTES")"

# --------------------------------------------------------------------------
# Backend selection
# --------------------------------------------------------------------------
[ "$FORMAT" = iso ] || [ "$FORMAT" = img ] || [ "$FORMAT" = both ] ||
    [ "$FORMAT" = real ] || [ "$FORMAT" = hfs ] ||
    die "--format must be iso, img, both, real or hfs" 2

want_iso=0; want_img=0
case $FORMAT in
    iso)  want_iso=1 ;;
    img)  want_img=1 ;;
    both) want_iso=1; want_img=1 ;;
    real) : ;;  # handled by write_real(), not by the ISO/FAT backends
    hfs)  : ;;  # handled by write_hfs_root(), no loader required
esac

ISO_BACKEND=
IMG_BACKEND=
if [ "$want_iso" = 1 ]; then
    case $BACKEND in
        auto|xorriso)
            if have xorriso; then ISO_BACKEND=xorriso
            elif [ "$BACKEND" = xorriso ]; then die "--backend xorriso requested but xorriso is missing"
            else ISO_BACKEND=python; fi ;;
        python) ISO_BACKEND=python ;;
        mtools) die "--backend mtools cannot write ISO images; use xorriso or python" 2 ;;
        *) die "unknown --backend: $BACKEND" 2 ;;
    esac
fi
if [ "$want_img" = 1 ]; then
    case $BACKEND in
        # auto prefers the Python writer for .img.  It is dependency-free and
        # byte-reproducible (proven in CI); mtools is not reproducible, and
        # two builds of the same tree differ inside the FAT volume, so making
        # it the default would put a non-reproducible artifact on the default
        # path.  Ask for --backend mtools explicitly when you want it; CI does,
        # in the structure and reproducibility jobs.
        auto)      if [ -n "${PYTHON:-}" ]; then IMG_BACKEND=python
                   elif have mformat && have mcopy; then IMG_BACKEND=mtools
                   else IMG_BACKEND=python; fi ;;
        mtools)    need mformat mcopy; IMG_BACKEND=mtools ;;
        python)    IMG_BACKEND=python ;;
        xorriso)   die "--backend xorriso cannot write .img; use mtools or python" 2 ;;
        *)         die "unknown --backend: $BACKEND" 2 ;;
    esac
fi

# --------------------------------------------------------------------------
# Output naming
# --------------------------------------------------------------------------
BASE=
if [ -n "$OUT" ]; then
    case $OUT in
        *.iso|*.img) BASE=${OUT%.*} ;;
        *) BASE=$OUT ;;
    esac
else
    case $MODE in
        stub|stub-milestones) BASE="edenos-stub-${SHA}" ;;
        root)                 BASE="edenos-${VERSION}-${SHA}" ;;
    esac
fi
mkdir -p "$(dirname -- "$BASE")" 2>/dev/null || true
[ -n "$MANIFEST" ] || MANIFEST="${BASE}.manifest.txt"
[ -n "$JSON_OUT" ] || JSON_OUT="${BASE}.build.json"

if [ "$DRY_RUN" = 1 ]; then
    step "plan"
    printf '  mode           %s\n' "$MODE"
    printf '  arch           %s\n' "$ARCH"
    printf '  stage          %s file(s), %s\n' "$STAGED_FILES" "$(human_size "$STAGED_BYTES")"
    printf '  format(s)      %s\n' "$FORMAT"
    if [ "$want_iso" = 1 ]; then printf '  iso            %s.iso  (backend: %s)\n' "$BASE" "$ISO_BACKEND"; fi
    if [ "$want_img" = 1 ]; then printf '  img            %s.img  (backend: %s)\n' "$BASE" "$IMG_BACKEND"; fi
    if [ "$REAL" = 1 ]; then
        if [ "$LOW_DISK_SIDECARS" = 1 ]; then
            printf '  real           %s.hfs.img + %s.esp.img  (low-disk two-drive sidecars)\n' "$BASE" "$BASE"
        else
            printf '  real           %s.img  (ESP 0x0B + Apple_HFS 0xAF)\n' "$BASE"
        fi
    fi
    if [ "$HFS_ONLY" = 1 ]; then printf '  hfs            %s.img  (MBR-wrapped Apple_HFS root)\n' "$BASE"; fi
    printf '  boot image     %s\n' "${BOOT_IMAGE:-<none>}"
    [ -n "$EFI_IMAGE" ] && printf '  efi image      %s\n' "$EFI_IMAGE"
    printf '  timestamp      %s\n' "$EPOCH"
    printf '  volume id      %s\n' "$VOLUME_ID"
    # The full command plan: the same pure-Python writer commands run on both
    # macOS and Linux (no hdiutil/cp -c/BSD sed -i/stat -f), so this is the
    # complete Linux command plan too.  Host-only fsck gates skip on Linux.
    printf '  command plan (portable, rootless):\n'
    printf '    # the Denim build of each tool runs instead when denim is installed (not hfs)\n'
    printf '    python3 tools/image/iso9660.py build  # when --format iso, python backend\n'
    printf '    python3 tools/image/fat.py build      # when --format img, python backend\n'
    if [ "$REAL" = 1 ]; then
        printf '    python3 tools/image/fat.py build <ESP tree> -o %s.esp.img --no-gpt --label EFIBOOT --timestamp %s\n' "$BASE" "$EPOCH"
        printf '    python3 tools/image/hfs.py build -o %s.hfs.img --root <stage> --partition mbr --label %s --free-mb %s\n' "$BASE" "$VOLUME_ID" "$HFS_FREE_MB"
        if [ "$LOW_DISK_SIDECARS" = 0 ]; then
            printf '    python3 tools/image/disk.py build --esp %s.esp.img --hfs %s.hfs.img -o %s.img\n' "$BASE" "$BASE" "$BASE"
        fi
    fi
    if [ "$HFS_ONLY" = 1 ]; then
        printf '    python3 tools/image/hfs.py build -o %s.img --root <stage> --partition mbr --label %s --free-mb %s\n' "$BASE" "$VOLUME_ID" "$HFS_FREE_MB"
    fi
    printf '    python3 tools/image/verify.py <iso|img> <artifact>  # when --verify\n'
    printf '  host-only gates (skipped on Linux): w3-fsck.sh, w3-fsckdisk.sh\n'
    exit 0
fi

# --------------------------------------------------------------------------
# Timestamps
#
# Stage files are created seconds apart, and both writers record file
# modification times in directory entries, so two builds of the *same* content
# produced different bytes whenever they straddled a second boundary.  On
# macOS with xorriso 1.5.8 the pipeline self-test caught it (two ISOs, same
# size, different sha256); on Linux xorriso 1.5.6 it only passed because the
# two runs happened to land inside one second.  Normalise the staging tree to
# the build epoch in UTC -- both backends then see identical inputs.
# --------------------------------------------------------------------------
normalize_mtimes() {
    [ -d "$STAGE/root" ] || return 0
    stamp=$("$PYTHON" -c 'import sys,time
print(time.strftime("%Y%m%d%H%M.%S", time.gmtime(int(sys.argv[1]))))' "$EPOCH") ||
        { warn "could not format the build timestamp; leaving mtimes alone"
          return 0; }
    # TZ=UTC0 keeps both touch and the formatter on UTC on every host.
    # -h: stamp the links, not what they point at.  Links are guest paths: here
    # they dangle (touch would create the target) or name a file on the host.
    find "$STAGE/root" -exec env TZ=UTC0 touch -h -t "$stamp" {} + 2>/dev/null ||
        warn "could not normalise staged mtimes; output may not be reproducible"
}

# --------------------------------------------------------------------------
# Writers
# --------------------------------------------------------------------------

# Ensure the canonical arm64 loader exists and is fresh.  The location
# contract (Docs/arm64/BOOT-CONTRACT.md §1) is tools/bootloader/BOOTAA64.EFI,
# built by tools/bootloader/build-arm64.sh; mkimage and xnu-boot.sh share it.
# Callers hold coord/buildlock, so rebuilding here cannot race another lane.
ensure_arm64_loader() {
    _loader="$SCRIPT_DIR/bootloader/BOOTAA64.EFI"
    _stale=0
    [ -f "$_loader" ] || _stale=1
    if [ "$_stale" = 0 ]; then
        for _src in "$SCRIPT_DIR/bootloader/uefi_stub_arm64.c" \
                    "$SCRIPT_DIR/bootloader/xnu_handoff_arm64.S" \
                    "$SCRIPT_DIR/bootloader/build-arm64.sh"; do
            [ "$_loader" -ot "$_src" ] && _stale=1
        done
    fi
    [ "$_stale" = 0 ] && return 0
    [ -f "$SCRIPT_DIR/bootloader/build-arm64.sh" ] ||
        die "arm64 loader is missing/stale and its builder is absent: $SCRIPT_DIR/bootloader/build-arm64.sh"
    log "  real ESP: building arm64 loader (tools/bootloader/build-arm64.sh)"
    sh "$SCRIPT_DIR/bootloader/build-arm64.sh" -q ||
        die "building the arm64 loader failed (tools/bootloader/build-arm64.sh)"
    [ -f "$_loader" ] || die "arm64 loader build produced no $_loader"
}



# Build the EFI system partition for a real boot.  OVMF loads
# EFI/BOOT/BOOTX64.EFI from it, and that loader reads the kernel and kexts from
# the same volume (tools/bootloader/uefi_stub.c).  The layout mirrors the
# already-proven ESP that xnu-boot.sh stages into $OUT/fat.
stage_real_esp() {
    esp="$1"
    rm -rf "$esp"
    mkdir -p "$esp/EFI/BOOT" "$esp/System/Library/Kernels" \
             "$esp/System/Library/Extensions" || die "cannot create ESP tree"

    if [ -n "$ESP_ROOT" ]; then
        cp -R "$ESP_ROOT/." "$esp/" || die "cannot copy --esp-root $ESP_ROOT"
    else
        if [ "$ARCH" = arm64 ] && [ "${EDEN_KCGEN:-}" = denim ]; then
            _kern_in=
            for candidate in System/Library/Kernels/kernel EFI/KERNEL.ELF BOOT/KERNEL; do
                [ -f "$STAGE/root/$candidate" ] && { _kern_in="$STAGE/root/$candidate"; break; }
            done
            [ -n "$_kern_in" ] || _kern_in="$SYSROOT_FALLBACK/System/Library/Kernels/kernel"
            [ -f "$_kern_in" ] || die "EDEN_KCGEN=denim: no kernel to build a kernelcache from"
            _kext_in="$STAGE/root/System/Library/Extensions"
            if [ ! -d "$_kext_in/." ] || [ -z "$(ls -A "$_kext_in" 2>/dev/null)" ]; then
                _kext_in="$SYSROOT_FALLBACK/System/Library/Extensions"
            fi
            [ -d "$_kext_in" ] || die "EDEN_KCGEN=denim: no kext directory"
            denim_tool kcgen denim
            mkdir -p "$STAGE/root/System/Library/Kernels"
            "$DENIM_TOOL" --format coalesced \
                --kernel "$_kern_in" --kext-dir "$_kext_in" \
                --out "$STAGE/root/System/Library/Kernels/kernelcache" ||
                die "Denim kcgen failed"
            log "  real ESP: kernelcache regenerated by Denim kcgen"
        fi
        # The loader: prefer one staged in the root, else this build's own.
        # arm64 firmware loads \EFI\BOOT\BOOTAA64.EFI; x86_64 loads BOOTX64.EFI.
        if [ -f "$STAGE/root/EFI/BOOT/$EFI_LOADER_NAME" ]; then
            cp "$STAGE/root/EFI/BOOT/$EFI_LOADER_NAME" "$esp/EFI/BOOT/$EFI_LOADER_NAME"
        elif [ "$ARCH" = arm64 ]; then
            # Canonical location contract (BOOT-CONTRACT §1): build the A2
            # loader when missing/stale, then stage it.  A loader staged in
            # the root (above) still wins, so stub/test roots are untouched.
            ensure_arm64_loader
            cp "$SCRIPT_DIR/bootloader/$EFI_LOADER_NAME" "$esp/EFI/BOOT/$EFI_LOADER_NAME"
        elif [ -f "$SCRIPT_DIR/bootloader/$EFI_LOADER_NAME" ]; then
            cp "$SCRIPT_DIR/bootloader/$EFI_LOADER_NAME" "$esp/EFI/BOOT/$EFI_LOADER_NAME"
        elif [ -n "$EFI_PAYLOAD" ] && [ -f "$STAGE/root/$EFI_PAYLOAD" ]; then
            cp "$STAGE/root/$EFI_PAYLOAD" "$esp/EFI/BOOT/$EFI_LOADER_NAME"
        else
            die "no loader for the ESP: staged EFI/BOOT/$EFI_LOADER_NAME, --efi-payload, or tools/bootloader/$EFI_LOADER_NAME (run tools/bootloader/build.sh)"
        fi
        # The kernel is staged by stage_root() when --kernel was passed;
        # otherwise use the one already in the sysroot.
        kern_src=
        for candidate in System/Library/Kernels/kernel EFI/KERNEL.ELF BOOT/KERNEL; do
            [ -f "$STAGE/root/$candidate" ] && { kern_src="$STAGE/root/$candidate"; break; }
        done
        [ -n "$kern_src" ] ||
            die "no kernel for the ESP: pass --kernel PATH or stage System/Library/Kernels/kernel"
        # The loader tries \EFI\KERNEL.ELF and \BOOT\KERNEL first; those are
        # 8.3 names, which OVMF resolves even on a FAT volume whose VFAT long
        # names it cannot read.  Stage every alias the loader knows.
        mkdir -p "$esp/EFI" "$esp/BOOT"
        # Docs/arm64/BOOT-CONTRACT.md: the arm64 loader tries \EFI\KERNEL,
        # \BOOT\KERNEL, \EFI\KERNEL.ELF in that order; stage every alias.
        # arm64 kernelcache (tools/image/kcgen.py output in the sysroot,
        # Docs/arm64/A6b.md): when present it replaces the plain kernel at
        # the loader aliases -- the prelinked kexts live inside it -- while
        # the plain kernel stays at System/Library/Kernels/kernel.
        kc_src=
        if [ "$ARCH" = arm64 ] && [ -f "$STAGE/root/System/Library/Kernels/kernelcache" ]; then
            kc_src="$STAGE/root/System/Library/Kernels/kernelcache"
            _kc_magic=$(od -An -tx1 -N4 "$kc_src" | tr -d ' \n') ||
                die "cannot read ESP kernelcache"
            [ "$_kc_magic" = cffaedfe ] ||
                die "ESP kernelcache is not a Mach-O 64-bit kernelcache (magic $_kc_magic)"
        fi
        for dest in EFI/KERNEL EFI/KERNEL.ELF BOOT/KERNEL; do
            if [ -n "$kc_src" ]; then
                cp "$kc_src" "$esp/$dest"
            else
                cp "$kern_src" "$esp/$dest"
            fi
        done
        cp "$kern_src" "$esp/System/Library/Kernels/kernel"
        if [ -n "$kc_src" ]; then
            log "  real ESP: kernelcache staged as EFI/KERNEL (+aliases); plain kernel at System/Library/Kernels/kernel"
        fi
        kext_src="$STAGE/root/System/Library/Extensions"
        if [ ! -d "$kext_src/." ] || [ -z "$(ls -A "$kext_src" 2>/dev/null)" ]; then
            # xnu-boot stages the userland and the ESP separately, so a
            # userland-only staged root has no kexts.  Fall back to the build
            # sysroot for this arch (sysroot-arm64 for arm64, never the x86_64
            # sysroot), which is where xnu-boot reads them from too.
            kext_src="$SYSROOT_FALLBACK/System/Library/Extensions"
        fi
        if [ -d "$kext_src" ]; then
            kext_count=0
            for kx in "$kext_src"/*.kext; do
                [ -d "$kx" ] || continue
                cp -RL "$kx" "$esp/System/Library/Extensions/"
                kext_count=$((kext_count + 1))
            done
            # hfs.kext links against com.apple.filesystems.hfs.encodings,
            # which lives outside the sysroot's Extensions (xnu-boot stages
            # it from the kernel tree).  Without it hfs.kext fails to load
            # ("library kext ... not found"), the kernel cannot mount the
            # Apple_HFS root, and IOFindBSDRoot waits forever (errno 19).
            # The built bundle lives in the object tree.  Objdirs are keyed by
            # the ORIGINAL source path, so in a private worktree the exact
            # BUILD_DIR$(repo_root) path below is absent; search the build
            # tree as a fallback.
            enc_src="$BUILD_DIR_DEFAULT$(repo_root)/Kernel/Extensions/hfs/hfs_encodings/hfs_encodings.kext"
            if [ ! -d "$enc_src" ]; then
                enc_src=$(find "$BUILD_DIR_DEFAULT" -type d \
                    -name hfs_encodings.kext -print -quit 2>/dev/null || true)
            fi
            if [ -n "$enc_src" ] && [ -d "$enc_src" ] &&
               [ ! -d "$esp/System/Library/Extensions/hfs_encodings.kext" ]; then
                cp -RL "$enc_src" "$esp/System/Library/Extensions/"
                kext_count=$((kext_count + 1))
            fi
            find "$esp/System/Library/Extensions" -name '*.dSYM' \
                -exec rm -rf {} + 2>/dev/null || true
            log "  real ESP: $kext_count kext bundle(s)"
        fi
        for rel in $EFI_INCLUDES; do
            [ -f "$STAGE/root/$rel" ] || continue
            mkdir -p "$esp/$(dirname "$rel")"
            cp "$STAGE/root/$rel" "$esp/$rel"
        done
        if [ -n "$BOOT_ARGS" ]; then
            printf '%s\n' "$BOOT_ARGS" > "$esp/boot-args"
        fi
    fi
    if [ -n "$DTB" ]; then
        [ -f "$DTB" ] || die "--dtb file not found: $DTB"
        _dtb_magic=$(od -An -tx1 -N4 "$DTB" | tr -d ' \n') || die "cannot read --dtb $DTB"
        [ "$_dtb_magic" = d00dfeed ] || die "--dtb $DTB is not an FDT (magic $_dtb_magic, expected d00dfeed)"
        mkdir -p "$esp/EFI" || die "cannot create ESP EFI dir"
        cp "$DTB" "$esp/EFI/DTB" || die "cannot stage --dtb $DTB into the ESP"
        log "  real ESP: DTB staged as EFI/DTB ($(human_size "$(file_size "$DTB")"))"
    fi

    [ -n "${PYTHON:-}" ] || die "the real image writer needs python3"
    _pe_info=$(run_pe "$esp/EFI/BOOT/$EFI_LOADER_NAME" \
        --require-subsystem 10) || die "ESP loader is not a PE32+ EFI application"
    # Firmware only loads its own architecture; a wrong-machine loader would
    # surface as a silent boot timeout, so refuse it here.
    case $ARCH in
        arm64)  printf '%s\n' "$_pe_info" | grep -q 'machine.*aarch64' ||
                    die "ESP loader $EFI_LOADER_NAME is not an AArch64 PE (expected for --arch arm64): $(printf '%s\n' "$_pe_info" | grep machine || true)" ;;
        x86_64) printf '%s\n' "$_pe_info" | grep -q 'machine.*x86_64' ||
                    die "ESP loader $EFI_LOADER_NAME is not an x86_64 PE (expected for --arch x86_64): $(printf '%s\n' "$_pe_info" | grep machine || true)" ;;
    esac
    if [ -f "$esp/System/Library/Kernels/kernel" ]; then
        # The real kernel is Mach-O 64-bit (the loader's Mach-O path), not the
        # ELF the stub pipeline wraps; check the magic byte-for-byte.
        magic=$(od -An -tx1 -N4 "$esp/System/Library/Kernels/kernel" |
            tr -d ' \n') || die "cannot read ESP kernel"
        [ "$magic" = cffaedfe ] ||
            die "ESP kernel is not a Mach-O 64-bit kernel (magic $magic)"
    fi
    chmod -R u+rwX "$esp" || true
    log "  real ESP: $(find "$esp" -type f | wc -l | tr -d ' ') files"
}

MKHFS_BIN=
MKHFS_ACTIVE=0
ensure_native_hfs() {
    if [ -n "${EDEN_MKHFS_BIN:-}" ] && [ -x "$EDEN_MKHFS_BIN" ]; then
        MKHFS_BIN=$EDEN_MKHFS_BIN
        MKHFS_ACTIVE=1
        return 0
    fi
    _src="${EDEN_MKHFS_SRC:-$SCRIPT_DIR/image/mkhfs.c}"
    [ -f "$_src" ] || return 1
    _cc=$(command -v clang 2>/dev/null || command -v cc 2>/dev/null || true)
    [ -n "$_cc" ] || return 1
    _bindir=$(host_tools_dir)
    if mkdir -p "$_bindir" 2>/dev/null && [ -w "$_bindir" ]; then
        MKHFS_BIN="$_bindir/mkhfs"
    else
        MKHFS_BIN="/tmp/eden-mkhfs-$(id -u)"
    fi
    if [ ! -x "$MKHFS_BIN" ] || [ "$_src" -nt "$MKHFS_BIN" ]; then
        _tmp="${MKHFS_BIN}.tmp.$$"
        log "  building native C hfs writer ($_cc -> $MKHFS_BIN)"
        if "$_cc" -O3 -std=c11 -Wall -Wextra -framework CoreFoundation -o "$_tmp" "$_src"; then
            mv -f "$_tmp" "$MKHFS_BIN"
        else
            rm -f "$_tmp"
            warn "native mkhfs compile failed; falling back to hfs.py"
            MKHFS_BIN=
            MKHFS_ACTIVE=0
            return 1
        fi
    fi
    MKHFS_ACTIVE=1
    return 0
}

# HFS stays on the C writer: the Denim port copies whole files per folder and
# needs minutes and gigabytes for a full sysroot (EDEN_HFS=denim opts in).
run_hfs() {
    case "${EDEN_HFS:-native}" in
        native|c)
            if ensure_native_hfs; then
                "$MKHFS_BIN" "$@"
                return $?
            fi
            "$PYTHON" "$SCRIPT_DIR/image/hfs.py" "$@"
            ;;
        *)
            run_image_tool hfs "$EDEN_HFS" "$@"
            ;;
    esac
}

run_hfs_root() {
    if [ -f "$STAGE/root-owners.txt" ]; then
        run_hfs build "$@" --owners-file "$STAGE/root-owners.txt"
    else
        run_hfs build "$@"
    fi
}


# Build a single bootable disk: MBR with a FAT16 ESP (0x0B) and an Apple_HFS
# root (0xAF), using only the pure-Python writers (no root, no mount).
# Build only the MBR-wrapped Apple_HFS root volume.  This is the same root
# that --format real emits as its <base>.hfs.img sidecar, but it needs no
# loader/kernel/kexts, so it can be built and checked with fsck_hfs on any
# host.  Used by tools/tests/w3-fsck.sh and the CI structure job.
write_hfs_root() {
    out=$1
    case ${EDEN_HFS:-native} in native|c|denim) ;; *) [ -n "${PYTHON:-}" ] || die "--format hfs needs python3" ;; esac
    normalize_mtimes
    run_hfs_root -o "$out" \
        --root "$STAGE/root" --partition mbr --label "$VOLUME_ID" \
        --free-mb "$HFS_FREE_MB" ||
        die "HFS+ root writer failed"
}

write_real() {
    out=$1
    base=${out%.img}
    [ -n "${PYTHON:-}" ] || die "--format real needs python3"
    normalize_mtimes

    stage_real_esp "$STAGE/esp"
    if [ "$LOW_DISK_SIDECARS" = 1 ]; then
        run_fat build "$STAGE/esp" \
            -o "$base.esp.img" --no-gpt --label EFIBOOT --timestamp "$EPOCH" ||
            die "FAT16 ESP writer failed"
        run_hfs_root -o "$base.hfs.img" \
            --root "$STAGE/root" --partition mbr --label "$VOLUME_ID" \
            --free-mb "$HFS_FREE_MB" ||
            die "two-drive HFS root writer failed"
        log "  two-drive bundle (low-disk): $(basename "$base.hfs.img") + $(basename "$base.esp.img")"
        return 0
    fi

    run_fat build "$STAGE/esp" \
        -o "$STAGE/esp.img" --no-gpt --label EFIBOOT --timestamp "$EPOCH" ||
        die "FAT16 ESP writer failed"

    # hfs.py stores symlinks as slnk entries; cp -R above preserved them.
    run_hfs_root -o "$STAGE/root.hfs" \
        --root "$STAGE/root" --partition none --label "$VOLUME_ID" \
        --free-mb "$HFS_FREE_MB" ||
        die "HFS+ root writer failed"

    run_disk build \
        --esp "$STAGE/esp.img" --hfs "$STAGE/root.hfs" -o "$out" ||
        die "disk packer failed"

    # The combined image boots to login on AHCI/IDE (BSD root disk0s1 via
    # IOFDiskPartitionScheme), but not from a USB stick: no USB host /
    # mass-storage driver is staged in the ESP (Kernel/Extensions/Makefile
    # leaves EdenXHCIPort unbuilt and IOUSBFamily fails to link — see
    # Docs/handoff/E2.md), so the XHCI device never becomes an IOMedia and
    # IOFindBSDRoot waits forever.  Until that stack lands, also emit the
    # proven two-drive bundle: an MBR-wrapped HFS root disk plus the bare FAT
    # ESP.  bootcheck --profile real prefers these sidecars and passes them
    # as two drives, exactly like tools/xnu-boot.sh.
    if [ "$MKHFS_ACTIVE" = 1 ] && [ -x "$MKHFS_BIN" ]; then
        "$MKHFS_BIN" wrap-mbr "$STAGE/root.hfs" -o "$base.hfs.img" ||
            die "two-drive HFS MBR wrap failed"
    else
        run_hfs_root -o "$base.hfs.img" \
            --root "$STAGE/root" --partition mbr --label "$VOLUME_ID" \
            --free-mb "$HFS_FREE_MB" ||
            die "two-drive HFS root writer failed"
    fi
    cp "$STAGE/esp.img" "$base.esp.img" ||
        die "could not write the ESP sidecar image"
    log "  two-drive bundle: $(basename "$base.hfs.img") + $(basename "$base.esp.img")"
}

write_iso() {
    out=$1
    if [ "$ISO_BACKEND" = xorriso ]; then
        set -- -as mkisofs -quiet -V "$VOLUME_ID" -o "$out"
        # Only claim a boot image when there is one.  `-b ""` made libisofs
        # answer "Trying to use an invalid file as boot image" and abort, so
        # `mkimage --root` failed outright on any host with xorriso -- i.e. on
        # every CI runner -- while the Python backend, which guards the same
        # option, sailed through.  A --root tree need not be bootable.
        if [ -n "$BOOT_IMAGE" ]; then
            set -- "$@" -b "$BOOT_IMAGE" -no-emul-boot \
                -boot-load-size "$BOOT_LOAD_SIZE"
        fi
        if [ -n "$EFI_IMAGE" ]; then
            set -- "$@" -eltorito-alt-boot -e "$EFI_IMAGE" -no-emul-boot
        fi
        # A fixed timestamp keeps repeated builds of the same tree identical.
        SOURCE_DATE_EPOCH=$EPOCH xorriso "$@" \
            -publisher "EdenOS portable pipeline" \
            "$STAGE/root" || die "xorriso failed"
    else
        set -- --volume-id "$VOLUME_ID" --timestamp "$EPOCH" \
            --print-manifest "$MANIFEST"
        [ -n "$BOOT_IMAGE" ] && set -- "$@" --boot-image "$BOOT_IMAGE" \
            --boot-load-size "$BOOT_LOAD_SIZE"
        [ -n "$EFI_IMAGE" ] && set -- "$@" --efi-image "$EFI_IMAGE" \
            --efi-load-size "$EFI_LOAD_SIZE"
        run_iso9660 build "$STAGE/root" -o "$out" "$@" ||
            die "ISO writer failed"
    fi
}

write_img() {
    out=$1
    if [ "$IMG_BACKEND" = mtools ]; then
        fat_img="$STAGE/fat.img"
        # mtools needs the geometry up front; 32 sectors/track, 64 heads is
        # the conventional geometry every tool understands.
        sectors=$(( ${SIZE_MB:-16} * 1024 * 1024 / 512 ))
        mformat -i "$fat_img" -C -T "$sectors" -h 64 -s 32 -v "$FAT_LABEL" -N 0 :: ||
            die "mformat failed"
        # mtools rejects a literal "." as a source path ("Cannot create entry
        # named . or .."), which is how `--backend mtools` failed on every
        # runner that had mtools installed.  Copy the top-level entries by
        # name instead, dotfiles included.  -m keeps the source mtime, so the
        # result is deterministic for as long as the staged tree is.
        ( cd "$STAGE/root" || exit 1
          for entry in .[!.]* *; do
              [ -e "$entry" ] || continue
              mcopy -i "$fat_img" -s -Q -m "$entry" :: || exit 1
          done ) || die "mcopy failed"
        size_opt=
        [ -n "$SIZE_MB" ] && size_opt="--size-mb $SIZE_MB"
        # shellcheck disable=SC2086
        run_fat wrap --fat "$fat_img" -o "$out" \
            --offset-sectors 2048 --label "$FAT_LABEL" $size_opt ||
            die "GPT wrap failed"
    else
        set -- --label "$FAT_LABEL" --timestamp "$EPOCH"
        [ -n "$SIZE_MB" ] && set -- "$@" --size-mb "$SIZE_MB"
        run_fat build "$STAGE/root" -o "$out" "$@" ||
            die "FAT/GPT writer failed"
    fi
}

# The python ISO writer needs a boot image to be bootable; warn rather than
# quietly shipping a non-bootable artifact, since that is the whole point.
normalize_mtimes

if [ "$want_iso" = 1 ] && [ -z "$BOOT_IMAGE" ]; then
    warn "no boot image selected; the ISO will be valid but not bootable"
fi

ARTIFACTS=
make_one() {
    kind=$1
    if [ "$kind" = real ] || [ "$kind" = hfs ]; then
        out="$BASE.img"
    else
        out="$BASE.$kind"
    fi
    if [ "$kind" = real ] && [ "$LOW_DISK_SIDECARS" = 1 ]; then
        step "writing $BASE.hfs.img + $BASE.esp.img"
        write_real "$out"
        base=${out%.img}
        [ -f "$base.hfs.img" ] && [ -f "$base.esp.img" ] ||
            die "real writer produced no two-drive bundle"
        for _side in "$base.hfs.img" "$base.esp.img"; do
            bytes=$(file_size "$_side")
            digest=$(sha256_of "$_side")
            if [ "$CHECKSUM" = 1 ]; then
                printf '%s  %s\n' "$digest" "$(basename "$_side")" > "$_side.sha256"
            fi
            printf '  %s (%s), sha256 %s\n' "$_side" "$(human_size "$bytes")" "$digest"
            ARTIFACTS="$ARTIFACTS $_side"
        done
        return 0
    fi
    step "writing $out"
    case $kind in
        iso)  write_iso "$out" ;;
        img)  write_img "$out" ;;
        real) write_real "$out" ;;
        hfs)  write_hfs_root "$out" ;;
    esac
    [ -f "$out" ] || die "$kind writer reported success but produced no file"
    if [ "$kind" = real ]; then
        base=${out%.img}
        [ -f "$base.hfs.img" ] && [ -f "$base.esp.img" ] ||
            die "real writer produced no two-drive bundle"
        ARTIFACTS="$ARTIFACTS $base.hfs.img $base.esp.img"
    fi
    bytes=$(file_size "$out")
    digest=$(sha256_of "$out")
    if [ "$CHECKSUM" = 1 ]; then
        printf '%s  %s\n' "$digest" "$(basename "$out")" > "$out.sha256"
    fi
    printf '  %s (%s), sha256 %s\n' "$out" "$(human_size "$bytes")" "$digest"
    ARTIFACTS="$ARTIFACTS $out"
}

if [ "$want_iso" = 1 ]; then make_one iso; fi
if [ "$want_img" = 1 ]; then make_one img; fi
if [ "$REAL" = 1 ]; then make_one real; fi
if [ "$HFS_ONLY" = 1 ]; then make_one hfs; fi

# --------------------------------------------------------------------------
# Verification
# --------------------------------------------------------------------------
verify_failed=0
if [ "$VERIFY" = 1 ]; then
    need_backend verify "${EDEN_VERIFY:-}" "--verify"
    for artifact in $ARTIFACTS; do
        step "verifying $artifact"
        if [ "$HFS_ONLY" = 1 ]; then
            case $artifact in
                *.img)
                    run_hfs verify "$artifact" ||
                        verify_failed=1 ;;
            esac
            continue
        fi
        if [ "$REAL" = 1 ]; then
            case $artifact in
                *.hfs.img)
                    run_hfs verify "$artifact" ||
                        verify_failed=1 ;;
                *.esp.img)
                    log "verifying $artifact as part of the combined image" ;;
                *)
                    run_disk verify "$artifact" ||
                        verify_failed=1 ;;
            esac
            continue
        fi
        case $artifact in
            *.iso) kind=iso ;;
            *.img) kind=img ;;
            *) kind=auto ;;
        esac
        if ! run_verify "$kind" "$artifact"; then
            verify_failed=1
        fi
    done
fi

# --------------------------------------------------------------------------
# Manifest + build record
# --------------------------------------------------------------------------
{
    echo "# EdenOS image manifest"
    echo "version $VERSION"
    echo "commit $SHA"
    echo "mode $MODE"
    echo "arch $ARCH"
    echo "host $(host_summary)"
    echo "epoch $EPOCH"
    echo "volume_id $VOLUME_ID"
    echo "staged_files $STAGED_FILES"
    echo "staged_bytes $STAGED_BYTES"
    if [ -n "$BOOT_IMAGE" ]; then echo "boot_image $BOOT_IMAGE"; fi
    if [ -n "$EFI_IMAGE" ]; then echo "efi_image $EFI_IMAGE"; fi
    for artifact in $ARTIFACTS; do
        echo "artifact $(basename "$artifact") $(file_size "$artifact") $(sha256_of "$artifact")"
    done
    echo "# staged content"
    ( cd "$STAGE/root" && find . -type f | sed 's|^\./||' | sort )
} > "$MANIFEST"

if [ -n "${PYTHON:-}" ]; then
    "$PYTHON" - "$JSON_OUT" "$VERSION" "$SHA" "$MODE" "$EPOCH" "$VOLUME_ID" \
        "$ISO_BACKEND" "$IMG_BACKEND" "$STAGED_FILES" "$STAGED_BYTES" \
        "$BOOT_IMAGE" "$EFI_IMAGE" "$FORMAT" "$BOOT_ARGS" "$ARCH" \
        $ARTIFACTS <<'PY'
import json, os, sys
(out, version, sha, mode, epoch, volume_id, iso_backend, img_backend,
 staged_files, staged_bytes, boot_image, efi_image, fmt, boot_args, arch,
 *artifacts) = sys.argv[1:]
record = {
    "schema": 1,
    "version": version,
    "commit": sha,
    "mode": mode,
    "arch": arch,
    "format": fmt,
    "boot_args": boot_args or None,
    "host": os.uname().sysname + " " + os.uname().machine,
    "epoch": int(epoch),
    "volume_id": volume_id,
    "backends": {"iso": iso_backend or None, "img": img_backend or None},
    "staging": {"files": int(staged_files), "bytes": int(staged_bytes)},
    "boot_image": boot_image or None,
    "efi_image": efi_image or None,
    "artifacts": [],
}
for path in artifacts:
    import hashlib
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    record["artifacts"].append({
        "path": path,
        "bytes": os.path.getsize(path),
        "sha256": h.hexdigest(),
    })
with open(out, "w", encoding="utf-8") as fh:
    json.dump(record, fh, indent=2, sort_keys=True)
    fh.write("\n")
PY
fi

step "done"
for artifact in $ARTIFACTS; do
    printf '  %s\n' "$artifact"
done
printf '  manifest %s\n' "$MANIFEST"
if [ -n "$STUB_MARKER" ]; then printf '  bootcheck expects: %s\n' "$STUB_MARKER"; fi
[ "$verify_failed" = 0 ] || exit 1
exit 0

#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P7-gm3-sysroot-hygiene-gate.sh — Host-only dual-arch Gold Master sysroot
# hygiene, arch purity, and symaudit zero-gap verification gate (arm64 + amd64).
#
# Classification: host-only (uses macOS host lipo/otool/nm/dyld_info + Denim symaudit).
# Default mode is strictly READ-ONLY on sysroots, -good baselines, and ../coord/good.txt.
#
# Usage:
#   sh tools/tests/HB-P7-gm3-sysroot-hygiene-gate.sh [--arch arm64|amd64|both] \
#       [--report <path>] [--refresh-good]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
EDEN_PARENT=$(CDPATH= cd -- "$REPO_ROOT/.." && pwd)
BUILD_DIR="$EDEN_PARENT/build"
COORD_DIR="$EDEN_PARENT/coord"

ARCH_MODE="both"
REPORT_PATH=""
REFRESH_GOOD=0

usage() {
    cat <<'EOF'
Usage: sh tools/tests/HB-P7-gm3-sysroot-hygiene-gate.sh [OPTIONS]

Host-only dual-arch sysroot hygiene, arch purity & symaudit verification gate.
Default mode is strictly read-only on sysroots, -good baselines, and ../coord/good.txt.

Options:
  --arch <arm64|amd64|both>  Target sysroot architecture(s) (default: both)
  --report <path>            Write detailed Markdown report to <path>
  --refresh-good             Opt-in: if ALL checks PASS, snapshot sysroot-<arch>
                             to sysroot-<arch>-good and update ../coord/good.txt
  -h, --help                 Show this help message
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            if [ $# -lt 2 ]; then
                echo "error: --arch requires a value (arm64|amd64|both)" >&2
                exit 2
            fi
            ARCH_MODE="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            shift
            ;;
        --report)
            if [ $# -lt 2 ]; then
                echo "error: --report requires a file path" >&2
                exit 2
            fi
            REPORT_PATH="$2"
            shift 2
            ;;
        --report=*)
            REPORT_PATH="${1#--report=}"
            shift
            ;;
        --refresh-good)
            REFRESH_GOOD=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "error: unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *)
        echo "error: invalid --arch '$ARCH_MODE' (expected arm64, amd64, or both)" >&2
        exit 2
        ;;
esac

# Build tools/symaudit into a temp scratch dir (never mutating tools/symaudit/ in-tree)
SYMAUDIT_CACHE_DIR="${TMPDIR:-/tmp}/edenos-symaudit-gm3"
mkdir -p "$SYMAUDIT_CACHE_DIR"
SYMAUDIT_BIN="$SYMAUDIT_CACHE_DIR/symaudit"
SYMAUDIT_SRC="$REPO_ROOT/tools/symaudit/src/main.den"

DENIM_BIN=""
if command -v denim >/dev/null 2>&1; then
    DENIM_BIN=$(command -v denim)
elif [ -x "$HOME/.local/bin/denim" ]; then
    DENIM_BIN="$HOME/.local/bin/denim"
fi

if [ ! -x "$SYMAUDIT_BIN" ] || [ "$SYMAUDIT_SRC" -nt "$SYMAUDIT_BIN" ]; then
    if [ -z "$DENIM_BIN" ]; then
        echo "error: denim compiler not found in PATH or \$HOME/.local/bin/denim" >&2
        exit 1
    fi
    echo "[HB-P7-GM3] Building tools/symaudit via $DENIM_BIN..."
    "$DENIM_BIN" build "$REPO_ROOT/tools/symaudit" -o "$SYMAUDIT_BIN"
fi

set +e
python3 - "$BUILD_DIR" "$SYMAUDIT_BIN" "$ARCH_MODE" "$REPORT_PATH" <<'PYEOF'
import concurrent.futures
import os
import re
import struct
import subprocess
import sys
import time
from collections import defaultdict

BUILD_DIR = sys.argv[1]
SYMAUDIT_BIN = sys.argv[2]
ARCH_MODE = sys.argv[3]
REPORT_PATH = sys.argv[4]

ARCHES = ["arm64", "amd64"] if ARCH_MODE == "both" else [ARCH_MODE]
EXPECTED_LIPO_ARCH = {"arm64": "arm64", "amd64": "x86_64"}

SCAN_SUBDIRS = [
    "System/Library/Frameworks",
    "System/Library/PrivateFrameworks",
    "System/Library/CoreServices",
    "System/Library/Extensions",
    "System/Applications",
    "usr/bin",
    "usr/sbin",
    "usr/lib",
    "usr/libexec",
    "bin",
    "sbin",
]

MACHO_MAGICS = {
    b"\xfe\xed\xfa\xce",  # MH_MAGIC
    b"\xce\xfa\xed\xfe",  # MH_CIGAM
    b"\xfe\xed\xfa\xcf",  # MH_MAGIC_64
    b"\xcf\xfa\xed\xfe",  # MH_CIGAM_64
    b"\xca\xfe\xba\xbe",  # FAT_MAGIC
    b"\xbe\xba\xfe\xca",  # FAT_CIGAM
    b"\xca\xfe\xba\xbf",  # FAT_MAGIC_64
    b"\xbf\xba\xfe\xca",  # FAT_CIGAM_64
}

FORBIDDEN_HOST_PREFIXES = (
    "/opt/homebrew",
    "/usr/local/Cellar",
    "/Users/",
)

CORESERVICES_ROOTS = [
    "/System/Library/CoreServices/SkyLightServer",
    "/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock",
    "/System/Library/CoreServices/SystemUIServer",
    "/System/Library/CoreServices/loginwindow",
    "/System/Applications/System Settings.app/Contents/MacOS/System Settings",
    "/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter",
    "/System/Library/CoreServices/Installer.app/Contents/MacOS/Installer",
    "/usr/libexec/hidd",
    "/usr/libexec/pboard",
    "/usr/libexec/cfprefsd",
    "/usr/libexec/distnoted",
    "/usr/libexec/lsd",
    "/usr/libexec/diskarbitrationd",
    "/usr/libexec/airportd",
    "/System/Library/CoreServices/ReportCrash",
]

# Documented allowlist ONLY for genuine arch-specific items (e.g. arch-specific kexts/bootloaders).
# Keep minimal and explicit; anything else is reported as dual-arch parity drift.
PARITY_ALLOWLIST = {
    "arm64_only": set(),
    "amd64_only": set(),
}

PHASE7_REQUIRED_ITEMS = [
    ("CoreGlyphs.bundle", "/System/Library/CoreServices/CoreGlyphs.bundle", "dir"),
    ("SkyLight.h (PrivateFrameworks)", "/System/Library/PrivateFrameworks/SkyLight.framework/Headers/SkyLight.h", "file"),
    ("SkyLight.h (Frameworks)", "/System/Library/Frameworks/SkyLight.framework/Headers/SkyLight.h", "file"),
    ("CoreUI.framework", "/System/Library/PrivateFrameworks/CoreUI.framework", "dir"),
    ("CoreUI.h", "/System/Library/PrivateFrameworks/CoreUI.framework/Headers/CoreUI.h", "file"),
    ("CoreText.framework", "/System/Library/Frameworks/CoreText.framework", "dir"),
    ("CoreText.h", "/System/Library/Frameworks/CoreText.framework/Headers/CoreText.h", "file"),
    ("AppKit.framework", "/System/Library/Frameworks/AppKit.framework", "dir"),
    ("AppKit.h", "/System/Library/Frameworks/AppKit.framework/Headers/AppKit.h", "file"),
    ("Metal.framework", "/System/Library/Frameworks/Metal.framework", "dir"),
    ("Metal.h", "/System/Library/Frameworks/Metal.framework/Headers/Metal.h", "file"),
    ("Swift overlays dir", "/usr/lib/swift", "dir"),
]

PHASE7_SYMMETRIC_DIRS = [
    "/System/Library/CoreServices/CoreGlyphs.bundle",
    "/System/Library/PrivateFrameworks/SkyLight.framework/Headers",
    "/System/Library/PrivateFrameworks/CoreUI.framework/Headers",
    "/System/Library/Frameworks/CoreText.framework/Headers",
    "/System/Library/Frameworks/AppKit.framework/Headers",
    "/System/Library/Frameworks/Metal.framework/Headers",
    "/usr/lib/swift",
]


def is_macho_file(path):
    """Fast magic-byte check for Mach-O (excluding Java class files that share 0xCAFEBABE)."""
    try:
        with open(path, "rb") as f:
            hdr = f.read(8)
        if len(hdr) < 4:
            return False
        magic = hdr[:4]
        if magic not in MACHO_MAGICS:
            return False
        # Disambiguate Java class files (0xCAFEBABE followed by minor/major >= 45) vs Mach-O FAT (nfat_arch < 20)
        if magic == b"\xca\xfe\xba\xbe" and len(hdr) == 8:
            nfat = struct.unpack(">I", hdr[4:8])[0]
            if nfat == 0 or nfat > 32:
                return False
        return True
    except OSError:
        return False


def run_cmd_retry(cmd, env=None, retries=1):
    """Run command with retry-once handling for transient concurrent slot rebuild races."""
    last = None
    for attempt in range(retries + 1):
        try:
            proc = subprocess.run(
                cmd,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                env=env,
                timeout=120,
            )
            if proc.returncode == 0 or attempt == retries:
                return proc
            last = proc
            time.sleep(0.15)
        except Exception as exc:
            if attempt == retries:
                raise
            time.sleep(0.15)
    return last


def collect_machos(sysroot):
    """Collect all regular (non-symlink) Mach-O files under SCAN_SUBDIRS."""
    found = []
    seen_inodes = set()
    for sub in SCAN_SUBDIRS:
        base = os.path.join(sysroot, sub)
        if not os.path.exists(base):
            continue
        for dirpath, dirnames, filenames in os.walk(base, followlinks=False):
            # Prune symlinked directories (e.g. Versions/Current -> A) so we scan real files once
            dirnames[:] = sorted(
                d for d in dirnames if not os.path.islink(os.path.join(dirpath, d))
            )
            for fn in sorted(filenames):
                full = os.path.join(dirpath, fn)
                if os.path.islink(full):
                    continue
                try:
                    st = os.stat(full)
                except OSError:
                    continue
                if not os.path.isfile(full):
                    continue
                if fn.endswith((".o", ".a", ".dSYM", ".h", ".plist", ".tbd", ".swiftmodule", ".swiftdoc", ".swiftinterface", ".png", ".icns", ".car", ".strings", ".json", ".txt", ".py", ".sh")):
                    continue
                key = (st.st_dev, st.st_ino)
                if key in seen_inodes:
                    continue
                if is_macho_file(full):
                    seen_inodes.add(key)
                    rel = "/" + os.path.relpath(full, sysroot)
                    found.append((rel, full))
    return sorted(found)


def inspect_one_macho(sysroot, arch, rel_path, full_path):
    """Inspect a single Mach-O for Check 1 (ARCH_PURITY) and Check 2 (HOST_PATH_HYGIENE)."""
    expected_arch = EXPECTED_LIPO_ARCH[arch]
    arch_defects = []
    host_defects = []

    # 1. lipo -archs
    p_lipo = run_cmd_retry(["lipo", "-archs", full_path])
    if p_lipo.returncode != 0:
        arch_defects.append((arch, rel_path, f"lipo -archs failed: {p_lipo.stderr.strip()}"))
        return arch_defects, host_defects
    archs = [w for w in p_lipo.stdout.strip().split() if w]
    if archs != [expected_arch]:
        kind = "fat binary" if len(archs) > 1 else "wrong arch"
        arch_defects.append((arch, rel_path, f"{kind}: got [{' '.join(archs)}], expected [{expected_arch}]"))

    # 2. otool -D (LC_ID_DYLIB) and otool -L (dependencies)
    p_d = run_cmd_retry(["otool", "-D", full_path])
    p_l = run_cmd_retry(["otool", "-L", full_path])
    if p_d.returncode != 0 or p_l.returncode != 0:
        host_defects.append((arch, rel_path, "otool -D/-L failed (transient or corrupt Mach-O)"))
        return arch_defects, host_defects

    id_lines = [ln.strip() for ln in p_d.stdout.splitlines()[1:] if ln.strip()]
    install_id = id_lines[0] if id_lines else ""

    dep_lines = []
    for ln in p_l.stdout.splitlines()[1:]:
        s = ln.strip()
        if not s:
            continue
        dep = s.split(" (compatibility version", 1)[0].strip()
        if dep:
            dep_lines.append(dep)

    # Check forbidden host prefixes in install_id and deps
    id_is_forbidden = False
    if install_id:
        for bad in FORBIDDEN_HOST_PREFIXES:
            if bad in install_id:
                host_defects.append((arch, rel_path, f"forbidden host path in LC_ID_DYLIB: {install_id}"))
                id_is_forbidden = True
                break
    for dep in dep_lines:
        if install_id and dep == install_id:
            continue
        for bad in FORBIDDEN_HOST_PREFIXES:
            if bad in dep:
                host_defects.append((arch, rel_path, f"forbidden host path in LC_LOAD_DYLIB: {dep}"))
                break

    # Fetch LC_RPATH and weak dylib set via otool -l only if needed
    need_otool_l = any(d.startswith("@rpath/") for d in dep_lines) or any(
        not d.startswith("@") and not os.path.exists(sysroot + d) for d in dep_lines
    )
    rpaths = []
    weak_deps = set()
    if need_otool_l:
        p_lc = run_cmd_retry(["otool", "-l", full_path])
        if p_lc.returncode == 0:
            lc_lines = p_lc.stdout.splitlines()
            for idx, ln in enumerate(lc_lines):
                s = ln.strip()
                if s == "cmd LC_RPATH" and idx + 2 < len(lc_lines):
                    m = re.match(r"^\s*path\s+(\S+)", lc_lines[idx + 2])
                    if m:
                        rpaths.append(m.group(1))
                elif s == "cmd LC_LOAD_WEAK_DYLIB" and idx + 2 < len(lc_lines):
                    m = re.match(r"^\s*name\s+(\S+)", lc_lines[idx + 2])
                    if m:
                        weak_deps.add(m.group(1))

    # Verify LC_ID_DYLIB matches on-disk sysroot path (for dylibs/frameworks with LC_ID_DYLIB)
    if install_id and not id_is_forbidden and not install_id.startswith(("@rpath/", "@loader_path/", "@executable_path/")):
        if install_id.startswith("/"):
            id_target = os.path.normpath(sysroot + install_id)
            if not os.path.exists(id_target):
                host_defects.append((arch, rel_path, f"LC_ID_DYLIB does not exist in sysroot: {install_id}"))
            else:
                try:
                    if os.path.realpath(id_target) != os.path.realpath(full_path):
                        host_defects.append(
                            (arch, rel_path, f"LC_ID_DYLIB mismatch: id={install_id} resolves to {os.path.relpath(os.path.realpath(id_target), sysroot)}")
                        )
                except OSError:
                    pass
        else:
            host_defects.append((arch, rel_path, f"non-absolute LC_ID_DYLIB install name: {install_id}"))

    # Verify all non-weak dependencies exist in sysroot (resolving @loader_path / @executable_path / @rpath)
    loader_dir = os.path.dirname(rel_path)
    for dep in dep_lines:
        if install_id and dep == install_id:
            # otool -L includes the dylib's own LC_ID_DYLIB as the first line
            continue
        if any(bad in dep for bad in FORBIDDEN_HOST_PREFIXES):
            continue  # already reported above
        if dep.startswith("@loader_path/"):
            cand = os.path.normpath(os.path.join(loader_dir, dep[len("@loader_path/"):]))
            if not os.path.exists(sysroot + cand) and dep not in weak_deps:
                host_defects.append((arch, rel_path, f"broken @loader_path dylib: {dep} -> {cand}"))
        elif dep.startswith("@executable_path/"):
            cand = os.path.normpath(os.path.join(loader_dir, dep[len("@executable_path/"):]))
            if not os.path.exists(sysroot + cand) and dep not in weak_deps:
                host_defects.append((arch, rel_path, f"broken @executable_path dylib: {dep} -> {cand}"))
        elif dep.startswith("@rpath/"):
            rel_dep = dep[len("@rpath/"):]
            resolved = False
            for rp in rpaths:
                if rp.startswith("@loader_path/"):
                    base = os.path.normpath(os.path.join(loader_dir, rp[len("@loader_path/"):]))
                elif rp == "@loader_path":
                    base = loader_dir
                elif rp.startswith("@executable_path/"):
                    base = os.path.normpath(os.path.join(loader_dir, rp[len("@executable_path/"):]))
                elif rp == "@executable_path":
                    base = loader_dir
                elif rp.startswith("/"):
                    base = rp
                else:
                    continue
                cand = os.path.normpath(os.path.join(base, rel_dep))
                if os.path.exists(sysroot + cand):
                    resolved = True
                    break
            if not resolved and dep not in weak_deps:
                # For dylibs loaded by apps with @rpath, also check /usr/lib/swift and /System/Library/Frameworks
                fallback_bases = ["/usr/lib/swift", "/System/Library/Frameworks", "/System/Library/PrivateFrameworks", "/usr/lib"]
                if not any(os.path.exists(sysroot + os.path.normpath(os.path.join(fb, rel_dep))) for fb in fallback_bases):
                    host_defects.append((arch, rel_path, f"unresolved @rpath dylib: {dep} (rpaths={rpaths})"))
        elif dep.startswith("/"):
            if not os.path.exists(sysroot + dep) and dep not in weak_deps:
                host_defects.append((arch, rel_path, f"missing dylib in sysroot: {dep}"))
        else:
            host_defects.append((arch, rel_path, f"relative/invalid dylib path: {dep}"))

    return arch_defects, host_defects


def parse_symaudit_output(text):
    """Parse symaudit stdout into structured missing libs, load-time unresolved, and lazy unresolved."""
    missing = []
    load_unresolved = []
    lazy_unresolved = []
    images = 0
    weak_count = 0
    section = None
    cur_bin = None

    for raw in text.splitlines():
        line = raw.rstrip("\n")
        if line.startswith("images:"):
            try:
                images = int(line.split(":", 1)[1].strip())
            except ValueError:
                pass
            continue
        if line == "MISSING LIBS:":
            section = "missing"
            cur_bin = None
            continue
        if line.startswith("LOAD-TIME UNRESOLVED (non-weak):"):
            section = "load"
            cur_bin = None
            continue
        if line.startswith("LAZY UNRESOLVED (warning):"):
            section = "lazy"
            cur_bin = None
            m = re.search(r"weak-unresolved:\s*(\d+)", line)
            if m:
                weak_count = int(m.group(1))
            continue

        if section == "missing" and line.startswith("  "):
            missing.append(line.strip())
        elif section in ("load", "lazy"):
            if line.startswith("     "):
                entry = line.strip()
                if section == "load":
                    load_unresolved.append((cur_bin or "?", entry))
                else:
                    lazy_unresolved.append((cur_bin or "?", entry))
            elif line.startswith("  ") and ":" in line:
                cur_bin = line.strip().split(":", 1)[0].strip()

    return {
        "images": images,
        "missing": missing,
        "load_unresolved": load_unresolved,
        "lazy_unresolved": lazy_unresolved,
        "weak_unresolved": weak_count,
    }


def run_symaudit_check(sysroot, arch):
    """Run Check 3 (CORESERVICES_AND_APPS_SYMAUDIT) on CoreServices/daemons + /usr/{bin,sbin}."""
    env = os.environ.copy()
    env["TARGET_ARCH"] = arch
    env["SYMAUDIT_NO_TRUNCATE"] = "1"

    missing_roots = []
    present_cs_roots = []
    for r in CORESERVICES_ROOTS:
        if os.path.exists(sysroot + r):
            present_cs_roots.append(r)
        else:
            missing_roots.append(r)

    cli_roots = []
    for sub in ("usr/bin", "usr/sbin"):
        d = os.path.join(sysroot, sub)
        if not os.path.isdir(d):
            continue
        for fn in sorted(os.listdir(d)):
            full = os.path.join(d, fn)
            if os.path.islink(full) or not os.path.isfile(full):
                continue
            if is_macho_file(full):
                cli_roots.append(f"/{sub}/{fn}")

    all_roots = present_cs_roots + cli_roots
    if not all_roots:
        return {
            "missing_roots": missing_roots,
            "cs_count": len(present_cs_roots),
            "cli_count": len(cli_roots),
            "parsed": parse_symaudit_output(""),
            "rc": 1,
            "stderr": "no roots found",
        }

    proc = run_cmd_retry([SYMAUDIT_BIN, sysroot] + all_roots, env=env, retries=1)
    parsed = parse_symaudit_output(proc.stdout)
    return {
        "missing_roots": missing_roots,
        "cs_count": len(present_cs_roots),
        "cli_count": len(cli_roots),
        "parsed": parsed,
        "rc": proc.returncode,
        "stderr": proc.stderr.strip(),
    }


def run_dual_arch_parity(sysroot_arm64, sysroot_amd64):
    """Run Check 4 (DUAL_ARCH_PARITY) comparing staged items across arm64 and amd64."""
    categories = [
        ("Frameworks", "System/Library/Frameworks", lambda n: n.endswith(".framework")),
        ("PrivateFrameworks", "System/Library/PrivateFrameworks", lambda n: n.endswith(".framework")),
        ("CoreServices", "System/Library/CoreServices", lambda n: not n.startswith(".")),
        ("System Applications", "System/Applications", lambda n: n.endswith(".app")),
        ("/usr/bin", "usr/bin", lambda n: not n.startswith(".")),
        ("/usr/sbin", "usr/sbin", lambda n: not n.startswith(".")),
        ("/usr/lib", "usr/lib", lambda n: not n.startswith(".")),
        ("/usr/lib/system", "usr/lib/system", lambda n: not n.startswith(".")),
    ]
    drifts = []
    stats = {}
    for label, rel_dir, pred in categories:
        d_arm = os.path.join(sysroot_arm64, rel_dir)
        d_amd = os.path.join(sysroot_amd64, rel_dir)
        s_arm = {n for n in os.listdir(d_arm) if pred(n)} if os.path.isdir(d_arm) else set()
        s_amd = {n for n in os.listdir(d_amd) if pred(n)} if os.path.isdir(d_amd) else set()
        stats[label] = (len(s_arm), len(s_amd))
        for item in sorted(s_arm - s_amd):
            full_rel = f"/{rel_dir}/{item}"
            if full_rel not in PARITY_ALLOWLIST["arm64_only"]:
                drifts.append(("amd64", full_rel, f"present on arm64, missing on amd64 ({label})"))
        for item in sorted(s_amd - s_arm):
            full_rel = f"/{rel_dir}/{item}"
            if full_rel not in PARITY_ALLOWLIST["amd64_only"]:
                drifts.append(("arm64", full_rel, f"present on amd64, missing on arm64 ({label})"))
    return stats, drifts


def run_header_sdk_hygiene(arches, sysroots):
    """Run Check 5 (HEADER_AND_SDK_HYGIENE)."""
    defects = []
    for arch in arches:
        sr = sysroots[arch]
        for label, rel, kind in PHASE7_REQUIRED_ITEMS:
            full = sr + rel
            if kind == "dir":
                if not os.path.isdir(full):
                    defects.append((arch, rel, f"missing required Phase 7 directory ({label})"))
                elif not os.listdir(full):
                    defects.append((arch, rel, f"empty required Phase 7 directory ({label})"))
            else:
                if not os.path.isfile(full):
                    defects.append((arch, rel, f"missing required Phase 7 header/file ({label})"))
                elif os.path.getsize(full) == 0:
                    defects.append((arch, rel, f"empty required Phase 7 header/file ({label})"))

    if "arm64" in sysroots and "amd64" in sysroots:
        for rel_dir in PHASE7_SYMMETRIC_DIRS:
            d_arm = sysroots["arm64"] + rel_dir
            d_amd = sysroots["amd64"] + rel_dir
            if not (os.path.isdir(d_arm) and os.path.isdir(d_amd)):
                continue
            s_arm = set(os.listdir(d_arm))
            s_amd = set(os.listdir(d_amd))
            for item in sorted(s_arm - s_amd):
                defects.append(("amd64", f"{rel_dir}/{item}", "header/bundle asymmetry: present on arm64, missing on amd64"))
            for item in sorted(s_amd - s_arm):
                defects.append(("arm64", f"{rel_dir}/{item}", "header/bundle asymmetry: present on amd64, missing on arm64"))
    return defects


def main():
    t0 = time.time()
    sysroots = {}
    for arch in ARCHES:
        sr = os.path.join(BUILD_DIR, f"sysroot-{arch}")
        if not os.path.isdir(sr):
            print(f"ERROR: sysroot not found: {sr}", file=sys.stderr)
            sys.exit(1)
        sysroots[arch] = sr

    arch_purity_defects = []
    host_path_defects = []
    macho_counts = {}

    for arch in ARCHES:
        sr = sysroots[arch]
        machos = collect_machos(sr)
        macho_counts[arch] = len(machos)
        with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
            futs = [ex.submit(inspect_one_macho, sr, arch, rel, full) for rel, full in machos]
            for fut in concurrent.futures.as_completed(futs):
                ad, hd = fut.result()
                arch_purity_defects.extend(ad)
                host_path_defects.extend(hd)

    arch_purity_defects.sort()
    host_path_defects.sort()

    symaudit_results = {}
    symaudit_defects = []
    for arch in ARCHES:
        res = run_symaudit_check(sysroots[arch], arch)
        symaudit_results[arch] = res
        for mr in res["missing_roots"]:
            symaudit_defects.append((arch, mr, "required CoreServices/daemon binary missing from sysroot"))
        for ml in res["parsed"]["missing"]:
            symaudit_defects.append((arch, ml, "missing dependent dylib (symaudit)"))
        for bname, entry in res["parsed"]["load_unresolved"]:
            symaudit_defects.append((arch, bname, f"LOAD-TIME unresolved non-weak symbol: {entry}"))
        for bname, entry in res["parsed"]["lazy_unresolved"]:
            symaudit_defects.append((arch, bname, f"LAZY unresolved non-weak symbol: {entry}"))
        if res["rc"] != 0 and not res["parsed"]["load_unresolved"] and not res["parsed"]["missing"]:
            symaudit_defects.append((arch, "symaudit", f"symaudit exited {res['rc']}: {res['stderr']}"))

    parity_stats = {}
    parity_defects = []
    if len(ARCHES) == 2:
        parity_stats, parity_defects = run_dual_arch_parity(sysroots["arm64"], sysroots["amd64"])

    header_defects = run_header_sdk_hygiene(ARCHES, sysroots)

    checks = [
        ("1. ARCH_PURITY", len(arch_purity_defects) == 0, len(arch_purity_defects)),
        ("2. HOST_PATH_HYGIENE", len(host_path_defects) == 0, len(host_path_defects)),
        ("3. CORESERVICES_AND_APPS_SYMAUDIT", len(symaudit_defects) == 0, len(symaudit_defects)),
        (
            "4. DUAL_ARCH_PARITY",
            True if len(ARCHES) < 2 else len(parity_defects) == 0,
            0 if len(ARCHES) < 2 else len(parity_defects),
        ),
        ("5. HEADER_AND_SDK_HYGIENE", len(header_defects) == 0, len(header_defects)),
    ]
    overall_pass = all(ok for _, ok, _ in checks)
    elapsed = time.time() - t0

    # Build Markdown report
    lines = []
    lines.append("# HB-P7-GM3 Dual-Arch Sysroot Hygiene & symaudit Gate Report (host-only)")
    lines.append("")
    lines.append(f"- **Scope**: `{', '.join(ARCHES)}` (host-only tooling gate; read-only)")
    lines.append(f"- **Overall Verdict**: `{'PASS' if overall_pass else 'FAIL'}` ({elapsed:.1f}s)")
    for arch in ARCHES:
        sr_res = symaudit_results[arch]
        lines.append(
            f"- **{arch}**: {macho_counts[arch]} Mach-O binaries scanned; "
            f"{sr_res['cs_count']}/{len(CORESERVICES_ROOTS)} CoreServices/daemons + "
            f"{sr_res['cli_count']} `/usr/{{bin,sbin}}` CLIs audited ({sr_res['parsed']['images']} transitive images, "
            f"{sr_res['parsed']['weak_unresolved']} weak-unresolved)"
        )
    lines.append("")
    lines.append("## Per-Check Summary")
    lines.append("")
    lines.append("| Check | Status | Defects |")
    lines.append("| :--- | :--- | ---: |")
    for name, ok, cnt in checks:
        status = "SKIP (single-arch)" if (name.startswith("4.") and len(ARCHES) < 2) else ("PASS" if ok else "FAIL")
        lines.append(f"| `{name}` | **{status}** | {cnt} |")
    lines.append("")

    def append_defect_section(title, items):
        lines.append(f"## {title} ({len(items)} defects)")
        lines.append("")
        if not items:
            lines.append("Zero defects found.")
            lines.append("")
            return
        lines.append("| Arch | Path / Binary | Defect |")
        lines.append("| :--- | :--- | :--- |")
        for a, p, msg in items:
            safe_p = p.replace("|", "\\|")
            safe_m = msg.replace("|", "\\|")
            lines.append(f"| `{a}` | `{safe_p}` | {safe_m} |")
        lines.append("")

    append_defect_section("Check 1: ARCH_PURITY", arch_purity_defects)
    append_defect_section("Check 2: HOST_PATH_HYGIENE", host_path_defects)
    append_defect_section("Check 3: CORESERVICES_AND_APPS_SYMAUDIT", symaudit_defects)
    if len(ARCHES) == 2:
        lines.append("## Check 4: DUAL_ARCH_PARITY Breakdown")
        lines.append("")
        lines.append("| Category | arm64 | amd64 |")
        lines.append("| :--- | ---: | ---: |")
        for label, (c_arm, c_amd) in parity_stats.items():
            lines.append(f"| `{label}` | {c_arm} | {c_amd} |")
        lines.append("")
        append_defect_section("Check 4: DUAL_ARCH_PARITY Drift", parity_defects)
    append_defect_section("Check 5: HEADER_AND_SDK_HYGIENE", header_defects)

    report_text = "\n".join(lines)

    if REPORT_PATH:
        os.makedirs(os.path.dirname(os.path.abspath(REPORT_PATH)), exist_ok=True)
        with open(REPORT_PATH, "w", encoding="utf-8") as f:
            f.write(report_text)

    # Concise stdout summary
    print(f"[HB-P7-GM3] Host-only Sysroot Hygiene Gate ({', '.join(ARCHES)}) — {'PASS' if overall_pass else 'FAIL'} in {elapsed:.1f}s")
    for arch in ARCHES:
        sr_res = symaudit_results[arch]
        print(
            f"  [{arch}] machos={macho_counts[arch]} "
            f"coreservices={sr_res['cs_count']}/{len(CORESERVICES_ROOTS)} "
            f"cli={sr_res['cli_count']} images={sr_res['parsed']['images']}"
        )
    for name, ok, cnt in checks:
        status = "SKIP" if (name.startswith("4.") and len(ARCHES) < 2) else ("PASS" if ok else "FAIL")
        print(f"  {status:4s}  {name} (defects={cnt})")
    if REPORT_PATH:
        print(f"[HB-P7-GM3] Full report written to: {REPORT_PATH}")

    sys.exit(0 if overall_pass else 1)


if __name__ == "__main__":
    main()
PYEOF
GATE_RC=$?
set -e

if [ "$REFRESH_GOOD" -eq 1 ]; then
    if [ "$GATE_RC" -ne 0 ]; then
        echo "[HB-P7-GM3] --refresh-good REFUSED: gate failed (rc=$GATE_RC); baselines untouched." >&2
        exit "$GATE_RC"
    fi
    echo "[HB-P7-GM3] Gate PASSED — refreshing -good baseline(s) and ../coord/good.txt..."
    ARCH_LIST="$ARCH_MODE"
    if [ "$ARCH_MODE" = "both" ]; then
        ARCH_LIST="arm64 amd64"
    fi
    for a in $ARCH_LIST; do
        SRC="$BUILD_DIR/sysroot-$a"
        DST="$BUILD_DIR/sysroot-$a-good"
        echo "  rsync -a --delete $SRC/ -> $DST/"
        rsync -a --delete "$SRC/" "$DST/"
    done
    mkdir -p "$COORD_DIR"
    NOW_TS=$(date "+%Y-%m-%d %H:%M:%S %Z")
    K_HASH="none"
    KC_HASH="none"
    CF_HASH="none"
    if [ -f "$BUILD_DIR/kernel-arm64" ]; then
        K_HASH=$(shasum -a 256 "$BUILD_DIR/kernel-arm64" | awk '{print $1}')
    fi
    if [ -f "$BUILD_DIR/kernelcache-arm64" ]; then
        KC_HASH=$(shasum -a 256 "$BUILD_DIR/kernelcache-arm64" | awk '{print $1}')
    fi
    CF_BIN="$BUILD_DIR/sysroot-arm64/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    if [ -f "$CF_BIN" ]; then
        CF_HASH=$(shasum -a 256 "$CF_BIN" | awk '{print $1}')
    fi
    cat >"$COORD_DIR/good.txt" <<EOF
time=$NOW_TS
ladder=HB-P7-gm3-sysroot-hygiene-gate.sh (host-only, PASS: $ARCH_MODE)
kernel=$K_HASH
kernelcache=$KC_HASH
CF=$CF_HASH
EOF
    echo "[HB-P7-GM3] Updated $COORD_DIR/good.txt"
fi

exit "$GATE_RC"

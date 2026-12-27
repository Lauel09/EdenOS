#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# apptrace-run.sh -- Single-boot multi-app host helper for EdenOS apptrace.
#
# Boots EdenOS once, stages all chosen apps into one isolated image, runs
# /usr/bin/apptrace on each app in turn while keeping the VM running between
# apps, and copies every report to the Mac through the virtio-9p shared folder.
#
# Extends tools/tests/desktop-e2e/{app_scoreboard.py,app_score_driver.py,qmp_driver.py},
# tools/tests/lib/gate-common.sh, and tools/qemu/eden-desktop.sh.
#
# Usage:
#   sh tools/tests/desktop-e2e/apptrace-run.sh [OPTIONS] <app-id-or-.app> [...]
#
# Examples:
#   sh tools/tests/desktop-e2e/apptrace-run.sh --timeout 25 vlc firefox
#   sh tools/tests/desktop-e2e/apptrace-run.sh --verify-tools --self-tests vlc firefox
#   sh tools/tests/desktop-e2e/apptrace-run.sh --deep --out /tmp/my-reports /Applications/Foo.app
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ORIG_PWD=$(pwd -P)
REPO_TOP=$(CDPATH= cd -- "$SCRIPT_DIR/../../.." && pwd -P)
# shellcheck source=../lib/gate-common.sh
. "$SCRIPT_DIR/../lib/gate-common.sh"

ARCH="arm64"
TIMEOUT_S="30"
APP_TIMEOUTS=""
DEEP=0
OUT_DIR=""
VERIFY_TOOLS=0
SELF_TESTS=0
KEEP_IMG=0
ALLOW_OUTDATED=0
DRY_RUN=0

usage() {
    cat <<'EOF'
Usage:
  sh tools/tests/desktop-e2e/apptrace-run.sh [OPTIONS] <app-id-or-.app-path> [...]

Options:
  --arch arm64|amd64    Target architecture (default: arm64; live HVF desktop runs arm64)
  --timeout S           Default per-app apptrace timeout in seconds (default: 30)
  --app-timeout ID=S    Override timeout in seconds for one app ID (repeatable)
  --deep                Pass --deep (dyld tracing) to apptrace run
  --out DIR             Host output directory (also mounted as VM shared folder)
  --verify-tools        Verify existing EdenOS tools (log/logd, ReportCrash, spindump,
                        eden_unimpl, open, dyld) in the same VM boot
  --self-tests          Stage & run the 13 synthetic fault cases + attach/export inside
                        the same VM boot and validate reports on the host
  --keep-img            Keep temporary staged disk image directory after exit
  --allow-outdated      Run although a framework is older than its source (the
                        result is then not evidence for the current source)
  --dry-run             Resolve apps and print execution plan without booting QEMU
  -h, --help            Show this help message
EOF
}

APPS_LIST=""
APP_COUNT=0

while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires a value"
            ARCH="$2"
            shift 2
            ;;
        --arch=*)
            ARCH="${1#--arch=}"
            shift
            ;;
        --timeout)
            [ "$#" -ge 2 ] || gate_die "--timeout requires seconds"
            TIMEOUT_S="$2"
            shift 2
            ;;
        --timeout=*)
            TIMEOUT_S="${1#--timeout=}"
            shift
            ;;
        --app-timeout)
            [ "$#" -ge 2 ] || gate_die "--app-timeout requires ID=SECONDS"
            APP_TIMEOUTS="${APP_TIMEOUTS}${2}
"
            shift 2
            ;;
        --app-timeout=*)
            APP_TIMEOUTS="${APP_TIMEOUTS}${1#--app-timeout=}
"
            shift
            ;;
        --deep)
            DEEP=1
            shift
            ;;
        --out)
            [ "$#" -ge 2 ] || gate_die "--out requires a directory"
            OUT_DIR="$2"
            shift 2
            ;;
        --out=*)
            OUT_DIR="${1#--out=}"
            shift
            ;;
        --verify-tools)
            VERIFY_TOOLS=1
            shift
            ;;
        --self-tests)
            SELF_TESTS=1
            shift
            ;;
        --keep-img)
            KEEP_IMG=1
            shift
            ;;
        --allow-outdated)
            ALLOW_OUTDATED=1
            shift
            ;;
        --dry-run)
            DRY_RUN=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        --)
            shift
            while [ "$#" -gt 0 ]; do
                APPS_LIST="${APPS_LIST}${1}
"
                APP_COUNT=$((APP_COUNT + 1))
                shift
            done
            ;;
        -*)
            gate_die "Unknown option: $1"
            ;;
        *)
            APPS_LIST="${APPS_LIST}${1}
"
            APP_COUNT=$((APP_COUNT + 1))
            shift
            ;;
    esac
done

case "$TIMEOUT_S" in
    ''|*[!0-9]*) gate_die "Invalid --timeout value: $TIMEOUT_S" ;;
esac

if [ "$APP_COUNT" -eq 0 ] && [ "$VERIFY_TOOLS" -eq 0 ] && [ "$SELF_TESTS" -eq 0 ]; then
    usage >&2
    exit 2
fi

if [ "$ARCH" != "arm64" ] && [ "$DRY_RUN" -eq 0 ]; then
    gate_die "Single-boot live desktop apptrace helper is arm64 HVF only (refusing --arch $ARCH)"
fi

if [ -n "${PYTHON:-}" ]; then
    PY="$PYTHON"
elif [ -x /usr/bin/python3 ]; then
    PY="/usr/bin/python3"
else
    PY=$(command -v python3 2>/dev/null || echo python3)
fi

cd "$REPO_TOP"
gate_init "APPTRACE-RUN" --arch "$ARCH"
gate_arch_vars "$ARCH"

[ -x "$EDEN_SYSROOT/usr/bin/apptrace" ] || gate_die "apptrace not built in sysroot: $EDEN_SYSROOT/usr/bin/apptrace"

# An app result from outdated frameworks sends people after bugs that are already fixed.
FRESH_RC=0
FRESH_OUT=$("$PY" -I "$SCRIPT_DIR/framework_freshness.py" --repo "$GATE_ROOT" --sysroot "$EDEN_SYSROOT") || FRESH_RC=$?
printf '%s\n' "$FRESH_OUT"
if [ "$FRESH_RC" -ne 0 ]; then
    [ "$FRESH_RC" -eq 1 ] || gate_die "Could not check whether the frameworks are current"
    [ "$ALLOW_OUTDATED" -eq 1 ] || gate_die "Rebuild the frameworks above, or pass --allow-outdated"
    gate_info "WARN: running with outdated frameworks (--allow-outdated)"
fi

STAMP=$(date -u +%Y%m%d-%H%M%S)
OUT_DIR="${OUT_DIR:-/tmp/eden-apptrace-${STAMP}-$$}"
mkdir -p "$OUT_DIR"
printf '%s\n' "$FRESH_OUT" > "$OUT_DIR/framework-freshness.log"
OUT_DIR=$(CDPATH= cd -- "$OUT_DIR" && pwd -P)

WORK_TMP="/tmp/eden-apptrace-work-${ARCH}-$$"
mkdir -p "$WORK_TMP"
STAGE_ROOT="$WORK_TMP/sysroot-stage"
IMG_DIR="$WORK_TMP/img"
QMP_PIPE="$WORK_TMP/qmp"
SPEC_FILE="$WORK_TMP/apps-spec.json"

SLOT=""
LOCK_HELD=0

cleanup() {
    _rc=$?
    if [ "$LOCK_HELD" -ne 0 ]; then
        gate_release_lock
        LOCK_HELD=0
    fi
    if [ -n "$SLOT" ]; then
        rm -f "$GATE_COORD/bootslot.$SLOT/owner"
        rmdir "$GATE_COORD/bootslot.$SLOT" 2>/dev/null || true
        SLOT=""
    fi
    if [ "$KEEP_IMG" -eq 0 ]; then
        rm -rf "$WORK_TMP" 2>/dev/null || true
    else
        rm -rf "$STAGE_ROOT" "${QMP_PIPE}.in" "${QMP_PIPE}.out" 2>/dev/null || true
    fi
    exit "$_rc"
}
trap cleanup EXIT INT TERM HUP

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    while [ -z "$SLOT" ]; do
        for _n in ${BOOT_SLOTS:-1 2 3 4}; do
            if mkdir "$GATE_COORD/bootslot.$_n" 2>/dev/null; then
                SLOT="$_n"
                break
            fi
            _o=$(awk '{print $2; exit}' "$GATE_COORD/bootslot.$_n/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -f "$GATE_COORD/bootslot.$_n/owner"
                rmdir "$GATE_COORD/bootslot.$_n" 2>/dev/null || true
                if mkdir "$GATE_COORD/bootslot.$_n" 2>/dev/null; then
                    SLOT="$_n"
                    break
                fi
            fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || gate_die "Timed out waiting for bootslot"
        sleep 2
    done
    printf 'APPTRACE-RUN %s boot\n' "$$" > "$GATE_COORD/bootslot.$SLOT/owner"
}

# Resolve each requested app (corpus ID from apps.json OR direct .app bundle path)
# and fetch any missing corpus app via app_scoreboard.py.
"$PY" - "$SCRIPT_DIR/apps.json" "$GATE_BUILD" "$SPEC_FILE" "$APPS_LIST" "$ORIG_PWD" "$TIMEOUT_S" "$APP_TIMEOUTS" <<'PY'
import json
import os
import re
import subprocess
import sys
from pathlib import Path

apps_json_path = Path(sys.argv[1])
build_dir = Path(sys.argv[2])
spec_out = Path(sys.argv[3])
raw_items = [ln.strip() for ln in sys.argv[4].splitlines() if ln.strip()]
orig_pwd = Path(sys.argv[5])
default_timeout = int(sys.argv[6])
overrides = {}
for ln in sys.argv[7].splitlines():
    ln = ln.strip()
    if not ln:
        continue
    if "=" not in ln:
        sys.exit(f"Invalid --app-timeout entry (expected ID=SECONDS): {ln}")
    k, v = ln.split("=", 1)
    overrides[k.strip()] = int(v.strip())

corpus = {a["id"]: a for a in json.loads(apps_json_path.read_text(encoding="utf-8"))["apps"]}
resolved = []
seen_ids = set()

for item in raw_items:
    if item in corpus:
        entry = corpus[item]
        app_id = item
        app_name = entry["app"]
        bundle_path = build_dir / "app-corpus" / "apps" / app_id / app_name
        if not bundle_path.is_dir():
            env = os.environ.copy()
            env["BUILD"] = str(build_dir)
            subprocess.run(
                [sys.executable, str(apps_json_path.parent / "app_scoreboard.py"), "fetch", "--app", app_id],
                env=env,
                check=True,
            )
        if not bundle_path.is_dir():
            sys.exit(f"Fetched app bundle missing: {bundle_path}")
    else:
        p = Path(item).expanduser()
        if not p.is_absolute():
            p = orig_pwd / p
        p = p.resolve()
        if not p.is_dir() or not p.name.endswith(".app"):
            sys.exit(f"Unknown app id or invalid .app bundle path: {item}")
        app_name = p.name
        base_id = re.sub(r"[^A-Za-z0-9._-]+", "-", p.stem.lower()).strip("-") or "app"
        app_id = base_id
        n = 2
        while app_id in seen_ids:
            app_id = f"{base_id}-{n}"
            n += 1
        bundle_path = p

    seen_ids.add(app_id)
    resolved.append(
        {
            "id": app_id,
            "app_name": app_name,
            "host_bundle": str(bundle_path),
            "guest_path": f"/Applications/{app_name}",
            "timeout_s": overrides.get(app_id, default_timeout),
        }
    )

spec_out.write_text(json.dumps({"apps": resolved}, indent=2) + "\n", encoding="utf-8")
PY

if [ "$SELF_TESTS" -eq 1 ]; then
    TEST_BINDIR="$GATE_BUILD/apptrace-tests-${ARCH}"
    gate_info "Building apptrace synthetic fault tests for $ARCH..."
    GMAKE=$(command -v gmake 2>/dev/null || echo make)
    CCACHE_DIR="${CCACHE_DIR:-$GATE_BUILD/ccache}" \
    CCACHE_TEMPDIR="${CCACHE_TEMPDIR:-/tmp/apptrace-ccache-tmp}" \
    "$GMAKE" -C "$GATE_ROOT/tools/tests/unittests/apptrace" \
        TARGET="$ARCH" EDEN_BUILD_DIR="$GATE_BUILD" all
    [ -x "$TEST_BINDIR/t_normal_exit" ] || gate_die "Missing staged test binaries in $TEST_BINDIR"
fi

if [ "$DRY_RUN" -eq 1 ]; then
    gate_info "DRY RUN plan:"
    gate_info "  arch=$ARCH timeout=${TIMEOUT_S}s deep=$DEEP verify_tools=$VERIFY_TOOLS self_tests=$SELF_TESTS"
    gate_info "  out_dir=$OUT_DIR"
    gate_info "  sysroot=$EDEN_SYSROOT"
    cat "$SPEC_FILE"
    exit 0
fi

gate_info "Staging single isolated $ARCH image with all chosen apps..."
gate_acquire_lock
LOCK_HELD=1
trap cleanup EXIT INT TERM HUP

rm -rf "$STAGE_ROOT" "$IMG_DIR"
if ! cp -cR "$EDEN_SYSROOT" "$STAGE_ROOT" 2>/dev/null; then
    rm -rf "$STAGE_ROOT"
    mkdir -p "$STAGE_ROOT"
    cp -R "$EDEN_SYSROOT/." "$STAGE_ROOT/"
fi
rm -rf "$STAGE_ROOT/System/Library/Kernels/kernel.dSYM"
mkdir -p "$STAGE_ROOT/Applications"

# Stage all chosen apps into the single VM image
"$PY" - "$SPEC_FILE" "$STAGE_ROOT" <<'PY'
import json
import shutil
import subprocess
import sys
from pathlib import Path

spec = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
stage_root = Path(sys.argv[2])
apps_dir = stage_root / "Applications"

for app in spec["apps"]:
    src = Path(app["host_bundle"])
    dst = apps_dir / app["app_name"]
    if dst.exists():
        shutil.rmtree(dst)
    rc = subprocess.run(["cp", "-cR", str(src), str(dst)], stderr=subprocess.DEVNULL).returncode
    if rc != 0:
        subprocess.run(["cp", "-R", str(src), str(dst)], check=True)
    print(f"  staged {app['id']} -> /Applications/{app['app_name']}", flush=True)
PY

# Stage synthetic fault test binaries when requested
if [ "$SELF_TESTS" -eq 1 ]; then
    TEST_BINDIR="$GATE_BUILD/apptrace-tests-${ARCH}"
    mkdir -p "$STAGE_ROOT/var/tmp/apptrace-tests"
    cp -R "$TEST_BINDIR/." "$STAGE_ROOT/var/tmp/apptrace-tests/"
    gate_info "Staged synthetic fault tests into /var/tmp/apptrace-tests"
fi

# Build and stage the SkyLightServer window-list probe for window_shown reporting
WINLIST_SRC="$WORK_TMP/apptrace-winlist.c"
cat > "$WINLIST_SRC" << 'WINLIST_EOF'
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "CARenderProto.h"

int main(void) {
    mach_port_t srv = MACH_PORT_NULL;
    kern_return_t kr = bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &srv);
    if (kr != KERN_SUCCESS || srv == MACH_PORT_NULL) {
        printf("WINDOWS=0 ERR=bootstrap(%d)\n", kr);
        return 1;
    }
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
        mach_port_deallocate(mach_task_self(), srv);
        printf("WINDOWS=0 ERR=alloc\n");
        return 1;
    }
    ca_msg_win_list_req_t req;
    memset(&req, 0, sizeof(req));
    req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = srv;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_WIN_LIST;

    struct {
        ca_msg_win_list_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;
    memset(&rbuf, 0, sizeof(rbuf));

    uint32_t n = 0;
    if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                 MACH_PORT_NULL, 2500, MACH_PORT_NULL) == KERN_SUCCESS &&
        mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
                 reply, 2500, MACH_PORT_NULL) == KERN_SUCCESS &&
        rbuf.rep.header.msgh_id == CA_MSG_WIN_LIST + 100 &&
        rbuf.rep.status == 0) {
        n = rbuf.rep.count;
        if (n > CA_WIN_LIST_MAX) n = CA_WIN_LIST_MAX;
        for (uint32_t i = 0; i < n; i++) {
            const ca_win_info_t *wi = &rbuf.rep.wins[i];
            printf("WIN wid=%u pid=%d onscreen=%u w=%d h=%d app=%s title=%s\n",
                   wi->wid, wi->owner_pid, wi->onscreen, wi->w, wi->h,
                   wi->app_name, wi->title);
        }
    }
    mach_port_destroy(mach_task_self(), reply);
    mach_port_deallocate(mach_task_self(), srv);
    printf("WINDOWS=%u\n", n);
    return 0;
}
WINLIST_EOF
mkdir -p "$STAGE_ROOT/usr/local/bin"
EDEN_TC="${EDEN_TC:-$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain}"
EDEN_SDK="${EDEN_SDK:-$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-${ARCH}.sdk}"
if MACOSX_DEPLOYMENT_TARGET= "$EDEN_TC/usr/bin/clang" \
    --target=aarch64-apple-darwin19 --sysroot="$EDEN_SDK" -mmacos-version-min=11.0 -O2 \
    --ld-path="$EDEN_TC/usr/bin/ld64" \
    -I"$GATE_ROOT/CoreServices/SkyLightServer" \
    -o "$STAGE_ROOT/usr/local/bin/apptrace-winlist" "$WINLIST_SRC" \
    -L"$EDEN_SDK/usr/lib" -lSystem >/dev/null 2>&1; then
    chmod 755 "$STAGE_ROOT/usr/local/bin/apptrace-winlist"
else
    gate_info "WARN: failed to build apptrace-winlist probe (window_shown will be unavailable)"
fi

EDEN_SYSROOT_ARM64="$STAGE_ROOT" sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
    --arch "$ARCH" \
    --autologin \
    --headless \
    --preset 1280x800 \
    --hidpi 1 \
    --img-dir "$IMG_DIR" \
    --prepare-img > "$OUT_DIR/prepare-img.log" 2>&1 || {
        tail -n 40 "$OUT_DIR/prepare-img.log" >&2
        gate_die "eden-desktop.sh --prepare-img failed"
    }

rm -rf "$STAGE_ROOT"
gate_release_lock
LOCK_HELD=0
trap cleanup EXIT INT TERM HUP

gate_info "Booting EdenOS once ($ARCH HVF) and running apptrace -> $OUT_DIR"
acquire_bootslot
rm -f "${QMP_PIPE}.in" "${QMP_PIPE}.out"
mkfifo "${QMP_PIPE}.in" "${QMP_PIPE}.out"

RUN_RC=0
set -- \
    --repo-root "$GATE_ROOT" \
    --sysroot "$EDEN_SYSROOT" \
    --arch "$ARCH" \
    --img-dir "$IMG_DIR" \
    --qmp-pipe "$QMP_PIPE" \
    --out-dir "$OUT_DIR" \
    --apps-spec "$SPEC_FILE" \
    --timeout-s "$TIMEOUT_S"

[ "$DEEP" -eq 1 ] && set -- "$@" --deep
[ "$VERIFY_TOOLS" -eq 1 ] && set -- "$@" --verify-tools
[ "$SELF_TESTS" -eq 1 ] && set -- "$@" --self-tests

"$PY" -u "$SCRIPT_DIR/apptrace_runner.py" "$@" || RUN_RC=$?
exit "$RUN_RC"

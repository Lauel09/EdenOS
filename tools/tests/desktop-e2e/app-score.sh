#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# app-score.sh -- APP-0 Live Unmodified Upstream macOS App Scorer for EdenOS (arm64 HVF).
#
# Reuses app_scoreboard.py (fetch + audit), stage_real_apps.py, qmp_driver.py,
# png_verify.py, and tools/qemu/eden-desktop.sh.
#
# Usage:
#   sh tools/tests/desktop-e2e/app-score.sh --host-ref
#   sh tools/tests/desktop-e2e/app-score.sh <id> --arch arm64 [--soak-s <sec>] [--out <dir>] [--keep-pngs <dir>] [--reference-dir <dir>]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=../lib/gate-common.sh
. "$SCRIPT_DIR/../lib/gate-common.sh"

APP_ID=""
ARCH="arm64"
SOAK_S="600"
OUT_DIR=""
KEEP_PNGS=""
REFERENCE_DIR=""
HOST_REF=0

usage() {
    cat <<'EOF'
Usage:
  sh tools/tests/desktop-e2e/app-score.sh --host-ref
  sh tools/tests/desktop-e2e/app-score.sh [--app <id> | <id>] [--arch arm64] [--soak-s <sec>] [--out <dir>] [--keep-pngs <dir>] [--reference-dir <dir>] [--host-ref]
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --app)
            [ "$#" -ge 2 ] || gate_die "--app requires an app id"
            APP_ID="$2"
            shift 2
            ;;
        --app=*)
            APP_ID="${1#--app=}"
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires a value"
            ARCH="$2"
            shift 2
            ;;
        --arch=*)
            ARCH="${1#--arch=}"
            shift
            ;;
        --soak-s)
            [ "$#" -ge 2 ] || gate_die "--soak-s requires seconds"
            SOAK_S="$2"
            shift 2
            ;;
        --soak-s=*)
            SOAK_S="${1#--soak-s=}"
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
        --keep-pngs)
            [ "$#" -ge 2 ] || gate_die "--keep-pngs requires a directory"
            KEEP_PNGS="$2"
            shift 2
            ;;
        --keep-pngs=*)
            KEEP_PNGS="${1#--keep-pngs=}"
            shift
            ;;
        --reference-dir)
            [ "$#" -ge 2 ] || gate_die "--reference-dir requires a directory"
            REFERENCE_DIR="$2"
            shift 2
            ;;
        --reference-dir=*)
            REFERENCE_DIR="${1#--reference-dir=}"
            shift
            ;;
        --host-ref)
            HOST_REF=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        -*)
            gate_die "Unknown option: $1"
            ;;
        *)
            if [ -z "$APP_ID" ]; then
                APP_ID="$1"
                shift
            else
                gate_die "Unexpected positional argument: $1"
            fi
            ;;
    esac
done

case "$SOAK_S" in
    ''|*[!0-9]*) gate_die "Invalid --soak-s value: $SOAK_S" ;;
esac

if [ "$ARCH" != "arm64" ]; then
    gate_die "Live app scoring is arm64 HVF only (refusing --arch $ARCH)"
fi

if [ -n "${PYTHON:-}" ]; then
    PY="$PYTHON"
elif [ -x /usr/bin/python3 ]; then
    PY="/usr/bin/python3"
else
    PY=$(command -v python3 2>/dev/null || echo python3)
fi

# Initialize gate-common.sh paths (GATE_ROOT, GATE_BUILD, GATE_COORD, EDEN_SYSROOT)
gate_init "APP-SCORE-${APP_ID:-HOSTREF}" --arch "$ARCH"
gate_arch_vars "$ARCH"

if [ "$HOST_REF" -eq 1 ]; then
    "$PY" "$SCRIPT_DIR/app_score_driver.py" --host-ref --repo-root "$GATE_ROOT"
    if [ -z "$APP_ID" ]; then
        exit 0
    fi
fi

[ -n "$APP_ID" ] || { usage >&2; exit 2; }

# Resolve app metadata from apps.json
APP_NAME=$("$PY" - "$SCRIPT_DIR/apps.json" "$APP_ID" <<'PY'
import json, sys
apps = json.loads(open(sys.argv[1], encoding="utf-8").read())["apps"]
for a in apps:
    if a["id"] == sys.argv[2]:
        print(a["app"])
        sys.exit(0)
sys.exit(1)
PY
) || gate_die "Unknown app id '$APP_ID' (not in $SCRIPT_DIR/apps.json)"

WORK_DIR="${OUT_DIR:-/tmp/eden-app-score-${APP_ID}-${ARCH}-$$}"
mkdir -p "$WORK_DIR"
WORK_DIR=$(CDPATH= cd -- "$WORK_DIR" && pwd -P)
PNG_DIR="${KEEP_PNGS:-$WORK_DIR/pngs}"
mkdir -p "$PNG_DIR"

SLOT=""
LOCK_HELD=0
STAGE_ROOT="$WORK_DIR/sysroot-stage"
IMG_DIR="$WORK_DIR/img"
QMP_PIPE="$WORK_DIR/qmp"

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
    rm -rf "$STAGE_ROOT" "$IMG_DIR" "${QMP_PIPE}.in" "${QMP_PIPE}.out" 2>/dev/null || true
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
    printf 'APP-SCORE-%s %s boot\n' "$APP_ID" "$$" > "$GATE_COORD/bootslot.$SLOT/owner"
}

gate_info "Fetching & auditing unmodified corpus app: $APP_ID ($APP_NAME)"
BUILD="$GATE_BUILD" "$PY" "$SCRIPT_DIR/app_scoreboard.py" fetch --app "$APP_ID"

# Audit returns non-zero when gaps > 0; record honest gap counts and continue live scoring
BUILD="$GATE_BUILD" "$PY" "$SCRIPT_DIR/app_scoreboard.py" audit \
    --app "$APP_ID" --arch "$ARCH" --sysroot "$EDEN_SYSROOT" || true

AUDIT_JSON="$GATE_BUILD/app-corpus/audit-${ARCH}/${APP_ID}.json"
[ -f "$AUDIT_JSON" ] || gate_die "Audit JSON missing: $AUDIT_JSON"

GAPS_STR=$("$PY" - "$AUDIT_JSON" <<'PY'
import json, sys
d = json.loads(open(sys.argv[1], encoding="utf-8").read())
if "error" in d:
    print("ERR/ERR")
else:
    print(f"{len(d.get('missing_libs', {}))}/{int(d.get('missing_symbols', 0))}")
PY
)

BUNDLE_PATH="$GATE_BUILD/app-corpus/apps/${APP_ID}/${APP_NAME}"
[ -d "$BUNDLE_PATH" ] || gate_die "Fetched unmodified app bundle missing: $BUNDLE_PATH"

gate_info "Staging isolated $ARCH image with single unmodified app ($APP_NAME, gaps=$GAPS_STR)"
gate_acquire_lock
LOCK_HELD=1

rm -rf "$STAGE_ROOT" "$IMG_DIR"
if ! cp -cR "$EDEN_SYSROOT" "$STAGE_ROOT" 2>/dev/null; then
    rm -rf "$STAGE_ROOT"
    mkdir -p "$STAGE_ROOT"
    cp -R "$EDEN_SYSROOT/." "$STAGE_ROOT/"
fi
rm -rf "$STAGE_ROOT/System/Library/Kernels/kernel.dSYM"
mkdir -p "$STAGE_ROOT/Applications"
rm -rf "$STAGE_ROOT/Applications/$APP_NAME"
if ! cp -cR "$BUNDLE_PATH" "$STAGE_ROOT/Applications/$APP_NAME" 2>/dev/null; then
    cp -R "$BUNDLE_PATH" "$STAGE_ROOT/Applications/$APP_NAME"
fi

if [ "$APP_ID" = "vlc" ]; then
    mkdir -p "$STAGE_ROOT/var/tmp/app-score-vlc"
    "$PY" "$SCRIPT_DIR/app_score_fixtures.py" generate-vlc-mp4 \
        "$STAGE_ROOT/var/tmp/app-score-vlc/clip.mp4" 6
fi

AUDIO_FLAG="--no-audio"
DRIVER_AUDIO_FLAG=""
if [ "$APP_ID" = "vlc" ]; then
    AUDIO_FLAG=""
    DRIVER_AUDIO_FLAG="--enable-audio"
fi

# shellcheck disable=SC2086
EDEN_SYSROOT_ARM64="$STAGE_ROOT" sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
    --arch "$ARCH" \
    --autologin \
    --headless \
    --preset 1280x800 \
    --hidpi 1 \
    $AUDIO_FLAG \
    --img-dir "$IMG_DIR" \
    --prepare-img > "$WORK_DIR/prepare-img.log" 2>&1 || {
        tail -n 30 "$WORK_DIR/prepare-img.log" >&2
        gate_die "eden-desktop.sh --prepare-img failed"
    }

rm -rf "$STAGE_ROOT"
gate_release_lock
LOCK_HELD=0

gate_info "Booting $ARCH HVF desktop & scoring $APP_ID (soak=${SOAK_S}s)"
acquire_bootslot
rm -f "${QMP_PIPE}.in" "${QMP_PIPE}.out"
mkfifo "${QMP_PIPE}.in" "${QMP_PIPE}.out"

resolve_agy() {
    _tried=""
    if [ -n "${EDEN_AGY:-}" ]; then
        if [ -x "$EDEN_AGY" ]; then
            export EDEN_AGY
            gate_info "Render reviewer resolved via EDEN_AGY: $EDEN_AGY"
            return 0
        fi
        _tried="EDEN_AGY=$EDEN_AGY"
    fi

    for _cand in \
        "$GATE_BUILD/bin/agy" \
        "$GATE_BUILD/tools/agy" \
        "$GATE_BUILD/tools/bin/agy" \
        "$GATE_BUILD/host/bin/agy"
    do
        _tried="${_tried:+$_tried, }$_cand"
        if [ -x "$_cand" ]; then
            EDEN_AGY="$_cand"
            export EDEN_AGY
            gate_info "Render reviewer resolved in build tree: $EDEN_AGY"
            return 0
        fi
    done

    _path_agy=$(command -v agy 2>/dev/null || true)
    _tried="${_tried:+$_tried, }PATH:agy"
    if [ -n "$_path_agy" ] && [ -x "$_path_agy" ]; then
        EDEN_AGY="$_path_agy"
        export EDEN_AGY
        gate_info "Render reviewer resolved via PATH: $EDEN_AGY"
        return 0
    fi

    if [ -n "${HOME:-}" ]; then
        _cand="$HOME/.local/bin/agy"
        _tried="${_tried:+$_tried, }$_cand"
        if [ -x "$_cand" ]; then
            EDEN_AGY="$_cand"
            export EDEN_AGY
            gate_info "Render reviewer resolved via HOME: $EDEN_AGY"
            return 0
        fi
    fi

    _login_home=$("$PY" -c 'import os, pwd; print(pwd.getpwuid(os.getuid()).pw_dir)' 2>/dev/null || true)
    if [ -n "$_login_home" ] && [ "$_login_home" != "${HOME:-}" ]; then
        _cand="$_login_home/.local/bin/agy"
        _tried="${_tried:+$_tried, }$_cand"
        if [ -x "$_cand" ]; then
            EDEN_AGY="$_cand"
            export EDEN_AGY
            gate_info "Render reviewer resolved via user login home: $EDEN_AGY"
            return 0
        fi
    fi

    gate_info "Render reviewer 'agy' not found (attempted: $_tried)"
    return 1
}

resolve_agy || true

SCORE_RC=0
set -- \
    --repo-root "$GATE_ROOT" \
    --app-id "$APP_ID" \
    --app-name "$APP_NAME" \
    --bundle-path "$BUNDLE_PATH" \
    --gaps "$GAPS_STR" \
    --arch "$ARCH" \
    --soak-s "$SOAK_S" \
    --img-dir "$IMG_DIR" \
    --out-dir "$WORK_DIR" \
    --png-dir "$PNG_DIR" \
    --qmp-pipe "$QMP_PIPE"
if [ -n "$DRIVER_AUDIO_FLAG" ]; then
    set -- "$@" "$DRIVER_AUDIO_FLAG"
fi
if [ -n "$REFERENCE_DIR" ]; then
    set -- "$@" --reference-dir "$REFERENCE_DIR"
fi
"$PY" -u "$SCRIPT_DIR/app_score_driver.py" "$@" || SCORE_RC=$?

exit "$SCORE_RC"

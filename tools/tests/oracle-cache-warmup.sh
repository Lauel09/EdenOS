#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# oracle-cache-warmup.sh -- Populate host macOS differential oracle cache in an Aqua session.
#
# Reads a list of probe ids/commands (defaulting to the 17 STAB-2j host oracles)
# and executes each once via `diff-oracle.sh run-host --cache-key <id>` so headless
# nightly runs can reuse hash-validated cached ground truth.
#
# Usage:
#   sh tools/tests/oracle-cache-warmup.sh [--cache-dir <dir>] [--list <file>] [--only <id>]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
ORACLE="$SCRIPT_DIR/diff-oracle.sh"
_BUILD_BASE="${EDEN_BUILD_DIR:-$REPO_ROOT/../build}"
CACHE_DIR="${EDEN_ORACLE_CACHE_DIR:-$_BUILD_BASE/oracle-cache}"
LIST_FILE=""
ONLY_IDS=""

usage() {
    cat <<'EOF'
Usage:
  sh tools/tests/oracle-cache-warmup.sh [--cache-dir <dir>] [--list <file>] [--only <id>]

Options:
  --cache-dir <dir>   Target oracle cache directory (default: <repo>/../build/oracle-cache).
  --list <file>       Custom pipe-delimited probe list: <id> | <probe-path> | <compiler-flags>
  --only <id>         Warm only the specified id (may be repeated).
  -h, --help          Show this help.
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --cache-dir)
            [ $# -ge 2 ] || { echo "oracle-cache-warmup: --cache-dir requires a path" >&2; exit 2; }
            CACHE_DIR="$2"
            shift 2
            ;;
        --cache-dir=*)
            CACHE_DIR="${1#--cache-dir=}"
            shift
            ;;
        --list)
            [ $# -ge 2 ] || { echo "oracle-cache-warmup: --list requires a file" >&2; exit 2; }
            LIST_FILE="$2"
            shift 2
            ;;
        --list=*)
            LIST_FILE="${1#--list=}"
            shift
            ;;
        --only)
            [ $# -ge 2 ] || { echo "oracle-cache-warmup: --only requires an id" >&2; exit 2; }
            ONLY_IDS="${ONLY_IDS:+$ONLY_IDS }$2"
            shift 2
            ;;
        --only=*)
            _v="${1#--only=}"
            ONLY_IDS="${ONLY_IDS:+$ONLY_IDS }$_v"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "oracle-cache-warmup: unknown argument '$1'" >&2
            usage >&2
            exit 2
            ;;
    esac
done

[ -f "$ORACLE" ] || { echo "oracle-cache-warmup: missing $ORACLE" >&2; exit 1; }

if ! sh "$ORACLE" is-aqua; then
    echo "oracle-cache-warmup: REFUSED — must run inside an Aqua session (launchctl managername == Aqua)" >&2
    exit 1
fi

HOST_SDK=$(xcrun --show-sdk-path)
TMP_DIR="/tmp/eden-oracle-warmup-$$"
mkdir -p "$TMP_DIR"
trap 'rm -rf "$TMP_DIR"' EXIT INT TERM

trim_ws() {
    printf '%s' "$1" | sed 's/^[[:space:]]*//; s/[[:space:]]*$//'
}

id_selected() {
    _cand="$1"
    [ -z "$ONLY_IDS" ] && return 0
    for _want in $ONLY_IDS; do
        [ "$_want" = "$_cand" ] && return 0
    done
    return 1
}

run_warm_entry() {
    _id="$1"
    _probe="$2"
    _flags="$3"

    case "$_probe" in
        /*) _probe_path="$_probe" ;;
        *)  _probe_path="$REPO_ROOT/$_probe" ;;
    esac

    if [ ! -f "$_probe_path" ]; then
        echo "WARM $_id: FAIL"
        echo "  missing probe source: $_probe_path" >&2
        return 1
    fi

    _out="$TMP_DIR/$_id.out"
    _err="$TMP_DIR/$_id.err"
    set --
    for _tok in $_flags; do
        if [ "$_tok" = "@HOST_SDK@" ]; then
            set -- "$@" "$HOST_SDK"
        else
            set -- "$@" "$_tok"
        fi
    done

    if sh "$ORACLE" run-host --cache-key "$_id" --cache-dir "$CACHE_DIR" "$_probe_path" "$_out" -- "$@" >"$_err" 2>&1; then
        echo "WARM $_id: OK"
        return 0
    else
        echo "WARM $_id: FAIL"
        sed 's/^/  /' "$_err" >&2
        return 1
    fi
}

if [ -n "$LIST_FILE" ]; then
    [ -f "$LIST_FILE" ] || { echo "oracle-cache-warmup: list file not found: $LIST_FILE" >&2; exit 2; }
    ACTIVE_LIST="$LIST_FILE"
else
    ACTIVE_LIST="$TMP_DIR/default-stab-2j.list"
    cat > "$ACTIVE_LIST" <<'EOF'
# 16 STAB-2j host macOS differential oracles runnable via diff-oracle.sh run-host
# (Docs/fleet/tracks/stability.md; APP-SHARED-UTTYPE-1 is excluded from default warm-up
# because HB-APP-shared-uttype-gate.sh invokes clang directly with its own Seatbelt lsd fallback)
APP-FF-COREMIDI-1 | tools/tests/apitests/coremidi/coremidi_parity_test.c | -std=c11 -fblocks -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework CoreMIDI -framework CoreFoundation
APP-ITERM2-AVFOUNDATION-1 | tools/tests/apitests/avfoundation/app_iterm2_avwriter_test.m | -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework Foundation -framework AVFoundation -framework CoreMedia -framework CoreVideo
APP-ITERM2-AVKIT-DEVICECHECK-1 | tools/tests/apitests/avkit_devicecheck/app_iterm2_avkit_devicecheck_test.m | -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework Foundation -framework AppKit -framework AVFoundation -framework AVKit -framework DeviceCheck
APP-ITERM2-COTEDITOR-SWIFTUI-ABI-1 | tools/tests/apitests/swiftui/app_swiftui_abi_test.swift | -parse-as-library -swift-version 5 -sdk @HOST_SDK@ -framework SwiftUI -framework AppKit -framework Foundation -framework CoreGraphics -framework UniformTypeIdentifiers -framework CoreTransferable -framework DeveloperToolsSupport
APP-ITERM2-METALKIT-1 | tools/tests/apitests/metalkit/app_iterm2_metalkit_test.m | -fobjc-arc -Wall -Wextra -isysroot @HOST_SDK@ -framework MetalKit -framework Metal -framework CoreGraphics -framework Foundation
APP-MACVIM-7 | tools/tests/apitests/appkit/app_macvim7_dirty_draw_test.m | -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework AppKit -framework Foundation
APP-SHARED-OPENGL-1 | tools/tests/apitests/opengl/app_shared_cgl_iosurface_test.c | -DGL_SILENCE_DEPRECATION -isysroot @HOST_SDK@ -framework CoreFoundation -framework IOSurface -framework OpenGL
APP-VLC-1 | tools/tests/apitests/appkit/app_vlc_1_test.m | -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework AppKit -framework Foundation
APP-VLC-5-au-channel-layout | tools/tests/apitests/audiotoolbox/app_vlc_5_au_channel_layout_test.c | -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework AudioToolbox -framework CoreAudio -framework CoreFoundation
APP-VLC-ADDRESSBOOK-1 | tools/tests/apitests/addressbook/addressbook_parity_test.m | -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework AddressBook -framework Foundation
APP-VLC-SCRIPTINGBRIDGE-1 | tools/tests/apitests/scriptingbridge/scriptingbridge_parity_test.m | -fobjc-arc -Wall -Wextra -isysroot @HOST_SDK@ -framework ScriptingBridge -framework Foundation
APP-VSCODIUM-COREBLUETOOTH | tools/tests/apitests/corebluetooth/app_vscodium_corebluetooth_test.m | -fobjc-arc -Wall -Wextra -isysroot @HOST_SDK@ -framework CoreBluetooth -framework Foundation -framework CoreFoundation
APP-VSCODIUM-MEDIAACCESSIBILITY-1 | tools/tests/apitests/mediaaccessibility/app_vscodium_mediaaccessibility_test.c | -Wall -Wextra -isysroot @HOST_SDK@ -framework MediaAccessibility -framework CoreFoundation -framework CoreGraphics -framework CoreText
APP-VSCODIUM-USERNOTIF-1 | tools/tests/apitests/usernotifications/app_vscodium_usernotifications_attachment_test.m | -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework UserNotifications -framework Foundation
FND-IOBLUETOOTH-1 | tools/tests/apitests/iobluetooth/iobluetooth_app_compat_test.m | -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework IOBluetooth -framework Foundation
P2-LIVE-65-hexfiend-render | tools/tests/apitests/appkit/p2_live65_hexfiend_render_test.m | -isysroot @HOST_SDK@ -Wno-deprecated-declarations -framework AppKit -framework CoreGraphics -framework Foundation
EOF
fi

OK_COUNT=0
FAIL_COUNT=0
TOTAL_COUNT=0

while IFS='|' read -r _raw_id _raw_probe _raw_flags; do
    _id=$(trim_ws "${_raw_id:-}")
    case "$_id" in
        ""|\#*) continue ;;
    esac
    id_selected "$_id" || continue
    _probe=$(trim_ws "${_raw_probe:-}")
    _flags=$(trim_ws "${_raw_flags:-}")
    TOTAL_COUNT=$((TOTAL_COUNT + 1))
    if run_warm_entry "$_id" "$_probe" "$_flags"; then
        OK_COUNT=$((OK_COUNT + 1))
    else
        FAIL_COUNT=$((FAIL_COUNT + 1))
    fi
done < "$ACTIVE_LIST"

echo "WARMUP-SUMMARY: ok=$OK_COUNT fail=$FAIL_COUNT total=$TOTAL_COUNT cache_dir=$CACHE_DIR"
[ "$TOTAL_COUNT" -gt 0 ] || { echo "oracle-cache-warmup: no matching probe entries" >&2; exit 1; }
[ "$FAIL_COUNT" -eq 0 ]

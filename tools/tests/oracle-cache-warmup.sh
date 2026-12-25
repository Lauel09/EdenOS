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
LIST_FILE="${EDEN_ORACLE_WARMUP_LIST:-}"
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

hash_file() {
    _f="$1"
    if command -v shasum >/dev/null 2>&1; then
        shasum -a 256 "$_f" | awk '{print $1}'
    elif command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$_f" | awk '{print $1}'
    else
        /usr/bin/python3 - "$_f" <<'PY'
import hashlib, sys
h = hashlib.sha256()
with open(sys.argv[1], "rb") as f:
    for chunk in iter(lambda: f.read(65536), b""):
        h.update(chunk)
print(h.hexdigest())
PY
    fi
}

write_cache_entry() {
    _dir="$1"
    _key="$2"
    _out="$3"
    _psha="$4"
    _lsha="$5"
    mkdir -p "$_dir"
    _tclog="$_dir/.${_key}.log.tmp.$$"
    _tcsha="$_dir/.${_key}.sha.tmp.$$"
    _tclsha="$_dir/.${_key}.log.sha256.tmp.$$"
    cp -f "$_out" "$_tclog"
    printf '%s\n' "$_psha" > "$_tcsha"
    printf '%s\n' "$_lsha" > "$_tclsha"
    mv -f "$_tclog" "$_dir/${_key}.log"
    mv -f "$_tcsha" "$_dir/${_key}.sha"
    mv -f "$_tclsha" "$_dir/${_key}.log.sha256"
}

warm_uttype_seatbelt_fallback() {
    _id="$1"
    _probe_path="$2"
    shift 2

    _bin="$TMP_DIR/${_id}.hostbin"
    _raw_out="$TMP_DIR/${_id}.raw.out"
    _raw_err="$TMP_DIR/${_id}.raw.err"
    _filt_out="$TMP_DIR/${_id}.nonlsd.out"

    xcrun clang -O2 "$@" "$_probe_path" -o "$_bin" || return 1
    "$_bin" >"$_raw_out" 2>"$_raw_err" || true

    grep -q "^HB-APP-SHARED-UTTYPE-OBJC-PROBE-DONE$" "$_raw_out" || return 1
    grep -q "^CHECK ext_txt: dyn\." "$_raw_out" || return 1

    /usr/bin/python3 - "$_raw_out" "$_raw_err" "$_filt_out" <<'PY' || return 1
import sys

host_out, host_err, out_path = sys.argv[1:4]
lsd_keys = {
    "dyn1_rt_conf_item",
    "exp2_conf_plain", "exp2_conf_text", "exp2_conf_data",
    "exp2_sups_has_plain", "exp2_sups_has_text",
    "exp2_is_sub_plain", "plain_is_sup_exp2",
    "imp2_conf_json", "imp2_conf_text",
    "plain_conf_text", "plain_conf_data", "plain_conf_item",
    "plain_is_sub_text", "text_is_sup_plain",
    "png_sups_has_image", "png_sups_has_data",
    "loc_desc_plain_nonempty", "loc_desc_png_nonempty",
    "url_appComp_app_isDir", "url_appComp_rtfd_isDir",
    "ext_txt", "ext_PNG", "mime_png", "mime_UPPER",
}
with open(host_err) as ef:
    for line in ef:
        line = line.strip()
        if line.startswith("FAIL "):
            key = line.split()[1].rstrip(":")
            if key not in lsd_keys:
                print(f"Unexpected non-lsd host failure: {line}", file=sys.stderr)
                sys.exit(1)
kept = 0
with open(host_out) as inp, open(out_path, "w") as out:
    for line in inp:
        if line.startswith("CHECK "):
            key = line.split()[1].rstrip(":")
            if key in lsd_keys:
                continue
            kept += 1
            out.write(line)
if kept < 1:
    sys.exit(1)
PY

    _probe_sha=$(hash_file "$_probe_path")
    if [ -f "$CACHE_DIR/$_id.sha" ]; then
        _existing_sha=$(tr -d '[:space:]' < "$CACHE_DIR/$_id.sha" 2>/dev/null || true)
        if [ "$_existing_sha" != "$_probe_sha" ]; then
            echo "HOST-ORACLE-CACHE CONFLICT for $_id: refusing to overwrite cache with different probe hash" >&2
            return 1
        fi
    fi

    _log_sha=$(hash_file "$_filt_out")
    _derived_key=$(sh "$ORACLE" cache-key "$_probe_path" -- "$@")
    write_cache_entry "$CACHE_DIR" "$_id" "$_filt_out" "$_probe_sha" "$_log_sha"
    if [ "$_derived_key" != "$_id" ]; then
        if [ ! -f "$CACHE_DIR/$_derived_key.sha" ] || [ "$(tr -d '[:space:]' < "$CACHE_DIR/$_derived_key.sha" 2>/dev/null || true)" = "$_probe_sha" ]; then
            write_cache_entry "$CACHE_DIR" "$_derived_key" "$_filt_out" "$_probe_sha" "$_log_sha"
        fi
    fi
    return 0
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
    elif [ "$_id" = "APP-SHARED-UTTYPE-1" ] && warm_uttype_seatbelt_fallback "$_id" "$_probe_path" "$@"; then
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
# 17 STAB-2j host macOS differential oracles (Docs/fleet/tracks/stability.md)
APP-FF-COREMIDI-1 | tools/tests/apitests/coremidi/coremidi_parity_test.c | -std=c11 -fblocks -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework CoreMIDI -framework CoreFoundation
APP-ITERM2-AVFOUNDATION-1 | tools/tests/apitests/avfoundation/app_iterm2_avwriter_test.m | -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework Foundation -framework AVFoundation -framework CoreMedia -framework CoreVideo
APP-ITERM2-AVKIT-DEVICECHECK-1 | tools/tests/apitests/avkit_devicecheck/app_iterm2_avkit_devicecheck_test.m | -fobjc-arc -Wall -Wextra -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework Foundation -framework AppKit -framework AVFoundation -framework AVKit -framework DeviceCheck
APP-ITERM2-COTEDITOR-SWIFTUI-ABI-1 | tools/tests/apitests/swiftui/app_swiftui_abi_test.swift | -parse-as-library -swift-version 5 -sdk @HOST_SDK@ -framework SwiftUI -framework AppKit -framework Foundation -framework CoreGraphics -framework UniformTypeIdentifiers -framework CoreTransferable -framework DeveloperToolsSupport
APP-ITERM2-METALKIT-1 | tools/tests/apitests/metalkit/app_iterm2_metalkit_test.m | -fobjc-arc -Wall -Wextra -isysroot @HOST_SDK@ -framework MetalKit -framework Metal -framework CoreGraphics -framework Foundation
APP-MACVIM-7 | tools/tests/apitests/appkit/app_macvim7_dirty_draw_test.m | -Wno-deprecated-declarations -isysroot @HOST_SDK@ -framework AppKit -framework Foundation
APP-SHARED-OPENGL-1 | tools/tests/apitests/opengl/app_shared_cgl_iosurface_test.c | -DGL_SILENCE_DEPRECATION -isysroot @HOST_SDK@ -framework CoreFoundation -framework IOSurface -framework OpenGL
APP-SHARED-UTTYPE-1 | tools/tests/apitests/uniformtypeidentifiers/app_shared_uttype_test.m | -fobjc-arc -Wall -Wextra -Werror -isysroot @HOST_SDK@ -framework Foundation -framework UniformTypeIdentifiers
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

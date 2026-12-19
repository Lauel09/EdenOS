#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# guest-runner.sh -- Unpacks DMG/PKG apps (in guest mode), registers all 10
# .app bundles via LSRegisterURL, launches each .app, verifies exit 0 and
# zero ReportCrash corpses, and prints structured CORPUS-APP10 lines.
set -u

MODE="guest"
APPS_DIR="/Applications"
PKGS_DIR="/var/tmp/corpus-app-10"
LSREG="/usr/local/bin/corpus-lsreg"

while [ $# -gt 0 ]; do
    case "$1" in
        --mode) MODE="$2"; shift 2 ;;
        --apps-dir) APPS_DIR="$2"; shift 2 ;;
        --pkgs-dir) PKGS_DIR="$2"; shift 2 ;;
        --lsreg) LSREG="$2"; shift 2 ;;
        *) echo "usage: $0 [--mode host|guest] [--apps-dir DIR] [--pkgs-dir DIR] [--lsreg BIN]" >&2; exit 2 ;;
    esac
done

export HOME="${HOME:-/tmp}"
mkdir -p "$HOME/Library/Logs/DiagnosticReports" /tmp/corpus-app10-logs

count_crashes() {
    local c1=0 c2=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        c1=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'Corpus|alacritty|Alacritty' || true)
    fi
    if [ -d "$HOME/Library/Logs/DiagnosticReports" ]; then
        c2=$(ls "$HOME/Library/Logs/DiagnosticReports" 2>/dev/null | grep -cE 'Corpus|alacritty|Alacritty' || true)
    fi
    echo $((c1 + c2))
}

CRASH_BEFORE=$(count_crashes)

if [ "$MODE" = "guest" ]; then
    i=0
    while [ "$i" -lt 10 ]; do
        ps aux 2>/dev/null | grep -qiE "SkyLightServer|WindowServer" && break
        sleep 1
        i=$((i + 1))
    done

    # Unpack 09-dmg-netsec via /usr/bin/dmg + DiskImageMounter.app into /Applications/CorpusNetSecApp.app
    rm -rf /tmp/corpus-dmg-unpack "$APPS_DIR/CorpusNetSecApp.app"
    if /usr/bin/dmg -i "$PKGS_DIR/CorpusNetSecApp.dmg" >/tmp/corpus-app10-logs/dmg-info.log 2>&1 && \
       /System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter --install "$PKGS_DIR/CorpusNetSecApp.dmg" >/tmp/corpus-app10-logs/dmg.log 2>&1 && \
       [ -x "$APPS_DIR/CorpusNetSecApp.app/Contents/MacOS/CorpusNetSecApp" ]; then
        echo "CORPUS-UNPACK 09-dmg-netsec OK tool=/usr/bin/dmg+DiskImageMounter"
    else
        echo "CORPUS-UNPACK 09-dmg-netsec FAIL"
        cat /tmp/corpus-app10-logs/dmg-info.log /tmp/corpus-app10-logs/dmg.log 2>/dev/null | head -n 20
    fi

    # Unpack 10-pkg-cocoa via /usr/bin/pkgutil into /Applications/CorpusPkgApp.app
    rm -rf /tmp/corpus-pkg-unpack "$APPS_DIR/CorpusPkgApp.app"
    mkdir -p /tmp/corpus-pkg-unpack
    if /usr/bin/pkgutil --payload-extract "$PKGS_DIR/CorpusPkgApp.pkg" /tmp/corpus-pkg-unpack >/tmp/corpus-app10-logs/pkg.log 2>&1; then
        PKG_APP=$(find /tmp/corpus-pkg-unpack -maxdepth 4 -name CorpusPkgApp.app -type d 2>/dev/null | head -n 1)
        if [ -n "$PKG_APP" ] && [ -d "$PKG_APP" ]; then
            cp -R "$PKG_APP" "$APPS_DIR/CorpusPkgApp.app"
            chmod 0755 "$APPS_DIR/CorpusPkgApp.app/Contents/MacOS/CorpusPkgApp"
            echo "CORPUS-UNPACK 10-pkg-cocoa OK tool=/usr/bin/pkgutil"
        else
            echo "CORPUS-UNPACK 10-pkg-cocoa FAIL missing_app_in_pkg"
        fi
    else
        echo "CORPUS-UNPACK 10-pkg-cocoa FAIL pkgutil_exit=$?"
        cat /tmp/corpus-app10-logs/pkg.log 2>/dev/null || true
    fi
fi

PASS=0
FAIL=0

run_one_app() {
    local id="$1"
    local app_name="$2"
    local exe_name="$3"
    shift 3
    local bundle="$APPS_DIR/$app_name"
    local bin="$bundle/Contents/MacOS/$exe_name"
    local log="/tmp/corpus-app10-logs/${id}.log"

    if [ ! -x "$bin" ]; then
        echo "CORPUS-APP10 $id FAIL reason=missing_binary path=$bin"
        FAIL=$((FAIL + 1))
        return
    fi
    if [ ! -f "$bundle/Contents/Info.plist" ]; then
        echo "CORPUS-APP10 $id FAIL reason=missing_info_plist"
        FAIL=$((FAIL + 1))
        return
    fi

    local ls_ok=1
    if [ -x "$LSREG" ]; then
        if ! "$LSREG" "$bundle" >/dev/null 2>&1; then
            ls_ok=0
        fi
    fi

    local rc=0
    "$bin" "$@" >"$log" 2>&1 || rc=$?

    if [ "$rc" -ne 0 ]; then
        echo "CORPUS-APP10 $id FAIL rc=$rc ls=$ls_ok"
        sed 's/^/  [err] /' "$log" | head -n 20
        FAIL=$((FAIL + 1))
        return
    fi

    local line=""
    if [ "$id" = "01-alacritty" ]; then
        line=$(grep "^alacritty " "$log" | head -n 1 | tr -d '\r')
        if [ -n "$line" ] && [ "$ls_ok" = "1" ]; then
            echo "CORPUS-APP10 $id PASS ls=$ls_ok output=$line"
            PASS=$((PASS + 1))
        else
            echo "CORPUS-APP10 $id FAIL ls=$ls_ok output=$(head -n 1 "$log" | tr -d '\r')"
            FAIL=$((FAIL + 1))
        fi
    else
        line=$(grep "^APP_RESULT $id " "$log" | head -n 1 | tr -d '\r')
        if [ -n "$line" ] && [ "$ls_ok" = "1" ]; then
            echo "CORPUS-APP10 $id PASS ls=$ls_ok $line"
            PASS=$((PASS + 1))
        else
            echo "CORPUS-APP10 $id FAIL rc=$rc ls=$ls_ok missing_marker"
            sed 's/^/  [out] /' "$log" | head -n 20
            FAIL=$((FAIL + 1))
        fi
    fi
}

run_one_app "01-alacritty"        "Alacritty.app"         "alacritty"         --version
run_one_app "02-nib-autolayout"   "CorpusNibApp.app"      "CorpusNibApp"
run_one_app "03-doc-calayer"      "CorpusDocLayerApp.app" "CorpusDocLayerApp"
run_one_app "04-swift6-cocoa"     "CorpusSwiftApp.app"    "CorpusSwiftApp"
run_one_app "05-metal-compute"    "CorpusMetalApp.app"    "CorpusMetalApp"
run_one_app "06-opengl-fbo"       "CorpusOpenGLApp.app"   "CorpusOpenGLApp"
run_one_app "07-graphics-imageio" "CorpusGraphicsApp.app" "CorpusGraphicsApp"
run_one_app "08-audio-media"      "CorpusMediaApp.app"    "CorpusMediaApp"
run_one_app "09-dmg-netsec"       "CorpusNetSecApp.app"   "CorpusNetSecApp"
run_one_app "10-pkg-cocoa"        "CorpusPkgApp.app"      "CorpusPkgApp"

CRASH_AFTER=$(count_crashes)
NEW_CRASHES=$((CRASH_AFTER - CRASH_BEFORE))
if [ "$NEW_CRASHES" -lt 0 ]; then NEW_CRASHES=0; fi
echo "CORPUS-APP10-CRASHES new=$NEW_CRASHES"
echo "CORPUS-APP10-SUMMARY pass=$PASS fail=$FAIL total=10"
[ "$FAIL" -eq 0 ] && [ "$NEW_CRASHES" -eq 0 ]

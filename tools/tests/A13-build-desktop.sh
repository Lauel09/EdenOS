#!/bin/sh
# A13: build the arm64 minimal-desktop products into
# ../build/sysroot-arm64 (never the x86_64 sysroot):
#   usr/local/bin/ravyndesk   (SysApps/RavynDesktop: /dev/fb shell +
#                              pty terminal, plain C, libc only)
#   usr/local/bin/d16fbprobe  (tools/tests, guest /dev/fb pixel probe
#                              used by the A13 gate driver)
#   System/Library/LaunchDaemons/org.ravyn.desktop.plist (manual-load;
#                              no RunAtLoad until login-session wiring)
#
# Recipe mirrors A11-build-d9d11.sh direct-clang arm64 lines.
# Takes coord/buildlock (bounded 600s). Usage:
#   tools/tests/A13-build-desktop.sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "A13-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "A13-build: SKIP toolchain clang missing" >&2; exit 2; }
[ -f "$SYSROOT/System/Library/Kernels/kernel" ] \
    || { echo "A13-build: SKIP arm64 kernel not staged (sysroot-arm64 stale?)" >&2; exit 2; }

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "A13-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'A13 %s A13-build-desktop\n' "$$" > "$COORD/buildlock/owner"
TMP=$(mktemp -d "${TMPDIR:-/tmp}/A13build.XXXXXX")
trap 'rm -rf "$COORD/buildlock" "$TMP"' EXIT INT TERM

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/System/Library/LaunchDaemons"
echo "A13-build: ravyndesk (direct clang, arm64)"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin \
    -mmacos-version-min=10.15 --sysroot="$SDK" -Wall -Wextra -Werror \
    -o "$TMP/ravyndesk" "$ROOT/SysApps/RavynDesktop/ravyndesk.c"
echo "A13-build: d16fbprobe (direct clang, arm64)"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin \
    -mmacos-version-min=10.15 --sysroot="$SDK" -Wall -Wextra -Werror \
    -o "$TMP/d16fbprobe" "$ROOT/tools/tests/d16fbprobe.c"

for f in ravyndesk d16fbprobe; do
    cp -f "$TMP/$f" "$SYSROOT/usr/local/bin/$f"
    chmod 755 "$SYSROOT/usr/local/bin/$f"
done
cp -f "$ROOT/SysApps/RavynDesktop/org.ravyn.desktop.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/org.ravyn.desktop.plist"

# a13-shell: SHELL for the AppKit gate's Terminal.app. Proves the pty
# reached a real shell on the serial log, then hands over to zsh.
cat > "$TMP/a13-shell" <<'EOF'
#!/bin/sh
# SHELL for the A13 commit gate. The zsh hooks below mirror the typed
# command line to /dev/console, so the gate proves keyboard input reached
# the shell (the terminal window itself is checked by the screenshots).
echo A13-SHELL-OK > /dev/console
ZDOTDIR=/usr/local/share/A13
export ZDOTDIR
exec /bin/zsh -i
EOF
cat > "$TMP/a13-shell.zshrc" <<'EOF'
preexec() { print -r -- "A13-SHELL-CMD $1" > /dev/console }
precmd() { print -r -- "A13-SHELL-DONE $?" > /dev/console }
PS1='%% '
EOF
mkdir -p "$SYSROOT/usr/local/share/A13"
cp -f "$TMP/a13-shell" "$SYSROOT/usr/local/bin/a13-shell"
cp -f "$TMP/a13-shell.zshrc" "$SYSROOT/usr/local/share/A13/.zshrc"
chmod 755 "$SYSROOT/usr/local/bin/a13-shell"

# AppKit apps (desktop shell + vendored GNUstep Prompt terminal). These
# are the WindowServer-path products; their gate waits on A14's
# WindowServer. They are built only when AppKit is staged so that the
# /dev/fb diagnostic gate build never depends on the WS lane.
if [ -f "$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit" ]; then
    echo "A13-build: AppKit desktop apps (arm64)"
    make -C "$ROOT/SysApps/RavynTerminal" install TARGET_ARCH=arm64
    make -C "$ROOT/SysApps/RavynDesktop/app" install TARGET_ARCH=arm64
else
    echo "A13-build: WARN AppKit not staged (A14) — skipped RavynDesktop.app/Terminal.app" >&2
fi

echo "A13-build: staged products (expect Mach-O arm64):"
for p in usr/local/bin/ravyndesk usr/local/bin/d16fbprobe \
         System/Library/LaunchDaemons/org.ravyn.desktop.plist; do
    if [ -e "$SYSROOT/$p" ]; then
        printf '  %-58s %s\n' "$p" "$(file -b "$SYSROOT/$p" 2>/dev/null | cut -c1-60)"
    else
        echo "A13-build: FAIL missing staged $SYSROOT/$p" >&2; exit 1
    fi
done
for p in usr/local/bin/ravyndesk usr/local/bin/d16fbprobe; do
    case "$(file -b "$SYSROOT/$p")" in
        *arm64*) ;;
        *) echo "A13-build: FAIL $p is not arm64: $(file -b "$SYSROOT/$p")" >&2; exit 1 ;;
    esac
done
if [ -e "$SYSROOT/Applications/Terminal.app/Contents/MacOS/Terminal" ]; then
    echo "A13-build: AppKit products (WindowServer path; gate waits on A14)"
    for p in Applications/Terminal.app/Contents/MacOS/Terminal \
             Applications/RavynDesktop.app/Contents/MacOS/RavynDesktopApp; do
        case "$(file -b "$SYSROOT/$p" 2>/dev/null)" in
            *arm64*) printf '  %-58s %s\n' "$p" "Mach-O arm64" ;;
            *) echo "A13-build: FAIL $p missing/not arm64" >&2; exit 1 ;;
        esac
    done
fi
echo "A13-build: PASS"

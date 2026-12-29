#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: EdenOS Fleet
# Contributor email: fleet@edenos.local
# Year: 2026
# Host-only tests for tools/fleet in temporary git repositories. One case for each finding.
set -u
SRC=$(cd "$(dirname "$0")/../.." && pwd -P)
X=$(cd "$(mktemp -d "${TMPDIR:-/tmp}/eden-fleet-test.XXXXXX")" && pwd -P) || exit 1
trap 'rm -rf -- "$X"' EXIT
unset GIT_DIR GIT_INDEX_FILE GIT_WORK_TREE EDEN_GUI_EVIDENCE_DIR EDEN_GUI_GATE_DIR \
    EDEN_GUI_SHARED_SYSROOT EDEN_BUILD_DIR EDEN_ARCH
FAILS=0
git() {
    command git -c user.name=test -c user.email=test@example.invalid \
        -c core.hooksPath=/dev/null -c commit.gpgsign=false "$@"
}
pass() { echo "CHECK $1: PASS"; }
fail() { echo "CHECK $1: FAIL${2:+: $2}"; FAILS=$((FAILS + 1)); }
expect_got() { # NAME WANT GOT [MSG]
    if [ "$2" = "$3" ]; then pass "$1"; else fail "$1" "${4:-wanted $2, got $3}"; fi
}
expect_ok() { # NAME COMMAND...
    n=$1; shift
    if "$@" > "$X/out" 2>&1; then pass "$n"; else fail "$n" "$(tail -n 6 "$X/out" | tr '\n' '|')"; fi
}
expect_block() { # NAME COMMAND...
    n=$1; shift
    if "$@" > "$X/out" 2>&1; then fail "$n" "expected rejection, command passed"; else pass "$n"; fi
}
setup_repo() { # CASE
    C=$X/$1
    mkdir -p "$C/build" "$C/tracks" "$C/wt"
    git init -q -b main "$C/EdenOS" || exit 1
    git init -q --bare "$C/origin.git" || exit 1
    cd "$C/EdenOS" || exit 1
    git remote add origin "$C/origin.git"
    mkdir -p tools
    cp -R "$SRC/tools/fleet" tools/
    echo base > README.md
    git add . && git commit -qm base || exit 1
    git push -q origin main && git fetch -q origin || exit 1
}
hook_result() { # dummy hook args... (stdin already piped by caller)
    shift
    if "$@" > "$X/out" 2>&1; then echo pass; else echo block; fi
}

# 1. Finding: pre-push main-docs-only wrong base and origin/main merge allowed.
setup_repo 1
git checkout -q -b remote-main
mkdir -p Kernel/extra Docs
echo code > Kernel/extra/main.c
echo doc > Docs/a.md
git add . && git commit -qm remote-main
git push -q origin remote-main:main
git checkout -q main && git fetch -q origin && git reset -q --hard origin/main
R=$(git rev-parse HEAD)
git checkout -q -b track/other
echo unreviewed > Kernel/extra/extra.c
git add . && git commit -qm unreviewed
git push -q origin track/other
git fetch -q origin
git checkout -q main && git merge -q --ff-only track/other
NEW=$(git rev-parse HEAD)
mkdir -p "$C/build" && : > "$C/build/main-docs-only"
got=$(printf '%s %s refs/heads/main %s\n' "$R" "$NEW" "$R" | hook_result hookx sh tools/fleet/hooks/pre-push)
expect_got finding-1-pre-push-origin-track-base block "$got"
git checkout -q -b remote-main2 "$R"
echo second > Kernel/extra/remote2.c
git add . && git commit -qm remote-main2
git push -q origin remote-main2:main
git checkout -q main && git fetch -q origin
git reset -q --hard "$R"
echo local > Docs/local.md && git add Docs/local.md && git commit -qm localdoc
git merge -q --no-edit origin/main
NEW=$(git rev-parse HEAD)
R2=$(git rev-parse origin/main)
got=$(printf '%s %s refs/heads/main %s\n' "$R2" "$NEW" "$R2" | hook_result hookx sh tools/fleet/hooks/pre-push)
expect_got finding-1-pre-push-origin-main-merge pass "$got"

# 2. Finding: track pause marker, main-only marker, --build-only on tracks, covers command.
setup_repo 2
mkdir -p Frameworks/AppKit Docs
echo window-one > Frameworks/AppKit/NSWindow.m
echo doc > Docs/a.md
git add . && git commit -qm ui && git push -q origin main && git fetch -q origin
expect_ok finding-2-track-new-no-paused sh tools/fleet/track.sh new demo
if [ ! -e "$C/tracks/demo/build/gui-gate/paused" ]; then pass finding-2-track-paused-absent; else fail finding-2-track-paused-absent "track.sh new still created paused"; fi
# An old marker inside an existing track must not stand in for the main marker.
mkdir -p "$C/tracks/demo/build/gui-gate"
: > "$C/tracks/demo/build/gui-gate/paused"
cd "$C/tracks/demo/EdenOS" || exit 1
echo window-track > Frameworks/AppKit/NSWindow.m
sh tools/fleet/gui-evidence.sh snapshot > "$X/snap2"
sh tools/fleet/gui-evidence.sh record build "$X/snap2"
git add Frameworks/AppKit/NSWindow.m
got=$(hook_result hookx sh tools/fleet/hooks/pre-commit)
expect_got finding-2-track-commit-build-only pass "$got"
git commit -qm track-ui
cd "$C/EdenOS" || exit 1
if sh tools/fleet/gui-evidence.sh covers track/demo > "$X/out" 2>&1; then
    fail finding-2-covers-needs-full "covers accepted build-only pass"
else
    pass finding-2-covers-needs-full
fi
# Full pass recorded by a batch tree containing the PR's UI blob still covers the PR.
git worktree add -q -b batch "$C/wt/batch/EdenOS" origin/main
cd "$C/wt/batch/EdenOS" || exit 1
echo window-track > Frameworks/AppKit/NSWindow.m
mkdir -p CoreServices/Dock && echo dock-batch > CoreServices/Dock/main.m
sh tools/fleet/gui-evidence.sh snapshot > "$X/batch-snap"
cd "$C/EdenOS" || exit 1
sh tools/fleet/gui-evidence.sh record gui "$X/batch-snap"
expect_ok finding-2-covers-batch-full sh tools/fleet/gui-evidence.sh covers track/demo
# Only the main checkout marker may pause a non-track worktree.
git worktree add -q -b feature "$C/wt/feature/EdenOS" origin/main
mkdir -p "$C/wt/feature/build/gui-gate"
: > "$C/wt/feature/build/gui-gate/paused"
cd "$C/wt/feature/EdenOS" || exit 1
echo window-feature > Frameworks/AppKit/NSWindow.m
sh tools/fleet/gui-evidence.sh snapshot > "$X/feature-snap"
sh tools/fleet/gui-evidence.sh record build "$X/feature-snap"
git add Frameworks/AppKit/NSWindow.m
got=$(hook_result hookx sh tools/fleet/hooks/pre-commit)
expect_got finding-2-nonmain-marker-ignored block "$got"
mkdir -p "$C/build/gui-gate" && : > "$C/build/gui-gate/paused"
got=$(hook_result hookx sh tools/fleet/hooks/pre-commit)
expect_got finding-2-main-marker-pauses pass "$got"
rm -f "$C/build/gui-gate/paused"

# 3. Finding: shared desktop programs promoted from the track that built them after pull.
setup_repo 3
mkdir -p CoreServices/Dock CoreServices/SkyLightServer include/eden
echo dock1 > CoreServices/Dock/main.m
echo sl1 > CoreServices/SkyLightServer/main.c
echo hm1 > include/eden/HarmonyMetrics.h
git add . && git commit -qm ui1
M1=$(git rev-parse HEAD)
git worktree add -q -b track/demo "$C/tracks/demo/EdenOS" "$M1"
cd "$C/tracks/demo/EdenOS" || exit 1
sh tools/fleet/gui-evidence.sh snapshot > "$X/snap3"
PROD="$C/tracks/demo/build/gui-gate/products/prod1"
mkdir -p "$PROD/root/System/Library/CoreServices" "$PROD/root/usr/local/bin" \
    "$PROD/root/System/Library/LaunchDaemons" "$PROD/root/System/Library/LaunchAgents" \
    "$PROD/root/usr/libexec" "$PROD/root/System/Applications/System Settings.app/Contents/MacOS" \
    "$PROD/root/System/Library/Frameworks/AppKit.framework/Versions/C" \
    "$PROD/root/System/Library/Frameworks/CoreText.framework/Versions/A" \
    "$PROD/root/System/Library/CoreServices/Dock.app/Contents/MacOS"
cp "$X/snap3" "$PROD/snapshot"
echo tested-sky > "$PROD/root/System/Library/CoreServices/SkyLightServer"
echo tested-sky2 > "$PROD/root/usr/local/bin/SkyLightServer"
echo plist > "$PROD/root/System/Library/LaunchDaemons/com.apple.WindowServer.plist"
echo tested-dock > "$PROD/root/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
echo plist > "$PROD/root/System/Library/LaunchAgents/com.apple.Dock.agent.plist"
cd "$C/EdenOS" || exit 1
SH="$C/build/sysroot-arm64"
for pair in \
  "System/Library/CoreServices/SkyLightServer old-sky" \
  "System/Library/CoreServices/Dock.app/Contents/MacOS/Dock old-dock" \
  "System/Library/CoreServices/SystemUIServer old-sui" \
  "System/Applications/System Settings.app/Contents/MacOS/System Settings old-settings" \
  "System/Library/Frameworks/AppKit.framework/Versions/C/AppKit old-appkit" \
  "System/Library/Frameworks/CoreText.framework/Versions/A/CoreText old-coretext" \
  "usr/libexec/hidd old-hidd"; do
    path=${pair% *}; val=${pair##* }
    mkdir -p "$SH/$(dirname "$path")"
    echo "$val" > "$SH/$path"
    touch -t 202001010000 "$SH/$path"
done
echo dock2 > CoreServices/Dock/main.m
git add CoreServices/Dock/main.m && git commit -qm ui2
expect_ok finding-3-install-post-merge-hook sh tools/fleet/install-hooks.sh
if [ -x "$C/EdenOS/.git/hooks/post-merge" ]; then pass finding-3-post-merge-installed; else fail finding-3-post-merge-installed "post-merge not installed"; fi
if [ -x "$C/EdenOS/.git/hooks/post-merge" ]; then
    if "$C/EdenOS/.git/hooks/post-merge" > "$X/out" 2>&1; then got=pass; else got=block; fi
else got=block; fi
expect_got finding-3-post-merge-runs pass "$got"
if [ "$(cat "$SH/System/Library/CoreServices/SkyLightServer" 2>/dev/null)" = "tested-sky" ]; then
    pass finding-3-tested-program-copied
else
    fail finding-3-tested-program-copied "shared SkyLightServer was not copied from the track product"
fi
if [ "$(cat "$SH/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock" 2>/dev/null)" = "old-dock" ] && grep -q 'Dock' "$X/out"; then
    pass finding-3-outdated-name-printed
else
    fail finding-3-outdated-name-printed "$(tail -n 4 "$X/out" | tr '\n' '|')"
fi

# 4. Finding: pre-commit allows a main merge which only brings origin/main.
setup_repo 4
mkdir -p Kernel/extra Docs
echo base > Kernel/extra/main.c
echo doc > Docs/a.md
git add . && git commit -qm base
git push -q origin main && git fetch -q origin
git checkout -q -b remote-advance
echo remote > Kernel/extra/remote.c
git add . && git commit -qm remote
git push -q origin remote-advance:main
git checkout -q main && git fetch -q origin
echo local > Docs/local.md && git add Docs/local.md && git commit -qm localdoc
git merge -q --no-edit --no-commit --no-ff origin/main >/dev/null 2>&1
mkdir -p "$C/build" && : > "$C/build/main-docs-only"
got=$(hook_result hookx sh tools/fleet/hooks/pre-commit)
expect_got finding-4-pre-commit-origin-main-merge pass "$got"

# 5. Finding: track.sh new uses a track branch that exists only on origin.
setup_repo 5
git checkout -q -b track/remoteonly
echo from-origin > remote-only.txt
git add . && git commit -qm remote-track
git push -q origin track/remoteonly
git checkout -q main
git branch -D track/remoteonly >/dev/null
git update-ref -d refs/remotes/origin/track/remoteonly 2>/dev/null || true
expect_ok finding-5-track-new-origin-only sh tools/fleet/track.sh new remoteonly
if [ -f "$C/tracks/remoteonly/EdenOS/remote-only.txt" ] && \
   [ "$(cat "$C/tracks/remoteonly/EdenOS/remote-only.txt")" = "from-origin" ] && \
   [ "$(git -C "$C/tracks/remoteonly/EdenOS" symbolic-ref --short -q HEAD)" = "track/remoteonly" ]; then
    pass finding-5-origin-only-branch-used
else
    fail finding-5-origin-only-branch-used "new track did not use origin/track/remoteonly"
fi

# 6. Finding: track.sh times must not make a restored file older than its build output.
setup_repo 6
mkdir -p CoreServices/Dock
echo main > CoreServices/Dock/timed.m
echo other > CoreServices/Dock/untouched.m
touch -t 202001010000 CoreServices/Dock/timed.m CoreServices/Dock/untouched.m
git add . && git commit -qm timed && git push -q origin main && git fetch -q origin
ORIG=$(python3 -c 'import os,sys; print(os.stat(sys.argv[1]).st_mtime_ns)' "$C/EdenOS/CoreServices/Dock/untouched.m")
expect_ok finding-6-track-new sh tools/fleet/track.sh new timing
T6="$C/tracks/timing/EdenOS"
MARKER="$C/tracks/timing/build/.track-times"
if [ -f "$MARKER" ]; then pass finding-6-marker-created; else fail finding-6-marker-created "no checkout marker"; fi
if [ -f "$MARKER" ]; then
python3 - "$T6/CoreServices/Dock/timed.m" "$C/tracks/timing/build/fake.o" "$MARKER" <<'PY'
import os, sys
f, obj, marker = sys.argv[1:]
base = os.stat(marker).st_mtime_ns + 5_000_000_000
with open(f, "w") as h: h.write("edited\n")
os.utime(f, ns=(base + 1_000_000_000, base + 1_000_000_000))
with open(obj, "w") as h: h.write("object\n")
os.utime(obj, ns=(base + 2_000_000_000, base + 2_000_000_000))
with open(f, "w") as h: h.write("main\n")
os.utime(f, ns=(base + 3_000_000_000, base + 3_000_000_000))
PY
fi
expect_ok finding-6-track-times sh tools/fleet/track.sh times timing
if python3 - "$T6/CoreServices/Dock/timed.m" "$C/tracks/timing/build/fake.o" "$T6/CoreServices/Dock/untouched.m" "$ORIG" <<'PY'
import os, sys
f, obj, other = sys.argv[1:4]
orig = int(sys.argv[4])
if not os.path.exists(obj):
    raise SystemExit(1)
raise SystemExit(0 if os.stat(f).st_mtime_ns >= os.stat(obj).st_mtime_ns and
                 os.stat(other).st_mtime_ns == orig else 1)
PY
then pass finding-6-restored-file-not-aged; else fail finding-6-restored-file-not-aged "restored file was made older than build output"; fi

# 7. Finding: track.sh new cleans up after a failure, only what that run created.
setup_repo 7
mkdir -p "$C/coord"
echo keep > "$C/coord/keep"
echo code > code.txt
git add . && git commit -qm code && git push -q origin main && git fetch -q origin
git worktree add -q -b track/existing "$C/wt/existing/EdenOS" main
if sh tools/fleet/track.sh new existing > "$X/out" 2>&1; then
    fail finding-7-failure-returned "track.sh new succeeded unexpectedly"
else
    pass finding-7-failure-returned
fi
if [ ! -e "$C/tracks/existing" ]; then pass finding-7-failed-dir-removed; else fail finding-7-failed-dir-removed "left tracks/existing"; fi
if [ -d "$C/wt/existing/EdenOS" ] && git show-ref -q --verify refs/heads/track/existing && \
   [ "$(cat "$C/coord/keep" 2>/dev/null)" = "keep" ]; then
    pass finding-7-preserved-existing
else
    fail finding-7-preserved-existing "removed pre-existing worktree, branch or coord"
fi
# Failure after worktree add removes the new worktree and branch, not pre-existing coord.
mkdir -p "$C/build/Developer/deny"
echo secret > "$C/build/Developer/deny/file"
chmod 000 "$C/build/Developer/deny/file"
if sh tools/fleet/track.sh new copyfail > "$X/out" 2>&1; then
    fail finding-7-late-failure-returned "copy failure did not stop track.sh new"
else
    pass finding-7-late-failure-returned
fi
chmod 600 "$C/build/Developer/deny/file"
if [ ! -e "$C/tracks/copyfail" ] && [ ! -e "$C/tracks/copyfail/EdenOS" ] && \
   ! git show-ref -q --verify refs/heads/track/copyfail && \
   [ "$(cat "$C/coord/keep" 2>/dev/null)" = "keep" ]; then
    pass finding-7-created-worktree-branch-removed
else
    fail finding-7-created-worktree-branch-removed "left worktree, branch or removed coord after late failure"
fi

# 8. Finding: rename detection in main-only-docs checks (code moved into Docs/).
setup_repo 8
mkdir -p Kernel/extra Docs
echo code > Kernel/extra/main.c
echo doc > Docs/a.md
git add . && git commit -qm code && git push -q origin main && git fetch -q origin
M8=$(git rev-parse HEAD)
mkdir -p "$C/build" && : > "$C/build/main-docs-only"
git mv Kernel/extra/main.c Docs/main.c
got=$(hook_result hookx sh tools/fleet/hooks/pre-commit)
expect_got finding-8-pre-commit-rename block "$got"
git commit -qm rename
NEW8=$(git rev-parse HEAD)
got=$(printf '%s %s refs/heads/main %s\n' "$M8" "$NEW8" "$M8" | hook_result hookx sh tools/fleet/hooks/pre-push)
expect_got finding-8-pre-push-rename block "$got"


# 9. Finding: one QEMU/firmware selector; environment wins over PATH.
Q="$X/qemu-pick"
mkdir -p "$Q/env/bin" "$Q/env/share/qemu" "$Q/path/bin" "$Q/path/share/qemu"
for arch in aarch64 x86_64; do
    fw=edk2-aarch64-code.fd; [ "$arch" = x86_64 ] && fw=edk2-x86_64-code.fd
    : > "$Q/env/share/qemu/$fw"
    : > "$Q/path/share/qemu/$fw"
    if [ "$arch" = x86_64 ]; then
        : > "$Q/env/share/qemu/edk2-i386-vars.fd"
        : > "$Q/path/share/qemu/edk2-i386-vars.fd"
    fi
    cat > "$Q/env/bin/qemu-system-$arch" <<'EOF'
#!/bin/sh
if [ "${1:-}" = "--version" ]; then echo "QEMU emulator version 11.2.0 (fake-env)"; fi
exit 0
EOF
    cat > "$Q/path/bin/qemu-system-$arch" <<'EOF'
#!/bin/sh
if [ "${1:-}" = "--version" ]; then echo "QEMU emulator version 9.9.9 (fake-path)"; fi
exit 0
EOF
    chmod +x "$Q/env/bin/qemu-system-$arch" "$Q/path/bin/qemu-system-$arch"
done
sel_out=$(PATH="$Q/path/bin:/usr/bin:/bin" \
    EDEN_QEMU_ARM64="$Q/env/bin/qemu-system-aarch64" \
    EDEN_QEMU_AMD64="$Q/env/bin/qemu-system-x86_64" \
    sh -c '. "$1"; eden_qemu_select arm64 --firmware; eden_qemu_select arm64 --firmware; printf "ARM=%s|%s|%s\n" "$EDEN_QEMU_BIN" "$EDEN_QEMU_FW" "$EDEN_QEMU_VERSION"; eden_qemu_select amd64 --firmware; eden_qemu_select amd64 --firmware; printf "AMD=%s|%s|%s|%s\n" "$EDEN_QEMU_BIN" "$EDEN_QEMU_FW" "$EDEN_QEMU_FW_VARS" "$EDEN_QEMU_VERSION"' \
    sh "$SRC/tools/lib/qemu.sh" 2>"$X/qemu.err") || sel_out=FAIL
expect_got qemu-select-env-arm64 \
    "ARM=$Q/env/bin/qemu-system-aarch64|$Q/env/share/qemu/edk2-aarch64-code.fd|11.2.0" \
    "$(printf '%s\n' "$sel_out" | sed -n '1p')"
expect_got qemu-select-env-amd64 \
    "AMD=$Q/env/bin/qemu-system-x86_64|$Q/env/share/qemu/edk2-x86_64-code.fd|$Q/env/share/qemu/edk2-i386-vars.fd|11.2.0" \
    "$(printf '%s\n' "$sel_out" | sed -n '2p')"
expect_got qemu-select-print-once 2 "$(grep -c '^eden-qemu:' "$X/qemu.err" || true)"
path_out=$(PATH="$Q/path/bin:/usr/bin:/bin" \
    sh -c '. "$1"; eden_qemu_select arm64 --firmware; printf "%s|%s|%s\n" "$EDEN_QEMU_BIN" "$EDEN_QEMU_FW" "$EDEN_QEMU_VERSION"' \
    sh "$SRC/tools/lib/qemu.sh" 2>"$X/qemu-path.err") || path_out=FAIL
expect_got qemu-select-path-arm64 \
    "$Q/path/bin/qemu-system-aarch64|$Q/path/share/qemu/edk2-aarch64-code.fd|9.9.9" "$path_out"

# Linux firmware names that bootcheck used to accept are still discovered.
for name in OVMF_CODE.fd OVMF_CODE_4M.fd OVMF.fd; do
    d="$Q/linux-$name"
    mkdir -p "$d/bin" "$d/share/qemu"
    cat > "$d/bin/qemu-system-x86_64" <<'EOF'
#!/bin/sh
if [ "${1:-}" = "--version" ]; then echo "QEMU emulator version 9.9.9 (linux-fw)"; fi
exit 0
EOF
    chmod +x "$d/bin/qemu-system-x86_64"
    : > "$d/share/qemu/$name"
    got=$(PATH="$d/bin:/usr/bin:/bin" HOMEBREW_PREFIX=/nonexistent \
        sh -c '. "$1"; eden_qemu_select amd64 --firmware; printf "%s" "$EDEN_QEMU_FW"' \
        sh "$SRC/tools/lib/qemu.sh" 2>/dev/null) || got=FAIL
    expect_got "qemu-select-linux-$name" "$d/share/qemu/$name" "$got"
done
d="$Q/linux-QEMU_EFI.fd"
mkdir -p "$d/bin" "$d/share/qemu"
cat > "$d/bin/qemu-system-aarch64" <<'EOF'
#!/bin/sh
if [ "${1:-}" = "--version" ]; then echo "QEMU emulator version 9.9.9 (linux-fw)"; fi
exit 0
EOF
chmod +x "$d/bin/qemu-system-aarch64"
: > "$d/share/qemu/QEMU_EFI.fd"
got=$(PATH="$d/bin:/usr/bin:/bin" HOMEBREW_PREFIX=/nonexistent \
    sh -c '. "$1"; eden_qemu_select arm64 --firmware; printf "%s" "$EDEN_QEMU_FW"' \
    sh "$SRC/tools/lib/qemu.sh" 2>/dev/null) || got=FAIL
expect_got qemu-select-linux-QEMU_EFI.fd "$d/share/qemu/QEMU_EFI.fd" "$got"

# A caller that uses no firmware does not fail on missing firmware; --firmware does.
NOFW="$Q/no-fw"
mkdir -p "$NOFW/bin"
cat > "$NOFW/bin/qemu-system-x86_64" <<'EOF'
#!/bin/sh
if [ "${1:-}" = "--version" ]; then echo "QEMU emulator version 9.9.9 (fake-nofw)"; fi
exit 0
EOF
chmod +x "$NOFW/bin/qemu-system-x86_64"
nofw_out=$(PATH="$NOFW/bin:/usr/bin:/bin" HOMEBREW_PREFIX=/nonexistent \
    EDEN_FW_AMD64="$Q/no-such-firmware.fd" \
    sh -c '. "$1"; eden_qemu_select amd64; printf "%s|%s|%s" "$EDEN_QEMU_BIN" "$EDEN_QEMU_FW" "$EDEN_QEMU_VERSION"' \
    sh "$SRC/tools/lib/qemu.sh" 2>/dev/null) || nofw_out=FAIL
expect_got qemu-select-no-firmware-optional \
    "$NOFW/bin/qemu-system-x86_64||9.9.9" "$nofw_out"
if PATH="$NOFW/bin:/usr/bin:/bin" HOMEBREW_PREFIX=/nonexistent \
    EDEN_FW_AMD64="$Q/no-such-firmware.fd" \
    sh -c '. "$1"; eden_qemu_select amd64 --firmware' \
    sh "$SRC/tools/lib/qemu.sh" >"$X/qemu-required.out" 2>"$X/qemu-required.err"; then
    fail qemu-select-required-firmware "selector succeeded without firmware"
elif grep -q 'firmware not' "$X/qemu-required.err"; then
    pass qemu-select-required-firmware
else
    fail qemu-select-required-firmware "missing firmware error text"
fi
: > "$X/quiet.iso"
if PATH="$NOFW/bin:/usr/bin:/bin" HOMEBREW_PREFIX=/nonexistent \
    EDEN_QEMU_AMD64="$NOFW/bin/qemu-system-x86_64" \
    EDEN_FW_AMD64="$Q/no-such-firmware.fd" BOOTCHECK_ACCEL=tcg \
    sh "$SRC/tools/bootcheck.sh" "$X/quiet.iso" --expect NEVER-PRINTED \
    --timeout 1 --outdir "$X/nofw-boot" -q >"$X/nofw-boot.out" 2>&1; then
    fail qemu-select-bootcheck-no-uefi "unexpected success"
elif grep -q 'firmware not' "$X/nofw-boot.out"; then
    fail qemu-select-bootcheck-no-uefi "bootcheck without --uefi demanded firmware"
else
    pass qemu-select-bootcheck-no-uefi
fi
if PATH="$NOFW/bin:/usr/bin:/bin" HOMEBREW_PREFIX=/nonexistent \
    EDEN_QEMU_AMD64="$NOFW/bin/qemu-system-x86_64" \
    EDEN_FW_AMD64="$Q/no-such-firmware.fd" BOOTCHECK_ACCEL=tcg \
    sh "$SRC/tools/bootcheck.sh" "$X/quiet.iso" --uefi --timeout 1 \
    --outdir "$X/uefi-boot" -q >"$X/uefi-boot.out" 2>&1; then
    fail qemu-select-bootcheck-uefi "bootcheck --uefi succeeded without firmware"
elif grep -q 'firmware not' "$X/uefi-boot.out"; then
    pass qemu-select-bootcheck-uefi
else
    fail qemu-select-bootcheck-uefi "bootcheck --uefi did not report missing firmware"
fi

# A QEMU whose --version hangs must not hang the selector.
HANG="$Q/hang"
mkdir -p "$HANG/bin"
printf '#!/bin/sh\nexec sleep 600\n' > "$HANG/bin/qemu-system-aarch64"
chmod +x "$HANG/bin/qemu-system-aarch64"
t0=$(date +%s)
hang_out=$(PATH="$HANG/bin:/usr/bin:/bin" HOMEBREW_PREFIX=/nonexistent \
    EDEN_FW_ARM64="$Q/no-such-firmware.fd" \
    sh -c '. "$1"; eden_qemu_select arm64; printf "%s" "$EDEN_QEMU_VERSION"' \
    sh "$SRC/tools/lib/qemu.sh" 2>/dev/null) || hang_out=FAIL
took=$(( $(date +%s) - t0 ))
expect_got qemu-select-hung-version unknown "$hang_out"
if [ "$took" -le 10 ]; then
    pass qemu-select-hung-version-timeout
else
    fail qemu-select-hung-version-timeout "took ${took}s"
fi

# 10. Finding: check-format.sh --staged skips files identical to MERGE_HEAD
# when MERGE_HEAD is on origin/main, but still checks the branch's own files.
setup_repo 10
mkdir -p CoreServices/App
printf 'int main(void) { return 0; }\n' > CoreServices/App/main.m
git add . && git commit -qm base && git push -q origin main && git fetch -q origin
BASE=$(git rev-parse HEAD)
printf 'int main(void){return 0;}\n' > CoreServices/App/main.m
git add . && git commit -qm drift && git push -q origin main && git fetch -q origin
git checkout -q -b feature "$BASE"
git merge -q --no-commit --no-ff origin/main
# A new Eden file of the branch's own, staged alongside the merged main.m.
printf 'int other(void) { return 1; }\n' > CoreServices/App/other.m
git add CoreServices/App/other.m
# A clang-format that rejects everything it is actually asked to check, so the
# only way this passes is main.m being skipped as identical to MERGE_HEAD.
mkdir -p "$C/bin"
printf '#!/bin/sh\nexit 2\n' > "$C/bin/clang-format"
chmod +x "$C/bin/clang-format"
if PATH="$C/bin:/usr/bin:/bin" sh tools/fleet/check-format.sh --staged > "$X/out10" 2>&1; then
    fail finding-10-mergehead-skip "check-format unexpectedly passed (other.m should be checked)"
elif grep -q 'other\.m' "$X/out10" && ! grep -q 'main\.m' "$X/out10"; then
    pass finding-10-mergehead-skip
else
    fail finding-10-mergehead-skip "$(tail -n 6 "$X/out10" | tr '\n' '|')"
fi

echo "FAILS=$FAILS"
[ "$FAILS" -eq 0 ]

#!/bin/sh
# Z8 gate for backlog item 2: private per-component helpers must use the same
# warnings as `world`, so a change that fails world cannot pass a helper.
# Host-side only (a small bmake dry run + one throwaway source compile).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
. "$ROOT/tools/tests/Z8-worldflags.sh"
BUILD=$ROOT/../build
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
pass=0; fail=0
ok()  { printf '  PASS %s\n' "$1"; pass=$((pass+1)); }
bad() { printf '  FAIL %s: %s\n' "$1" "$2"; fail=$((fail+1)); }

T=$(mktemp -d "${TMPDIR:-/tmp}/z8-strict.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT HUP INT TERM

# 1. No helper may carry a bare -Wno-error (the three-sprint regression).
bare=no
for f in w3-build.sh w4-build-skylight.sh w5-build-libsystem.sh \
         w5-build-foundation.sh w1-build-ws.sh w1-build-appkit.sh; do
    if grep -Eq -- '-Wno-error([[:space:]]|$)' "$ROOT/tools/tests/$f"; then
        bad "no bare -Wno-error" "$f has one"; bare=yes
    fi
done
[ "$bare" = no ] && ok "no helper carries a bare -Wno-error"

# 2. World vs helper warning flags for a BSD leaf (w3-build.sh's domain).
world_line=$(env -u SUBDIR bmake -n -m "$ROOT/BSD/share/mk" -C BSD/bin/cat all 2>/dev/null \
             | grep -m1 'clang.*cat.c')
helper_line=$(sh tools/tests/w3-build.sh BSD/bin/cat 2>&1 | grep -m1 'clang.*cat.c')
[ -n "$world_line" ] || { bad "world flags" "no compile line from bmake -n"; world_line=''; }
[ -n "$helper_line" ] || { bad "helper flags" "no compile line from w3-build.sh"; helper_line=''; }
ww=$(printf '%s\n' "$world_line" | tr ' ' '\n' | grep '^-W' | sort -u)
hw=$(printf '%s\n' "$helper_line" | tr ' ' '\n' | grep '^-W' | sort -u)
printf '%s\n' "$ww" | grep -qx -- '-Werror' && ok "world uses -Werror (WARNS=6)" \
    || bad "world uses -Werror" "missing"
printf '%s\n' "$hw" | grep -qx -- '-Werror' && ok "w3 helper uses -Werror" \
    || bad "w3 helper uses -Werror" "missing"
if printf '%s\n' "$ww" | grep -qx -- '-Werror' && printf '%s\n' "$hw" | grep -qx -- '-Werror'; then
    missing=""
    for fl in $(printf '%s\n' "$ww"); do
        printf '%s\n' "$hw" | grep -qx -- "$fl" || missing="$missing $fl"
    done
    [ -z "$missing" ] && ok "helper warning set covers every world warning flag" \
        || bad "flag parity" "helper missing:$missing"
fi

# 3. Framework helpers must derive strictness from their component Makefile
#    (those Makefiles set MK_WERROR=no, so world does NOT use -Werror there).
for pair in "w4-build-skylight.sh:Frameworks/CoreGraphics" \
            "w1-build-appkit.sh:Frameworks/AppKit" \
            "w1-build-ws.sh:CoreServices/WindowServer"; do
    hf=${pair%%:*}; dir=${pair#*:}
    grep -q 'z8_world_warn_flags' "$ROOT/tools/tests/$hf" \
        && ok "$hf derives flags from its Makefile" \
        || bad "$hf derives flags" "no z8_world_warn_flags call"
    derived=$(z8_world_warn_flags "$ROOT/$dir")
    [ -z "$derived" ] && ok "$dir: world MK_WERROR=no -> no -Werror" \
        || bad "$dir strictness" "derived '$derived', world builds it without -Werror"
done

# 4. Deliberately bad change fails in both the world and the helper flag set.
cat > "$T/bad.c" <<'EOF'
int z8_bad_unused(void);
int z8_bad_unused(void) { int never_used = 1; return 0; }
EOF
cat > "$T/good.c" <<'EOF'
int z8_bad_unused(void);
int z8_bad_unused(void) { return 0; }
EOF
wwf=$(printf '%s\n' "$ww" | tr '\n' ' ')
hwf=$(printf '%s\n' "$hw" | tr '\n' ' ')
try() { # $1=label $2=flagset $3=source $4=want(0=fail,1=pass)
    out=$("$TC" -fsyntax-only --sysroot="$SDK" -mmacos-version-min=10.15 \
              $2 "$3" 2>&1); rc=$?
    if [ "$4" = fail ]; then
        if [ $rc -ne 0 ] && printf '%s\n' "$out" | grep -q 'error:' \
           && printf '%s\n' "$out" | grep -q 'unused variable'; then
            ok "$1 rejects the bad change (rc=$rc)"
        else
            bad "$1 rejects the bad change" "rc=$rc out=$(printf '%s\n' "$out" | head -1)"
        fi
    else
        [ $rc -eq 0 ] && ok "$1 accepts the clean source" \
            || bad "$1 accepts clean source" "rc=$rc out=$(printf '%s\n' "$out" | head -1)"
    fi
}
try 'world flags'   "$wwf" "$T/bad.c"  fail
try 'helper flags'  "$hwf" "$T/bad.c"  fail
try 'world flags'   "$wwf" "$T/good.c" pass
try 'helper flags'  "$hwf" "$T/good.c" pass
# The old -Wno-error suffix used to make the helper accept the bad change.
out=$("$TC" -fsyntax-only --sysroot="$SDK" -mmacos-version-min=10.15 \
         $hwf -Wno-error "$T/bad.c" 2>&1); rc=$?
[ $rc -eq 0 ] && ok "old -Wno-error suffix accepted the bad change (regression reproduced)" \
    || bad "regression reproduction" "rc=$rc"

printf 'Z8-strictbuild gate: %d/%d PASS\n' "$pass" $((pass+fail))
[ "$fail" -eq 0 ]

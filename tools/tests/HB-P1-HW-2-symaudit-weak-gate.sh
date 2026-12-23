#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-HW-2-symaudit-weak-gate.sh -- Host macOS dyld ground-truth & Python/Denim
# parity gate for weak-only missing dylibs in tools/symaudit.py and tools/symaudit.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "P1-HW-2-symaudit-weak" "$@"

HOST_OS=$(uname -s)
[ "$HOST_OS" = "Darwin" ] || gate_die "This gate requires macOS host dyld/otool/nm/dyld_info"

command -v clang >/dev/null 2>&1 || gate_die "clang not found"
command -v otool >/dev/null 2>&1 || gate_die "otool not found"
command -v nm >/dev/null 2>&1 || gate_die "nm not found"
command -v dyld_info >/dev/null 2>&1 || gate_die "dyld_info not found"
command -v python3 >/dev/null 2>&1 || gate_die "python3 not found"

find_denim() {
    if [ -n "${DENIM:-}" ] && [ -x "$DENIM" ]; then
        printf '%s\n' "$DENIM"
        return 0
    fi
    _d=$(command -v denim 2>/dev/null || true)
    if [ -n "$_d" ] && [ -x "$_d" ]; then
        printf '%s\n' "$_d"
        return 0
    fi
    if [ -x "$HOME/.local/bin/denim" ]; then
        printf '%s\n' "$HOME/.local/bin/denim"
        return 0
    fi
    if [ -x "$GATE_BUILD/denim/bin/denim" ]; then
        printf '%s\n' "$GATE_BUILD/denim/bin/denim"
        return 0
    fi
    return 1
}

DENIM_BIN=$(find_denim) || gate_die "denim compiler not found (checked DENIM, PATH, \$HOME/.local/bin/denim, \$GATE_BUILD/denim/bin/denim)"

FIXTURE="$GATE_OUT/fixture"
SYMAUDIT_PY="$GATE_ROOT/tools/symaudit.py"
SYMAUDIT_DEN="$GATE_OUT/symaudit-denim"

cleanup() {
    rm -rf "$GATE_ROOT/tools/symaudit/out"
}
trap cleanup EXIT INT TERM

rm -rf "$FIXTURE" "$SYMAUDIT_DEN"
mkdir -p "$FIXTURE/usr/lib" "$FIXTURE/bin" "$GATE_OUT/logs"

gate_info "Building Denim symaudit ($DENIM_BIN)"
"$DENIM_BIN" build "$GATE_ROOT/tools/symaudit" -o "$SYMAUDIT_DEN" || gate_die "denim build tools/symaudit failed"
rm -rf "$GATE_ROOT/tools/symaudit/out"
[ -x "$SYMAUDIT_DEN" ] || gate_die "Denim symaudit binary missing after build"

# Helper: extract the lines between two section headers (exclusive).
extract_section() {
    _file="$1"
    _start="$2"
    _end="$3"
    if [ -n "$_end" ]; then
        awk -v s="$_start" -v e="$_end" '
            index($0, s) == 1 { f = 1; next }
            index($0, e) == 1 { f = 0 }
            f && NF { print }
        ' "$_file"
    else
        awk -v s="$_start" '
            index($0, s) == 1 { f = 1; next }
            f && NF { print }
        ' "$_file"
    fi
}

# Helper: run both Python and Denim symaudit, verify exact diff -u parity and exit code match.
# Sets LAST_RC, LAST_OUT (path to Python stdout, identical to Denim stdout).
run_both_symaudit() {
    _label="$1"
    _arch_env="$2"
    _sysroot="$3"
    shift 3
    _py_out="$GATE_OUT/logs/${_label}.py.out"
    _den_out="$GATE_OUT/logs/${_label}.den.out"
    _py_rc=0
    _den_rc=0
    if [ -n "$_arch_env" ]; then
        TARGET_ARCH="$_arch_env" python3 -I "$SYMAUDIT_PY" "$_sysroot" "$@" >"$_py_out" 2>&1 || _py_rc=$?
        TARGET_ARCH="$_arch_env" "$SYMAUDIT_DEN" "$_sysroot" "$@" >"$_den_out" 2>&1 || _den_rc=$?
    else
        python3 -I "$SYMAUDIT_PY" "$_sysroot" "$@" >"$_py_out" 2>&1 || _py_rc=$?
        "$SYMAUDIT_DEN" "$_sysroot" "$@" >"$_den_out" 2>&1 || _den_rc=$?
    fi
    if [ "$_py_rc" -ne "$_den_rc" ]; then
        echo "--- Python ($_py_rc) ---" >&2
        cat "$_py_out" >&2
        echo "--- Denim ($_den_rc) ---" >&2
        cat "$_den_out" >&2
        gate_die "${_label}: exit code mismatch (python=$_py_rc denim=$_den_rc)"
    fi
    if ! diff -u "$_py_out" "$_den_out" >"$GATE_OUT/logs/${_label}.diff"; then
        cat "$GATE_OUT/logs/${_label}.diff" >&2
        gate_die "${_label}: Python vs Denim output mismatch"
    fi
    LAST_RC="$_py_rc"
    LAST_OUT="$_py_out"
}

gate_info "Compiling synthetic Mach-O fixtures in $FIXTURE"

# Stub /usr/lib/libSystem.B.dylib inside fixture sysroot so symaudit resolves it cleanly.
cat > "$GATE_OUT/stub_sys.c" <<'EOF'
int _eden_fixture_sys_stub(void) { return 0; }
EOF
clang -shared -install_name /usr/lib/libSystem_stub.dylib "$GATE_OUT/stub_sys.c" -o "$FIXTURE/usr/lib/libSystem.B.dylib"
install_name_tool -id /usr/lib/libSystem.B.dylib "$FIXTURE/usr/lib/libSystem.B.dylib" >/dev/null 2>&1 || true

# Shared source for synthetic libraries.
cat > "$GATE_OUT/libweak.c" <<'EOF'
int weak_fn(void) { return 42; }
EOF
cat > "$GATE_OUT/libreq.c" <<'EOF'
int req_fn(void) { return 11; }
EOF
cat > "$GATE_OUT/libreq_reexp.c" <<'EOF'
int reexp_fn(void) { return 22; }
EOF
cat > "$GATE_OUT/libholder.c" <<'EOF'
int holder_fn(void) { return 33; }
EOF
cat > "$GATE_OUT/libopt_strong.c" <<'EOF'
int strong_fn(void) { return 7; }
EOF
cat > "$GATE_OUT/libmixed.c" <<'EOF'
int mixed_fn(void) { return 9; }
EOF

clang -shared -install_name /usr/lib/libweak.dylib "$GATE_OUT/libweak.c" -o "$FIXTURE/usr/lib/libweak.dylib"
clang -shared -install_name /usr/lib/libreq.dylib "$GATE_OUT/libreq.c" -o "$FIXTURE/usr/lib/libreq.dylib"
clang -shared -install_name /usr/lib/libreq_reexp.dylib "$GATE_OUT/libreq_reexp.c" -o "$FIXTURE/usr/lib/libreq_reexp.dylib"
clang -shared -install_name /usr/lib/libholder.dylib "$GATE_OUT/libholder.c" \
    -Wl,-reexport_library,"$FIXTURE/usr/lib/libreq_reexp.dylib" -o "$FIXTURE/usr/lib/libholder.dylib"
clang -shared -install_name /usr/lib/libopt_strong.dylib "$GATE_OUT/libopt_strong.c" -o "$FIXTURE/usr/lib/libopt_strong.dylib"
clang -shared -install_name /usr/lib/libmixed.dylib "$GATE_OUT/libmixed.c" -o "$FIXTURE/usr/lib/libmixed.dylib"

# Case A: weak-only missing dylib + weak-imported symbol guarded by if (weak_fn)
cat > "$GATE_OUT/case_a.c" <<'EOF'
extern int weak_fn(void) __attribute__((weak_import));
int main(void) {
    if (weak_fn) return weak_fn();
    return 0;
}
EOF
clang "$GATE_OUT/case_a.c" -Wl,-weak_library,"$FIXTURE/usr/lib/libweak.dylib" -o "$FIXTURE/bin/case_a"

# Case B1: required missing dylib via LC_LOAD_DYLIB
cat > "$GATE_OUT/case_b.c" <<'EOF'
extern int req_fn(void);
int main(void) { return req_fn(); }
EOF
clang "$GATE_OUT/case_b.c" "$FIXTURE/usr/lib/libreq.dylib" -o "$FIXTURE/bin/case_b"

# Case B2: required missing dylib via LC_REEXPORT_DYLIB (only libholder.dylib reexports it)
cat > "$GATE_OUT/case_b_reexp.c" <<'EOF'
extern int holder_fn(void);
int main(void) { return holder_fn(); }
EOF
clang "$GATE_OUT/case_b_reexp.c" "$FIXTURE/usr/lib/libholder.dylib" \
    -L"$FIXTURE/usr/lib" -o "$FIXTURE/bin/case_b_reexp"

# Case C: weak missing dylib + non-weak bound symbol
cat > "$GATE_OUT/case_c.c" <<'EOF'
extern int strong_fn(void);
int main(void) { return strong_fn(); }
EOF
clang "$GATE_OUT/case_c.c" "$FIXTURE/usr/lib/libopt_strong.dylib" -o "$FIXTURE/bin/case_c"
python3 - "$FIXTURE/bin/case_c" "/usr/lib/libopt_strong.dylib" <<'PY'
import struct, sys
path, target = sys.argv[1], sys.argv[2].encode()
with open(path, 'rb') as f:
    data = bytearray(f.read())
magic, _, _, _, ncmds, _, _, _ = struct.unpack_from('<IIIIIIII', data, 0)
assert magic == 0xfeedfacf, hex(magic)
off = 32
patched = False
for _ in range(ncmds):
    cmd, cmdsize = struct.unpack_from('<II', data, off)
    if cmd == 0x0c:  # LC_LOAD_DYLIB
        name_off = struct.unpack_from('<I', data, off + 8)[0]
        raw_name = data[off + name_off : off + cmdsize].split(b'\x00', 1)[0]
        if raw_name == target:
            struct.pack_into('<I', data, off, 0x80000018)  # LC_LOAD_WEAK_DYLIB
            patched = True
            break
    off += cmdsize
assert patched, "failed to patch LC_LOAD_DYLIB -> LC_LOAD_WEAK_DYLIB"
with open(path, 'wb') as f:
    f.write(data)
PY
codesign -f -s - "$FIXTURE/bin/case_c" >/dev/null 2>&1 || true

# Case D: mixed (one image loads dylib weakly, another loads it required)
cat > "$GATE_OUT/case_d_weak.c" <<'EOF'
extern int mixed_fn(void) __attribute__((weak_import));
int main(void) { return mixed_fn ? mixed_fn() : 0; }
EOF
cat > "$GATE_OUT/case_d_req.c" <<'EOF'
extern int mixed_fn(void);
int main(void) { return mixed_fn(); }
EOF
clang "$GATE_OUT/case_d_weak.c" -Wl,-weak_library,"$FIXTURE/usr/lib/libmixed.dylib" -o "$FIXTURE/bin/case_d_weak"
clang "$GATE_OUT/case_d_req.c" "$FIXTURE/usr/lib/libmixed.dylib" -o "$FIXTURE/bin/case_d_req"

# Remove the synthetic target libraries to simulate missing dylibs.
rm -f "$FIXTURE/usr/lib/libweak.dylib" \
      "$FIXTURE/usr/lib/libreq.dylib" \
      "$FIXTURE/usr/lib/libreq_reexp.dylib" \
      "$FIXTURE/usr/lib/libopt_strong.dylib" \
      "$FIXTURE/usr/lib/libmixed.dylib"

# --- Case A ---
gate_info "Case A: weak-only missing dylib + weak-imported symbol"
_dyld_rc=0
"$FIXTURE/bin/case_a" >/dev/null 2>&1 || _dyld_rc=$?
[ "$_dyld_rc" -eq 0 ] || gate_die "Case A: host macOS dyld failed (rc=$_dyld_rc, expected 0)"
echo "CHECK case_a_dyld_rc: 0 (PASS)"

run_both_symaudit "case_a" "" "$FIXTURE" /bin/case_a
[ "$LAST_RC" -eq 0 ] || gate_die "Case A: symaudit exited $LAST_RC (expected 0)"
_miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
[ -z "$_miss" ] || { cat "$LAST_OUT" >&2; gate_die "Case A: MISSING LIBS not empty: $_miss"; }
_miss_weak=$(extract_section "$LAST_OUT" "MISSING WEAK LIBS (optional):" "")
printf '%s\n' "$_miss_weak" | grep -q '/usr/lib/libweak.dylib <- case_a' || {
    cat "$LAST_OUT" >&2
    gate_die "Case A: /usr/lib/libweak.dylib not listed under MISSING WEAK LIBS (optional):"
}
grep -q '^LOAD-TIME UNRESOLVED (non-weak): 0$' "$LAST_OUT" || {
    cat "$LAST_OUT" >&2
    gate_die "Case A: expected LOAD-TIME UNRESOLVED (non-weak): 0"
}
echo "CHECK case_a_symaudit_parity: PASS (MISSING LIBS empty, weak listed, load-time=0, rc=0)"

# --- Case B1 (LC_LOAD_DYLIB) ---
gate_info "Case B1: required missing dylib via LC_LOAD_DYLIB"
_dyld_rc=0
("$FIXTURE/bin/case_b") >/dev/null 2>&1 || _dyld_rc=$?
[ "$_dyld_rc" -ne 0 ] || gate_die "Case B1: host macOS dyld unexpectedly succeeded (rc=0)"
echo "CHECK case_b1_dyld_rc: $_dyld_rc (non-zero PASS)"

run_both_symaudit "case_b1" "" "$FIXTURE" /bin/case_b
_miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
printf '%s\n' "$_miss" | grep -q '/usr/lib/libreq.dylib <- case_b' || {
    cat "$LAST_OUT" >&2
    gate_die "Case B1: /usr/lib/libreq.dylib missing from MISSING LIBS:"
}
if grep -q '^MISSING WEAK LIBS (optional):' "$LAST_OUT"; then
    _miss_weak=$(extract_section "$LAST_OUT" "MISSING WEAK LIBS (optional):" "")
    printf '%s\n' "$_miss_weak" | grep -q '/usr/lib/libreq.dylib' && gate_die "Case B1: required lib listed under MISSING WEAK LIBS"
fi
echo "CHECK case_b1_symaudit_parity: PASS (listed under MISSING LIBS)"

# --- Case B2 (LC_REEXPORT_DYLIB) ---
gate_info "Case B2: required missing dylib via LC_REEXPORT_DYLIB"
_dyld_rc=0
(DYLD_LIBRARY_PATH="$FIXTURE/usr/lib" "$FIXTURE/bin/case_b_reexp") >/dev/null 2>&1 || _dyld_rc=$?
[ "$_dyld_rc" -ne 0 ] || gate_die "Case B2: host macOS dyld unexpectedly succeeded (rc=0)"
echo "CHECK case_b2_dyld_rc: $_dyld_rc (non-zero PASS)"

run_both_symaudit "case_b2" "" "$FIXTURE" /bin/case_b_reexp
_miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
printf '%s\n' "$_miss" | grep -q '/usr/lib/libreq_reexp.dylib <- libholder.dylib' || {
    cat "$LAST_OUT" >&2
    gate_die "Case B2: /usr/lib/libreq_reexp.dylib missing from MISSING LIBS:"
}
echo "CHECK case_b2_symaudit_parity: PASS (reexported missing lib listed under MISSING LIBS)"

# --- Case C (weak missing dylib + non-weak bound symbol) ---
gate_info "Case C: weak missing dylib + non-weak bound symbol"
_dyld_rc=0
("$FIXTURE/bin/case_c") >/dev/null 2>&1 || _dyld_rc=$?
[ "$_dyld_rc" -ne 0 ] || gate_die "Case C: host macOS dyld unexpectedly succeeded (rc=0)"
echo "CHECK case_c_dyld_rc: $_dyld_rc (non-zero PASS)"

run_both_symaudit "case_c" "" "$FIXTURE" /bin/case_c
[ "$LAST_RC" -ne 0 ] || gate_die "Case C: symaudit exited 0 (expected non-zero)"
_miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
[ -z "$_miss" ] || { cat "$LAST_OUT" >&2; gate_die "Case C: MISSING LIBS should be empty for weak-only dylib: $_miss"; }
_load_sec=$(extract_section "$LAST_OUT" "LOAD-TIME UNRESOLVED (non-weak):" "LAZY UNRESOLVED")
printf '%s\n' "$_load_sec" | grep -q '_strong_fn' || {
    cat "$LAST_OUT" >&2
    gate_die "Case C: _strong_fn not reported under LOAD-TIME UNRESOLVED (non-weak):"
}
_miss_weak=$(extract_section "$LAST_OUT" "MISSING WEAK LIBS (optional):" "")
printf '%s\n' "$_miss_weak" | grep -q '/usr/lib/libopt_strong.dylib <- case_c' || {
    cat "$LAST_OUT" >&2
    gate_die "Case C: /usr/lib/libopt_strong.dylib not listed under MISSING WEAK LIBS (optional):"
}
echo "CHECK case_c_symaudit_parity: PASS (_strong_fn failed load-time, rc=$LAST_RC)"

# --- Case D (mixed weak + required) ---
gate_info "Case D: mixed weak + required references to same missing dylib"
run_both_symaudit "case_d" "" "$FIXTURE" /bin/case_d_weak /bin/case_d_req
_miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
printf '%s\n' "$_miss" | grep -q '/usr/lib/libmixed.dylib <- case_d_weak,case_d_req' || {
    cat "$LAST_OUT" >&2
    gate_die "Case D: /usr/lib/libmixed.dylib missing from MISSING LIBS:"
}
if grep -q '^MISSING WEAK LIBS (optional):' "$LAST_OUT"; then
    _miss_weak=$(extract_section "$LAST_OUT" "MISSING WEAK LIBS (optional):" "")
    printf '%s\n' "$_miss_weak" | grep -q '/usr/lib/libmixed.dylib' && gate_die "Case D: mixed lib incorrectly listed under MISSING WEAK LIBS"
fi
echo "CHECK case_d_symaudit_parity: PASS (mixed lib listed under MISSING LIBS only)"

# --- Real sysroot parity checks ---
if [ -d "$GATE_BUILD/sysroot-arm64" ] && [ -f "$GATE_BUILD/sysroot-arm64/sbin/launchd" ] && [ -f "$GATE_BUILD/sysroot-arm64/usr/bin/login" ]; then
    gate_info "Real sysroot-arm64 parity (/sbin/launchd + /usr/bin/login)"
    run_both_symaudit "sysroot_arm64_boot" "arm64" "$GATE_BUILD/sysroot-arm64" /sbin/launchd /usr/bin/login
    [ "$LAST_RC" -eq 0 ] || gate_die "sysroot-arm64: symaudit exited $LAST_RC"
    _miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
    [ -z "$_miss" ] || { cat "$LAST_OUT" >&2; gate_die "sysroot-arm64: unexpected MISSING LIBS: $_miss"; }
    echo "CHECK sysroot_arm64_parity: PASS (MISSING LIBS empty, rc=0)"
fi

if [ -d "$GATE_BUILD/sysroot-amd64" ] && [ -f "$GATE_BUILD/sysroot-amd64/sbin/launchd" ] && [ -f "$GATE_BUILD/sysroot-amd64/usr/bin/login" ]; then
    gate_info "Real sysroot-amd64 parity (/sbin/launchd + /usr/bin/login)"
    run_both_symaudit "sysroot_amd64_boot" "x86_64" "$GATE_BUILD/sysroot-amd64" /sbin/launchd /usr/bin/login
    [ "$LAST_RC" -eq 0 ] || gate_die "sysroot-amd64: symaudit exited $LAST_RC"
    _miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
    [ -z "$_miss" ] || { cat "$LAST_OUT" >&2; gate_die "sysroot-amd64: unexpected MISSING LIBS: $_miss"; }
    echo "CHECK sysroot_amd64_parity: PASS (MISSING LIBS empty, rc=0)"
fi

# Verify weak-only Swift dylibs on real sysroot-amd64 land under MISSING WEAK LIBS (optional):
if [ -f "$GATE_BUILD/sysroot-amd64/usr/local/bin/HB-P7-swift-gui-overlays-probe" ] && \
   [ -f "$GATE_BUILD/sysroot-amd64/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI" ]; then
    gate_info "Real sysroot-amd64 weak Swift dylibs parity"
    run_both_symaudit "sysroot_amd64_swift_weak" "x86_64" "$GATE_BUILD/sysroot-amd64" \
        /usr/local/bin/HB-P7-swift-gui-overlays-probe \
        /System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI
    _miss=$(extract_section "$LAST_OUT" "MISSING LIBS:" "LOAD-TIME UNRESOLVED (non-weak):")
    [ -z "$_miss" ] || { cat "$LAST_OUT" >&2; gate_die "sysroot-amd64 weak Swift: MISSING LIBS not empty: $_miss"; }
    _miss_weak=$(extract_section "$LAST_OUT" "MISSING WEAK LIBS (optional):" "")
    for _sw in libswiftCoreImage.dylib libswiftDataDetection.dylib libswiftOSLog.dylib libswift_Builtin_float.dylib libswiftsimd.dylib; do
        printf '%s\n' "$_miss_weak" | grep -q "/usr/lib/swift/$_sw <-" || {
            cat "$LAST_OUT" >&2
            gate_die "sysroot-amd64 weak Swift: $_sw not listed under MISSING WEAK LIBS (optional):"
        }
    done
    echo "CHECK sysroot_amd64_swift_weak_parity: PASS (all 5 weak Swift dylibs in MISSING WEAK LIBS, MISSING LIBS empty)"
fi

echo "GATE-PASS [${GATE_ID}]: all checks passed (FAILS=0)"

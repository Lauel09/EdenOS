#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Host differential probe (<2s) comparing pure-Denim lipo, install_name_tool,
# codesign, plutil, lsbom, and xar against macOS /usr/bin/* equivalents.
set -euo pipefail

BIN_DIR="${DENIM_TOOLS_BIN_DIR:-/Users/ariya/eden-os/build/denim-tools/host}"
TMP="$(mktemp -d /tmp/hb-denim-probe.XXXXXX)"
trap 'rm -rf "$TMP"' EXIT

PASS=0
FAIL=0

check_eq() {
  local label="$1" got="$2" want="$3"
  if [[ "$got" == "$want" ]]; then
    PASS=$((PASS + 1))
  else
    echo "FAIL [$label]" >&2
    echo "  got : $(printf '%q' "$got")" >&2
    echo "  want: $(printf '%q' "$want")" >&2
    FAIL=$((FAIL + 1))
  fi
}

check_rc() {
  local label="$1" got="$2" want="$3"
  if [[ "$got" -eq "$want" ]]; then
    PASS=$((PASS + 1))
  else
    echo "FAIL [$label]: rc got=$got want=$want" >&2
    FAIL=$((FAIL + 1))
  fi
}

T0_MS="$(perl -MTime::HiRes=time -e 'printf "%.0f\n", time*1000')"

# ============================================================================
# 1. lipo differential tests (real arm64 thin + real fat Mach-O)
# ============================================================================
THIN_BIN="$BIN_DIR/lsbom"
FAT_SYS="/usr/bin/true"

check_eq "lipo -info thin" "$("$BIN_DIR/lipo" -info "$THIN_BIN")" "$(/usr/bin/lipo -info "$THIN_BIN")"
check_eq "lipo -archs thin" "$("$BIN_DIR/lipo" -archs "$THIN_BIN")" "$(/usr/bin/lipo -archs "$THIN_BIN")"

"$BIN_DIR/lipo" "$THIN_BIN" -verify_arch arm64
check_rc "lipo -verify_arch arm64" $? 0

if [[ -f "$FAT_SYS" ]]; then
  check_eq "lipo -info fat" "$("$BIN_DIR/lipo" -info "$FAT_SYS")" "$(/usr/bin/lipo -info "$FAT_SYS")"
  check_eq "lipo -archs fat" "$("$BIN_DIR/lipo" -archs "$FAT_SYS")" "$(/usr/bin/lipo -archs "$FAT_SYS")"

  "$BIN_DIR/lipo" -thin arm64e "$FAT_SYS" -output "$TMP/thin_denim"
  /usr/bin/lipo -thin arm64e "$FAT_SYS" -output "$TMP/thin_sys"
  cmp -s "$TMP/thin_denim" "$TMP/thin_sys"
  check_rc "lipo -thin arm64e byte-identical" $? 0

  /usr/bin/lipo -thin x86_64 "$FAT_SYS" -output "$TMP/thin_x86"
  "$BIN_DIR/lipo" -create "$TMP/thin_x86" "$TMP/thin_denim" -output "$TMP/fat_denim"
  check_eq "lipo -create arches via sys lipo" "$(/usr/bin/lipo -archs "$TMP/fat_denim")" "x86_64 arm64e"
fi

# ============================================================================
# 2. install_name_tool differential tests (real arm64 Mach-O dylib)
# ============================================================================
cat > "$TMP/libfoo.c" << 'EOF'
int foo_add(int a, int b) { return a + b; }
EOF
clang -arch arm64 -dynamiclib -install_name /usr/local/lib/libfoo.dylib -Wl,-headerpad_max_install_names -o "$TMP/libfoo_base.dylib" "$TMP/libfoo.c"
cp "$TMP/libfoo_base.dylib" "$TMP/libfoo_denim.dylib"
cp "$TMP/libfoo_base.dylib" "$TMP/libfoo_sys.dylib"

"$BIN_DIR/install_name_tool" \
  -id @rpath/libfoo.1.dylib \
  -change /usr/lib/libSystem.B.dylib /usr/lib/libSystem.B.dylib \
  -add_rpath @loader_path/../lib \
  -add_rpath /opt/eden/lib \
  "$TMP/libfoo_denim.dylib"
"$BIN_DIR/install_name_tool" -delete_rpath /opt/eden/lib "$TMP/libfoo_denim.dylib"

/usr/bin/install_name_tool \
  -id @rpath/libfoo.1.dylib \
  -change /usr/lib/libSystem.B.dylib /usr/lib/libSystem.B.dylib \
  -add_rpath @loader_path/../lib \
  -add_rpath /opt/eden/lib \
  "$TMP/libfoo_sys.dylib" 2>/dev/null
/usr/bin/install_name_tool -delete_rpath /opt/eden/lib "$TMP/libfoo_sys.dylib" 2>/dev/null

OT_DENIM="$(otool -L "$TMP/libfoo_denim.dylib" | tail -n +2)"
OT_SYS="$(otool -L "$TMP/libfoo_sys.dylib" | tail -n +2)"
check_eq "install_name_tool otool -L" "$OT_DENIM" "$OT_SYS"

RP_DENIM="$(otool -l "$TMP/libfoo_denim.dylib" | awk '/cmd LC_RPATH/{f=3} f>0{print; f--}' | grep 'path ')"
RP_SYS="$(otool -l "$TMP/libfoo_sys.dylib" | awk '/cmd LC_RPATH/{f=3} f>0{print; f--}' | grep 'path ')"
check_eq "install_name_tool LC_RPATH" "$RP_DENIM" "$RP_SYS"

# ============================================================================
# 3. codesign differential tests (ad-hoc arm64 + strict verify + FREEDOM)
# ============================================================================
cp "$THIN_BIN" "$TMP/hello_arm64"
/usr/bin/codesign --remove-signature "$TMP/hello_arm64" 2>/dev/null || true

"$BIN_DIR/codesign" -s - -f "$TMP/hello_arm64"
check_rc "codesign -s - -f rc" $? 0

/usr/bin/codesign --verify --strict "$TMP/hello_arm64"
check_rc "sys codesign --verify --strict on Denim-signed arm64" $? 0

"$BIN_DIR/codesign" -dv "$TMP/hello_arm64" 2>&1 | grep -q "CodeDirectory"
check_rc "codesign -dv inspects CodeDirectory" $? 0

# FREEDOM policy: --verify never rejects even unsigned/corrupted binary
cp "$TMP/hello_arm64" "$TMP/unsigned_bin"
/usr/bin/codesign --remove-signature "$TMP/unsigned_bin" 2>/dev/null || true
"$BIN_DIR/codesign" -v "$TMP/unsigned_bin"
check_rc "codesign FREEDOM -v on unsigned" $? 0

# ============================================================================
# 4. plutil differential tests (SystemVersion.plist + rich fixture)
# ============================================================================
SYSP="/System/Library/CoreServices/SystemVersion.plist"
check_eq "plutil -lint sys" "$("$BIN_DIR/plutil" -lint "$SYSP")" "$(/usr/bin/plutil -lint "$SYSP")"
check_eq "plutil -p sys" "$("$BIN_DIR/plutil" -p "$SYSP")" "$(/usr/bin/plutil -p "$SYSP")"
check_eq "plutil -extract raw sys" "$("$BIN_DIR/plutil" -extract ProductName raw "$SYSP")" "$(/usr/bin/plutil -extract ProductName raw "$SYSP")"

cat > "$TMP/fixture.plist" << 'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Active</key>
	<true/>
	<key>Count</key>
	<integer>42</integer>
	<key>Items</key>
	<array>
		<string>alpha</string>
		<string>beta</string>
	</array>
	<key>Neg</key>
	<integer>-7</integer>
	<key>Payload</key>
	<data>aGVsbG8=</data>
	<key>Stamp</key>
	<date>2026-01-15T12:30:00Z</date>
	<key>Title</key>
	<string>EdenOS &amp; Denim</string>
</dict>
</plist>
EOF

# Roundtrip: xml1 -> binary1 -> xml1 -> json, validated by /usr/bin/plutil
"$BIN_DIR/plutil" -convert binary1 -o "$TMP/fix.bplist" "$TMP/fixture.plist"
/usr/bin/plutil -lint "$TMP/fix.bplist" >/dev/null
check_rc "sys plutil -lint on Denim bplist00" $? 0
check_eq "sys plutil -p on Denim bplist00" "$(/usr/bin/plutil -p "$TMP/fix.bplist")" "$(/usr/bin/plutil -p "$TMP/fixture.plist")"

"$BIN_DIR/plutil" -convert xml1 -o "$TMP/fix_rt.plist" "$TMP/fix.bplist"
/usr/bin/plutil -lint "$TMP/fix_rt.plist" >/dev/null
check_rc "sys plutil -lint on Denim xml1" $? 0
check_eq "plutil -p roundtrip" "$("$BIN_DIR/plutil" -p "$TMP/fix_rt.plist")" "$(/usr/bin/plutil -p "$TMP/fix_rt.plist")"

cat > "$TMP/json_src.plist" << 'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Flag</key>
	<false/>
	<key>Name</key>
	<string>eden</string>
	<key>Nums</key>
	<array>
		<integer>1</integer>
		<integer>2</integer>
	</array>
</dict>
</plist>
EOF
"$BIN_DIR/plutil" -convert json -o "$TMP/fix_denim.json" "$TMP/json_src.plist"
/usr/bin/plutil -convert json -o "$TMP/fix_sys.json" "$TMP/json_src.plist"
check_eq "plutil -convert json semantic" "$(/usr/bin/plutil -p "$TMP/fix_denim.json")" "$(/usr/bin/plutil -p "$TMP/fix_sys.json")"
check_eq "plutil -p on json" "$("$BIN_DIR/plutil" -p "$TMP/fix_denim.json")" "$(/usr/bin/plutil -p "$TMP/fix_denim.json")"

# -replace differential
cp "$TMP/json_src.plist" "$TMP/rep_denim.plist"
cp "$TMP/json_src.plist" "$TMP/rep_sys.plist"
"$BIN_DIR/plutil" -replace Name -string "denim-os" "$TMP/rep_denim.plist"
/usr/bin/plutil -replace Name -string "denim-os" "$TMP/rep_sys.plist"
check_eq "plutil -replace string" "$("$BIN_DIR/plutil" -extract Name raw "$TMP/rep_denim.plist")" "$(/usr/bin/plutil -extract Name raw "$TMP/rep_sys.plist")"

# Invalid plist exit code
echo "not a plist <<<" > "$TMP/bad.plist"
set +e
"$BIN_DIR/plutil" -lint "$TMP/bad.plist" >/dev/null 2>&1
RC_DENIM=$?
/usr/bin/plutil -lint "$TMP/bad.plist" >/dev/null 2>&1
RC_SYS=$?
set -e
check_rc "plutil -lint invalid rc" "$RC_DENIM" "$RC_SYS"

# ============================================================================
# 5. lsbom differential tests (real mkbom fixture)
# ============================================================================
mkdir -p "$TMP/bomsrc/sub"
printf 'hello\n' > "$TMP/bomsrc/a.txt"
printf 'world!\n' > "$TMP/bomsrc/sub/b.txt"
ln -s a.txt "$TMP/bomsrc/link.txt"
/usr/bin/mkbom "$TMP/bomsrc" "$TMP/test.bom"

check_eq "lsbom default" "$("$BIN_DIR/lsbom" "$TMP/test.bom")" "$(/usr/bin/lsbom "$TMP/test.bom")"
check_eq "lsbom -s" "$("$BIN_DIR/lsbom" -s "$TMP/test.bom")" "$(/usr/bin/lsbom -s "$TMP/test.bom")"
check_eq "lsbom -f" "$("$BIN_DIR/lsbom" -f "$TMP/test.bom")" "$(/usr/bin/lsbom -f "$TMP/test.bom")"
check_eq "lsbom -d" "$("$BIN_DIR/lsbom" -d "$TMP/test.bom")" "$(/usr/bin/lsbom -d "$TMP/test.bom")"
check_eq "lsbom -l" "$("$BIN_DIR/lsbom" -l "$TMP/test.bom")" "$(/usr/bin/lsbom -l "$TMP/test.bom")"

# ============================================================================
# 6. xar differential tests (uncompressed + deflate/zlib archives)
# ============================================================================
mkdir -p "$TMP/xarsrc/sub"
printf 'Hello XAR uncompressed and compressed!\n' > "$TMP/xarsrc/a.txt"
perl -e 'print "EdenOS-Denim-XAR-Deflate-Test " x 80, "\n"' > "$TMP/xarsrc/sub/b.txt"

(cd "$TMP/xarsrc" && /usr/bin/xar --compression=gzip -cf "$TMP/deflate.xar" a.txt sub)
(cd "$TMP/xarsrc" && /usr/bin/xar --compression=none -cf "$TMP/none.xar" a.txt sub)

check_eq "xar -tf deflate" "$("$BIN_DIR/xar" -tf "$TMP/deflate.xar")" "$(/usr/bin/xar -tf "$TMP/deflate.xar")"
check_eq "xar -tf none" "$("$BIN_DIR/xar" -tf "$TMP/none.xar")" "$(/usr/bin/xar -tf "$TMP/none.xar")"

mkdir -p "$TMP/xout_def" "$TMP/xout_none"
"$BIN_DIR/xar" -xf "$TMP/deflate.xar" -C "$TMP/xout_def"
cmp -s "$TMP/xarsrc/a.txt" "$TMP/xout_def/a.txt"
check_rc "xar -xf deflate a.txt" $? 0
cmp -s "$TMP/xarsrc/sub/b.txt" "$TMP/xout_def/sub/b.txt"
check_rc "xar -xf deflate sub/b.txt" $? 0

"$BIN_DIR/xar" -xf "$TMP/none.xar" -C "$TMP/xout_none"
cmp -s "$TMP/xarsrc/a.txt" "$TMP/xout_none/a.txt"
check_rc "xar -xf none a.txt" $? 0
cmp -s "$TMP/xarsrc/sub/b.txt" "$TMP/xout_none/sub/b.txt"
check_rc "xar -xf none sub/b.txt" $? 0

T1_MS="$(perl -MTime::HiRes=time -e 'printf "%.0f\n", time*1000')"
ELAPSED_MS="$(( T1_MS - T0_MS ))"

echo "HB-denim-tools-probe: PASS=$PASS FAIL=$FAIL (${ELAPSED_MS}ms)"
if [[ "$FAIL" -ne 0 ]]; then
  exit 1
fi
if [[ "$ELAPSED_MS" -ge 2000 ]]; then
  echo "WARN: probe exceeded 2000ms (${ELAPSED_MS}ms)" >&2
fi

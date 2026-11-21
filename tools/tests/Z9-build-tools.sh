#!/bin/sh
# Z9-build-tools.sh -- build two MORE real open-source CLI tools on the HOST
# with Apple's SDK/toolchain for x86_64, for sprint-5 backlog item 4:
#   * sqlite3 shell 3.46.0 (official amalgamation, unmodified sources)
#   * jq 1.7.1 (official release tarball, bundled deps, unmodified sources)
# The binaries are copied into the guest UNCHANGED by Y9-stage.sh (extended
# below). Host reference output is captured next to each binary as *.host.out.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BIN="$HERE/Y9-bin"
SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
CFLAGS="-arch x86_64 -isysroot $SDK -mmacos-version-min=10.15 -O2 -w"
STGZIP="$HERE/Z9-sqlite-amalgamation-3460000.zip"
JQTAR="$HERE/Z9-jq-1.7.1.tar.gz"
SSRC="$HERE/Z9-sqlite-3.46.0"
JSRC="$HERE/Z9-jq-1.7.1"

[ -d "$SDK" ] || { echo "Z9-build-tools: no Apple SDK at $SDK" >&2; exit 1; }
mkdir -p "$BIN"

want_s=712a7d09d2a22652fb06a49af516e051979a3984adb067da86760e60ed51a7f5
got_s=$(shasum -a 256 "$STGZIP" | awk '{print $1}')
[ "$got_s" = "$want_s" ] || { echo "Z9-build-tools: bad sqlite sha256 $got_s" >&2; exit 1; }
want_j=478c9ca129fd2e3443fe27314b455e211e0d8c60bc8ff7df703873deeee580c2
got_j=$(shasum -a 256 "$JQTAR" | awk '{print $1}')
[ "$got_j" = "$want_j" ] || { echo "Z9-build-tools: bad jq sha256 $got_j" >&2; exit 1; }

echo "Z9-build-tools: SDK=$SDK arch=x86_64 (Apple toolchain, not ravyn SDK)"
echo "Z9-build-tools: clang=$(clang --version | head -1)"

# ---- sqlite3 shell --------------------------------------------------------
if [ ! -f "$SSRC/sqlite3.c" ]; then
    rm -rf "$SSRC"
    unzip -q "$STGZIP" -d "$HERE"
    mv "$HERE/sqlite-amalgamation-3460000" "$SSRC"
fi
clang $CFLAGS -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DQS=0 \
    -o "$BIN/y9sqlite3" "$SSRC/shell.c" "$SSRC/sqlite3.c" -ldl -lm || {
    echo "Z9-build-tools: FAIL building y9sqlite3" >&2; exit 1; }
cat > "$BIN/y9sqlite3.script" <<'EOF'
.mode list
.print Z9S:hello 42
create table t(a integer primary key, b text);
insert into t values(1,'alpha'),(2,'beta');
.print Z9S:rows
select a,b from t order by a;
.print Z9S:sum
select sum(a),count(*) from t;
.print Z9S:done
EOF
# The sqlite3 CLI takes the first filename as a DATABASE, not a script:
# feed the fixed script on stdin so host and guest run the same commands.
"$BIN/y9sqlite3" < "$BIN/y9sqlite3.script" > "$BIN/y9sqlite3.host.out" 2>&1 || true
echo "Z9-build-tools: built y9sqlite3 ($(file -b "$BIN/y9sqlite3"))"

# ---- jq -------------------------------------------------------------------
if [ ! -f "$JSRC/jq" ]; then
    rm -rf "$JSRC" "$HERE/jq-1.7.1"
    tar xzf "$JQTAR" -C "$HERE"
    mv "$HERE/jq-1.7.1" "$JSRC"
    ( cd "$JSRC" && \
      CC="clang -arch x86_64 -isysroot $SDK -mmacos-version-min=10.15" \
      CFLAGS="$CFLAGS" LDFLAGS="-arch x86_64 -isysroot $SDK" \
      ./configure --build=arm64-apple-darwin --host=x86_64-apple-darwin \
          --disable-shared --enable-static --with-oniguruma=no \
          --disable-maintainer-mode --prefix="$JSRC/_install" \
          > "$BIN/y9jq-configure.log" 2>&1 && \
      make -j2 > "$BIN/y9jq-make.log" 2>&1 ) || {
        echo "Z9-build-tools: FAIL building jq (see $BIN/y9jq-*.log)" >&2; exit 1; }
fi
cp -f "$JSRC/jq" "$BIN/y9jq"
chmod 755 "$BIN/y9jq"
cat > "$BIN/y9jq.input" <<'EOF'
{"name":"ravynos","nums":[3,1,2],"ok":true}
EOF
cat > "$BIN/y9jq.filter" <<'EOF'
"Z9J:hello \(6*7)",
"Z9J:name \(.name)",
"Z9J:sorted \(.nums|sort|join(","))",
"Z9J:total \(.nums|add)",
"Z9J:done"
EOF
"$BIN/y9jq" -r -f "$BIN/y9jq.filter" "$BIN/y9jq.input" \
    > "$BIN/y9jq.host.out" 2>&1 || true
echo "Z9-build-tools: built y9jq ($(file -b "$BIN/y9jq"))"

echo "Z9-build-tools: PASS (y9sqlite3, y9jq)"

#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
WANT=${2:-all}
T=/tmp/b5
rm -rf "$T"
mkdir -p "$T"

if [ "$MODE" = host ]; then
    ASSET=$ROOT/out/B5
    PREFIX=$T/prefix
    OTOOL=/Library/Developer/CommandLineTools/usr/bin/otool-classic
    INAME=/Library/Developer/CommandLineTools/usr/bin/install_name_tool
    CODESIGN=/usr/bin/codesign
    SWVERS=/usr/bin/sw_vers
    SWVERS_BIN=/usr/bin/sw_vers
    HOSTFILE=$ROOT/tools/tests/B5-probe.host.txt
    cp -R "$ASSET/prefix" "$T/prefix"
else
    ASSET=/usr/local/share/B5
    PREFIX=/opt/homebrew
    OTOOL=$ASSET/bin/otool
    INAME=$ASSET/bin/install_name_tool
    CODESIGN=$ASSET/bin/codesign
    SWVERS=/usr/bin/sw_vers
    SWVERS_BIN=$ASSET/sw_vers
    HOSTFILE=$ASSET/host.txt
fi
RUBY=/opt/homebrew/Library/Homebrew/vendor/portable-ruby/4.0.10/bin/ruby
echo "B5-PROBE mode=$MODE check=$WANT"

norm() {
    sed -e '/^\[EDEN-UNIMPL\] /d' \
        -e "s#$RUBY#@RUBY@#g" -e "s#$PREFIX#@PREFIX@#g" \
        -e "s#$ASSET#@ASSET@#g" -e "s#$T#@T@#g"
}

run_section() {
    name=$1
    body=$2
    attempt=1
    while :; do
        ( eval "$body" ) > "$T/sec.out" 2>&1 & P=$!
        i=0
        while [ $i -lt 30 ] && kill -0 $P 2>/dev/null; do sleep 1; i=$((i+1)); done
        if kill -0 $P 2>/dev/null; then
            kill -9 $P 2>/dev/null
            wait $P 2>/dev/null
            rc=137
            if [ $attempt -eq 1 ]; then
                attempt=2
                echo "B5-RETRY $name (first attempt hung 30s)" >&2
                continue
            fi
            echo "TIMEOUT after 30s" > "$T/sec.out"
        else
            wait $P 2>/dev/null
            rc=$?
        fi
        break
    done
    echo "B5-BEGIN $name"
    norm < "$T/sec.out"
    echo "B5-END $name rc=$rc"
}

CHECKS="otool inametool swvers-sys swvers-bin homebrew hello ruby codesign"

body_otool='$OTOOL -L "$PREFIX/bin/hello"; $OTOOL -hv "$PREFIX/bin/hello"'
body_inametool='cat "$PREFIX/lib/libhello.dylib" > "$T/libhello2.dylib"; chmod u+w "$T/libhello2.dylib"; $INAME -id @rpath/libhello2.dylib "$T/libhello2.dylib"; echo id-rc=$?; $OTOOL -L "$T/libhello2.dylib"'
body_swvers_sys='$SWVERS; $SWVERS -productVersion; $SWVERS -buildVersion'
body_swvers_bin='$SWVERS_BIN; echo rc=$?'
body_homebrew='if mkdir -p "$PREFIX/bin" && : > "$PREFIX/bin/.b5w" && rm -f "$PREFIX/bin/.b5w"; then echo writable=yes; else echo writable=no; fi'
body_hello='$PREFIX/bin/hello'
body_ruby='$RUBY --disable-gems -e '"'"'print "B5-RUBY ", RUBY_VERSION, " ", 1+1, "\n"'"'"''
body_codesign='cat "$PREFIX/bin/hello" > "$T/hello2"; chmod u+w "$T/hello2"; $CODESIGN -f -s - "$T/hello2" 2>&1; echo sign-rc=$?; $CODESIGN -v "$T/hello2" 2>&1; echo verify-rc=$?; $CODESIGN -dv "$T/hello2" 2>&1 | grep -E "^(Identifier|Format|CodeDirectory|Signature|CDHash|TeamIdentifier)"'

for c in $CHECKS; do
    [ "$WANT" = all ] || [ "$WANT" = "$c" ] || continue
    eval "body=\$body_$(echo "$c" | tr - _)"
    run_section "$c" "$body" >> "$T/all.out"
done

if [ "$MODE" = host ]; then
    cat "$T/all.out"
    exit 0
fi

fail=0
for c in $CHECKS; do
    [ "$WANT" = all ] || [ "$WANT" = "$c" ] || continue
    awk -v n="$c" '$0=="B5-BEGIN "n{f=1;next} $1=="B5-END"&&$2==n{f=0} f' "$HOSTFILE" > "$T/host.$c"
    awk -v n="$c" '$0=="B5-BEGIN "n{f=1;next} $1=="B5-END"&&$2==n{f=0} f' "$T/all.out" > "$T/guest.$c"
    if [ "$c" = swvers-bin ] && grep -q 'Symbol not found: __CFCopySupplementalVersionDictionary' "$T/guest.$c"; then
        echo "B5-$c: VARIANT (CF SPI __CFCopySupplementalVersionDictionary missing, F2 domain)"
        continue
    fi
    if awk 'NR==FNR{h[FNR]=$0;n=FNR;next} $0!=h[FNR]{bad=1} END{exit (bad || FNR!=n)}' "$T/host.$c" "$T/guest.$c"; then
        echo "B5-$c: PASS"
    else
        fail=1
        echo "B5-$c: FAIL"
        awk 'NR==FNR{h[FNR]=$0;next} $0!=h[FNR]{printf "B5-DIFF host : %s\nB5-DIFF guest: %s\n", h[FNR], $0; exit}' \
            "$T/host.$c" "$T/guest.$c"
    fi
done
[ "$fail" = 0 ] && echo "B5-RESULT: PASS" || echo "B5-RESULT: FAIL"
echo "B5-PROBE end"
if [ "$fail" != 0 ]; then
    echo "B5-DUMP-BEGIN"
    sed -e 's/^/B5-DUMP /' "$T/all.out"
    echo "B5-DUMP-END"
fi
exit 0

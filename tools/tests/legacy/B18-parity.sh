#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# B18 parity probe: the same command matrix run with the stock macOS tools
# on the host and with the EdenOS tools in the guest, diffed per check.
#
#   B18-parity.sh host            emit the host golden output
#   B18-parity.sh guest           run in the guest and compare with the golden
#
# The golden is shipped to the guest as $ASSET/parity.host.txt.  Every check
# must match byte for byte after path normalization, except the documented
# FREEDOM check (unsigned code is allowed on EdenOS) and sw_vers, whose
# values are host-specific: the guest checks its format and that its values
# agree with the kern.osproductversion/kern.osversion sysctls instead.
set -u
TZ=UTC
export TZ
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
if [ "$MODE" = host ]; then
    ASSET=$ROOT/out/B18
    T=$ASSET/tmp
    OTOOL=/Library/Developer/CommandLineTools/usr/bin/otool-classic
    INAME=/Library/Developer/CommandLineTools/usr/bin/install_name_tool
    CODESIGN=/usr/bin/codesign
    SWVERS=/usr/bin/sw_vers
    HOSTFILE=$HERE/B18-parity.host.txt
else
    ASSET=/usr/local/share/B18
    T=/tmp/b18
    OTOOL=$ASSET/bin/otool
    INAME=$ASSET/bin/install_name_tool
    CODESIGN=$ASSET/bin/codesign
    SWVERS=/usr/bin/sw_vers
    HOSTFILE=$ASSET/parity.host.txt
fi
SYSCTL=/usr/sbin/sysctl
[ -x "$SYSCTL" ] || SYSCTL=/usr/bin/sysctl
rm -rf "$T"
mkdir -p "$T"

norm() {
    sed -e '/^\[EDEN-UNIMPL\] /d' \
        -e "s#$T#@T@#g" \
        -e 's#/Library/Developer/CommandLineTools/usr/bin#@TOOLDIR@#g' \
        -e "s#$ASSET/bin#@TOOLDIR@#g" \
        -e "s#$ASSET#@ASSET@#g"
}

run_section() {
    name=$1
    body=$2
    attempt=1
    while :; do
        ( eval "$body" ) > "$T/sec.out" 2>&1 & P=$!
        i=0
        while [ $i -lt 20 ] && kill -0 $P 2>/dev/null; do sleep 1; i=$((i+1)); done
        if kill -0 $P 2>/dev/null; then
            kill -9 $P 2>/dev/null
            wait $P 2>/dev/null
            rc=137
            if [ $attempt -eq 1 ]; then
                attempt=2
                echo "B18-RETRY $name (first attempt hung 20s)" >&2
                continue
            fi
            echo "TIMEOUT after 20s" > "$T/sec.out"
        else
            wait $P 2>/dev/null
            rc=$?
        fi
        break
    done
    echo "B18-BEGIN $name"
    norm < "$T/sec.out"
    echo "B18-END $name rc=$rc"
}

CHECKS="otool-L otool-l otool-hv inametool-id inametool-change codesign-sign codesign-display codesign-display-verbose codesign-verify codesign-verify-tampered codesign-display-unsigned codesign-verify-unsigned"

body_otool_L='$OTOOL -L "$ASSET/prefix/bin/hello"'
body_otool_l='$OTOOL -l "$ASSET/prefix/bin/hello"'
body_otool_hv='$OTOOL -hv "$ASSET/prefix/lib/libhello.dylib"'
body_inametool_id='cp "$ASSET/prefix/lib/libhello.dylib" "$T/libhello2.dylib"; chmod u+w "$T/libhello2.dylib"; $INAME -id @rpath/libhello2.dylib "$T/libhello2.dylib"; echo id-rc=$?; $OTOOL -L "$T/libhello2.dylib"'
body_inametool_change='cp "$ASSET/prefix/bin/hello" "$T/hello3"; chmod u+w "$T/hello3"; $INAME -change @rpath/libhello.dylib @rpath/libhello3.dylib "$T/hello3"; echo change-rc=$?; $OTOOL -L "$T/hello3"'
body_codesign_sign='cp "$ASSET/prefix/bin/hello" "$T/hello"; $CODESIGN -f -s - "$T/hello"; echo sign-rc=$?'
body_codesign_display='$CODESIGN -dv "$T/hello"'
body_codesign_display_verbose='$CODESIGN -dvvv "$T/hello"'
body_codesign_verify='$CODESIGN -v "$T/hello"; echo v-rc=$?; $CODESIGN -vv "$T/hello"; echo vv-rc=$?'
body_codesign_verify_tampered='cp "$T/hello" "$T/tampered"; printf X | dd of="$T/tampered" bs=1 seek=20000 count=1 conv=notrunc >/dev/null 2>&1; $CODESIGN -v "$T/tampered"; echo rc=$?'
body_codesign_display_unsigned='cp "$ASSET/prefix/bin/hello-unsigned" "$T/unsigned"; $CODESIGN -dv "$T/unsigned"; echo rc=$?'
body_codesign_verify_unsigned='$CODESIGN -v "$T/unsigned"; echo rc=$?'

if [ "$MODE" = host ]; then
    for c in $CHECKS; do
        eval "body=\$body_$(echo "$c" | tr - _)"
        run_section "$c" "$body"
    done
    echo "B18-BEGIN sw_vers"
    $SWVERS | norm
    $SWVERS -productName | norm
    $SWVERS -productVersion | norm
    $SWVERS -buildVersion | norm
    echo "B18-END sw_vers rc=0"
    exit 0
fi

for c in $CHECKS; do
    eval "body=\$body_$(echo "$c" | tr - _)"
    run_section "$c" "$body" >> "$T/all.out"
done

fail=0
for c in $CHECKS; do
    awk -v n="$c" '$0=="B18-BEGIN "n{f=1;next} $1=="B18-END"&&$2==n{f=0} f' "$HOSTFILE" > "$T/host.$c"
    awk -v n="$c" '$0=="B18-BEGIN "n{f=1;next} $1=="B18-END"&&$2==n{f=0} f' "$T/all.out" > "$T/guest.$c"
    if [ "$c" = codesign-verify-unsigned ] && \
       grep -qx '@T@/unsigned: unsigned, allowed' "$T/guest.$c" && \
       grep -qx 'rc=0' "$T/guest.$c"; then
        echo "B18-$c: FREEDOM (unsigned code allowed)"
        continue
    fi
    if cmp -s "$T/host.$c" "$T/guest.$c"; then
        echo "B18-$c: PASS"
    else
        fail=1
        echo "B18-$c: FAIL"
        diff -u "$T/host.$c" "$T/guest.$c" | sed -n '3,7p' | sed 's/^/B18-DIFF /'
    fi
done

sv_fail=0
sv=$($SWVERS)
pv=$($SWVERS -productVersion)
bv=$($SWVERS -buildVersion)
spv=$($SYSCTL -n kern.osproductversion)
sbv=$($SYSCTL -n kern.osversion)
if ! printf '%s\n' "$sv" | grep -Eq '^ProductName:		[^	]+$' || \
   ! printf '%s\n' "$sv" | grep -Eq '^ProductVersion:		[0-9][0-9.]*$' || \
   ! printf '%s\n' "$sv" | grep -Eq '^BuildVersion:		[0-9A-Za-z]+$' || \
   [ "$(printf '%s\n' "$sv" | wc -l | tr -d ' ')" != 3 ]; then
    echo "B18-sw_vers: FAIL (output format)"; sv_fail=1
elif [ "$pv" != "$spv" ]; then
    echo "B18-sw_vers: FAIL (productVersion $pv != kern.osproductversion $spv)"; sv_fail=1
elif [ "$bv" != "$sbv" ]; then
    echo "B18-sw_vers: FAIL (buildVersion $bv != kern.osversion $sbv)"; sv_fail=1
elif ! printf '%s\n' "$sv" | grep -q "^ProductVersion:		$pv\$" || \
     ! printf '%s\n' "$sv" | grep -q "^BuildVersion:		$bv\$"; then
    echo "B18-sw_vers: FAIL (full output disagrees with option output)"; sv_fail=1
else
    echo "B18-sw_vers: PASS"
fi
[ "$sv_fail" = 0 ] || fail=1

if [ "$fail" = 0 ]; then
    echo "B18-RESULT: PASS"
else
    echo "B18-RESULT: FAIL"
fi
exit 0

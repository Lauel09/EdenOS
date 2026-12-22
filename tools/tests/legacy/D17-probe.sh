#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# D17 probe: macho-tools (lipo, install_name_tool, codesign) parity.
# host mode runs the host tools and the denim builds and compares each case,
# also against the committed golden; guest mode compares installed tools with
# the golden; golden mode records the host observations (two runs must match).
# usage: D17-probe.sh [host|guest|golden]
set -u
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
GOLDEN=${GOLDEN:-$REPO/tools/tests/D17-host.txt}
T=$(mktemp -d "${TMPDIR:-/tmp}/d17probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
FAILS=0
say() { echo "D17-$*"; }
fail() { say "CHECK-$1 FAIL ${2:-}"; FAILS=$((FAILS + 1)); }
pass() { say "CHECK-$1 PASS"; }

FIXDIR=$T/fixtures
mkdir -p "$FIXDIR"
FIXTURES="f_arm64 f_x86 libfx.dylib fat libx.a dupnames entitled"
FIX_BLOBS='
f_arm64 H4sIALgmI2sC/+3cX0hTURwH8N+9d5P+WC4ZsezfnsIkNrGZi15WuVISteXDiOA025UNtylzSw1LC3wIX+qtXiKQ6CVJwpeIwBctSIj1UFFkYCJJBWUPgQ/ZufeebVczlXrp4fuBw7m/u3N+53fuva9nz+e//CwkkoiTedvCm0Mh6iendou28VbDG2ONh4/7T/sDDfQbiVan5fmo52nyB5uWme9bMkHEVtFkcZuxlNqVyg9bmi+oGPnsplg257VQnzlkLJ3ojCbCLJpoaVsmX0zkC5pieZV9Gs+rrrb+hL+6tim/n0X7FP1TKf8MzM/RQ9RnE+O8vNsvYi+Py8XzcPDW7jOur/Fee2MbeWtcUpNMK9e8ks1k5OXfCLnTHUl3LNrsDnfHwuL37aKOF3c+7D5/uerk4PdAvT1SVl0h5hl7KtGbdq3o72DMUsY7m2mdUr4/h3hfZtq6XrGGsYc6q5Y1Vwtvp7o7UmrcdcTF64o2G/N28HzlYr5P7VLPpVOh5pjK2kOpiNvlch9LhuJqZ1uytcMYv0fUE+HPcR3v94q4XbynnSIe5rFjDR/8wlHK8BICC0X0kF9fH1XYS8moK1tfrpfFvn3is4gpiz6RHEXfj8TrEAXY/vq1AgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADAf8pJxpnychGbjzcrf5okMSrWelkf9LqAX7F4hBlHrVUWUUNhNUnr46FogjaRPiA7vEiy5dbZqsf5c/tOYsukYXoazfxk4SgfaTeVaef3ZD2ULdoC2hJnKX9k30rkG3bK+lHwtcj+dYDUwkLJ+AEPBX6Uur5Nz8zd97QWeZ7tujJzI109dilzyFIyWTYwOHd7qPfeg2Db+GzLqOVVJtMqNwStCz0jPRf63zweqLm67+6//l4ZvjldNfX20+eJJ5XjxX0bCm71vq+YOvPoonpw6N3I11mt2F87bwheyEEAAA==
f_x86 H4sIALgmI2sC/zv/6+0/dgYGRmYGBgYmIOYH4htARiuDAgMISAKxBxDHxwc4urtGuQb5M2AARgbCAGTOC7A5Ia4RIVj0C6BpgPJZoZgJKhwfX5JaUYJQhm6eAzPEPH4kPguyuSwMDcjc+PjSvPLMvJT4zLy0fCzmBUDNi0DiMxHwJyS8fDz9vF1dPEMQ/kHxJ5TegBQGyOFowsDQIABVZwGkjKF8CyBhAA0PCSAuEICwJwBpUIxxg9yI5iYmBvxuxgf4GCDm8gCxfmlxkX5OZpJ+SmVOClReGuoOkayHJxUXGel2zjFRsL8Z89QIqg/iJykwBrGZwXFwlEULLco1gP6TgMYXMgDZawG1A+IHH1aQqXC3AHFwZXFJaq6ekx7QXZlJEH1qUPMzgAQHkNaE8gsEGKgKQj06nx53/QNiGh6IPQz2owxUDplmgvrNgQGC/aH+dEAzjxnsZ0agWxlJyV6jYBSMglEwCkbBKBgFo2AUjIJRQBQA9dMMoBi9w8GMSxNjPIMQrHPJzHCADciKz82IT61ITS4tSY3PSE1MSS1i4MxNzMxj4GUAK4Ap52cUgNsjBuYj+u0KwJ4zpjHxYGNAAAAYqVnhsBAAAA==
libfx.dylib H4sIALgmI2sC/+3cTWgTQRQH8NlNIoLR5lDEr0JORaUkpWnBS2GxRlIsGmzA3NZqmhJNs6FJaSsBAxpR9BLUghcxh+pBvahVPCipUK8aEAMiUvBiDz0IRaUH45vdWTNsq0S8/n/weDuzsy87s3OdvFlb+ellTGFkE8U2ijsqYyXm411sJ8UXCl2PheMxtp62cdsjQhXdup4fnc43hznrLYmB7VJbleu6WVFu6vpkZiqVSeipTNLYoN6qeDgutVX2Z3yeEbPO0ODRI+FDgzHH/Bz5smJlRYRtK8UBih2O/uBkbiKYNk6PpIPp1CkeyelAYoaydb+XsaJP1O+mFBLtbs2qpYqaUc2qe5LyZspbeJ9jLs53+he7xe+U++fnPq+G2Oz3ZWNi8Wu9h/r8v+vuMoNfu8xvs+jeT8kn1fFK62Ct+5CHP22tg7UCwzO5/Oh44KC8Dp2iTkTMb59oR8W6d4h2lq9LC5NsDLAaLeXxRht7Ttflqkt/zx/bI+7LWRX7ThOf2d5Dzi3uMuen0HuIF/D9dWsBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAC0zE/RJYKTj1WvO9is6OMjqYx5zp252JJHdNsXfHyb0jzP72fWeNvaJ2+VisjH49upj0Yrbqa6eQH+ZII1j+5TZS3rV80j5a2w/0KAyYfsX728tbByLRqOZp/9uF0q9BjFsf5K6NKJ3m/eRu7d286H5x88ihuvl5NVd71WO6sei3sahSeFc6UPL65GrnTd+9/7U4HKQMfTsb657YcX5m9UyvW92v0zF+4OXzRuzl5//LHvF6Vb5XWIQQAA
fat H4sIALgmI2sC/+3cT0gUURwH8Dczq/2zdoslzKy2S5TUrtlaRofGcstItDaDJYppbUd2c3eVde0flhZ4kC51K4iIIroUSXipKBZC+wthh7Kior8UFZQdAgntvZmnO02brhZU8P3AmzdvZ95v3ptxD7P+Zm71XbpKCBEFQsbQWiLERitbG11k0c+yiEampfgGXUwiAAAAAAAAAPDfudv7sY/e+AsS+xGAFist3XSlhTi07dNoKaVFUdYVr/Zs8ngrfo4hpHEcFuetFqfS46tM0d9m6sDbGbyI/GNFiau74sndzPFkSY9nNbQtxrgW0mxsKkpDdGcoGlBC0eraFPHW8Xg+Q1scZp76+SpbU77WU7KmMjmfH+bJ6zbDOTCeRzchzTa+XxGtFvF2EV3k8/ORTUudTV8/RGt2xSawMZrGJJKhxzwU9oMPi8t+CHI11Mdc4VCVK7A7HODbp/Nx2Lc/vzn7ZMGC1mNux/KHm18X8H76nHK0wtYl7Rp0WPJMl3wunV82v15G7LhF/Bj6HMoyWNTBsdCyYXd9XI04VzjpuEJVer85PH6QLsbSeh5v19n+7PdnY2nr6+ueb2x1YWLLNW2OuXybsRb53GSilwo+T9kUT9LmLNCxCiP5egEAAAAAAKSF3afl82K+4ZB+1UlQyJSBm0uJJDLpmhIJKuoudVtDXFWCqj+gxsi4iD8UJROJtsPA7lbBNnicqVo7ed/uoHfOP4dRtDAAAAAAAAAAAAAAAAAAAACQGsv/z+L/8mf/m59MS7b0F/L/ZVMH3h5p/r+P5xHYDe0fct9HmP8fNuX/h0eb/y+b5snrG0LyHKTM/5dN+f+yKf9f5vn/8t/N/793+uWsHfuXrD/1xVtuD+aVjDb/3/eH8v9zabx83l/Ws0n8VWFVqfPHgy6n07Uq5o+oO2tjNfX6/oPPC8im5wX4dZrB2220nZ3GH3z/StJFh+Dtt5KLdP1wQlLuD/VsgM/wbEA43WcDbKO+rAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA8I9ykN9+/3/3cO//7x7m/f++NN//3/s0K0H3tBuGaaefiVpTtLADsENsJclH9jMIkdscovYoeDoGXh0gVCv+WGSxm3i/znV+fvWm57y7xuq+PfPAmyMNJR37upZZcp7mHTzVc+Jc09kLvtrOd9UJy4OurhqxwpfR39jeuKfl0ZWDpa3zz/zu9sLA0VdLXjx+/+HO9cLOKc3jM483PSt4sfnyXnXpuSftn96xwX4HVQFnbciBAAA=
libx.a H4sIALgmI2sC/1O0SSxKzrDjUjbUNzJQQABDc0tzEzNTUxNjBQVTA0OgCETa0MDAzMREQQGEISCBKz5eLzjS18XVTSHYPyjE1YUBCDgYIKAAyo7PTczMA9JAewyNsNhjbIHdHjMjC7g9uRZmevlQc8//evuPnYGBkRnIZgRiFiDeAWIoQOQlgdiCkQEnKIDSNxhR+exQzAzlx8eXpFaUIPTFx4e4RoRgmsePZB4LsgQLQwMyNz4+OT+3IDG5JL40rzwzLyU+3scFWV4ASkO9wfCCEeIWDyaIP4GACdW81Iz4tKLE3FTs7jOA0g5QmoMJ4TcQ4GZgyEA2zwiIJRhgdklBMcRSkHgA1B0JTJB45QaJoYUFI1w/6SDUo/Ppcdc/IKbhgdjD6OGLYawIzM6qIAbGCgFGAR52jglAVSpAMRkg3vAfAmDxw+DIJ9DG5MzLhupeNpDB/MimQxMsAC7IKuAgAwAA
dupnames H4sIALgmI2sC/+3cT0gUURwH8N/M7FKR5SJWav9WiCgJVypq81BrtakkKeph6/Ia3TEX3VXcXVIR9LJgRGCHoMjqkBiFkUiXDoEXRYKI7VDkIehmB/HQJTxkv5l5uqOZZkGn7wceb34zb37ze2/m+ubd/OyPLCKFmMoth5tfI0qR1zxF+dwquAlRU1YevBKsraZfKLQ+M8+Mlac+GKpf5f7Aihtk7JZNlaeFSBidicywlfn6NTtfriNWnXld1OcMhUjGrkdiYRGJNbWtkm9Q5gs5YnWdedrrVVV56WLwfGV9Zj7L5in7KSWzBs51PE7U55Hj/Nwdk7Gf4xK5Hnnc2gP28QD35hvbyq1mRU0qrV3zWraTnZe/EfIl4x2+1kiDL9zVGpbXd8s6ro0NjVy4eiL8oOHOw9L8CeOovM+eU4HVzGPNegcTriLuPI7nHOL55cn35ZRlX7Oe4ZyDT9d1s5ZiriXSsLFx/mXjqtxmlUtz41bXFU8Y0eKzi/eYDsp6m3mdN3N/WMbt8j3ulfEox3nKxtd54RyleQlqF7LpFR/fHtfEBzPNHnnd2atynQLyMxrUln1SSzRr/RSuSxbk+evPAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/hMv2XvKS2Ts3L6s/e4mRVj/CrB2FGvUv4mPRLRZGJ1GYzJhiGZDDxsdtCWqR2K0jawBi8OzFc/Sc3ZacWbfvpfEKmmElcY0/zlrnEfucJSZy+c4raKQ6jIfYD5Cp8yWfTdRYNSrWlu//8TirwOUcLI9pkeNOA33xr+VPX2cMz135oun9FH3rZmioaF0eaHx6d7bVNf8xPPekbFQ2+TXpnHXx3S6Ra0OuRd6XvZ0p6Zf36y4ceTJv14vHEjV7Uq+GC7bv+9urOV7/P5ssKAx//KB92+enTo5OXeai/0JdEHzPMhBAAA=
entitled H4sICCEuI2sAA2VudGl0bGVkMgDt3F9oW1UcB/Bzk3adbVzrGG52indhjG2Y3DRN1kyzNF2T1cyaxTaFVt0uaXO6ZL35s5ubpnkQK6Kg7GEquO1FdMMpTKWgIDLQILruQRSHikNcYRZR5mAgSFvUem7uaZv+cR36sofvBw7n/m7O+Z3fOfe+3nw1c/1vCyECYUys3cXaJjMhzxFRv0XuYe1h1mQ50tYRfDzYdYAsIyy/tYye55dynmiwN7rCfP+SCTyu5s3Eb8uyRke0hWFL8/WajXwbKmITqVBFRitDWc6nC8l0XE6mBzMr5FN4vt6KeFG+FfZpnFdnKPxIMBCay+Xn+xxdiHXZ/UYvkMXn6GIjG/g4D+uaeexhsYMYNWzS5/uN6+OsF1lfx1pkSU0mcvOab2YdMfKyd4RI+ZwqKcl+KV5U4vz3zbyOS2/+dP/wMy2Pnfm9K7whsTPg5POMPTWWm35t1sOqz6t2sq6hYp3tbH96nl7z4vX1dT18DWMPndV61vlaWOsu5jSasu+1s7qS/ca8e1k+B5/vpyN0IK/F+hUqZ2NaQrLbpX1qLEULGXUoZ4zfxutJ+AlZy/odPNbPV3cfj8dYXAqtfm6z7eRrVkLXbD35iF2/VDLL3wlGXXP1zfcmvm99Kb0p/Az8S3Kay/sRWB38TWn4z48VAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABuUyIxvil38LjyO3TzstFzg2SyXu9N5UHfr2FXciohG59aUzlBY3GqkjtSsWSa3EnKA+aG1wsN8+vcXY4XvtsXibxCGrmcRjdzxVJiCx4hxt8C6FxGWmHCuCdcY30NG1NvbMTcz+bov58jpipegjBEjE/6a4zYPyaayp+63wL//AnQtJbUFBp32tyMa7fLFXfG3LS5abBll6epucXdFGsebHY7XbTJtcvjjLlc5NAbU+99OzHeeHn6mxutdR2ffjzbdfrEE7XvR32vTPZ1fFaz2uJbw88ePFZ1/eBfU32Dmw/97P9SLZ3+s+ciHdYu1A09+s70rW3h350sisfD5+i6/Mix6v2vj3WFj4x+Mt54xjZ1qeXsxvbp51eb/+HZtnCisXUjLb3w1tvnX9wxop489dDkyw+ULl+0vvrH9h53/NRky9Ufrv32xbj7wvrR2jWvPT3hvPrk+afo7nd//ODGr+xR6Q9N/2qfPeqjR9kpb/W2jqQUcZiquWQmvcfaZHdYRZoeyMST6cN7rD3RfTaPtdXn3RI40B7tiwTFrJLMaWKkZ29nqF202iSpLZtVqCQFogEx0hnqjooshSQFw1bRmtC0bO5BSSoUCvaYPsw+kEnpI3NSRM1kqaoVO1k2G5thj2txq89rZF9Ujc8bTw5oPu8QLfrYdJ4ox95gNakV7YepZtNiuSFbTFEyBa+kD/Nqap5KfEo+p2VSNnbJf8tpKtsavy8Ox5Q89Ur8plcy1pLKdfjYGansqLqzIZMgjAUc2yxbVq1AEGYdjZbahWUtlsqlZq7U6Y9g7f99lQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADgdvIPJorSF3CKAAA=
'
write_blob() {
	_name=$1
	_blob=$2
	printf '%s\n' "$_blob" | base64 -d | gzip -d >"$FIXDIR/$_name"
	chmod 755 "$FIXDIR/$_name"
}
while read -r _n _b; do
	[ -n "$_n" ] || continue
	write_blob "$_n" "$_b"
done <<EOF
$FIX_BLOBS
EOF

HOSTBIN=/usr/bin
MINEBIN=$REPO/tools/clt/macho-tools
GUESTBIN=${GUESTBIN:-/usr/bin}
TOOLNAME=

norm() {
	_extra=
	[ "$TOOLNAME" = install_name_tool ] && _extra="/^[^:]*: replacing existing signature\$/d"
	sed -e "s#/private/var/folders/[^ 	]*/d17probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/var/folders/[^ 	]*/d17probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/private/tmp/d17probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/tmp/d17probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#$T#@T@#g" \
		-e 's#-host2/#/#' -e 's#-host/#/#' -e 's#-mine/#/#' -e 's#-guest/#/#' \
		-e "s#[^ 	]*/$TOOLNAME#@TOOL@#g" ${_extra:+-e "$_extra"}
}

lc_dump_thin() {
	_f=$1
	_magic=$(od -An -tx1 -N4 "$_f" 2>/dev/null | tr -d ' \n')
	if [ "$_magic" != cffaedfe ]; then
		echo "not-macho64"
		return
	fi
	_n=$(od -An -tu4 -j16 -N4 "$_f" | tr -d ' ')
	_pos=32
	_i=0
	while [ "$_i" -lt "$_n" ]; do
		_lcmd=$(od -An -tu4 -j"$_pos" -N4 "$_f" | tr -d ' ')
		_lcs=$(od -An -tu4 -j$((_pos + 4)) -N4 "$_f" | tr -d ' ')
		echo "cmd=$_lcmd size=$_lcs"
		case $_lcmd in
		12 | 13 | 32 | 2147483672 | 2147483676 | 2147483679 | 2147483683)
			_lso=$(od -An -tu4 -j$((_pos + 8)) -N4 "$_f" | tr -d ' ')
			if [ "$_lcs" -gt "$_lso" ]; then
				_lname=$(dd if="$_f" bs=1 skip=$((_pos + _lso)) count=$((_lcs - _lso)) 2>/dev/null | tr '\0' '\n' | head -1)
				echo "name=$_lname"
			fi
			;;
		esac
		_pos=$((_pos + _lcs))
		_i=$((_i + 1))
	done
}

lc_dump() {
	_f=$1
	[ -f "$_f" ] || { echo "no-file"; return; }
	_magic=$(od -An -tx1 -N4 "$_f" 2>/dev/null | tr -d ' \n')
	case $_magic in
	cafebabe)
		_fsz=$(wc -c <"$_f" | tr -d ' ')
		_n=$(be32 "$_f" 4)
		_i=0
		while [ "$_i" -lt "$_n" ]; do
			_base=$((8 + _i * 20))
			_off=$(be32 "$_f" $((_base + 8)))
			_sz=$(be32 "$_f" $((_base + 12)))
			if [ $((_off + _sz)) -gt "$_fsz" ]; then
				echo "bad-slice $_i off=$_off size=$_sz"
			else
				dd if="$_f" of="$T/slice" bs=1 skip="$_off" count="$_sz" 2>/dev/null
				echo "slice $_i"
				lc_dump_thin "$T/slice"
			fi
			_i=$((_i + 1))
		done
		rm -f "$T/slice"
		;;
	*) lc_dump_thin "$_f" ;;
	esac
}

be32() {
	_h=$(od -An -tx1 -j"$2" -N4 "$1" 2>/dev/null | tr -d ' \n')
	echo $((0x${_h:-0}))
}

run_case() {
	_tool=$1
	_tag=$2
	_files=$3
	[ "$_files" = - ] && _files=
	_cmd=$4
	_side=$5
	TOOLNAME=$_tool
	_d=$T/$_tag-$_side
	mkdir -p "$_d"
	_oldifs=$IFS
	IFS=' '
	for _fx in $FIXTURES; do cp "$FIXDIR/$_fx" "$_d/"; done
	IFS=$_oldifs
	case $_side in
	host) _bin=$HOSTBIN/$_tool _cs=/usr/bin/codesign ;;
	mine) _bin=$MINEBIN/$_tool/out/release/$_tool _cs=$MINEBIN/codesign/out/release/codesign ;;
	*) _bin=$GUESTBIN/$_tool _cs=$GUESTBIN/codesign ;;
	esac
	(
		cd "$_d" || exit 1
		TOOL=$_bin CS=$_cs sh -c "$_cmd" >stdout.txt 2>stderr.txt
		echo $? >rc.txt
	)
	_obs=$T/obs-$_tag-$_side.txt
	{
		echo "CASE $_tool/$_tag"
		echo "RC $(cat "$_d/rc.txt")"
		echo "OUT-BEGIN"
		norm <"$_d/stdout.txt"
		echo "OUT-END"
		echo "ERR-BEGIN"
		norm <"$_d/stderr.txt"
		echo "ERR-END"
		for _f in $_files; do
			echo "FILE $_f"
			lc_dump "$_d/$_f"
		done
	} >"$_obs"
}

c() {
	CASES="$CASES
$1	$2	${3:--}	$4"
}

CASES=
cases() {
	c lipo info-thin '' '$TOOL -info f_arm64'
	c lipo info-fat '' '$TOOL -info fat'
	c lipo info-archive '' '$TOOL -info libx.a'
	c lipo info-notmacho '' 'printf "hello\n" >t.txt && $TOOL -info t.txt'
	c lipo info-missing '' '$TOOL -info nope'
	c lipo info-noargs '' '$TOOL -info'
	c lipo archs-fat '' '$TOOL -archs fat'
	c lipo archs-thin '' '$TOOL -archs f_arm64'
	c lipo create-fat 'out1' '$TOOL -create f_arm64 f_x86 -output out1'
	c lipo create-dup '' '$TOOL -create f_arm64 f_arm64 -output out2'
	c lipo thin-arm64 'out3' '$TOOL -thin arm64 fat -output out3'
	c lipo thin-missing '' '$TOOL -thin i386 fat -output out4'
	c lipo thin-thin-input '' '$TOOL -thin arm64 f_arm64 -output out5'
	c lipo extract-arm64 'out6' '$TOOL -extract arm64 fat -output out6'
	c lipo extract-missing '' '$TOOL -extract i386 fat'
	c lipo remove-x86 'out7' '$TOOL -remove x86_64 fat -output out7'
	c lipo remove-all '' '$TOOL -remove arm64 -remove x86_64 fat -output out8'
	c lipo verify-ok '' '$TOOL -verify_arch arm64 fat'
	c lipo verify-bad '' '$TOOL -verify_arch i386 fat'
	c lipo replace-missing '' '$TOOL -replace i386 f_x86 fat -output out9'
	c lipo replace-ok 'out10' '$TOOL -replace arm64 f_arm64 fat -output out10'
	c lipo segalign 'out11' '$TOOL -create f_arm64 f_x86 -segalign 12 -output out11'

	c lipo detailed-info-fat '' '$TOOL -detailed_info fat'
	c lipo detailed-info-thin '' '$TOOL -detailed_info f_arm64'
	c lipo detailed-info-archive '' '$TOOL -detailed_info libx.a'
	c lipo info-two '' '$TOOL -info fat f_arm64'
	c lipo archs-archive '' '$TOOL -archs libx.a'
	c lipo thin-archive '' '$TOOL -thin arm64 libx.a -output outa'
	c lipo extract-thin-input '' '$TOOL -extract arm64 f_arm64'
	c lipo remove-thin-input '' '$TOOL -remove arm64 f_arm64'
	c lipo verify-multi-ok '' '$TOOL -verify_arch arm64 x86_64 fat'
	c lipo create-thin 'outc' '$TOOL -create f_arm64 -output outc'
	c lipo create-no-output '' '$TOOL -create f_arm64'
	c lipo unknown-flag '' '$TOOL -bogus fat'
	c lipo no-command '' '$TOOL fat'

	c install_name_tool int-id-dylib 'w' 'cp libfx.dylib w && $TOOL -id /new/id.dylib w'
	c install_name_tool int-change 'w' 'cp f_arm64 w && $TOOL -change /usr/lib/libSystem.B.dylib /new/System w'
	c install_name_tool int-change-missing-name 'w' 'cp f_arm64 w && $TOOL -change /nope /x w'
	c install_name_tool int-add-rpath 'w' 'cp f_arm64 w && $TOOL -add_rpath @loader_path/r w'
	c install_name_tool int-add-rpath-dup 'w' 'cp f_arm64 w && $TOOL -add_rpath @executable_path/../Frameworks w'
	c install_name_tool int-del-rpath 'w' 'cp f_arm64 w && $TOOL -delete_rpath @executable_path/../Frameworks w'
	c install_name_tool int-del-rpath-missing 'w' 'cp f_arm64 w && $TOOL -delete_rpath /nope w'
	c install_name_tool int-rpath 'w' 'cp f_arm64 w && $TOOL -rpath @executable_path/../Frameworks @new/rp w'
	c install_name_tool int-rpath-missing 'w' 'cp f_arm64 w && $TOOL -rpath /nope @x w'
	c install_name_tool int-headerpad 'w' 'cp f_arm64 w && $TOOL -headerpad w'
	c install_name_tool int-noopts 'w' 'cp f_arm64 w && $TOOL w'
	c install_name_tool int-missing-file '' '$TOOL nope'
	c install_name_tool int-dir '' '$TOOL /tmp'
	c install_name_tool int-dup-id 'w' 'cp f_arm64 w && $TOOL -id x -id y w'
	c install_name_tool int-two-inputs 'w' 'cp f_arm64 w && $TOOL -id x w w2'
	c install_name_tool int-dup-names 'w' 'cp dupnames w && $TOOL -change /aaa/lib.dylib /new/lib.dylib w'
	c install_name_tool int-fat-id 'w' 'cp fat w && $TOOL -id /new/id w'
	c install_name_tool int-fat-change 'w' 'cp fat w && $TOOL -change /usr/lib/libSystem.B.dylib /new/System w'
	c install_name_tool int-fat-add-rpath 'w' 'cp fat w && $TOOL -add_rpath @loader_path/r w'
	c install_name_tool int-signed-warn 'w' 'cp f_arm64 w && $CS -s - -f w && $TOOL -change /usr/lib/libSystem.B.dylib /x w'
	c install_name_tool int-signed-rpath 'w' 'cp f_arm64 w && $CS -s - -f w && $TOOL -add_rpath @x w'
	c install_name_tool int-usage '' '$TOOL'
	c install_name_tool int-missing-arg '' '$TOOL -change'
	c install_name_tool int-notmacho '' 'printf "hi\n" >t.txt && $TOOL -id x t.txt'
	c install_name_tool int-long-id '' 'cp f_arm64 w && $TOOL -id aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa w'

	c install_name_tool int-fat-del-rpath 'w' 'cp fat w && $TOOL -delete_rpath @executable_path/../Frameworks w'
	c install_name_tool int-fat-rpath 'w' 'cp fat w && $TOOL -rpath @executable_path/../Frameworks @new/rp w'
	c install_name_tool int-fat-headerpad 'w' 'cp fat w && $TOOL -headerpad w'
	c install_name_tool int-cs-id-preserved 'w' 'cp entitled w && $TOOL -id /newid w && $CS -dv w 2>&1 | sed -n "s/^Identifier=//p"'

	c codesign cs-d-thin '' '$TOOL -d f_arm64'
	c codesign cs-dv-thin '' '$TOOL -dv f_arm64'
	c codesign cs-d-fat '' '$TOOL -d fat'
	c codesign cs-dv-fat '' '$TOOL -dv fat'
	c codesign cs-d-unsigned '' '$TOOL -d f_x86'
	c codesign cs-v-unsigned '' '$TOOL -v f_x86'
	c codesign cs-v-signed '' '$TOOL -v f_arm64'
	c codesign cs-ent-nosig '' '$TOOL -d --entitlements :- f_arm64'
	c codesign cs-sign-verify 'w' 'cp f_arm64 w && $TOOL -s - -f w && $TOOL -v w'
	c codesign cs-sign-ident '' 'cp f_arm64 w && $TOOL -s - -f w && $TOOL -dv w 2>d.txt; sed -n "s/^Identifier=//p" d.txt'
	c codesign cs-sign-i '' 'cp f_arm64 w && $TOOL -s - -f -i myid w && $TOOL -dv w 2>d.txt; sed -n "s/^Identifier=//p" d.txt'
	c codesign cs-sign-already 'w' 'cp f_arm64 w && $CS -s - -f w && $TOOL -s - w'
	c codesign cs-v-modified 'w' 'cp f_arm64 w && dd if=/dev/zero of=w bs=1 seek=4000 count=1 conv=notrunc 2>/dev/null && $TOOL -v w'
	c codesign cs-d-dylib '' '$TOOL -d libfx.dylib'
	c codesign cs-dv-dylib '' '$TOOL -dv libfx.dylib'

	c codesign cs-ent-display '' '$TOOL -d --entitlements :- entitled'
	c codesign cs-ent-dv '' '$TOOL -dv --entitlements :- entitled'
	c codesign cs-v-entitled '' '$TOOL -v entitled'
	c codesign cs-v-fat '' '$TOOL -v fat'
}

split_golden() {
	mkdir -p "$T/golden"
	awk -v dir="$T/golden" '
		/^CASE / { name=$2; gsub("/", "_", name); f=dir "/" name ".txt"; open=1 }
		open { print > f }
	' "$GOLDEN"
}

compare() {
	_cobs=$1
	_cexp=$2
	_ctag=$3
	_dtag=$(printf '%s' "$_ctag" | tr / _)
	if diff -u "$_cexp" "$_cobs" >"$T/diff-$_dtag.txt" 2>&1; then
		pass "$_ctag"
	else
		fail "$_ctag"
		sed -n '1,14p' "$T/diff-$_dtag.txt" | sed 's/^/  /'
	fi
}

cases
[ "$MODE" = guest ] || [ "$MODE" = host ] && [ -f "$GOLDEN" ] && split_golden
if [ "$MODE" = golden ]; then
	: >"$T/golden-new.txt"
fi
OLDIFS=$IFS
IFS='
'
for _line in $CASES; do
	[ -n "$_line" ] || continue
	IFS='	' read -r _tool _tag _files _cmd <<EOF
$_line
EOF
	_key=${_tag}
	case $MODE in
	host)
		run_case "$_tool" "$_tag" "$_files" "$_cmd" host
		run_case "$_tool" "$_tag" "$_files" "$_cmd" mine
		compare "$T/obs-$_tag-mine.txt" "$T/obs-$_tag-host.txt" "$_tool/$_tag-vs-host"
		if [ -f "$T/golden/${_tool}_${_tag}.txt" ]; then
			compare "$T/obs-$_tag-host.txt" "$T/golden/${_tool}_${_tag}.txt" "$_tool/$_tag-golden"
		fi
		;;
	guest)
		run_case "$_tool" "$_tag" "$_files" "$_cmd" guest
		if [ -f "$T/golden/${_tool}_${_tag}.txt" ]; then
			compare "$T/obs-$_tag-guest.txt" "$T/golden/${_tool}_${_tag}.txt" "$_tool/$_tag"
		else
			fail "$_tool/$_tag" "no golden entry"
		fi
		;;
	golden)
		run_case "$_tool" "$_tag" "$_files" "$_cmd" host
		run_case "$_tool" "$_tag" "$_files" "$_cmd" host2
		compare "$T/obs-$_tag-host2.txt" "$T/obs-$_tag-host.txt" "$_tool/$_tag-deterministic"
		cat "$T/obs-$_tag-host.txt" >>"$T/golden-new.txt"
		;;
	esac
done
IFS=$OLDIFS

if [ "$MODE" = golden ]; then
	cp "$T/golden-new.txt" "$GOLDEN"
	say "recorded $GOLDEN"
fi
if [ "$FAILS" -eq 0 ]; then
	say GATE-OK
else
	say "GATE-FAIL checks=$FAILS"
	exit 1
fi

#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
GOLDEN=${GOLDEN:-$REPO/tools/tests/D18-host.txt}
T=$(mktemp -d "${TMPDIR:-/tmp}/d18probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
FAILS=0
say() { echo "D18-$*"; }
fail() { say "CHECK-$1 FAIL ${2:-}"; FAILS=$((FAILS + 1)); }
pass() { say "CHECK-$1 PASS"; }

FIXDIR=$T/fixtures
mkdir -p "$FIXDIR"
FIXTURES="f_arm64 f_x86 fat libx.a libfx.dylib tiny_o_arm64"
FIX_BLOBS='
f_arm64 H4sICCU/I2sAA2ZfYXJtNjQA7dxfSFNRHAfw3+426Y/lkhFm//YUJrGJzTR6uZUrJVFbPowITrNd2XCbMrfUsLTAh/Cl3uolAolekiR8iQh80YKEWA8VRQYmklRQ9hD4kJ1z75letyFSLz18P3A493d3zu/8ztlez14ufvtdSGQhTuFtG28lVqJBcolXtIO3Ot4Yaz560nfW52+iHJbcVzlEns96nhZfoCXPfDVrgoztsinyNWNJrSe5Miw7X8Bq5HOaYoVMbDRgDhlLxbsj8RCLxNs68uSLynwBU7wqX559GufVUN94yldbn8mlZu1T9s/l4Vlo9Tl6iQYcclwN7w7KuIbHFWTUUMJbp2o83+C9i/ebeWvOqkmhtWtey1Yy8vLfCHlSXQlPNNLqCfVGQ/LznbKOV/c+7b14tfr08E9/ozNcXlsp5xl7KtWbeLaK0DZhK+edw7ROGd+fyBOwrl5frFsj1zD20GAXWZdr4e1Mb1dSi7mPuXldkVZj3i6er0LOV7Ue7UIqGWyNaqwzmAx73G7PiUQwpnV3JNq7jPH7ZD1hlWgD7/fLWJyvsFvGozwuWccPfuk4pXkJ/qUiesyfb45b2WuLUVemvuVekfsWS4kWlWegZuW06vux8DpkAY6//loBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAOA/5SLjTnmFjM3Xm605ozODGBWLXtEHvS3gTywWZsZVa42FtWBIS9DGWDASpy2kD8gML7I4ltfZrscr9/ZdxPKkYXoaYXG6cJyPdJrKdPJ3ih4qNrGAWOI8rVzZtxOpoy5Fvwq+Hpm/DrC0sWAidshL/l9l7h+zcwsPve1F3hd7rs3dStVOXEkfsZVOlw8NL9wd6X/wKNAxOd82bnuTTrcrTQH7Ut9Y36XBd0+H6q4fuP+vn1eFbs9Wz7z/8nXqWdVk8cCmgjv9Hytnzj25rB0e+TD2fV4U+wc7bwheyEEAAA==
f_x86 H4sICCU/I2sAA2ZfeDg2ADv/6+0/dgYGRmYGBgYmIOYH4htARiuDAgMISAKxBxDHxwc4urtGuQb5M2AARkwhDAAy5wXYnBDXiBAs+gXQNED5rFDMBBWOjy9JrShBKEM3z4EZYh4/Ep8F2VwWhgZkbnx8aV55Zl5KfGZeWj4W8wKg5kUg8ZkYcANEePl4+nm7unjCzBJA8yeU3gDlMjKghqMJA0ODAFSdBZAyhvItgIQBNDwkgLhAAMKeAKQVgDQ3yI1obmJiwO9mfICPAWIuDxDrlxYX6edkJumnVOakQOWloe4QyXp4UnGRkW7nHBMF+5sxT42g+iB+kgJjEBuUzhhYjrJoMaBGuQbQfyBzHJhR7QfZawG1A+IHH1aQqXC3AHFwZXFJaq6ekx7QXZlJEH1qUPMzgAQHkNaE8gvQ0xmFINSj8+lx1z8gpuGB2MNgP8pA5ZBpJqjfHBgg2B/qTwc080DCPEBTBBCpgZjsNQpGwSgYBaNgFIyCUTAKRsEoGAVEAQUGSJ/SAMpH7nAwY6iGKYpnEALRTGBFB9iArPjcjPjUitTk0pLU+IzUxJTUIgbO3MTMPAZeBrACmHJ+RgG4PWJgPqLfrgDsOWMaEw82BgQAGKlZ4bAQAAA=
fat H4sICCU/I2sAA2ZhdADt3EtoE0EYB/DJJvUZzSpB6jteRIsmtUZb8eCqjbYorVaFIMqami2JTdqSpr7wUQUPxYveFEREES8Wi/SiogTEtyD1oFVR8YlFBa0HQcT6ze602W5rG1tBhf8PJrOzO/vtzGZ72PTbvf3j4hXGmGRjbCjVdsZkquQm+nDSOifTKVQW36SP0QwAAAAAAAAA/jv3vn38QTf+NrrxZxIVF5VWWjjAPPr28VSKqKjqqsXLA+sDZaU9Y9gyOA6P806PszYQXNvL/rJlB9HOEkUSq1U1qW1PprtZ4yl2I57L1HaY4zpYvbmpqnVV26JVYTVaVVHdS7xVIl7Q1JbYr6XP18rikhWBwuLOWLJlnqJuEk0b634e/YzVy6JfAVVzRbuAPnLF+cimUiMby4eo9lA9ko/RMiaJ9T3mvvAffHhc/kOQr6424YtFy33hHbGw2D5RjMO95cWtaSfzZjcc83sWPdrwJk/sZ8xpgl74Mr/OmOOaI4d1/8pn0Px4HMXe/fj8uAXiGMYcVmbxqF1jobJmR21Si3uXeGlc0XJjv+kifoQ+hlE9U7RrrNfZIK0ranhzI/CdL85Jbbyqz3GS2GauJTE3hRmlVMxTscTjq50URU5fDZn8eQEAAAAAAGTEw4x7ylzRNt9w2Hv07uyksrG8lvROqSG0pMYjqrZd21yX1NSIFgprCTY8HopWsVFM79DZ3WWTu44zTm+n79s9dOfcM4yqhwEAAAAAAAAAAAAAAAAAAIDe8fx/p/iXP//f/Bgq2fa/kP+vWHYQ7d/N/w+KPAK3qd0t9/038/9jlvz/2EDz/xXLPEV9U5y8X+b/K5b8f8WS/6+I/H/l7+b/3z/9aurWffmrT30pK3FHcgoHmv8f/EP5/5MoXq7YXzGySULlMU2tCSUjPq/XtywRimvbqhOVtUb/rucFFMvzAoqxfbJoN1E7O4MLvmMpa6EhlHW42AVaPpyyqw/6ejYgaHo2IJbpswHygL9WAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD4R3nYoN//39rf+/9b+3n/fzDD9/9/e+ZMUU+3aZhuWifpTcnBD8APsYmlH9nPYkxp8kj6o+CZ6Hx1gK1CDSXi8/2s7OsM7+fXb9vP+Std/jtT9r89Uld4bU/LQseEZzkHT7WfaNx79nyw+npbRcrxsKWlUioNZnXsat6188DjyweLGmadGez2eeGjr/NfPnn/4e6NedfH1o8Ycnzv87yXGy7t1hY0Pm3+1MYH+xNVAWdtyIEAAA==
libx.a H4sICCU/I2sAA2xpYnguYQBTtEksSs6w41I21DcyUEAAQ3NLcxMzU1MTYwUFUwNDoAhE2tDAwMzEREEBhCEggSs+Xi840tfF1U0h2D8oxNWFAQg4GCCgAMqOz03MzAPSQHsMjbDYY2yB3R4zIwu4PbkWZnr5UHPP/3r7j52BgZEZyGYEYhYg3gFiKEDkJYHYgpEBJyiA0jcYUfnsUMwM5cfHl6RWlCD0xceHuEaEYJrHj2QeC7IEC0MDMjc+Pjk/tyAxuSS+NK88My8lPt7HBVleAEpDvcHwghHiFg8miD+BgAnVvNSM+LSixNxU7O4zgNIOUJqDCeE3EOBmYMhANs8IiCUYYHZJQTHEUpB4ANQdCUyQeOUGiTGgAka4ftJBqEfn0+Ouf0BMwwOxh+Hi/AijUYAIzM6qIAbGCgFGAR52jglAVSpAMRkg3vAfAmDxw+DIJ9DG5MzLhupeNpDB/MimQxMsAC7IKuAgAwAA
libfx.dylib H4sICCU/I2sAA2xpYmZ4LmR5bGliAO3cTWgTQRQH8LebjQhGm0MRvwo5FZWSlKYFL4XFGkmxaLAFc1uraUo0zYYmpa0EDGhE0UtQC17EHKoH9aJW8aCkQr1qQAyISMGLPfQgFJUejDPZWTNug0S8/n/wmJ3ZmZeZYa8vb9ZXf3qIFGI2sdjG4o5KVCAvH6KdLL6wMIyRUHSENtKb990iVDFsGNmxmWxjmjPfspjYLvVVkmiUl7uGMZWaTqRiRiIVN5vkWxOLo1L/j3wO/Jzhep6hwaNHQocG7Vx68/ayYrWKCNtWFgdY7HCMB6Yyk4GkeXo0GUgmTvGIz/hjs6y13vcS5b0ifzdrgqLfrVu5VJEzolt5T7J2M2u38DHHWZx7+he7xe8U+xfmP68Fae77ijm59LXaw8Z8v/Puqgd/dvGutqTtZ41XyuOR7sG69yE3X23dg3UDw7OZ7NiE/6B8D50iT1icb5/o83NzHaKf5vfSwiFrA1RhV3m81kbP2XOx7DLe82V7xHu55fvk3x3/KR72N6Q7crrq51PYPsQGvH/9tAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFrmY9ElgpPLqjcUNivGxGgiVa9zJxctu8Ww/cDntymNen4fWfNt6588ZZZELo9vZ2NstqKRqvEEfGWMGqX7LLOe9qn1kvJW2H8hQHKR/auXtxZXr0VCkfSzH7cLuR4zP95fCl460fvNU8u8e9v58PyDR1Hz9Uq8rFUrlbPqsai7lnuSO1f48OJq+ErXvf99P+0vDXQ8He+b3354ceFGqVjdq98/c+Hu8EXz5tz1xx/7fgGlW+V1iEEAAA==
tiny_o_arm64 H4sICJI/I2sAA3Rpbnlfb19hcm02NAA7/+vtPx4GBkYGBgjBAsQ7QAwFBjCQBGILRgacIAJK32BE5bNDMTOUHx9fklpRgtAXHx/iGhGCaZ4OknlMQNqACeImINGArC4+PiWxJBGZ7+IY4ohpDgeUZmGCmIcLxMcn5+cWJCaXxJfmlWfmpcTH+7ggy1tAaQUoLcAE8VsAEzTw0Iw3AmIJBpicFBRDFIHEI4AMNiC9gwliJjfILJhboRiklg2Pm/GB/84MFx/wM+x8we+wk5OBYYImo8NODkZObhibAcgGqpl4gDn+GnI8wQA4/AQwg0wG4icfqN9sBYA0K5DPA6FtGSDibGJAmg8p3YCYfEDTDKB8ASgfFk9cID4zIpxBbuJH0g8KD34k9QzxxQzx6QzxaQw5JbkFRmDSEExCbAAAF9Fb/NgCAAA=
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
TOOLNAME=size

norm() {
	sed -e "s#/private/var/folders/[^ 	]*/d18probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/var/folders/[^ 	]*/d18probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/private/tmp/d18probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/tmp/d18probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#$T#@T@#g" \
		-e "s#[^ 	]*/$TOOLNAME#@TOOL@#g"
}

run_case() {
	_tag=$1
	_cmd=$2
	_side=$3
	_d=$T/$_tag-$_side
	mkdir -p "$_d"
	_oldifs=$IFS
	IFS=' '
	for _fx in $FIXTURES; do cp "$FIXDIR/$_fx" "$_d/"; done
	IFS=$_oldifs
	case $_side in
	host | host2) _bin=$HOSTBIN/$TOOLNAME ;;
	mine) _bin=$MINEBIN/$TOOLNAME/out/release/$TOOLNAME ;;
	*) _bin=$GUESTBIN/$TOOLNAME ;;
	esac
	(
		cd "$_d" || exit 1
		TOOL=$_bin sh -c "$_cmd" >stdout.txt 2>stderr.txt
		echo $? >rc.txt
	)
	_obs=$T/obs-$_tag-$_side.txt
	{
		echo "CASE $TOOLNAME/$_tag"
		echo "RC $(cat "$_d/rc.txt")"
		echo "OUT-BEGIN"
		norm <"$_d/stdout.txt"
		echo "OUT-END"
		echo "ERR-BEGIN"
		norm <"$_d/stderr.txt"
		echo "ERR-END"
	} >"$_obs"
}

CASES=
c() {
	CASES="$CASES
$1	$2"
}

cases() {
	c thin '$TOOL f_arm64'
	c thin-multi '$TOOL f_arm64 f_x86'
	c thin-multi-darwin '$TOOL -m f_arm64 f_x86'
	c thin-two-same '$TOOL f_arm64 f_arm64'
	c object '$TOOL tiny_o_arm64'
	c object-darwin '$TOOL -m tiny_o_arm64'
	c object-darwin-long '$TOOL -m -l tiny_o_arm64'
	c dylib '$TOOL libfx.dylib'
	c dylib-darwin-hex '$TOOL -m -x libfx.dylib'
	c fat '$TOOL fat'
	c fat-darwin '$TOOL -m fat'
	c fat-darwin-long '$TOOL -m -l fat'
	c fat-darwin-hex '$TOOL -m -x fat'
	c fat-x-berkeley '$TOOL -x fat'
	c fat-arch '$TOOL -arch arm64 fat'
	c fat-arch-x86 '$TOOL -arch x86_64 fat'
	c fat-arch-missing '$TOOL -arch i386 fat'
	c fat-arch-two '$TOOL -arch arm64 -arch i386 fat'
	c fat-arch-dup '$TOOL -arch arm64 -arch arm64 fat'
	c fat-arch-all '$TOOL -arch all fat'
	c fat-arch-darwin '$TOOL -m -arch x86_64 fat'
	c fat-two-files '$TOOL fat f_arm64'
	c all-flags '$TOOL -m -l -x fat'
	c archive '$TOOL libx.a'
	c archive-darwin '$TOOL -m libx.a'
	c archive-arch '$TOOL -arch x86_64 libx.a'
	c archive-arch-missing '$TOOL -arch arm64 libx.a'
	c archive-arch-two '$TOOL -arch arm64 -arch x86_64 libx.a'
	c archive-arch-all '$TOOL -arch all libx.a'
	c archive-two '$TOOL libx.a libx.a'
	c text 'printf "hello\n" >t.txt && $TOOL t.txt'
	c text-darwin 'printf "hello\n" >t.txt && $TOOL -m t.txt'
	c empty ': >empty && $TOOL empty'
	c trunc-header 'head -c 20 f_arm64 >trunc && $TOOL trunc'
	c trunc-28 'head -c 28 f_arm64 >trunc && $TOOL trunc'
	c trunc-cmds 'head -c 32 f_arm64 >trunc && $TOOL trunc'
	c trunc-cmds-100 'head -c 100 f_arm64 >trunc && $TOOL trunc'
	c dir '$TOOL .'
	c dir-darwin '$TOOL -m .'
	c missing '$TOOL nope'
	c noargs '$TOOL'
	c dashdash-file '$TOOL -- f_arm64'
	c dashdash-opt '$TOOL -- -m f_arm64'
	c dashdash-only '$TOOL --'
	c bad-flag '$TOOL -z f_arm64'
	c arch-noarg '$TOOL -arch'
	c arch-bogus '$TOOL -arch bogus fat'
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
	IFS='	' read -r _tag _cmd <<EOF
$_line
EOF
	case $MODE in
	host)
		run_case "$_tag" "$_cmd" host
		run_case "$_tag" "$_cmd" mine
		compare "$T/obs-$_tag-mine.txt" "$T/obs-$_tag-host.txt" "$TOOLNAME/$_tag-vs-host"
		if [ -f "$T/golden/${TOOLNAME}_${_tag}.txt" ]; then
			compare "$T/obs-$_tag-host.txt" "$T/golden/${TOOLNAME}_${_tag}.txt" "$TOOLNAME/$_tag-golden"
		fi
		;;
	guest)
		run_case "$_tag" "$_cmd" guest
		if [ -f "$T/golden/${TOOLNAME}_${_tag}.txt" ]; then
			compare "$T/obs-$_tag-guest.txt" "$T/golden/${TOOLNAME}_${_tag}.txt" "$TOOLNAME/$_tag"
		else
			fail "$TOOLNAME/$_tag" "no golden entry"
		fi
		;;
	golden)
		run_case "$_tag" "$_cmd" host
		run_case "$_tag" "$_cmd" host2
		compare "$T/obs-$_tag-host2.txt" "$T/obs-$_tag-host.txt" "$TOOLNAME/$_tag-deterministic"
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

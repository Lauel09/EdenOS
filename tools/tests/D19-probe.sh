#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
GOLDEN=${GOLDEN:-$REPO/tools/tests/D19-host.txt}
T=$(mktemp -d "${TMPDIR:-/tmp}/d19probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
FAILS=0
say() { echo "D19-$*"; }
fail() { say "CHECK-$1 FAIL ${2:-}"; FAILS=$((FAILS + 1)); }
pass() { say "CHECK-$1 PASS"; }

FIXDIR=$T/fixtures
mkdir -p "$FIXDIR"
FIXTURES="f_arm64 f_x86 fat libx.a libfx.dylib tiny_o_arm64 rich_arm64.o rich_x86_64.o librich.a librich_thin.a fatrich"
FIX_BLOBS='
f_arm64 H4sICCU/I2sAA2ZfYXJtNjQA7dxfSFNRHAfw3+426Y/lkhFm//YUJrGJzTR6uZUrJVFbPowITrNd2XCbMrfUsLTAh/Cl3uolAolekiR8iQh80YKEWA8VRQYmklRQ9hD4kJ1z75letyFSLz18P3A493d3zu/8ztlez14ufvtdSGQhTuFtG28lVqJBcolXtIO3Ot4Yaz560nfW52+iHJbcVzlEns96nhZfoCXPfDVrgoztsinyNWNJrSe5Miw7X8Bq5HOaYoVMbDRgDhlLxbsj8RCLxNs68uSLynwBU7wqX559GufVUN94yldbn8mlZu1T9s/l4Vlo9Tl6iQYcclwN7w7KuIbHFWTUUMJbp2o83+C9i/ebeWvOqkmhtWtey1Yy8vLfCHlSXQlPNNLqCfVGQ/LznbKOV/c+7b14tfr08E9/ozNcXlsp5xl7KtWbeLaK0DZhK+edw7ROGd+fyBOwrl5frFsj1zD20GAXWZdr4e1Mb1dSi7mPuXldkVZj3i6er0LOV7Ue7UIqGWyNaqwzmAx73G7PiUQwpnV3JNq7jPH7ZD1hlWgD7/fLWJyvsFvGozwuWccPfuk4pXkJ/qUiesyfb45b2WuLUVemvuVekfsWS4kWlWegZuW06vux8DpkAY6//loBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAOA/5SLjTnmFjM3Xm605ozODGBWLXtEHvS3gTywWZsZVa42FtWBIS9DGWDASpy2kD8gML7I4ltfZrscr9/ZdxPKkYXoaYXG6cJyPdJrKdPJ3ih4qNrGAWOI8rVzZtxOpoy5Fvwq+Hpm/DrC0sWAidshL/l9l7h+zcwsPve1F3hd7rs3dStVOXEkfsZVOlw8NL9wd6X/wKNAxOd82bnuTTrcrTQH7Ut9Y36XBd0+H6q4fuP+vn1eFbs9Wz7z/8nXqWdVk8cCmgjv9Hytnzj25rB0e+TD2fV4U+wc7bwheyEEAAA==
f_x86 H4sICCU/I2sAA2ZfeDg2ADv/6+0/dgYGRmYGBgYmIOYH4htARiuDAgMISAKxBxDHxwc4urtGuQb5M2AARkwhDAAy5wXYnBDXiBAs+gXQNED5rFDMBBWOjy9JrShBKEM3z4EZYh4/Ep8F2VwWhgZkbnx8aV55Zl5KfGZeWj4W8wKg5kUg8ZkYcANEePl4+nm7unjCzBJA8yeU3gDlMjKghqMJA0ODAFSdBZAyhvItgIQBNDwkgLhAAMKeAKQVgDQ3yI1obmJiwO9mfICPAWIuDxDrlxYX6edkJumnVOakQOWloe4QyXp4UnGRkW7nHBMF+5sxT42g+iB+kgJjEBuUzhhYjrJoMaBGuQbQfyBzHJhR7QfZawG1A+IHH1aQqXC3AHFwZXFJaq6ekx7QXZlJEH1qUPMzgAQHkNaE8gvQ0xmFINSj8+lx1z8gpuGB2MNgP8pA5ZBpJqjfHBgg2B/qTwc080DCPEBTBBCpgZjsNQpGwSgYBaNgFIyCUTAKRsEoGAVEAQUGSJ/SAMpH7nAwY6iGKYpnEALRTGBFB9iArPjcjPjUitTk0pLU+IzUxJTUIgbO3MTMPAZeBrACmHJ+RgG4PWJgPqLfrgDsOWMaEw82BgQAGKlZ4bAQAAA=
fat H4sICCU/I2sAA2ZhdADt3EtoE0EYB/DJJvUZzSpB6jteRIsmtUZb8eCqjbYorVaFIMqami2JTdqSpr7wUQUPxYveFEREES8Wi/SiogTEtyD1oFVR8YlFBa0HQcT6ze602W5rG1tBhf8PJrOzO/vtzGZ72PTbvf3j4hXGmGRjbCjVdsZkquQm+nDSOifTKVQW36SP0QwAAAAAAAAA/jv3vn38QTf+NrrxZxIVF5VWWjjAPPr28VSKqKjqqsXLA+sDZaU9Y9gyOA6P806PszYQXNvL/rJlB9HOEkUSq1U1qW1PprtZ4yl2I57L1HaY4zpYvbmpqnVV26JVYTVaVVHdS7xVIl7Q1JbYr6XP18rikhWBwuLOWLJlnqJuEk0b634e/YzVy6JfAVVzRbuAPnLF+cimUiMby4eo9lA9ko/RMiaJ9T3mvvAffHhc/kOQr6424YtFy33hHbGw2D5RjMO95cWtaSfzZjcc83sWPdrwJk/sZ8xpgl74Mr/OmOOaI4d1/8pn0Px4HMXe/fj8uAXiGMYcVmbxqF1jobJmR21Si3uXeGlc0XJjv+kifoQ+hlE9U7RrrNfZIK0ranhzI/CdL85Jbbyqz3GS2GauJTE3hRmlVMxTscTjq50URU5fDZn8eQEAAAAAAGTEw4x7ylzRNt9w2Hv07uyksrG8lvROqSG0pMYjqrZd21yX1NSIFgprCTY8HopWsVFM79DZ3WWTu44zTm+n79s9dOfcM4yqhwEAAAAAAAAAAAAAAAAAAIDe8fx/p/iXP//f/Bgq2fa/kP+vWHYQ7d/N/w+KPAK3qd0t9/038/9jlvz/2EDz/xXLPEV9U5y8X+b/K5b8f8WS/6+I/H/l7+b/3z/9aurWffmrT30pK3FHcgoHmv8f/EP5/5MoXq7YXzGySULlMU2tCSUjPq/XtywRimvbqhOVtUb/rucFFMvzAoqxfbJoN1E7O4MLvmMpa6EhlHW42AVaPpyyqw/6ejYgaHo2IJbpswHygL9WAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD4R3nYoN//39rf+/9b+3n/fzDD9/9/e+ZMUU+3aZhuWifpTcnBD8APsYmlH9nPYkxp8kj6o+CZ6Hx1gK1CDSXi8/2s7OsM7+fXb9vP+Std/jtT9r89Uld4bU/LQseEZzkHT7WfaNx79nyw+npbRcrxsKWlUioNZnXsat6188DjyweLGmadGez2eeGjr/NfPnn/4e6NedfH1o8Ycnzv87yXGy7t1hY0Pm3+1MYH+xNVAWdtyIEAAA==
libx.a H4sICCU/I2sAA2xpYnguYQBTtEksSs6w41I21DcyUEAAQ3NLcxMzU1MTYwUFUwNDoAhE2tDAwMzEREEBhCEggSs+Xi840tfF1U0h2D8oxNWFAQg4GCCgAMqOz03MzAPSQHsMjbDYY2yB3R4zIwu4PbkWZnr5UHPP/3r7j52BgZEZyGYEYhYg3gFiKEDkJYHYgpEBJyiA0jcYUfnsUMwM5cfHl6RWlCD0xceHuEaEYJrHj2QeC7IEC0MDMjc+Pjk/tyAxuSS+NK88My8lPt7HBVleAEpDvcHwghHiFg8miD+BgAnVvNSM+LSixNxU7O4zgNIOUJqDCeE3EOBmYMhANs8IiCUYYHZJQTHEUpB4ANQdCUyQeOUGiTGgAka4ftJBqEfn0+Ouf0BMwwOxh+Hi/AijUYAIzM6qIAbGCgFGAR52jglAVSpAMRkg3vAfAmDxw+DIJ9DG5MzLhupeNpDB/MimQxMsAC7IKuAgAwAA
libfx.dylib H4sICCU/I2sAA2xpYmZ4LmR5bGliAO3cTWgTQRQH8LebjQhGm0MRvwo5FZWSlKYFL4XFGkmxaLAFc1uraUo0zYYmpa0EDGhE0UtQC17EHKoH9aJW8aCkQr1qQAyISMGLPfQgFJUejDPZWTNug0S8/n/wmJ3ZmZeZYa8vb9ZXf3qIFGI2sdjG4o5KVCAvH6KdLL6wMIyRUHSENtKb990iVDFsGNmxmWxjmjPfspjYLvVVkmiUl7uGMZWaTqRiRiIVN5vkWxOLo1L/j3wO/Jzhep6hwaNHQocG7Vx68/ayYrWKCNtWFgdY7HCMB6Yyk4GkeXo0GUgmTvGIz/hjs6y13vcS5b0ifzdrgqLfrVu5VJEzolt5T7J2M2u38DHHWZx7+he7xe8U+xfmP68Fae77ijm59LXaw8Z8v/Puqgd/dvGutqTtZ41XyuOR7sG69yE3X23dg3UDw7OZ7NiE/6B8D50iT1icb5/o83NzHaKf5vfSwiFrA1RhV3m81kbP2XOx7DLe82V7xHu55fvk3x3/KR72N6Q7crrq51PYPsQGvH/9tAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAFrmY9ElgpPLqjcUNivGxGgiVa9zJxctu8Ww/cDntymNen4fWfNt6588ZZZELo9vZ2NstqKRqvEEfGWMGqX7LLOe9qn1kvJW2H8hQHKR/auXtxZXr0VCkfSzH7cLuR4zP95fCl460fvNU8u8e9v58PyDR1Hz9Uq8rFUrlbPqsai7lnuSO1f48OJq+ErXvf99P+0vDXQ8He+b3354ceFGqVjdq98/c+Hu8EXz5tz1xx/7fgGlW+V1iEEAAA==
tiny_o_arm64 H4sICJI/I2sAA3Rpbnlfb19hcm02NAA7/+vtPx4GBkYGBgjBAsQ7QAwFBjCQBGILRgacIAJK32BE5bNDMTOUHx9fklpRgtAXHx/iGhGCaZ4OknlMQNqACeImINGArC4+PiWxJBGZ7+IY4ohpDgeUZmGCmIcLxMcn5+cWJCaXxJfmlWfmpcTH+7ggy1tAaQUoLcAE8VsAEzTw0Iw3AmIJBpicFBRDFIHEI4AMNiC9gwliJjfILJhboRiklg2Pm/GB/84MFx/wM+x8we+wk5OBYYImo8NODkZObhibAcgGqpl4gDn+GnI8wQA4/AQwg0wG4icfqN9sBYA0K5DPA6FtGSDibGJAmg8p3YCYfEDTDKB8ASgfFk9cID4zIpxBbuJH0g8KD34k9QzxxQzx6QzxaQw5JbkFRmDSEExCbAAAF9Fb/NgCAAA=
rich_arm64.o H4sICLdXI2sAA3JpY2hfYXJtNjQubwA7/+vtPx4GBkYGBgjBAsQcTAxwIAnEHYwMOIEMlNaA6hGB8tmhmAXKj48vSa0oQeiLjw9xjQjBNI8HzTw4YGFoQObGx6ckliQi810cQxwxzYHZb4JuHhqIj08qLkbho5oH8xcHDv3oQRQfn5yfV1yCxEf1rwCa+ywIuM8IiCXg9kjBxZmg4g5ABi/IXGYGhglAmhuIA5DsAGE2IOYCYmb8VmEFB5jjr8EwyA3sUPFWIOZD8nw9iM+ECP9KEJ8ZEX6gMOZjQfjfAYj5kfjqID6S+jQQH8k8kFX8SPaB0qc8IyJe+MDyDfBw9YboYYbJhzOgxpUxmO+AEIhPz8lPSsyBJNf48tTEbCizoCizLLEkFcqDqgIlGoiiotS0+LQ8Bki0xxdX5oKYubn5eRB2aV5KalpmXmoKhAvVDk7DOSW5BcZg0ghMGoJJA4hzAEsrv3CgAwAA
rich_x86_64.o H4sICLdXI2sAA3JpY2hfeDg2XzY0Lm8AO//r7T92BgZGZgYgAcQsQMzBxAAHkkDcwciAEwhDaQ2oHm4onx2KWaD8+PiS1IoShL74+BDXiBBM85jRzIMDFoYGZG58fEpiSSIy38UxxBHTHJj92ujmoYH4+KTiYhQ+qnkwf3Hg0I8eRPHxyfl5xSVIfFT/sqO5T5+A+4yAWAJujxRcnAkqbgFkcALpE0C6AureADQz2KCYmYF0cPjwYUYkZzM4ADE/C0JAHcRnRoRTGojPhLALpJkfKZBA6UqeEeJ+EOADyzfAw9EboocZFt7hDKhhbAzmOyAE4tNz8pMScyDJLL48NTEbyiwoyixLLEmF8qCqQJENUVSUmhaflscAia744spcEDM3Nz8Pwi7NS0lNy8xLTYFwodoRaQ8AOeHwGkADAAA=
librich.a H4sICLdXI2sAA2xpYnJpY2guYQDtVM2L00AUf/lwu3a1Kyj4gWBFwQVhN0nTNguiXWi9iLi4BfU0m21Tt9gkJY3aPbkXwaN/jwcRehEvevLsP+A/4GFxPpNJ1iC2XgQfvHnzm483897M+306evceAFQF4BQwMQD0L9hqeKxELMAJbPQx6V+95Ua9/dvla+aGZVRTMZubTbvp1GpWtVo3TDzCpk3DaNg2tvUGX7lbRmh958n9dududefBw26nzQ+l8g3rCrfnub3OrcntHW63saJeGExiNDnwAT0dhXvuCO1NJkm/78ZuAmJvGgMaR8MXbuxx9NJzn7Euk6K4TOPXcW3aThJXNOztIzfyG/Z6yN3B5x/fj3BiFdInjY51WYVELmJ9o0ChXOZ2je85x3GJq84xkoOguNt53D3uTzzympqb0OFQhoilTsLtre7WcT/ifDvvLyeIPkuxPxHXcsH+fIoQe3gJZ+M9k7uf85v7WVgvJOdcSsZVPt7CndPEL66Gt8D+6LZ0BtElrGWgBfPH8kFDX4WSO5T4+GusFSn4VwSraf4PCNbS/JEcV/Q0/hbWVQnfIFhaPyBY8keOWpXOI//zipK+S4XOHyZ5vcf2aGL+EWTfqkZxKx3IFmNafrm6lGuZLoq8ARoEmXrvhb4fBqz/POh7g2Hg9TNUQP/wKPbHNdpatDVpywnnP59l43LqVpbPpk4DSYRG+Az/TUWD+fjsLLeCf1Y4npfPRK0tymdaso3JzQX5TMT1t/hM8IG438aCfEb48CS2H7GdQpbPhCxxnYfPZrOZTGMJD4kBwUMiT4KHxFlFPCTCFjwklvwDPETlJ5ar9VNwCQAA
librich_thin.a H4sICL1XI2sAA2xpYnJpY2hfdGhpbi5hAFO0SSxKzrDjKspMzohPLMo1M9HLVwACQ3NLcxNzC2NDAwUFUwNDoIiRAVjcwMDMxERBwdLIQgECErjO/3r7j4eBgZGBAUKwADEHEwMcSAJxByMDTiADpTWgekSgfHYoZoHy4+NLUitKEPri40NcI0IwzeNBMw8OWBgakLnx8SmJJYnIfBfHEEdMc2D2m6Cbhwbi45OKi1H4qObB/MWBQz96EMXHJ+fnFZcg8VH9K4DmPgsC7jMCYgm4PVJwcSaouAOQwQsyl5mBYQKQ5gbiACQ7QJgNiLmAmBm/VVjBAeb4azAMcgM7VLwViPmQPF8P4jMhwr8SxGdGhB8ojPlYEP53AGJ+JL46iI+kPg3ERzIPZBU/kn2g9CnPiIgXPrB8AzxcvSF6mGHy4QyocWUM5jsgBOLTc/KTEnMgyTW+PDUxG8osKMosSyxJhfKgqkCJBqKoKDUtPi2PARLt8cWVuSBmbm5+HoRdmpeSmpaZl5oC4UK1g9NwTklugTGYNAKThmDSAOIcAGj4XfTkAwAA
fatrich H4sICLdXI2sAA2ZhdHJpY2gA7dw9bxMxGMDx515ECoQUCQZASIwgMQBth46pBBMLQyTYrCu5oIrkUjUHtBNdkBj5CHwOBoSUBbGw8S34AgwV9tm+typCTbMg/X+Sz36cs+Pz3fr4x8mXryISBiIdXUcifVOZS0/3daVwbPo+mz4BAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAr9/PP75OOSBDpdqBLrMtaWP1+U5ePweLx11x9z4257OKOK7GLlcrTw7wap9TgyYvB6fmi1nyluDiEoDZ+mORJPX68M9g5PY////vt+VqU2p3NGnFzPv9cawvGt7dIqZfTbJbX4ubzdlrre/CP9W3ocqP8n1tlf+j6t3Xjoq6/6/rQrfdZa44LrkRydvP5PKgtuzglYj2uOu6aOKr2aWTisPovM3i9tknmu7oT2PUbveL343Ifn9oxkd/v59Lc480i7lcd6tV4upuM7Wem3qXJa9fcP9h7m+Spi9xd5mXbmw7SkRplYl+Xmh1NTHMymWa2/SYbpqO9LB3a0A1vfnsAAAAAAAAAAAAAAAAAAAAAAAAAAAAAsAom/7/rUquXyf+/7Wqfr3/dxcvm/3db85XOmP/fLYdZW+fM//fPtar8/6ut9W2fM/+/rxtXzLyRyCdp5v/Hrpjc/0uyXP7/t0j98qV+EMAHXXq1h39v4rDa/yMTR9X+mT3uxdXz98WeI+Bjf46Av9+fI+DnW3SOgH8v/hwBv6//wTkC43yyv1lcN4rro+L60C7nL3V4mJaggwAA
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
TOOLNAME=nm

norm() {
	sed -e "s#/private/var/folders/[^ 	]*/d19probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/var/folders/[^ 	]*/d19probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/private/tmp/d19probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/tmp/d19probe\.[A-Za-z0-9]*#@T@#g" \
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
	c bsd '$TOOL f_arm64'
	c darwin '$TOOL -m f_arm64'
	c posix '$TOOL -P f_arm64'
	c just '$TOOL -j f_arm64'
	c hex '$TOOL -x f_arm64'
	c undef '$TOOL -u f_arm64'
	c defined '$TOOL -U f_arm64'
	c ext '$TOOL -g f_arm64'
	c dbg '$TOOL -a f_arm64'
	c weak '$TOOL -W f_arm64'
	c sec '$TOOL -s __TEXT __text f_arm64'
	c secbad '$TOOL -s __TEXT f_arm64'
	c num '$TOOL -n f_arm64'
	c nosort '$TOOL -p f_arm64'
	c rev '$TOOL -r f_arm64'
	c numrev '$TOOL -n -r f_arm64'
	c dec '$TOOL -t d f_arm64'
	c oct '$TOOL -t o f_arm64'
	c afile '$TOOL -A f_arm64'
	c ofile '$TOOL -o f_arm64'
	c size '$TOOL -S f_arm64'
	c sizesort '$TOOL --size-sort f_arm64'
	c fmtlong '$TOOL --format=darwin f_arm64'
	c port '$TOOL --portability f_arm64'
	c Xx '$TOOL -X 16 f_arm64'
	c archarm '$TOOL -arch arm64 fat'
	c archx86 '$TOOL -arch x86_64 fat'
	c archall '$TOOL -arch all fat'
	c archbad '$TOOL -arch bogus fat'
	c archivarm '$TOOL -arch arm64 libx.a'
	c multi '$TOOL f_arm64 f_x86'
	c multiA '$TOOL -A f_arm64 f_x86'
	c multidarwin '$TOOL -m f_arm64 fat'
	c dylib '$TOOL libfx.dylib'
	c dylibm '$TOOL -m libfx.dylib'
	c obj '$TOOL tiny_o_arm64'
	c objm '$TOOL -m tiny_o_arm64'
	c fatm '$TOOL -m fat'
	c fatx '$TOOL -x fat'
	c archx '$TOOL -x fat'
	c ar '$TOOL libx.a'
	c arA '$TOOL -A libx.a'
	c text 'printf "hello\n" >t.txt && $TOOL t.txt'
	c empty ': >empty && $TOOL empty'
	c trunc 'head -c 20 f_arm64 >trunc && $TOOL trunc'
	c missing '$TOOL nope'
	c dir '$TOOL .'
	c noargs '$TOOL'
	c badflag '$TOOL -z f_arm64'
	c fnoarg '$TOOL -f'
	c tmissing '$TOOL -t'
	c archmissing '$TOOL -arch'
	c fmtmissing '$TOOL --format'
	c tbad '$TOOL -t q f_arm64'
	c dashdash '$TOOL -- f_arm64'
	c dashdashopt '$TOOL -- -m f_arm64'
	c rich '$TOOL rich_arm64.o'
	c richm '$TOOL -m rich_arm64.o'
	c richx86 '$TOOL rich_x86_64.o'
	c richx86m '$TOOL -m rich_x86_64.o'
	c rich-undef '$TOOL -u rich_arm64.o'
	c rich-defined '$TOOL -U rich_arm64.o'
	c richg '$TOOL -g rich_arm64.o'
	c richW '$TOOL -W rich_arm64.o'
	c richhex '$TOOL -x rich_arm64.o'
	c richP '$TOOL -P rich_arm64.o'
	c richj '$TOOL -j rich_arm64.o'
	c richn '$TOOL -n rich_arm64.o'
	c richr '$TOOL -r rich_arm64.o'
	c richS '$TOOL -S rich_arm64.o'
	c richss '$TOOL --size-sort rich_arm64.o'
	c richd '$TOOL -t d rich_arm64.o'
	c richsec '$TOOL -s __TEXT __const rich_arm64.o'
	c richsec2 '$TOOL -s __DATA __bss rich_arm64.o'
	c richsec3 '$TOOL -s __TEXT __nope rich_arm64.o'
	c fatrich '$TOOL fatrich'
	c fatrichm '$TOOL -m fatrich'
	c fatrichall '$TOOL -arch all fatrich'
	c fatrichx '$TOOL -arch x86_64 fatrich'
	c fatrich-arm64 '$TOOL -arch arm64 fatrich'
	c fatrich2 '$TOOL -arch arm64 -arch x86_64 fatrich'
	c fatrich-file-name '$TOOL -A -arch all fatrich'
	c fatrichm2 '$TOOL -m -arch all fatrich'
	c librich '$TOOL librich.a'
	c librichm '$TOOL -m librich.a'
	c librich-arm64 '$TOOL -arch arm64 librich.a'
	c librichx '$TOOL -arch x86_64 librich.a'
	c librichall '$TOOL -arch all librich.a'
	c librich-file-name '$TOOL -A librich.a'
	c librichthin '$TOOL librich_thin.a'
	c librichthinm '$TOOL -m librich_thin.a'
	c librichthin_arch '$TOOL -arch arm64 librich_thin.a'
	c librichthin_archx '$TOOL -arch x86_64 librich_thin.a'
	c multi2 '$TOOL rich_arm64.o rich_x86_64.o'
	c multi2m '$TOOL -m rich_arm64.o rich_x86_64.o'
	c multithinfat '$TOOL -m rich_arm64.o fatrich'
	c Sarchive '$TOOL -S libx.a f_arm64'
	c Sfile '$TOOL -S f_arm64 librich_thin.a'
	c Sfat '$TOOL -S fatrich'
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

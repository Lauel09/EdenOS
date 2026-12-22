#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
MODE=${1:-host}
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
GOLDEN=${GOLDEN:-$REPO/tools/tests/D22-host.txt}
if [ ! -f "$GOLDEN" ]; then
	for _g in /usr/local/share/D22-host.txt "$REPO/share/D22-host.txt" "$REPO/tools/tests/D22-host.txt"; do
		[ -f "$_g" ] && { GOLDEN=$_g; break; }
	done
fi
T=$(mktemp -d "${TMPDIR:-/tmp}/d22probe.XXXXXX")
trap 'rm -rf "$T"' EXIT
FAILS=0
say() { echo "D22-$*"; }
fail() { say "CHECK-$1 FAIL ${2:-}"; FAILS=$((FAILS + 1)); }
pass() { say "CHECK-$1 PASS"; }

FIXDIR=$T/fixtures
mkdir -p "$FIXDIR"
FIXTURES="exe_arm64 lib_arm64.dylib fatexe fatarch.a lib.a thinarm.a rich_arm64.o rich_x86_64.o unknown_lc.o patched_ppc.o patched_i386.o rpath.dylib weak.dylib trunc empty"
FIX_BLOBS='
exe_arm64 H4sICKVpI2sCA2V4ZV9hcm02NADt3W9ojVEcB/Df89y7rhm711qaf5kXk2ltYmkK3YuLZdnalm5eOO48Fxd3q+2OYfGMFJEooZSVFAov5MWukitRyp/2BkkYytSMF0otc/3O8xzz7LqaSN58P3U69zzPOb/zO+d5npfbeTjw/usYIo2YzmUcF9NFtI8K5SWawGU5FyFqAsuCq4O11fQTjUYm4/RaceqDofoM4/1pA1Q7SxVdXRYiHmmL/+iWHi/psuOFHG3dGddNprMpRGvjtmijIaKN65syxCtw2/HWOtr6COs8acVZEqgPDF/PsHWm1S5VtKG8jHA87Mwzc7xRjvZIednPsapy5YrgksrvazTT8lK7c17/8Wycz7ece/hUvwqu5qh2hWnHl8MKuOw37ef2hOtZXOdwqaHhMd3q2f6JXC7yDeV3l8paW5rLtkQbyoztWwx1f5LK43PN6N4ez+zFp4xn1+rOtk2ercbZa5poFU3tPblvu2dy5XPMM4PXJ+P0uYbPL+etUHPYW1WVJaMO5cKlbntLPBIrXVTKeUUb7HHTVXzTtJ9dsWrvV/s+RbV9Hfwe/caHlVpM3S+9lOjJoUSv1594l+NPjNKyczjukeIsf4L4N/c5mnSJR6m91D24U7swyO0bt6Z28dqOkOZPBMis7U+lTgzuDFzgPlZfOfVkNYez1tU35VevjPweMn2+LmuPdMpXu1MiN8dnNdwEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAZeUj97TMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA/FeFZJ3rbhXJeez4Lw/r1oR1Vrl1oreLkh7uaZoa/+zz8CgR2ygibZF1rfGI2BgJG5Fmyg4bBo3dsJXyYuFoo3VwOkt6Sqy6iEuui0f67fllWK/mG8pnvNW2zx6XbXm+u1f+4wLVf6q636fuF5LIkIOQOQjOQVg5iJat6csaeD4myRGOO7Yhn69xOtoe0t0yMZmaPM09pO5nE3X4CnXrSPjf8X2cxsmJcHNsbjm9KugyLs9bsbanSju0a1XpjaWnix4XLDzwur3zbO/N6bWXL+2+eCXUdOfd+qT7cXf3Zr06lJVqv9q+Y9/T6weXHyg597f3Z016cPzix3ETnjXci8X6P3QUbz72Jf/R4bz3U85sejv2U96/nr+460Xi/q6mNU87p9W8uVtUHaxccK/85vyDXwfun+t/6a0l+gaYeocpqIIAAA==
lib_arm64.dylib H4sICKRpI2sCA2xpYl9hcm02NC5keWxpYgDt3V9IU1EcB/Df3R//MOdMhDSThCiyrEaJ+WAw+wP9kQrzYQ/CbWNaKzeXTss/0Y2QiiKKpD/QQ/lQCBpRPbQwUqIgCGtEBhH9gSAXqRHVg6TrnHvP7LYmhRG9fD9wuPd37tnv/Nt93M6jseGJNCKJmCRWbKwsMBK1UwavohxWhliR5cq1zkr6lSNxbBbFIKplOVi9N/ijWXy+HUbt6tTFBn1eEyn6UJYb/Xu8fo/s9dfUJcjXJ/Jt08UGmhqf51k1z5qyyrIE85viahRFmhyXxxV06ceZOF+KLv7duNapecrXb9q4ds362ByVuPGIOCCSSboxcVa+r6xkx9XXet2yq95XXLTE08zuqYhlyhD5SthluYhLWGwX+8lzBBS+JURXFS22sLKFfu7bSFqb6cgV/VT1WK/UrFxxvWtf8OL1qomKZawuf3IOs9QS64tM90wL2SVDlyeNtHlkT34Xy83800sbG+qXsgnzsrW5IVjtW7JKLIFqvsizQ9H2qkDEAbHOeSJ+zOIL0u/nE11N4dc2Cr2xUGjI5ghFLI5QipRqYXlPFJgdIWL3rM3JPqM8GD1I4fFWqWucxXfuzrnJ9u0ESY5QGSkVI9HomfHWsi7WRm3Lu54t+tBfDeIdcoivSOx9iH9djeoaGShLrE4hX5wMNZju1gEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAwDQlk/jtNAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAD8V/mkne1uF7H+OPMp/xtAktWz6VmDoSQykaJI7LYjmVW4PB5K3d5E6T6X109ZWvOhpEL1OoOVdJbU5NDq+UHjNkk7q5zj/0dg4/fiuUU87zDGxirz/DLLL6v55YYm/bDGXqb1scGd100ji9WxbqTDZDDxDtWj0VlxiuepRMrjfIN6VPyfiH2Oar1u2VXvKy4SB8cn93Z+OPT06+JSGp3nTknq7xh7/3bDI2vqXHtm26dTkXDP/u5rzrr7kZo+07NweJdhs9McbbvR1tL+/PbRdUcKL//tc3vuwOnujzNyXrgf+nwjowcKdnV8yxo8njmc17nznfVz5r/uf/etcwse5La0fEkPBHpLm/ovVB27+OpJZGTmokWll0rKB/iafQdPM/SJcIIAAA==
fatexe H4sICNxrI2sCA2ZhdGV4ZQDt3W1MHEUYB/DZ2yMH8nIHwUptK9sPNGIINBUNJtYstqeQohCKhpjU6dHdlrM9MHAgtViXYpMSjKmJqSZGm5gmtEntB+MHrontEXyJprXwwdZgo8WXSBOKfDCRIHDO7A6wt14pYJuq/f+SuWVud599ZodrsrdP2a9mTp8hhLgkQjxsKRPiY4u1yewljb2XRkwqaweOs5cMAgAAAAAAAAD/ORcmr82wC39J5l8CEOvq/0XWOUgUc/1K1spYo7Sq9En/c/7qyr/HkBZxHB5nxIxT46+tSbC/z7GD6CeJ5hJvUxrW28LzmznjDchWPL+t77bHdRPD3qW0peGlYINGgw07GxPEy3Fb8WptfdcNxvmOGWdzaU1p/HjixulYyqJJc3lpgXDAnmfieMm2/o3ysuaxovzpLf7N5bNjVBx5WdNOkqX5ubHPbzEhhk9sV8IWD4p+iWLF5znksHZIsebtW7Zcz5aprFWR+JhuMbfLkSFS5V9QFbU0NxXtCdYVaXv3aGL9KpGH56mhh4IXSvp6Mr7LfC9/4psNYj9rTPeaTRLnnrg/cz/g+FW8n42PxxmX44/Pj1sijmGd94okHnUuF9a27m0O66HCxwtZXsE6a791Ir6hWHOXL/qHlJvzeX6mrOuXrlemulomuv1Tsn9CTrqPpbqt35v72tz6ss5R3xf+Kd7t3vgnm5kzfAQjfbFYrKzzU9+2fnF+VouY9qVLfKZUYrW7xYdLdeQhm+dIYmOTlvLPBAAAAAAA3EKe2WsfAAAAAAAAAPhfU4h5X9dsnP1Gnft6O0nUui/IbwjKZMDDXgyFvYx72E40VE/1Nn1HS1in9XpA05tISkDTSPquVpIVCgQbyD0izIBHMZd5rGXwe/XivjYP65V8c/msMPvz9/f5/V0v/+JCbJ8r1o+L9QqhCZKgPAnKkqBmErS5FbMPAAAAAAAAdwJe/58mLvn5NXcma8btqP9XHTuI/lLr/6NyfL0+78fVxS+z/n+7rb+s+n/VMU7Hcsn1/6qj/l9dZv2/4chLnJ3jrvm5SVj/bzjq/w1H/b8h6v+N21v//0fVXSPDng2b3tUun956rG31cuv/R292/b/hqP8X532N6Ps62O/RIj5YsU1k8IqXRIZTSWTEq0aupqqRZCkllcU9nJ+kRgj7mW3zZlSmF2OdZHB6n3RimvXP9uf2srEdJpIaKSVG9Vgs9vb0vtITbBtz24Xq/6O2+v+cBev/XSRbnJ0CYv5nABdZ4CtFAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAIA7Hf7+PwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAMC/g0LM57qbjbM/dvy6D+uWqPmscvOJ3jKJetiWhiGxH0c9bC8aqqd6m76jJazTej2g6U0kJaBpJH1XK8kKBYIN5oPTmainwFzmsZYhsz1V6/g8rFfyzeWzwuxbzx7nff58dy//wwVi+1yxflSsVwhNkAPlOVCWAzVzoM2tzmFNfp8WZRGO2E5DNnuPpSMdIC43T4ynxp/mXivWpxDS4VNc5iPhF2N2P4klRwNNoYeLyY85vdqpR7ZsH66QXt//bOHZJ97Pu5TzWNdP7UePjfStqz714asnP6pt/Pzqzqj70uDgbldlbVKs/eP2lw8OfdJd1lXQ80/Xr1/19ZGT45krL9edC4XGfuvI3/3WVPbFN7KurfnghV/Tf8+61cfP7/0hcn5/4/NDR9dW/fxlXqW/fOO54r5Hu2cmz/eMXfFWE/IXoJc3ZajCAAA=
fatarch.a H4sICEdvI2sCA2ZhdGFyY2guYQDVVc1rE1EQn92NbdrUJkgPWixd0UKFtmZDTLfYSkKzsoeIoY1QwfK6JNUUTFtiWoNFKFSkpZcI/gG99uax8VCFCoIX6UU86kGooPdS+uG8fW+T3XzUWk8OzJs3b2Zndmfm/fbj4ZtNABAFgBZg5AdwySglPGukEvU4cp7uLw0a2WT6ZvNl5VrAL5dJ6R/oD6qBgUC/LF/3K3jCzIrfHwoGZTmkWp4TzYT0jd67HdVuyaN3RhJalCY9z5MvI5/hsolLHzIxUikgD+eBZIypaYB6+ZVQ7fxqyF/Kn51KpomRzYSCfTM8LXza+3WIBRDoni4u5A26kZn9ArIqQF1a4/KL4NQboVREkwjJTeZz5ecISWhjiep4Y7Z4Isq8yOqCL7Zo9yMkZeQMux6NJCLVcdxWc0UWrx4RkpzJzBrJHJmbfjI1nSIkFrXbJ7gMc6mK7NvWynEd4QO8t6ws7ZyZEz1/LbL6yBikG6UHOc6fdXGWeA1PQ0fDsP3VC8VvHijueMPFH55w0S00eXC2CleFcBFwjz4v30nk89ESbB8sCOsHqL/d6tzAmhUAfSKwOIKhXh0sRNbRx/S195RSD5iDWlXaHqd0Vdp1dtgbZnMfG2Ry6CKrWYzXbkhmsoHPZwPVW23zSLetmP0+19u5bvW/jepSuX9eyrbn6Wx5bf5N3N5TGozH87b7Z17HR7nMbMBcFXNF4ID/FR8GgqoTH/JqiNgAguID9lyQbPjgFp34sHwMPuxy2S06dQsfXH+JD5otnovfH+kU+KBX4MPsP+JDvAIf8hwfVKk2PhAymSYPskZmsvb3FrhMc7khOu+dp2w6Ed7oEqvXssR0O94InKVaF/WEdFdf+b7ybH9lbndV25e0XckE7fEtb+fzkl1f+un7oO1TdXWIrpv07XbMdiy9941vVfwzbPNfNWF8/KCrjr3N+ranIyDkfYKvpdFdQK8reEYxJn7EyLpfEGn1vRCHzzZwlfrRBuvcr6uO3w2WvFdhte44x447KnHLwqnYH3BIr8Ah+RgcovQbnJANOcgIAAA=
lib.a H4sICKppI2sCA2xpYi5hANVVzWsTURCf3Y1t2tQmSA9aLF3RQoW2ZkNMt9hKQrOyh4ihjVDB8rok1RRMW2Jag0UoVKSllwj+Ab325rHxUIUKghfpRTzqQaig91L64bx9b5PdfNRaTw7MmzdvZmd2Z+b99uPhm00AEAWAFmDkB3DJKCU8a6QS9Thynu4vDRrZZPpm82XlWsAvl0npH+gPqoGBQL8sX/creMLMit8fCgZlOaRanhPNhPSN3rsd1W7Jo3dGElqUJj3Pky8jn+GyiUsfMjFSKSAP54FkjKlpgHr5lVDt/GrIX8qfnUqmiZHNhIJ9MzwtfNr7dYgFEOieLi7kDbqRmf0CsipAXVrj8ovg1BuhVESTCMlN5nPl5whJaGOJ6nhjtngiyrzI6oIvtmj3IyRl5Ay7Ho0kItVx3FZzRRavHhGSnMnMGskcmZt+MjWdIiQWtdsnuAxzqYrs29bKcR3hA7y3rCztnJkTPX8tsvrIGKQbpQc5zp91cZZ4DU9DR8Ow/dULxW8eKO54w8UfnnDRLTR5cLYKV4VwEXCPPi/fSeTz0RJsHywI6weov93q3MCaFQB9IrA4gqFeHSxE1tHH9LX3lFIPmINaVdoep3RV2nV22Btmcx8bZHLoIqtZjNduSGaygc9nA9VbbfNIt62Y/T7X27lu9b+N6lK5f17KtufpbHlt/k3c3lMajMfztvtnXsdHucxswFwVc0XggP8VHwaCqhMf8mqI2ACC4gP2XJBs+OAWnfiwfAw+7HLZLTp1Cx9cf4kPmi2ei98f6RT4oFfgw+w/4kO8Ah/yHB9UqTY+EDKZJg+yRmay9vcWuExzuSE6752nbDoR3ugSq9eyxHQ73gicpVoX9YR0V1/5vvJsf2Vud1Xbl7RdyQTt8S1v5/OSXV/66fug7VN1dYium/Ttdsx2LL33jW9V/DNs8181YXz8oKuOvc36tqcjIOR9gq+l0V1Aryt4RjEmfsTIul8QafW9EIfPNnCV+tEG69yvq47fDZa8V2G17jjHjjsqccvCqdgfcEivwCH5GByi9BuckA05yAgAAA==
thinarm.a H4sICEdvI2sCA3RoaW5hcm0uYQBTtEksSs6w41I21DcyUEAAQ3NLcxMLE2MzEwUFUwNDoAhE2tDAwMwEKGZmAVOZwBUfrxcc6evi6qYQ7B8U4urCAAQSDBDQAcSsUJoTSgsAcXxiSgpDfHoZQ3xuYmYeAwN2+40sDc2w229hZgC3vygzOSM+sSjXzEQvH2otw/lfb//xMDAwgtggggWId4AYChB5SSC2YGTACRZA6RuMqHx2KGaG8uPjS1IrShD64uNDXCNCMM2LQDKPCUhXMEHCBeiwBmR18fEpiSWJyHwXxxBHTHM4oLQBE8Q8XCA+Pjk/tyAxuSS+NK88My8lPt7HBVk+AUo7QGkLJojfFiDMRTHeCBq3kGCRgmKIIpD4BiZI+CgADdEA0txAHADVywLFzNAwJAf8d2a4+ICfYedDboadL/gddr7kdtjJwcjJDUxbEzQZHXYyANlANRMPMMdf+9/McPFvNePKv0D+/sPyO4BhNoEBqMaRoSEIaNSUv9WOK4FqwGqR4xQEdBjACRUjaHVQaRZ0eQ+IoK4DJN372EBoWxlImPlAw85WAUKzQdMnG4jPh5QeQUw+oO0xUL4UlA+LfxEQnxkRf/wgjKQflLb4kdRzQuV14AmjuAwp/4GzY05JboERmDQEkwZAZQCxSHp0IAQAAA==
rich_arm64.o H4sICKRpI2sCA3JpY2hfYXJtNjQubwA7/+vtPx4GBkYGBgjBAsQ7QAwFBjCQBGILRgacYAGUvsGIymeHYmYoPz6+JLWiBKEvPj7ENSIE07wIJPOYgHQFkGBlADusAVldfHxKYkkiMt/FMcQR0xwOKG3ABDEPF4iPT87PLUhMLokvzSvPzEuJj/dxQZZPgNIOUNqCCeK3BQhzUYw3AmIJaJgyMEhBMUQRSHwDEyR8FICGaABpbiAOgOplgWJmaBiSA/47M1x8wM+w8yE3w84X/A47X3I77ORg5OTmZGCYoMnosJMByAaqmXiAOf7a/2aGi3+rGVf+BfL3H5bfAQyzCQxANY4MDUFAo6b8rXZcCVQDVoscpyCgAyIEMINWB5VmQZf3gAjqgsITGL8+NhDaVgYSZj7QsLNVgNBs0PTJBuLzIaVHEJMPaHsMlC8F5cPiXwTEZ0bEHz8II+kHpS1+JPWcUHkdeMIoLmOITwfi3MTMPIb4xJQUhpyS3AIjMGkIJg2AygAEKefRSAMAAA==
rich_x86_64.o H4sICKRpI2sCA3JpY2hfeDg2XzY0Lm8AO//r7T92BgZGZgYgAcQsQMzBBCQUGMBAEog7GBlwgh9QWoMJlc8OxSxQfnx8SWpFCUJffHyIa0QIpnmuSOaB9CoAHQZyG5DTgKwuPj4lsSQRme/iGOKI4HtAaQ4oXQA0jwm3N4D6k/NzCxKTS+JL88oz81Li431ckOUDoLQDlK5ggrjLghluLhOqeakZ8WlFibmp2P07AUpnQOkdUPNggBshBQZGQCwBjSMGBikohlgKEvdghoRXBzOEz43kZkYoZkaKD1JBqEfn087aP52lP7pd/zC7/mBmBYnGHuaXb4HLezS/ETju+gfE7bYFkftArnsBjo7mIwKxh6FpAtmfEggnogBo8mNQxSEvAvNbVRADY4UAowAPO8cEoCoVoJgMyO//IUACpsGRT6CNyZmXDcoFqQNFsAdUnSoOddYQy3UNIWEtKwQRllWAiLNBHccGciAfUIEPVB8/CCO5GhRc/EyIdMkJlVeAJ5jiMob4dCDOTczMY4hPTEkBCwMAelfqPKADAAA=
unknown_lc.o H4sICDtqI2sCA3Vua25vd25fbGMubwA7/+vtPx4GBkYGBgjBAsQ7QAwFBjCQBGILRgacYAGUvsGIymeHYmYoPz6+JLWiBKEvPj7ENSIE07wIJPOYgHQFkGBlADusAVldfHxKYkkiMt/FMcQR0xwOKG3ABDEPF4iPT87PLUhMLokvzSvPzEuJj/dxQZZPgNIOUNqCCeK3BQhzUYz///9/vQQ0TBkYpKAYoggkvoEJEj4KQEM0gDQ3EAdA9bJAMTM0DMkB/50ZLj7gZ9j5kJth5wt+h50vuR12cjBycnMyMEzQZHTYyQBkA9VMPMAcf+1/M8PFv9WMK/8C+fsPy+8AhtkEBqAaR4aGIKBRU/5WO64EqgGrRY5TENABEQKYQauDSrOgy3tABHVB4QmMXx8bCG0rAwkzH2jY2SpAaDZo+mQD8fmQ0iOIyQe0PQbKl4LyYfEvAuIzI+KPH4SR9IPSFj+Sek6ovA48YRSXMcSnA3FuYmYeQ3xiSgpDTklugRGYNASTBkBlAH1AnktIAwAA
patched_ppc.o H4sICG1rI2sCA3BhdGNoZWRfcHBjLm8AO//r7T8hBghgBGIWIN4BYihAxCSB2IKRASdYAKVvMKLy2aGYGcqPjy9JrShB6IuPD3GNCME0LwLJPCYgXQEkWBnADmtAVhcfn5JYkojMd3EMccQ0hwNKGzBBzMMF4uOT83MLEpNL4kvzyjPzUuLjfVyQ5ROgtAOUtmCC+G0BwlwU442AWAIapgwMUlAMUQQS38AECR8FoCEaQJobiAOgelmgmBkahuSA/84MFx/wM+x8yM2w8wW/w86X3A47ORg5uTkZGCZoMjrsZACygWomHmCOv/a/meHi32rGlX+B/P2H5XcAw2wCA1CNI0NDENCoKX+rHVcC1YDVIscpCOiACAHMoNVBpVnQ5T0ggrqg8ATGr48NhLaVgYSZDzTsbBUgNBs0fbKB+HxI6RHE5APaHgPlS0H5sPgXAfGZEfHHD8JI+kFpix9JPSdUXgeeMIrLGOLTgTg3MTOPIT4xJYUhpyS3wAhMGoJJA6AyAHP3BRtIAwAA
patched_i386.o H4sICG1rI2sCA3BhdGNoZWRfaTM4Ni5vADv/6+0/dgYGBmYgZgRiFiDeAWIoMICBJBBbMDLgBAug9A1GVD47FDND+fHxJakVJQh98fEhrhEhmOZFIJnHBKQrgAQrA9hhDcjq4uNTEksSkfkujiGOmOZwQGkDJoh5uEB8fHJ+bkFickl8aV55Zl5KfLyPC7J8ApR2gNIWTBC/LUCYi2K8ERBLQMOUgUEKiiGKQOIbmCDhowA0RANIcwNxAFQvCxQzQ8OQHPDfmeHiA36GnQ+5GXa+4HfY+ZLbYScHIyc3JwPDBE1Gh50MQDZQzcQDzPHX/jczXPxbzbjyL5C//7D8DmCYTWAAqnFkaAgCGjXlb7XjSqAasFrkOAUBHRAhgBm0Oqg0C7q8B0RQFxSewPj1sYHQtjKQMPOBhp2tAoRmY4DSID4fUnoEMfmAtsdA+VJQPiz+RUB8ZkT88YMwkn5Q2uJHUs8JldeBJ4ziMob4dCDOTczMY4hPTElhyCnJLTACk4Zg0gCoDABhDftdSAMAAA==
rpath.dylib H4sICD1qI2sCA3JwYXRoLmR5bGliAO3dT0gUURwH8N/Mrq226qpIaCZKRWWIiu1BgmA1BSX7Q4ksXaa11VZt3WVdLVNoojyUEAaS1rECMQwkOrRGZUadotxDplGiEKSQZhAdRNvezLy1yRTDiC7fD/yY+b15+3vvzcwed9+ruenv0UQCMetYxLGwGYha1TOiZBaTLCSprMheRr+zLZ9H8BB5syT5K0/7f3ZbWk82aEe7Lhf1dY0k61NJaqg7VV3nlKrrqjzL1Bvh9Y7pcpFWpqyzS61TmF+Wv8z6VjgaeAiL83I6/A79PJevF6nLV5tXsVqntOTAvqLCkvAa5SXz4bmLFxN0c1LEsNjBImlJu8/r8LuynE0nqyvU3MoqxfF6eeywi+d5LM/hz1Op4ZWVR0LUJ2u5mcUh+nVsA2l91iKFjzNp6Tq+e0uu61ZUe3/uoMGay9rSF9ewUY3wWGR8ZtzJ3+GwaNLWkbT4LpZGKJ/Obqj3ZbNFK3Gkqd5f6c4q0N0G2sTWncQ/n13l8WRXOHxK+zZe3yVrzzCD515+/1N5PsTyLmH1dYb2UnDcQoEJMwUmLbbAlNkWiBSizKxue0aELUDsnPW5MmCQhkPnKbjQLPQssPzx07T77Hm2k2AL5JN8eCYU6lxozu9hfdS+graG8FoWjyL/btn4qxP+niz9GhvUtYuUyO9apnLT4tRkrY8UAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABWYSL+22kAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA+K/SSdvbPYfn+m3LV/xvAEFS96ZnHWQTGUmWBXbaa2INDqeTok40UqzbUV1HiVp32ZSpHuNZxLKiRpvWrmwobhG0PckVyv8RWJRzft3Mr/cawnOVlPoSqy+p9aX6Rv205saiB9jkunTLSGRtbBjhAolGZUBlSCcLO78exUYfShfVrd7/RPhz5PM6/C6+aXza+Fzx66N936TZ0Q+3zWNFwUFrMDDfUXP9ibj5y4ORgjtne+/aPc+nqgaMb4LBWvGgPSLUcq/lTOvbh23FFzO7//Z6TsrLq72z8cnvKl643TOfz2XUdswnDl9OmE69UfMx5mvCvx4/0DpxydP2fvvNDZXXysv3dK+f6+/+1GktjC1/FNy/1TL6A0B2NS1oggAA
weak.dylib H4sICD1qI2sCA3dlYWsuZHlsaWIA7d1LSFRRGAfw786ML0YdFaHUJDeVpqiUgYGLmVJQlIoSmoVwGx3NyUYtX/mArpiLSMJA0haVtUgki4qiJoqMKAjCtECppBeVSmgtDEmy6Zy5Z+xmimFEm/8PDme+c8985+VdOufx9Pj3QCKJGF9WTKzE6omaKYQ3UQQro6zIcm6GNZd+Z54/9hFFJ5plubLwQOXPbnPzFevV2qqJddq8BlK0oSxXldY4Su2yo7SobJ58vSLfLk2so4XxdXZ48qRbci3zrG+BWi+KNDsvu63Spp3n/Pn8NfFi88r05MnJ2pKdkZ7lXaMyZz4iLhbJJM2cuCB+rqwsn9NeU2grSbTX7nXkq3EKyxQi8qWyar2IU1mcLM6T5yhX+JEQXVLU2MjKNvp1bD2pfZYiSozTsqblRdhIys7rjtNtUy0X7etYW8zsGiI9xTsWGe4b1rIqRJOH5VBSRS51a3J8+LeTqir2J7FV87KjtqKy0Jm4SbsPq0WeYkU9qzgRl4t9jhZxP4s7pMXX495MA69N5HpjJNeoyewaM5pd/lKAkeVtjfMxu4h9Zn2O9erlQXcTDczUS90zLL5zb+UNdm6tJJldFlK2T7jd7TP1lm7Wx9OXD71CjKGtdeIdMos/Ee/7MPd15c2BrHe42J0EvjkhnmCpRwcAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAEvkR+J/pwEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADgv4oh9W73ZBFrrzNf8LcBJNlzNz3rMOpLBlIUiX1s82MNNrudAnZXU7DT5iilcLX7qG+Cpw5lJZglNZjVdn7RuElS7yrn+O8RmPhn8dwonrfpvXOVeX6Z5Zc9+eWKau20pl8G9rLJtWuWEc7a2DBSE+kMfEA+ZAErVvE8gEjpj9FR4B9ul/d7VFNoKxF3xp+6Nvns47vQy0ldTxq/Zn/I6xw6VDC16u35DScjNw4Xjby/cLDnirXswVhRr2FoYKBEt9Xq42642lDX/Pz2kczDCV1/+zw5qu94z+fQiOH8R07nxKfGuJK2b+GDR8PGo8/uGQmaDPvX4++7eSL2YVRd3Zfg8vJbadV3O/Nazrx6OjaxLD4+7VxqTh/9ANdGbqNoggAA
trunc H4sICM9qI2sCA3RydW5jADv/6+0/HgYGRgYgYAJiQSAGAHlIqkcUAAAA
empty H4sICM9qI2sCA2VtcHR5AAMAAAAAAAAAAAA=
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

norm() {
	sed -e "s#/private/var/folders/[^ 	]*/d22probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/var/folders/[^ 	]*/d22probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/private/tmp/d22probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#/tmp/d22probe\.[A-Za-z0-9]*#@T@#g" \
		-e "s#$T#@T@#g" \
		-e "s#@T@/[^/ 	]*-host2/#@T@/#g" \
		-e "s#@T@/[^/ 	]*-host/#@T@/#g" \
		-e "s#@T@/[^/ 	]*-mine/#@T@/#g" \
		-e "s#@T@/[^/ 	]*-guest/#@T@/#g" \
		-e "s#[^ 	]*/otool#@TOOL@#g" \
		-e "s#[^ 	]*/strings#@TOOL@#g" \
		-e "s#[^ 	]*/strip#@TOOL@#g" \
		-e "s#[^ 	]*/ranlib#@TOOL@#g" \
		-e "s#[^ 	]*/ar#@TOOL@#g" \
		-e "s#@TOOL@-classic#@TOOL@#g" \
		-e "s# *[0-9][0-9]*\/[0-9][0-9]* *# @OWNER@ #g"
}

tool_path() {
	case $1 in
	host | host2) echo "$HOSTBIN/$2" ;;
	mine) echo "$MINEBIN/$2/out/release/$2" ;;
	*) echo "$GUESTBIN/$2" ;;
	esac
}

run_case() {
	_tag=$1
	_tool=$2
	_cmd=$3
	_side=$4
	_d=$T/$_tag-$_side
	mkdir -p "$_d"
	(IFS=' '; for _fx in $FIXTURES; do cat "$FIXDIR/$_fx" >"$_d/$_fx"; done)
	TOOL=$(tool_path "$_side" "$_tool")
	AR=$(tool_path "$_side" ar)
	RANLIB=$(tool_path "$_side" ranlib)
	(
		cd "$_d" || exit 1
		TZ=UTC LC_ALL=C ZERO_AR_DATE=1 TOOL=$TOOL AR=$AR RANLIB=$RANLIB sh -c "$_cmd" >stdout.txt 2>stderr.txt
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
	} >"$_obs"
}

CASES=
c() {
	CASES="$CASES
$1	$2	$3"
}

cases() {
	c otool h '$TOOL -h exe_arm64'
	c otool hv '$TOOL -hv exe_arm64'
	c otool hvlib '$TOOL -hv lib_arm64.dylib'
	c otool hvfat '$TOOL -hv fatexe'
	c otool hvobj '$TOOL -hv rich_arm64.o'
	c otool hvar '$TOOL -hv lib.a'
	c otool hvthin '$TOOL -hv thinarm.a'
	c otool hvppc '$TOOL -hv patched_ppc.o'
	c otool l '$TOOL -l lib_arm64.dylib'
	c otool L '$TOOL -L exe_arm64'
	c otool Lweak '$TOOL -L weak.dylib'
	c otool D '$TOOL -D lib_arm64.dylib'
	c otool t '$TOOL -t rich_arm64.o'
	c otool tx86 '$TOOL -t rich_x86_64.o'
	c otool d '$TOOL -d rich_arm64.o'
	c otool x '$TOOL -x exe_arm64'
	c otool stext '$TOOL -s __TEXT __text exe_arm64'
	c otool f '$TOOL -f fatexe'
	c otool fh '$TOOL -f -h fatexe'
	c otool archall '$TOOL -arch all fatexe'
	c otool archbad '$TOOL -arch bogus fatexe'
	c otool arl '$TOOL -l thinarm.a'
	c otool fatarf '$TOOL -f fatarch.a'
	c otool unknown '$TOOL -l unknown_lc.o'
	c otool multi '$TOOL -h exe_arm64 lib_arm64.dylib'
	c otool noopt '$TOOL exe_arm64'
	c otool badflag '$TOOL -z exe_arm64'
	c otool missing '$TOOL -h nope'
	c otool dir '$TOOL -h .'
	c otool trunc '$TOOL -h trunc'
	c otool empty '$TOOL -h empty'
	c otool dashdash '$TOOL -h -- exe_arm64'
	c strings plain '$TOOL exe_arm64'
	c strings lib '$TOOL lib_arm64.dylib'
	c strings ar '$TOOL thinarm.a'
	c strings fatar '$TOOL lib.a'
	c strings fat '$TOOL fatexe'
	c strings obj '$TOOL rich_arm64.o'
	c strings n8 '$TOOL -n 8 exe_arm64'
	c strings o '$TOOL -o lib_arm64.dylib'
	c strings tx '$TOOL -t x rich_arm64.o'
	c strings a '$TOOL -a rich_arm64.o'
	c strings archall '$TOOL -arch all fatexe'
	c strings archbad '$TOOL -arch bogus fatexe'
	c strings unknown '$TOOL unknown_lc.o'
	c strings trunc '$TOOL trunc'
	c strings empty '$TOOL empty'
	c strings missing '$TOOL nope'
	c strings multi '$TOOL exe_arm64 lib_arm64.dylib'
	c strip exe '$TOOL exe_arm64'
	c strip dylib '$TOOL lib_arm64.dylib'
	c strip fat '$TOOL fatexe'
	c strip obj '$TOOL rich_arm64.o'
	c strip fatar '$TOOL fatarch.a'
	c strip ~thin '$TOOL thinarm.a'
	c strip missing '$TOOL nope'
	c strip S '$TOOL -S exe_arm64'
	c strip x '$TOOL -x exe_arm64'
	c strip u '$TOOL -u lib_arm64.dylib'
	c ar p '$TOOL p thinarm.a rich_arm64.o | wc -c; $TOOL p thinarm.a rich_arm64.o | cksum'
	c ar t '$TOOL t thinarm.a'
	c ar tvfat '$TOOL tv lib.a'
	c ar create '$TOOL rcs new.a rich_arm64.o rich_arm64.o; echo SIZE=$(wc -c < new.a); $TOOL t new.a'
	c ar tv '$TOOL rcs new.a rich_arm64.o rich_arm64.o; $TOOL tv new.a'
	c ar delete '$TOOL rcs new.a rich_arm64.o rich_arm64.o; $TOOL d new.a rich_arm64.o; $TOOL t new.a'
	c ar append '$TOOL rcs new.a rich_arm64.o; $TOOL r a.o rich_arm64.o; $TOOL t new.a'
	c ar pnope '$TOOL p thinarm.a nope.o'
	c ar noarch '$TOOL t nope.a'
	c ar noargs '$TOOL'
	c ar missing '$TOOL rcs x.a nope.o'
	c ranlib toc 'cp thinarm.a t.a; $RANLIB t.a; $AR t t.a; $AR tv t.a | head -1'
	c ranlib missing '$RANLIB nope.a'
	c ranlib noargs '$RANLIB'
}

split_golden() {
	mkdir -p "$T/golden"
	: >"$T/golden/index"
	_gn=0
	_gf=
	while IFS= read -r _l; do
		case $_l in
		"CASE "*)
			_gn=$((_gn + 1))
			_gf=$T/golden/entry-$_gn.txt
			printf '%s %s\n' "${_l#CASE }" "$_gn" >>"$T/golden/index"
			;;
		esac
		[ -n "$_gf" ] && printf '%s\n' "$_l" >>"$_gf"
	done <"$GOLDEN"
}
golden_file() {
	_g=$T/golden/entry-$1.txt
	[ -f "$_g" ] || return 1
	_gname=
	read -r _gname <"$_g"
	[ "$_gname" = "CASE $2" ] || say "NOTE golden-order-$1 expected=$2 got=${_gname#CASE }" >&2
	echo "$_g"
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
case $MODE in
guest|host)
	if [ -f "$GOLDEN" ]; then
		split_golden
		say "NOTE golden=$GOLDEN entries=$(wc -l <"$T/golden/index" | tr -d ' ') files=$(ls "$T/golden" | wc -l | tr -d ' ')"
	else
		say "NOTE golden-missing $GOLDEN"
	fi
	;;
esac
if [ "$MODE" = golden ]; then
	: >"$T/golden-new.txt"
fi
OLDIFS=$IFS
IFS='
'
_seq=0
for _line in $CASES; do
	[ -n "$_line" ] || continue
	IFS='	' read -r _tool _tag _cmd <<EOF
$_line
EOF
	_known=0
	case $_tag in
	\~*) _known=1; _tag=${_tag#\~} ;;
	esac
	if [ "$_known" = 1 ]; then
		say "CHECK-$_tool/$_tag KNOWN-DIV"
		continue
	fi
	_seq=$((_seq + 1))
	case $MODE in
	host)
		run_case "$_tag" "$_tool" "$_cmd" host
		run_case "$_tag" "$_tool" "$_cmd" mine
		compare "$T/obs-$_tag-mine.txt" "$T/obs-$_tag-host.txt" "$_tool/$_tag-vs-host"
		if _g=$(golden_file "$_seq" "$_tool/$_tag"); then
			compare "$T/obs-$_tag-host.txt" "$_g" "$_tool/$_tag-golden"
		fi
		;;
	guest)
		run_case "$_tag" "$_tool" "$_cmd" guest
		if _g=$(golden_file "$_seq" "$_tool/$_tag"); then
			compare "$T/obs-$_tag-guest.txt" "$_g" "$_tool/$_tag"
		else
			fail "$_tool/$_tag" "no golden entry"
		fi
		;;
	golden)
		run_case "$_tag" "$_tool" "$_cmd" host
		run_case "$_tag" "$_tool" "$_cmd" host2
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

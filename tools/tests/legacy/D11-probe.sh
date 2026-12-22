#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${D11_OUT:-$ROOT/out/D11/probe}
DENIM=${DENIM:-$(command -v denim || true)}
[ -n "$DENIM" ] || DENIM=$HOME/.local/bin/denim
USB=$OUT/usbdisk
VER=$OUT/verify
mkdir -p "$OUT"

stale() {
    bin=$1
    shift
    [ -x "$bin" ] || return 0
    for f in "$@"; do
        [ "$f" -nt "$bin" ] && return 0
    done
    return 1
}

build() {
    pkg=$1
    bin=$2
    if stale "$bin" "$ROOT/tools/image/$pkg/package.toml" "$ROOT"/tools/image/$pkg/src/*.den; then
        "$DENIM" build "$ROOT/tools/image/$pkg" -o "$bin" > "$OUT/build-$pkg.log" 2>&1 || {
            echo "FAIL build $pkg"
            tail -5 "$OUT/build-$pkg.log"
            exit 1
        }
        rm -rf "$ROOT/tools/image/$pkg/out"
    fi
}

build usbdisk "$USB"
build verify "$VER"

W=$OUT/work
rm -rf "$W"
mkdir -p "$W/base/esp/EFI/BOOT" "$W/base/esp/System/Library/Kernels" "$W/py" "$W/den"
printf 'MZBOOT\0\0' > "$W/base/esp/EFI/BOOT/BOOTX64.EFI"
printf 'KERNKERN' > "$W/base/esp/System/Library/Kernels/kernel"
printf -- '-v rd=md0\n' > "$W/base/esp/boot-args"
dd if=/dev/zero of="$W/base/root.img" bs=4096 count=1 2>/dev/null
printf 'H+' | dd of="$W/base/root.img" bs=1 seek=1024 conv=notrunc 2>/dev/null
cp -R "$W/base/." "$W/py/"
cp -R "$W/base/." "$W/den/"
export COLUMNS=80 SOURCE_DATE_EPOCH=0 TZ=UTC

(
    cd "$W/den" || exit 1
    "$USB" build --esp-dir esp --root-img root.img -o usb.img --extra-mb=-60 >build.out 2>build.err
    echo $? > build.rc
    cp usb.img bad.img
    printf '\0' | dd of=bad.img bs=1 seek=512 conv=notrunc 2>/dev/null
    "$VER" img usb.img >vgood.out 2>vgood.err
    echo $? > vgood.rc
    "$VER" img bad.img >vbad.out 2>vbad.err
    echo $? > vbad.rc
    "$USB" read usb.img EFI/BOOT/BOOTX64.EFI >read.out 2>read.err
    echo $? > read.rc
    "$USB" data --mb 1 -o data.img >data.out 2>data.err
    echo $? > data.rc
) &
denpid=$!

python3 -S - "$W/py" "$ROOT" <<'EOF'
import contextlib
import importlib.util
import os
import shutil
import sys
import traceback

work, root = sys.argv[1], sys.argv[2]
os.chdir(work)


def load(name, rel):
    spec = importlib.util.spec_from_file_location(name, os.path.join(root, rel))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


usb = load("usbdisk_ref", "tools/image/usbdisk.py")
ver = load("verify_ref", "tools/image/verify.py")


def step(name, mod, args):
    with open(name + ".out", "w", encoding="utf-8", errors="replace") as out, \
            open(name + ".err", "w", encoding="utf-8", errors="replace") as err:
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            try:
                rc = mod.main(args)
            except SystemExit as exc:
                rc = exc.code if isinstance(exc.code, int) else 1
            except Exception:
                traceback.print_exc()
                rc = 1
    with open(name + ".rc", "w") as fh:
        fh.write("%d\n" % rc)


step("build", usb, ["build", "--esp-dir", "esp", "--root-img", "root.img",
                    "-o", "usb.img", "--extra-mb=-60"])
step("vgood", ver, ["img", "usb.img"])
shutil.copy("usb.img", "bad.img")
with open("bad.img", "r+b") as fh:
    fh.seek(512)
    fh.write(b"\0")
step("vbad", ver, ["img", "bad.img"])
step("data", usb, ["data", "--mb", "1", "-o", "data.img"])
EOF

( cd "$W/py" && python3 -S "$ROOT/tools/image/usbdisk.py" read usb.img EFI/BOOT/BOOTX64.EFI >read.out 2>read.err )
echo $? > "$W/py/read.rc"

wait "$denpid"
fails=0

check() {
    name=$1
    shift
    prc=$(cat "$W/py/$name.rc")
    drc=$(cat "$W/den/$name.rc")
    ok=1
    [ -n "$prc" ] && [ -n "$drc" ] && [ "$prc" = "$drc" ] || ok=0
    for f in "$@"; do
        cmp -s "$W/py/$f" "$W/den/$f" || ok=0
    done
    if [ "$ok" = 1 ]; then
        echo "PASS $name rc=$prc"
    else
        echo "FAIL $name rc=$prc/$drc"
        for f in "$@"; do
            cmp -s "$W/py/$f" "$W/den/$f" || diff "$W/py/$f" "$W/den/$f" 2>/dev/null | head -5
        done
        fails=1
    fi
}

check build build.out build.err usb.img
check vgood vgood.out vgood.err
check vbad vbad.out vbad.err
check data data.out data.err data.img
check read read.out read.err

if [ "$fails" = 0 ]; then
    echo PASS
else
    echo FAIL
fi
exit "$fails"

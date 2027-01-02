#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
#
# Installs a built kernel, its symbols and System.kext.
#
# Usage: install-kernel.sh <config object folder> <kernel name> <root>...
set -eu
CONFIG=${1:?usage: install-kernel.sh CONFIG KERNEL ROOT...} KERNEL=${2:?}
shift 2
[ -s "$CONFIG/$KERNEL" ] || { echo "install-kernel: no kernel at $CONFIG/$KERNEL" >&2; exit 1; }
[ -d "$CONFIG/config/System.kext" ] || { echo "install-kernel: no System.kext in $CONFIG/config" >&2; exit 1; }
for root in "$@"; do
    k=$root/System/Library/Kernels e=$root/System/Library/Extensions
    mkdir -p "$k" "$e"
    cp -f "$CONFIG/$KERNEL" "$k/kernel"
    rm -rf "$k/$KERNEL.dSYM" "$e/System.kext"
    cp -R "$CONFIG/$KERNEL.dSYM" "$k/"
    cp -R "$CONFIG/config/System.kext" "$e/System.kext"
    # The build leaves the symbol sets beside the bundles.
    for p in "$e/System.kext/PlugIns"/*.kext; do
        name=${p##*/}
        name=${name%.kext}
        [ ! -f "$CONFIG/config/$name.symbolset" ] || cp "$CONFIG/config/$name.symbolset" "$p/$name"
    done
done

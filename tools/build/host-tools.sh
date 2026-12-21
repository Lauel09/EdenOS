#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Source after setting BUILD_ROOT. Makes meson and pkg-config available to the
# dependency scripts: uses the host's copies, else installs them into a private
# virtualenv under the build directory (nothing is installed system-wide).
_ht="$BUILD_ROOT/host-tools"
PATH="$PATH:$_ht/bin"
_need=""
command -v meson >/dev/null 2>&1 || _need="$_need meson"
command -v pkg-config >/dev/null 2>&1 || _need="$_need pkgconf"
if [ -n "$_need" ]; then
    echo "[host-tools] installing into $_ht:$_need"
    [ -x "$_ht/bin/python" ] || python3 -m venv "$_ht"
    # shellcheck disable=SC2086
    "$_ht/bin/python" -m pip install --quiet $_need
    if ! command -v pkg-config >/dev/null 2>&1; then
        ln -sf pkgconf "$_ht/bin/pkg-config"
    fi
fi
export PATH

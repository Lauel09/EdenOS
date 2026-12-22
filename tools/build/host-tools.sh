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
    if [ ! -x "$_ht/bin/pip" ]; then
        _venv_ok=0
        for _py in python3 python3.14 python3.13 python3.12 python3.11 /usr/bin/python3; do
            command -v "$_py" >/dev/null 2>&1 || continue
            rm -rf "$_ht"
            if "$_py" -m venv "$_ht" >/dev/null 2>&1 && [ -x "$_ht/bin/pip" ]; then
                _venv_ok=1
                break
            fi
        done
        if [ "$_venv_ok" -ne 1 ]; then
            echo "[host-tools] ERROR: failed to create Python virtualenv with pip in $_ht" >&2
            exit 1
        fi
    fi
    # shellcheck disable=SC2086
    "$_ht/bin/python" -m pip install --quiet $_need
    if ! command -v pkg-config >/dev/null 2>&1; then
        ln -sf pkgconf "$_ht/bin/pkg-config"
    fi
fi
export PATH

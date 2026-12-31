#!/bin/sh
# Build and run the read-only Dock probes. Binaries go to a temporary directory;
# nothing is written into the repository or into Dock's preferences.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/dock-probes.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

for probe in window_levels dock_windows screen_stack; do
    swiftc -O "$here/$probe.swift" -o "$tmp/$probe"
    echo "=== $probe ==="
    "$tmp/$probe"
    echo
done

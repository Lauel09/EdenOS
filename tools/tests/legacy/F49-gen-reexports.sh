# SPDX-License-Identifier: MPL-2.0
# Regenerates Frameworks/CoreFoundation/A8ObjCClassReexports: the symbols the
# macOS host CoreFoundation exports and that our Foundation defines directly
# (dyld_info -exports, so symbols Foundation merely reexports from CF are not
# listed). CoreFoundation's own definitions are subtracted at link time.
# Usage: F49-gen-reexports.sh <Foundation binary>
set -eu
FND=${1:?usage: $0 <Foundation binary>}
HOST_CF=/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
exports() {
    dyld_info -exports "$1" | awk 'NF == 2 && $1 ~ /^0x/ { print $2 }' | grep '^_' | sort -u
}
exports "$HOST_CF" > "$tmp/host"
exports "$FND" > "$tmp/fnd"
comm -12 "$tmp/host" "$tmp/fnd"

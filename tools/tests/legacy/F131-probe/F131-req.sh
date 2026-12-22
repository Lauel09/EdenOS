#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SYSROOT=${1:?usage: F131-req.sh SYSROOT}
sha() { shasum -a 256 "$SYSROOT/$1" | awk '{print $1}'; }
art() { printf '  %s %s\n' "$1" "$(sha "$1")"; }

cat <<EOF
# F131 test request

## r1: modern NSHashTable breadth (options, copyIn, pointer personality, set algebra, enumeration, copy, legacy C API); F131-GATE

- Slice: NSHashTable ObjC class was entirely absent (only the legacy C API existed); backed by NSPointerFunctions in the same object layout NSMapTable uses. Legacy C API still works off the same storage.
- Host evidence: tools/tests/F131-probe golden from two identical host runs (39 lines).
- Expected: F131-GATE PASS (warm eligible, userspace-only).

\`\`\`req
ready: yes
warm: auto
timeout_s: 600
artifacts:
EOF
art System/Library/Frameworks/Foundation.framework/Versions/C/Foundation
for f in usr/local/bin/F131-probe usr/local/bin/F131-gate usr/local/share/f131/F131-probe.host.txt; do
    art "$f"
done
cat <<'EOF'
probes:
  /usr/local/bin/F131-gate => ^F131-GATE PASS
```
EOF

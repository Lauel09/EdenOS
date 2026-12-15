#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SYSROOT=${1:?usage: F125-req.sh SYSROOT}
sha() { shasum -a 256 "$SYSROOT/$1" | awk '{print $1}'; }
art() { printf '  %s %s\n' "$1" "$(sha "$1")"; }

cat <<EOF
# F125 test request

## r1: collection enumeration/filtering breadth (NSIndexSet, NSSet, NSOrderedSet, NSArray); F121/F118/F113/F98/F98b/F94/F93/F73/F53 regression

- Slice: NSIndexSet enumerate indexes/ranges + passingTest + countOfIndexesInRange:, NSSet enumerate/passingTest, NSOrderedSet enumerateAtIndexes/passingTest/sortedArrayUsingDescriptors + copyItems inits, NSMutableOrderedSet sort/replace/remove/capacity, NSArray sortedArrayUsingFunction:context:hint: + pathsMatchingExtensions:.
- Host evidence: tools/tests/F125-probe golden from two identical host runs.
- Expected: F125-GATE PASS + F121/F118/F113/F98/F98b/F94/F93/F73-MACH/F53 gates PASS (warm eligible).

\`\`\`req
ready: yes
warm: auto
timeout_s: 600
artifacts:
EOF
art System/Library/Frameworks/Foundation.framework/Versions/C/Foundation
for f in usr/local/bin/F125-probe usr/local/bin/F125-gate usr/local/share/f125/F125-probe.host.txt \
         usr/local/bin/F121-probe usr/local/bin/F121-gate usr/local/share/f121/F121-probe.host.txt \
         usr/local/bin/F118-probe usr/local/bin/F118-gate usr/local/share/f118/F118-probe.host.txt \
         usr/local/bin/F113-probe usr/local/bin/F113-gate usr/local/share/f113/F113-probe.host.txt \
         usr/local/bin/F98-probe usr/local/bin/F98-gate usr/local/bin/F98b-probe usr/local/bin/F98b-gate \
         usr/local/share/f98/F98-probe.host.txt usr/local/share/f98/F98b-probe.host.txt \
         usr/local/bin/F94-probe usr/local/bin/F94-gate usr/local/share/f94/F94-probe.host.txt \
         usr/local/bin/F93-probe usr/local/bin/F93-gate usr/local/share/f93/F93-probe.host.txt \
         usr/local/bin/F73-machprobe usr/local/bin/F73-mach-gate usr/local/share/f73/F73-machprobe.host.txt \
         usr/local/bin/F53-cf-classes usr/local/bin/F53-kcf usr/local/bin/F53-gate \
         usr/local/share/F53/F53-cf-classes.host.txt usr/local/share/F53/F53-kcf.host.txt \
         usr/local/share/F53/F53-classes.txt usr/local/share/F53/F53-kcf.txt; do
    art "$f"
done
cat <<'EOF'
probes:
  /usr/local/bin/F125-gate => ^F125-GATE PASS
  /usr/local/bin/F121-gate => ^F121-GATE PASS
  /usr/local/bin/F118-gate => ^F118-GATE PASS
  /usr/local/bin/F113-gate => ^F113-GATE PASS
  /usr/local/bin/F98-gate => ^F98-GATE PASS
  /usr/local/bin/F98b-gate => ^F98b-GATE PASS
  /usr/local/bin/F94-gate => ^F94-GATE PASS
  /usr/local/bin/F93-gate => ^F93-GATE PASS
  /usr/local/bin/F73-mach-gate => ^F73-MACH-GATE PASS
  /usr/local/bin/F53-gate => ^F53-GATE PASS
```
EOF

# SPDX-License-Identifier: MPL-2.0
# Compare the C38 guest probe output with the committed host golden.
# Enumerated variants are host/guest differences with an observed reason;
# anything else is a hard diff. Guest-only lines are reported too, except
# the ones listed in extra_ok (observed host/guest behavior differences).
import re
import sys

host = open(sys.argv[1]).read().splitlines()
guest = open(sys.argv[2]).read().splitlines()

variants = [
    (r"^create-null ", "host-traps-on-NULL guest-permissive"),
    (r"^signpost .*ids=", "signpost-id-counter-variant"),
    (r"^activity scope ", "activity-tls-chain-variant"),
    (r"^dt: .*errno=", "strerror-locale-variant"),
]

# Guest lines with no host counterpart, each an observed difference.
extra_ok = [
    (r"^create-null child-nonnull=", "host-child-traps-before-print"),
]


def key(line):
    if line.startswith("dt: "):
        return "dt"
    return line.split("=")[0]


gd = {}
for line in guest:
    gd.setdefault(key(line), []).append(line)

diffs = 0
for line in host:
    k = key(line)
    cands = gd.get(k, [])
    if line in cands:
        cands.remove(line)
        print("SAME   " + line)
        continue
    g = cands[0] if cands else "<missing>"
    tag = "DIFF"
    for pat, name in variants:
        if re.search(pat, line):
            tag = "VARIANT-" + name
            break
    if tag == "DIFF":
        diffs += 1
    elif cands:
        cands.pop(0)
    print(tag + "  host: " + line)
    print(tag + "  guest: " + g)

if "C38-END" not in guest:
    diffs += 1
    print("DIFF   guest output truncated: no C38-END")

extra = 0
for lines in gd.values():
    for line in lines:
        if any(re.search(pat, line) for pat, _ in extra_ok):
            continue
        extra += 1
        print("EXTRA-GUEST  " + line)

print("C38-COMPARE hard-diffs=%d extra-guest=%d hostlines=%d guestlines=%d"
      % (diffs, extra, len(host), len(guest)))
sys.exit(1 if diffs else 0)

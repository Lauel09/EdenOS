import re, sys
host = open(sys.argv[1]).read().splitlines()
guest = open(sys.argv[2]).read().splitlines()
variants = [
    (r"hw\.model", "machine-variant"),
    (r"hw\.optional\.(watchpoint|breakpoint)", "guest-cpu-variant"),
    (r"clonefile", "guest-HFS-vs-host-APFS"),
    (r"spawn-pgrp|CHILD pgrp-eq", "host-spawn-anomaly"),
    (r"spawn-fileaction|spawnout", "host-spawn-anomaly"),
    (r"copycloneforce|clonefileat|fclonefileat", "guest-HFS-vs-host-APFS"),
    (r"getattrlistbulk", "clonefile-consequence"),
]
gd = {}
order = []
for line in guest:
    key = line.split(" rc=")[0].split(" ok=")[0]
    gd.setdefault(key, []).append(line)
    order.append(key)
diffs = 0
for line in host:
    key = line.split(" rc=")[0].split(" ok=")[0]
    cands = gd.get(key, [])
    match = line in cands
    if match:
        cands.remove(line)
        print("SAME   " + line)
    else:
        g = cands[0] if cands else "<missing>"
        tag = "DIFF"
        for pat, name in variants:
            if re.search(pat, line):
                tag = "VARIANT-" + name
                break
        diffs += 1
        print(tag + "  host: " + line)
        print(tag + "  guest: " + g)
print("C25-COMPARE diffs=%d hostlines=%d guestlines=%d" % (diffs, len(host), len(guest)))

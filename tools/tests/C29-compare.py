import re, sys
host = open(sys.argv[1]).read().splitlines()
guest = open(sys.argv[2]).read().splitlines()
# Enumerated host/guest differences with observed reasons (Docs/compat/C29.md).
variants = [
    (r"engaged_secure", "host-xzone=1 guest-no-xzone=0"),
    (r"pidpath_token_fake", "host-kernel-token-validation-ESRCH guest-val0-pid"),
    (r"spawn_with_chdir", "host-spawn-chdir-anomaly"),
    (r"child (wrapped_created|lock_no_tsd|freeze_callbacks|introspection)", "host-trap guest-permissive"),
    (r"wrapped-child|lock_no_tsd|freeze survived|intro-child", "host-trap guest-permissive"),
    (r"tsd_cache_range", "shared-cache-layout-variant"),
    (r"pidpath_token_null|jit_callback_null|child (pidpath_null|jit_null)", "null-arg-handling-variant"),
]
gd = {}
for line in guest:
    key = line.split(" ")[0].split("=")[0]
    gd.setdefault(key, []).append(line)
diffs = 0
for line in host:
    key = line.split(" ")[0].split("=")[0]
    cands = gd.get(key, [])
    if line in cands:
        cands.remove(line)
        print("SAME   " + line)
    else:
        g = cands[0] if cands else "<missing>"
        tag = "DIFF"
        for pat, name in variants:
            if re.search(pat, line):
                tag = "VARIANT-" + name
                break
        if tag == "DIFF":
            diffs += 1
        print(tag + "  host: " + line)
        print(tag + "  guest: " + g)
print("C29-COMPARE hard-diffs=%d hostlines=%d guestlines=%d" % (diffs, len(host), len(guest)))

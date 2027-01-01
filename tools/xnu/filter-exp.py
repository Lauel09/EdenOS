#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Drop KPI export names that no object in the kernel link defines.

usage: filter-exp.py NM all-kpi.exp link.filelist all-alias.exp [object...]

The XNU export lists name DriverKit implementations that need Apple's iig and
vtable padding slots that this configuration leaves out.  ld64 refuses an
exported name with no definition, so keep only defined symbols and the aliases
of defined symbols.  The list is rewritten in place; dropped names go to
all-kpi.exp.dropped next to it.
"""
import subprocess
import sys


def main():
    nm, exp, filelist, aliases, *extra = sys.argv[1:]
    with open(filelist) as f:
        objects = [line.strip() for line in f if line.strip()]
    out = subprocess.run([nm, "-g", "-U", "-j"] + objects + extra, check=True,
                         capture_output=True, text=True).stdout
    defined = {line for line in out.splitlines()
               if line and not line.endswith(":")}
    with open(aliases) as f:
        for line in f:
            words = line.split()
            if len(words) == 2 and words[0] in defined:
                defined.add(words[1])
    with open(exp) as f:
        names = f.read().splitlines()
    dropped = [n for n in names if n.startswith("_") and n not in defined]
    if not dropped:
        return
    gone = set(dropped)
    with open(exp, "w") as f:
        f.writelines(n + "\n" for n in names if n not in gone)
    with open(exp + ".dropped", "w") as f:
        f.writelines(n + "\n" for n in dropped)
    print("filter-exp: dropped %d of %d exports" % (len(dropped), len(names)))


if __name__ == "__main__":
    main()

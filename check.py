#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Compiles every shader stage with mslc and validates it with spirv-val."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

mslc = sys.argv[1]
here = Path(__file__).resolve().parent
bad = total = 0
with tempfile.TemporaryDirectory() as out:
    for f in sorted(here.glob("*/*.metal")):
        text = f.read_text(errors="replace")
        for stage in ("vertex", "fragment", "kernel"):
            if not re.search(r"^\s*(\[\[[^\]]*\]\]\s*)?" + stage + r"\b", text, re.M):
                continue
            total += 1
            spv = Path(out) / "out.spv"
            r = subprocess.run([mslc, "--stage", stage, "-o", str(spv), str(f)], capture_output=True, text=True)
            if r.returncode == 0:
                r = subprocess.run(["spirv-val", "--target-env", "vulkan1.3", str(spv)], capture_output=True, text=True)
            ok = r.returncode == 0
            bad += not ok
            why = "" if ok else (r.stderr or r.stdout).strip().split("\n")[0][:160]
            print(f"CHECK {f.parent.name}/{f.stem}-{stage}: {'PASS' if ok else 'FAIL'} {why}".rstrip())
print(f"{total - bad} of {total} stages passed")
sys.exit(bad != 0 or total == 0)

---
name: clean-when-not-needed
description: Delete stale artifacts/logs routinely; keep what active lanes, tracked files and baselines need
metadata:
  type: feedback
---
Delete logs and outputs as soon as no running lane needs them (clean.sh runs after every lane and every 30 min; keep list tools/fleet/keep.txt). Never delete what an active lane reads, git-tracked files, or ../build/sysroot-arm64-good. Before any commit, leave generated files (logs, dumps, stray outputs) out; build products are gitignored.
**Why:** user 2026-12-10/11: a milestone commit carried logs; 40+ GB of stale outputs.
**How to apply:** at wrap-up remove runtime logs/notes that are not needed; durable facts go to notes ([[notes-protocol]]).

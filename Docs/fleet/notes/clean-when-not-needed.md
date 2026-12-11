---
name: clean-when-not-needed
description: Delete eden build/test artifacts and lane logs once nothing needs them (ongoing housekeeping)
metadata:
  type: feedback
---

Keep the eden tree clean: delete artifacts and logs as soon as no running or parked lane needs them. Never delete what an active lane reads (its logs/.sid/.cont, progress, test-results, arm64 outputs still cited by live work, sysroot-arm64), git-tracked files (eden-os/out/local), or parked x86 lanes' logs (N3/O/P/Q/S).

**Why:** user, 2026-12-10, chose "stale only" cleanup and added "when not needed" — i.e. make it routine. First pass removed 88 x86-era dirs in eden-os/out (37G -> 13G) and finished-lane logs.

**How to apply:** when a lane finishes and its successor is queued, delete fleet/logs/<lane>.log* and its out/ scratch the successor no longer needs. Related: [[eden-worker-workflow]], [[leave-running-lanes-alone]].

Automated 2026-12-11 after the user objected that the milestone commit carried logs/outputs ("a script should have cleaned after each run"): fleet/clean.sh (keep list fleet/keep.txt) runs after every lane finish and every 30 min from fleet.sh; first run freed 43G (57G -> 14G). tools/tests/*.host.txt untracked + gitignored. Before any milestone commit, review `git status` for generated files (logs, *.host.txt, dumps, stray files) and leave them out.

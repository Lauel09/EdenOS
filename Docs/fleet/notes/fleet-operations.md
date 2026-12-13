---
name: fleet-operations
description: Fleet size, engines/models, isolation, heat and cost rules for running tools/fleet
metadata:
  type: feedback
---
- Size: 10 work lanes + BULKTEST + BULKTEST2 + COORD (../fleet/max 13); lower only for heat, and say so. caffeinate -ims while running.
- Runs itself: fleet.sh queues/requeues, COORD verifies, queues successors, commits per verified gate with a CHANGELOG entry. Drain: touch ../fleet/stop.
- Isolation (CANON H1): each writing lane in ../wt/<L> (branch lane/<L>), sysroot ../build/sysroot-<L>, objdir ../build/out/arm64-obj-<L>. Testers boot on a clone of ../build/sysroot-arm64-good (../coord/good.txt); refresh it at each R1-R9 PASS.
- Engines: opencode (default) or agy (LANE_ENGINE=agy, lane-agy.sh; agy print mode needs --mode auto + a never-ask prompt). agy lanes don't show in opencode watchers.
- Models: free/unlimited first; paid models (e.g. Go deepseek) only when the user allows, per lane. COORD model in models-coord.txt.
- Heat/cost: opencode snapshot false (oc-xdg/opencode.json), lanes under taskpolicy -b, no scans of /System, git grep only.
- Edit running scripts only by atomic replace (tmp + sh -n + mv).
- End of a run: wip-push.sh / runtime-push.sh snapshot lanes without touching them; fold lane files into the main branch per lane.
**Why:** user rulings 2026-12-10..13.
**How to apply:** tools/fleet/README.md has setup; Docs/fleet/STATE.md has live state.

---
name: fleet-operations
description: Fleet size, engines/models, isolation, heat and cost rules for running tools/fleet
metadata:
  type: feedback
---
- Size: 13 work lanes + BULKTEST + BULKTEST2 + BULKTEST3 + COORD (../fleet/max 17, BOOT_SLOTS="1 2 3"; Mac mini ruling 2026-12-13); lower only for heat, and say so. caffeinate -ims while running.
- Runs itself: fleet.sh queues/requeues, COORD verifies, queues successors, commits per verified gate with a CHANGELOG entry. Drain: touch ../fleet/stop.
- Isolation (CANON H1): each writing lane in ../wt/<L> (branch lane/<L>), sysroot ../build/sysroot-<L>, objdir ../build/out/arm64-obj-<L>. Testers boot on a clone of ../build/sysroot-arm64-good (../coord/good.txt); refresh it at each R1-R9 PASS.
- Engines: opencode (default) or agy (LANE_ENGINE=agy, lane-agy.sh; agy print mode needs --mode auto + a never-ask prompt). agy lanes don't show in opencode watchers.
- Models: free models only, preferring Ember and Savant (models.txt: muse-ember-1.1-free, subq-savant-1.4-free, nemotron-3.5-super-vl-free, deepseek-v4.1-flash-free, iceman-contributor-free; models-coord.txt: deepseek-v4.1-flash-free + free Ember/Savant; user 2026-12-13).
- Heat/cost: opencode snapshot false (oc-xdg/opencode.json), lanes under taskpolicy -b, no scans of /System, git grep only.
- Edit running scripts only by atomic replace (tmp + sh -n + mv).
- End of a run: wip-push.sh / runtime-push.sh snapshot lanes without touching them; fold lane files into the main branch per lane.
- MCP & future harness: `tools/fleet/fleet-mcp.py` exposes safe fleet status/read/queue tools over stdio MCP (registered in `oc-xdg/opencode/opencode.json`). Future direction (user 2026-12-14): build a smarter Raven/Hermes-inspired DAG + memory harness layer on top of `tools/fleet`.
**Why:** user rulings 2026-12-10..14.
**How to apply:** tools/fleet/README.md has setup; Docs/fleet/STATE.md has live state.

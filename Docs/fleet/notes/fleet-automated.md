---
name: fleet-automated
description: Since 2026-12-11 23:00 the eden fleet runs itself (COORD lane); Opus should not monitor or review; tooling lives in repo tools/fleet
metadata:
  type: feedback
---

User 2026-12-11: "Make sure all of this ALL OF THIS is automated without you wasting a single token" and "whatever memory tool script notes ... should go on the repo and remote too in the commits ... I am going to run them all on my mac mini too".

Done: fleet tooling moved to eden-os/tools/fleet (fleet.sh, lane.sh, clean.sh, preamble, coord.txt, lane-footer.txt, models, qemu shims, install.sh, README); runtime eden/fleet symlinks to it (install.sh recreates it on any machine). fleet.sh auto-requeues persistent lanes (BULKTEST) and starts a COORD lane (deepseek) that verifies reports, requeues/queues successors, applies small blockers, maintains Docs/fleet/STATE.md, writes user questions to fleet/QUESTIONS.md (+osascript notification), and commits+pushes at the desktop milestone. Memory notes mirrored to eden-os/Docs/fleet/notes/ (COORD reads them). Lane cap: fleet/max (13, see [[fleet-size]]).

**How to apply:** don't arm monitors or review lanes; when the user asks, read Docs/fleet/STATE.md and fleet/QUESTIONS.md. When I save a new memory about the fleet/project, also copy it into eden-os/Docs/fleet/notes/. Edit tools/fleet scripts only by atomic replace (running bash reads incrementally). Old pre-repo scripts in fleet/parked/pre-repo.

HEAT 2026-12-11 23:04: overheat at 8 lanes (load 13.7) from lane greps/git/host-binary scans, not QEMU. Fix: lane.sh runs non-BULKTEST lanes under `taskpolicy -b` (efficiency cores, LANE_NICE), preamble HEAT rule (git grep, no scans of /System, ~/proto target), fleet/max 7.

SAFE EDITS 2026-12-11 23:3x: lanes edited A64-gate-boot.sh in place while BULKTEST ran it -> bogus syntax error, lane spent turns investigating. Fix: gate-boot/ladder self-snapshot (GATE_SNAPSHOT/GATE_SELF), preamble SAFE EDITS rule (tmp + sh -n + mv; rerun once on syntax error).

2026-12-11 23:5x: user asked for one more testing flow -> BULKTEST2 (LANE_ROLE=bulktest, persistent), gate scripts use BOOT_SLOTS "1 2", claim protocol fleet/claims/<lane>-<mtime>, out/arm64-bulktest2. fleet/max 8 (heat: 2 guests now possible).

HEAT 2026-12-12 02:18: load 26 from OpenCode per-step git snapshots of the whole eden-os tree (~/.local/share/opencode/snapshot), worse with faster models (Ember). Fix: fleet oc-xdg/opencode/opencode.json = {"snapshot": false} (repo tools/fleet/oc-xdg too); install.sh now always copies it. Running opencode runs only pick up config on restart. Never re-enable snapshots for lanes.
User 2026-12-12 02:2x: also set "snapshot": false in user's ~/.config/opencode/opencode.json (desktop app + own sessions); backup was in session scratchpad.

2026-12-12 11:3x: COORD runs on Claude Sonnet (user choice): lane.sh execs tools/fleet/coord-claude.sh for COORD when fleet/coord.engine exists (model name on line 1). Runs Sonnet only if done/reports/test-results changed since last run or 30 min passed; else cheap skip. Opus stays out of the loop. clean.sh now also deletes gate*.img/ladder*.img older than 60 min in eden-os/out (skips open files and keep.txt path components). Freed ~155 GB; the 3 milestone-proof ladder images (A1f-r9conf, A2g-r5smp1/4) were lost to a keep-list bug (fixed), logs kept.

BASELINE 2026-12-12 12:4x (user: "seamless flow"): preamble+coord LAST-GOOD BASELINE rule — testers boot each request on APFS clone of ../build/sysroot-arm64-good + its named artifacts (mkimage --root); live sysroot only for integration ladder, bisect culprit on failure; testers create baseline at next R1-R9 PASS (../coord/good.txt).

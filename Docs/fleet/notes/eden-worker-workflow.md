---
name: eden-worker-workflow
description: "How the user wants roadmap work done — Opus coordinates, spawns opencode hy4-flash-free workers, verifies their output"
metadata:
  node_type: memory
  type: user
  originSessionId: e9f5634b-b04e-431c-99a4-7c7678a06aff
  modified: 2026-12-10T10:18:48.949Z
---

User wants Opus as coordinator/verifier: spawn 1-3 (more if load demands) workers via `opencode run --standalone -m opencode/hy4-flash-free --auto --title eden-lane-X "<prompt>"` in /Users/solus/Documents/eden/eden-os, then independently verify each lane. User is fine with heavy model load. Watch sessions with /Users/solus/Documents/eden/ocwatch.py (TUI over ~/.local/share/opencode/opencode.db, read-only).

**How to apply:** give lanes disjoint files, forbid commits and parallel QEMU/sysroot writes; re-run checks yourself. Related: [[commit-on-milestones]].

Always use `--standalone`: on 2026-12-10 the shared opencode background service wedged and plain `opencode run` hung silently before creating a session (empty log, no session row) for 30+ min. After launching, verify within ~3 min that a session_v2 row with the lane title exists; arm a Monitor for start/finish/stall.

Launch every lane via `/Users/solus/Documents/eden/lane.sh <lane> <prompt-file> <log> [model]` (LANE_DIR=/Users/solus/Documents/eden/eden-os): standalone, hang detection (no session in 180s, or no update 1200s with no running tool), up to 20 retries resuming the same session, final log line `EXIT n`. User asked for 20 retries (2026-12-10).

UPDATE: superseded launcher. Work now runs through the automated fleet at /Users/solus/Documents/eden/fleet/: drop `queue/<LANE>.txt` (+ optional `queue/<LANE>.env`, e.g. LANE_TOOL_STALL_S=7200 for boot lanes), run `FLEET_MAX=4 ./fleet.sh` in background. `lane.sh` rotates through ranked `models.txt` (usage limit / unavailable / deprecated / 429 -> shared `cooldown/`, resumes same session on next model), retries hangs 20x. Logs `logs/`, status `fleet.log`, finished prompts `done/<LANE>.{done,failed}.txt`. User wants zero hand-testing of models by Opus: just give work and review results (2026-12-10). Free-model availability changes; let rotation discover it.

Notify Opus only when intervention is needed: watch fleet.log for `lane X done|failed`, `queue empty`, `stopping`. Do NOT watch model switches, cooldowns, hangs or retries — the fleet handles those (user, 2026-12-10).

Reporting to user: silent by default. Only message the user for a major achievement (milestone/gate passed) or when their direction is needed. Routine reviews, queued fixes, lane completions: act silently, minimal tokens (2026-12-10).

Workers must run every check/gate/boot/build in the background (nohup ... &), started early, and never stop main work to wait on it (user, 2026-12-10). Enforced via fleet/preamble.txt, which lane.sh prepends to every fresh and resumed prompt, plus AGENTS.md "Fast commands". Edit lane.sh only by atomic replace (write new file + mv): running bash lanes read the script incrementally.

Always keep 5 lanes running on important work (FLEET_MAX=5; refill queue/ whenever a lane finishes; user says muse-ember has no limits, dozens are possible) (2026-12-10). opencode/muse-ember-1.1-free is first in models.txt. lane.sh restarts a lane in a fresh session on the SAME model when context > LANE_CTX_MAX (160k) or on an overflow error, passing progress/<LANE>.md + the old session's last words; workers must keep that progress file current (preamble.txt). Host: 10 cores, 16 GB, so only 2 boot slots.

Bulk code writing / bulk testing (user, 2026-12-10, host overheats with many QEMU): only lane BULKTEST (env LANE_ROLE=bulktest in queue/BULKTEST.env) may boot; fleet/bin/qemu-system-aarch64 shim refuses everyone else. Coders compile -j2 only, file fleet/test-requests/<lane>.md; BULKTEST batches one build + serial boots, writes fleet/test-results/<lane>.md + SUMMARY.md. Requeue BULKTEST whenever it ends. Also: lanes must finish their background jobs before ending (A4b ended early once). Before renaming a queued lane, check the fleet has not already picked it up.

Heat: lanes run with XDG_CONFIG_HOME=fleet/oc-xdg (opencode config without the browse MCP; verified no browse child) and OPENCODE_DISABLE_FILEWATCHER=1, set in fleet.sh. OPENCODE_CONFIG_DIR/CONFIG_CONTENT cannot disable a global MCP (additive). Host is a fanless MacBook Air M4 (Mac16,13); Spotlight indexing of eden/ also heats (user must exclude it in System Settings).

SPEED (user 2026-12-11 "work as fast as they can with minimum wait time and wastage"): lane.sh has an early-finish guard — put LANE_MIN_S=10800 in queue/<LANE>.env for long lanes (resumes up to 3x with a stay-alive nudge unless progress/<LANE>.done-ok exists). preamble has SPEED + COORDINATION BUDGET rules; BULKTEST told FIFO, minimal boots, immediate NOT READY notes.

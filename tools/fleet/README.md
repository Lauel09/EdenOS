# eden fleet
Self-running opencode worker fleet for eden-os.
- Setup: sh tools/fleet/install.sh, opencode auth login, start ../fleet/fleet.sh.
- Lane cap: ../fleet/max. Drain: touch ../fleet/stop.
- COORD lane reviews, queues work, commits at milestones with a CHANGELOG.md entry.
- Rules: preamble.txt. State: Docs/fleet/STATE.md. Notes (only store): Docs/fleet/notes/INDEX.md. Questions: Docs/fleet/QUESTIONS.md.
- Wrap-up: touch ../fleet/stop; wip-push.sh snapshots lane worktrees; fold lane files into the main branch per lane; runtime-push.sh keeps runtime state on branch fleet-runtime.
- Env: FLEET_MAX, COORD_GAP_S, COORD_EVERY_S (fleet.sh); LANE_MODELS_FILE, LANE_CTX_FRAC/LANE_CTX_MAX, LANE_MIN_S, LANE_NICE, LANE_ROLE, LANE_TOOL_STALL_S (lane.sh, set in queue/<LANE>.env).
- Gate scripts in tools/tests run from a private snapshot (GATE_SNAPSHOT) and pick bootslot 1 or 2 (BOOT_SLOTS).

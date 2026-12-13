---
name: commit-on-milestones
description: "eden-os repo — commit only when a roadmap milestone is reached, not per fix or per lane"
metadata:
  node_type: memory
  type: feedback
  originSessionId: e9f5634b-b04e-431c-99a4-7c7678a06aff
  modified: 2026-12-10T10:18:45.442Z
---

SUPERSEDED 2026-12-12 by canon.md: commit atomically at every verified lane gate (Docs/CANON.md Phase 0.4).

Old rule: In /Users/solus/Documents/eden/eden-os, do not commit after each fix or worker lane; commits happen only on milestones (ROADMAP.md milestones / gate passes). Do not offer per-lane commits.

**Why:** user said "We only commit on milestones" (2026-12-10) when offered three per-lane commits.

UPDATE 2026-12-11: user: "No commits until a testing bare minimum desktop appears. A bare minimum desktop, a button, and a menu with command line in it. When that happens you commit, till then keep working." So the ONLY commit trigger now is: guest shows a desktop with a clickable button and a menu that opens a command line (terminal). Don't propose commits for gate passes before that.

**How to apply:** keep verified work uncommitted in the tree; when a milestone gate passes, propose one milestone commit. See [[eden-worker-workflow]].

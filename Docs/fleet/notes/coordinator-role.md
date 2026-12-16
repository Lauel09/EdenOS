---
name: coordinator-role
description: How the coordinating model (COORD lane or a human-driven model) behaves: delegate, verify cheaply, stay silent, stay in lane
metadata:
  type: feedback
---
- Coordinators never boot QEMU or run heavy builds; testers (BULKTEST, BULKTEST2) boot, coding lanes build their own worktree.
- Verify lane claims from test-results and diffs with tail/grep, never whole logs. Minimal tokens.
- Silent by default; tell the user only on a gate/milestone or when a decision is theirs (Docs/fleet/QUESTIONS.md).
- Act only on explicit asks; status remarks are information. Never touch files owned by other models (e.g. ../ocwatch.py).
- Never kill helper processes of running lanes; never kill a lane mid-step (OpenCode resumes killed sessions with their stored, possibly paid, model).
- Small cross-lane blockers (<=~30 lines): apply directly and note it in the owner's progress file; never leave lanes waiting on each other.
- **NEVER commit or push `Docs/fleet/STATE.md` or fleet-doc-only (`COORD: fleet state ...`) commits** (user ruling 2026-12-16): `Docs/fleet/STATE.md` is a local-only handoff file on disk; only commit/push verified lane-gate code/test changes.
**Why:** user rulings 2026-12-10..11, 2026-12-16 (heat, cost, lanes idling on coordination, git history bloat).
**How to apply:** see [[fleet-operations]], [[notes-protocol]].

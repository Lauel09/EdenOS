---
name: docs-minimal
description: Bare-minimum md, no code in docs, CHANGELOG entry with each commit, no comments in fleet scripts, minimal tokens
metadata:
  type: feedback
---
Docs are bare minimum: no code blocks, diffs or logs in md. Every commit gets a CHANGELOG.md entry. Fleet scripts: no comments beyond a header; usage in tools/fleet/README.md. STATE.md <= 15 lines (local-only, never committed). Compat notes: update one rolling `Docs/compat/<subsystem>.md` per subsystem (e.g. `Security.md`, `libxpc.md`, `Foundation.md`); never create new per-lane `Docs/compat/<LANE>.md` files (user 2026-12-16). Replies and notes terse.
**Why:** every lane reads docs; bloat costs tokens (user 2026-12-11, 2026-12-16).
**How to apply:** preamble DOCS rule; COORD enforces at commit.

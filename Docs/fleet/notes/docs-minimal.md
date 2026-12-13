---
name: docs-minimal
description: Bare-minimum md, no code in docs, CHANGELOG entry with each commit, no comments in fleet scripts, minimal tokens
metadata:
  type: feedback
---
Docs are bare minimum: no code blocks, diffs or logs in md. Every commit gets a CHANGELOG.md entry. Fleet scripts: no comments beyond a header; usage in tools/fleet/README.md. STATE.md <= 15 lines. Replies and notes terse.
**Why:** every lane reads docs; bloat costs tokens (user 2026-12-11).
**How to apply:** preamble DOCS rule; COORD enforces at commit.

---
name: lanes-dont-overcoordinate
description: Lane prompts must not make workers block on ownership; small cross-lane fixes are allowed, coordinator applies tiny blockers itself
metadata:
  type: feedback
---

User 2026-12-11: "Why are models wasting so much time on coordinating?" — A14 spent many turns deliberating whether/how to get X3 to apply a 3-line loader fix, because my prompts had strict "Do NOT touch <other lane's files>" lists and "propose diffs in your doc" rules.

**Why:** strict ownership turned a 1-line blocker into hours of idle cross-lane waiting.

**How to apply:** fleet/preamble.txt now has a COORDINATION BUDGET rule (small <=~30-line fixes in another lane's file: just apply, note in owner's progress file; never wait idle). In new prompts keep ownership for large areas only, not "propose diffs". When a report names a small blocker with an exact diff, apply it myself right away instead of routing it through another lane's progress file. Related: [[eden-worker-workflow]].

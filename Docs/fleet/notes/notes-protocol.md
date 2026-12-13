---
name: notes-protocol
description: Where and how every model that runs or coordinates the fleet keeps notes (this folder)
metadata:
  type: reference
---
- This folder is the only persistent note store for the fleet and project; no private model memory, scratch files or chat logs hold anything that is needed.
- Start: read Docs/fleet/STATE.md, then notes/INDEX.md and the notes it lists.
- One fact per file, frontmatter name/description/metadata.type (user|feedback|project|reference); feedback/project bodies end with **Why:** and **How to apply:**. Link with [[name]].
- Add a line to INDEX.md per note. Update an existing note instead of adding a duplicate; delete notes that are wrong or superseded. Absolute dates.
- STATE.md is the live handoff (<=15 lines), rewritten, never appended. Open user questions go to Docs/fleet/QUESTIONS.md (remove when answered, record the answer as a note).
- Never store secrets; store where they are kept.
- Commit note changes with the work they belong to.
**How to apply:** applies to COORD, any coordinator model, and lanes recording user rulings.

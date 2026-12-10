# Machine-readable status

`Docs/status.jsonl` is the structured twin of `Docs/PROGRESS-archive.md`:
one JSON object per line, append-only, so agents and scripts can query
exact slices (by component, verdict, or date) instead of reading
thousands of lines of prose.

Fields:

| Field | Meaning |
|---|---|
| `date` | ISO date the entry was recorded |
| `component` | Tree area, e.g. `Developer`, `Kernel`, `tools/mkimage.sh` |
| `summary` | One-line statement of what changed or what the state is |
| `verdict` | `pass` \| `fail` \| `blocked` \| `in-progress` \| `snapshot` |
| `probe` | Path of the probe/test that backs the verdict, or `null` |
| `source` | Where the claim comes from (log path, doc section, CI job) |

Rules:

- Append new entries; never rewrite history. A later entry supersedes
  an earlier one for the same component.
- Every non-`snapshot` verdict must name a `probe` or a `source` a
  reader can re-run or re-read. No guessed causes (see `AGENTS.md`).
- `pass` is strict (AGENTS.md "Pass criteria"): OS-behavior claims
  require the probe to pass on the actual macOS host machine **and**
  in the EdenOS VM with matching per-check output. One-sided results
  are `blocked`, or labelled host-only for build tooling that cannot
  run in the guest — never `pass`.
- Validate with:

  ```sh
  python3 -c 'import json,sys; [json.loads(l) for l in open("Docs/status.jsonl")]'
  ```

`PROGRESS.md` / `Docs/PROGRESS-archive.md` remain the narrative record;
this file is the queryable one. Keep both updated in the same commit
when a stage changes state.

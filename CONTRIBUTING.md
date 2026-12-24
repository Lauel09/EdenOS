# Contributing to EdenOS

The binding rules for every change — human or agent — are in
[AGENTS.md](AGENTS.md). Read it first; this file is only a pointer and a
summary. The longer contributor guide is in
[Docs/CONTRIBUTING.md](Docs/CONTRIBUTING.md), and the license terms for
every component are indexed in [LICENSES.md](LICENSES.md).

The short version:

- **Smallest correct change** for the exact defect or feature. No
  unrelated refactors or reformatting of vendored code.
- **Never invent facts.** Every Apple ABI/layout/constant needs a named
  source (SDK header, Apple open source, host probe, or a facts-only
  spec in `Docs/specs/`). If no source answers, report `INFO_NEEDED:`
  with what you tried instead of guessing.
- **Every fix ships with a probe** under `tools/tests/` that pins its
  behavior, run on the host first, compared per check (never by totals).
- **Host-specific build fixes** are guarded (`.if ${.MAKE.OS} == Darwin`
  / `uname`) so the Linux build stays green, prefixed `macbuild:` in
  the commit message, and logged in `Docs/PROGRESS-archive.md`.
- **Commits:** one logical change, only after its probe passes. Say what
  changed, why, and the source of every Apple fact. If an AI tool wrote
  or reviewed part of it, say which part and how it was tested, and end
  with `Co-Authored-By: <model name>`.
- **Never commit** build products, images, screenshots, raw logs, or
  reverse-engineering output. Build in `../build`, never in-tree.

## File header

Every new EdenOS source file and script starts with these four lines, in
the comment syntax of its language. Fill in your own name, your own
email and the year you wrote the file:

```c
/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Jane Doe
 * Contributor email: jane@example.com
 * Year written: 2026
 */
```

In shell and Python the same lines start with `#`, below the `#!` line
if there is one. In Swift and Denim they start with `//`.

- The email is public. Use one you are happy to publish.
- When you edit an existing file, leave its header as it is. Git history
  records who changed what.
- Never add this header to files imported from Apple, FreeBSD, ravynOS or
  another project. They keep their own license and notices
  ([LICENSES.md](LICENSES.md)).

`sh tools/fleet/install-hooks.sh` installs a commit check that rejects a
new file without the header.

Machine-readable project status lives in `Docs/status.jsonl`
(human explanation in `Docs/Status.md`), and the probe map is
`tools/tests/INDEX.md` (regenerate with
`python3 tools/tests/gen-index.py`).

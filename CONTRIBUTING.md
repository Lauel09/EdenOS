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
  behavior (`CHECK <key>: <value>` lines), verified on macOS first
  (either a real Mac or the `macOS reference probes` GitHub Actions job
  with the macOS version and run link), then on EdenOS, compared per
  check (never by totals) via `tools/tests/compare-parity.py` or
  `tools/tests/diff-oracle.sh`.
- **Host-specific build fixes** are guarded (`.if ${.MAKE.OS} == Darwin`
  / `uname`) so the Linux build stays green, prefixed `macbuild:` in
  the commit message, and logged in `Docs/PROGRESS-archive.md`.
- **Commits:** one logical change, only after its probe passes. Say what
  changed, why, and the source of every Apple fact. Do **not** add
  `Co-Authored-By:` or AI tool signature lines — `AGENTS.md` forbids
  them and `tools/fleet/hooks/commit-msg` strips them automatically.
  (If an AI tool wrote or reviewed part of a change, you may note that
  factually in the PR description without attribution trailers.)
- **Pull request text:** at most 250 words, using every heading of the
  template. Put logs, tables and long evidence in one comment on the PR.
- **Never commit** build products, images, screenshots, raw logs, or
  reverse-engineering output. Build in `../build`, never in-tree.

## Contributor terms

You keep the copyright in your work and license it under the license of the
files you change, which is MPL-2.0 for most of EdenOS. You also
allow the project to move it to another open-source license later, never to
a closed one. Read [CONTRIBUTOR-TERMS.md](CONTRIBUTOR-TERMS.md), sign off
every commit with `git commit -s`, and tick the box in the pull request.

You do not need to agree to anything to use, test, change or fork EdenOS.

## Contributing without a Mac

You do not need a physical Mac to obtain macOS reference outputs for
command-line probes:

1. **Write the probe** under `tools/tests/` (`.c`, `.m`, `.mm`, `.cpp`,
   `.cc`, or `.cxx`) printing `CHECK <key>: <value>` lines, and opt it
   in by adding `/* EDEN-MACOS-REF: <optional clang flags> */` within
   the first 40 lines.
2. **Get the macOS reference result from the PR:** opening or updating a
   PR touching `tools/tests/**` triggers
   `.github/workflows/macos-reference.yml` (also runnable manually via
   `workflow_dispatch`). Note that a **first-time contributor's run may
   wait for a maintainer to approve it** before GitHub Actions starts
   the job. The job runs each opted-in probe for both `arm64` and
   `x86_64`, records both in the job summary, and uploads separate raw
   files (`*.macos-arm64.txt` and `*.macos-x86_64.txt`) as an artifact.
   Record the exact macOS version/build and run link from the job
   summary.
3. **Run the probe in EdenOS before and after your fix**, then generate
   the per-check comparison table (runs on Linux and macOS with Python
   stdlib only). **Always compare the same architecture on both sides**
   (`macos-arm64` against EdenOS `arm64`, or `macos-x86_64` against
   EdenOS `amd64`/`x86_64`):
   ```sh
   python3 tools/tests/compare-parity.py --arch <arm64|x86_64> <probe.macos-<arch>.txt> <eden-before.txt> <eden-after.txt>
   ```
   Paste the resulting Markdown table into a comment on the PR. In the PR
   description, give the result, the macOS version, the GitHub Actions run
   link and a link to that comment.

**Limits:**
- Changes requiring screenshots, pointer clicks, or keyboard input still
  need a maintainer or contributor with a Mac.
- Hardware and driver changes still need real hardware.
- A full EdenOS build and boot on a Linux PC is **not yet proven**; do
  not assume or claim that it works end-to-end on Linux.

## File header

Every new EdenOS source file and script starts with these four lines, in
the comment syntax of its language. Fill in your own name, your own
email and the year you wrote the file:

```c
/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Jane Doe
 * Contributor email: jane@example.com
 * Year: 2026
 */
```

In shell and Python the same lines start with `#`, below the `#!` line
if there is one. In Swift and Denim they start with `//`.

In Atlas (`CoreServices/Filer`), Pulse and Beacon, the first line is replaced by these two:

```c
 * SPDX-License-Identifier: GPL-3.0-only
 * Additional permission: LICENSES/EdenOS-app-exception.txt
```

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

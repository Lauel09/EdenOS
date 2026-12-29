# EdenOS Fleet Tooling (`tools/fleet/`)

Active verification, hygiene, and isolation tools used by EdenOS contributors and the Gemini Desktop fleet:

- `verify-bin.sh` — Mach-O arch, `install_name`, zero host/Homebrew/`@rpath` leaks, and zero `amd64` AVX/AVX2/FMA verification.
- `verify-code.sh` — `cppcheck` high-signal static analysis (`--strict`, `--git-diff`) and host ASan/UBSan test runner (`--asan`).
- `slot-sysroot.sh` — Instant APFS copy-on-write (`cp -cR`) per-slot sysroot snapshots (`create`, `path`, `diff`, `promote`, `clean`).
- `install-hooks.sh` + `hooks/` — Version-controlled strict `pre-commit`, `commit-msg`, `post-commit`, `post-merge` and `pre-push` git hooks. `gui-evidence.sh covers <ref>` checks that a desktop-gate pass covers a PR or its batch before merging; `gui-programs.sh promote` (called by `post-merge`) copies tested programs from the track that built them when they match main exactly.
- `HB-GUI-interact-gate.sh` (in `tools/tests/`) — the desktop gate: builds the UI programs, boots arm64 once, and checks by terminal commands (login to desktop, no panic/crash, desktop programs running, SkyLightServer restarts after `kill -9`, test apps stay alive 20 s, idle CPU within limit), always closing the VM. The maintainer checks look and feel by hand.
- `clean.sh` — Automated disk-space reclamation. Also compresses idle logs in place and removes idle temporary worktrees that hold no uncommitted work.
- `share-source.py` — Shares the unchanged source files of a worktree with the main checkout (APFS clones), so that a worktree does not cost a second 5.8 GB. `track.sh new` and `clean.sh` call it.
- `test-fleet.sh` — Host-only checks for these tools in temporary git repositories (no real tracks, builds or hooks are touched).

Legacy OpenCode/Claude/Raven harness scripts live in `tools/fleet/archive/` for reference only — do not use them in active workflows.

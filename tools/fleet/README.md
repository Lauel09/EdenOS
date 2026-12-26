# EdenOS Fleet Tooling (`tools/fleet/`)

Active verification, hygiene, and isolation tools used by EdenOS contributors and the Gemini Desktop fleet:

- `verify-bin.sh` — Mach-O arch, `install_name`, zero host/Homebrew/`@rpath` leaks, and zero `amd64` AVX/AVX2/FMA verification.
- `verify-code.sh` — `cppcheck` high-signal static analysis (`--strict`, `--git-diff`) and host ASan/UBSan test runner (`--asan`).
- `slot-sysroot.sh` — Instant APFS copy-on-write (`cp -cR`) per-slot sysroot snapshots (`create`, `path`, `diff`, `promote`, `clean`).
- `install-hooks.sh` + `hooks/` — Version-controlled strict `pre-commit` and `commit-msg` git hooks.
- `clean.sh` — Automated disk-space reclamation. Also compresses idle logs in place and removes idle temporary worktrees that hold no uncommitted work.
- `share-source.py` — Shares the unchanged source files of a worktree with the main checkout (APFS clones), so that a worktree does not cost a second 5.8 GB. `track.sh new` and `clean.sh` call it.

Legacy OpenCode/Claude/Raven harness scripts live in `tools/fleet/archive/` for reference only — do not use them in active workflows.

# EdenOS Fleet Tooling (`tools/fleet/`)

Active verification, hygiene, and isolation tools used by EdenOS contributors and the Gemini Desktop fleet:

- `verify-bin.sh` — Mach-O arch, `install_name`, zero host/Homebrew/`@rpath` leaks, and zero `amd64` AVX/AVX2/FMA verification.
- `verify-code.sh` — `cppcheck` high-signal static analysis (`--strict`, `--git-diff`) and host ASan/UBSan test runner (`--asan`).
- `slot-sysroot.sh` — Instant APFS copy-on-write (`cp -cR`) per-slot sysroot snapshots (`create`, `path`, `diff`, `promote`, `clean`).
- `install-hooks.sh` + `hooks/` — Version-controlled strict `pre-commit` and `commit-msg` git hooks.
- `clean.sh` — Automated disk-space reclamation.

Legacy OpenCode/Claude/Raven harness scripts live in `tools/fleet/archive/` for reference only — do not use them in active workflows.

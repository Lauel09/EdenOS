# Hard Blockers (For Smarter Models)

Maintained by COORD. Free-model lanes leave hard architectural/kernel/multi-component blockers here so the user can hand them directly to a smarter model (Carbon/Opus) without asking. Remove items once committed and verified on `main`.

## Phase 0 — Harness
- None currently open (H-harness hardening landed in `7c5f45608`).

## Phase 1 — XNU / Mach / dyld / libSystem
- **Live-sysroot R1–R9 ladder refresh cadence:** keep `../build/sysroot-arm64-good` refreshed whenever kernel/core-lib promotions accumulate significantly.

## Phase 2 — Networking, Security, Brew, Xcode CLT
- **`BREW-GATE` final `ca-certificates` post-install (`/usr/bin/security`):** `HB-brew3` (`tools/tests/HB-brew-gate.sh`) verified unmodified `curl` HTTPS (`--cacert /etc/ssl/cert.pem` + default CA), `git clone https://...`, Homebrew `install.sh`, and pouring, linking, and running all 6 prebuilt bottles (`ripgrep`, `jq`, `git`, `neovim`, `python@3.15`, `node`); only `ca-certificates` `post-install` exits non-zero because `/usr/bin/security` is missing (for `security find-certificate -a -p` against `/etc/ssl/cert.pem`). Implement minimal `/usr/bin/security` and re-run `HB-brew-gate.sh` for 0-warning `BREW-GATE-PASS`.

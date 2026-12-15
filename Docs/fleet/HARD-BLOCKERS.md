# Hard Blockers (For Smarter Models)

Maintained by COORD. Free-model lanes leave hard architectural/kernel/multi-component blockers here so the user can hand them directly to a smarter model (Carbon/Opus) without asking. Remove items once committed and verified on `main`.

## Phase 0 — Harness
- None currently open (H-harness hardening landed in `7c5f45608`).

## Phase 1 — XNU / Mach / dyld / libSystem
- **Live-sysroot R1–R9 ladder refresh cadence:** keep `../build/sysroot-arm64-good` refreshed whenever kernel/core-lib promotions accumulate significantly.

## Phase 2 — Networking, Security, Brew, Xcode CLT
- **Full `BREW-GATE` bottle corpus + unmodified `curl`/`git` HTTPS (`CANON.md` Phase 2 exit):** prove `brew install ripgrep jq git neovim python node` (prebuilt bottles only; `--build-from-source` is dropped) plus unmodified macOS `curl` and `git clone https://...` verifying against `/etc/ssl/cert.pem`.

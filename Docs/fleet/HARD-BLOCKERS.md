# Hard Blockers (For Smarter Models)

Maintained by COORD. Free-model lanes leave hard architectural/kernel/multi-component blockers here so the user can hand them directly to a smarter model (Carbon/Opus) without asking. Remove items once committed and verified on `main`.

## Phase 0 — Harness
- None currently open (H-harness hardening landed in `7c5f45608`).

## Phase 1 — XNU / Mach / dyld / libSystem
- **HFS `VNOP_CLONEFILE` (`K5`):** `clonefile(2)`/`fclonefileat(2)` currently return `ENOTSUP` on the root HFS volume (`C123` verified syscall validation, kernel FS vnop remains unimplemented).
- **`/usr/bin/arch` non-TTY output:** omits trailing `\n` when stdout is not a TTY (found during `C95` `CORPUS-CLI-100` audit).
- **Live-sysroot R1–R9 ladder refresh cadence:** keep `../build/sysroot-arm64-good` refreshed whenever kernel/core-lib promotions accumulate significantly.

## Phase 2 — Networking, Security, Brew, Xcode CLT
- **Real `configd` / `SystemConfiguration` dynamic store + `mDNSResponder` reliability (`B69`/`B72`):** `scutil --show` currently reports no `configd`, and `B69` DNS probes flake on `mDNSResponder` mute / no-DHCP boots. Needs a clean-room `configd` Mach service + deterministic DHCP→DNS→mDNSResponder wiring.
- **Full `BREW-GATE` bottle corpus + unmodified `curl`/`git` HTTPS (`CANON.md` Phase 2 exit):** prove `brew install ripgrep jq git neovim python node` (prebuilt bottles only; `--build-from-source` is dropped) plus unmodified macOS `curl` and `git clone https://...` verifying against `/etc/ssl/cert.pem`.
- **Idiomatic Denim CLT + image wiring (`D1`/`D2`/`D3`):** refactor `tools/clt/xcode-select/` and `tools/clt/xcrun/` against `~/denim/lang/llms.txt` (raw/multiline strings, built-in/stdlib methods, `denim fmt --check`, strict `unproved = "error"`) and update `tools/clt/clt-install.sh` to install the compiled Denim binaries instead of shell `xcode-select.sh`/`xcrun.sh`.

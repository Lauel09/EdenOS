---
name: denim
description: User's language at ~/denim; use in eden via emit-C + cross clang or host build; strict checks; replaces protolang
metadata:
  type: reference
---
Denim lives at ~/denim (compiler in ~/denim/lang, release binary ~/denim/lang/target/release/denim, symlink ~/.local/bin/denim; replaces protolang — never use proto/~/proto). If ~/denim/lang/target/release/denim is older than ~/denim/lang sources (or missing new stdlib intrinsics), rebuild it in release mode (`cargo build --release --manifest-path ~/denim/lang/Cargo.toml`). Compiles to portable C (emit-C + cross clang for arm64, or host build). Before writing any Denim code, models MUST read `~/denim/lang/llms.txt`. Always work in strict mode (`[checks] unproved = "error"` in `package.toml`) and consider/follow all compiler hints to make every check provable; exceptions with reason in Docs/fleet/denim-feedback.md.
**Why:** user renamed/evolved protolang to Denim and ruled to always stick to Denim and remove everything proto (2026-12-15).
**How to apply:** primary immediate target (user 2026-12-15): `xcode-select` + `xcrun` + CLT management CLIs written in idiomatic strict Denim (`unproved = "error"`, following `~/denim/lang/llms.txt` and using the new stdlib APIs `fs.read_link`/`set_mode`/`real_path`/`temp_dir`/`make_temp_dir`, `os.euid`, `io.Stream.is_tty`, `proc.status`). Queue a follow-up lane (D3) to audit and refactor D1's `~/denim/xcode-select` (which was written before `llms.txt` and those stdlib APIs existed) into idiomatic Denim. Shift effort off `brew --build-from-source` (dropped; prebuilt brew package installs are sufficient for now). Later: host tools, parsers, daemons.

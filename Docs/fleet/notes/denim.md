---
name: denim
description: User's language at ~/denim; use in eden via emit-C + cross clang or host build; strict checks; replaces protolang
metadata:
  type: reference
---
Denim lives at ~/denim (compiler in ~/denim/lang, release binary ~/denim/lang/target/release/denim, symlink ~/.local/bin/denim; replaces protolang — never use proto/~/proto). If ~/denim/lang/target/release/denim is older than ~/denim/lang sources (or missing new stdlib intrinsics), rebuild it in release mode (`cargo build --release --manifest-path ~/denim/lang/Cargo.toml`). Compiles to portable C (emit-C + cross clang for arm64, or host build). Before writing any Denim code, models MUST read `~/denim/lang/llms.txt`. Always work in strict mode (`[checks] unproved = "error"` in `package.toml`) and consider/follow all compiler hints to make every check provable; exceptions with reason in Docs/fleet/denim-feedback.md.
**Why:** user renamed/evolved protolang to Denim and ruled to always stick to Denim and remove everything proto (2026-12-15).
**How to apply:** primary immediate target (user 2026-12-15): `xcode-select` CLI written in Denim (Apple-compatible `-p`/`-s`/`-r`/`-v` + terminal `--install` to manage/stage the EdenOS Xcode Command Line Tools bundle), shifting effort off `brew --build-from-source` (dropped; prebuilt brew package installs are sufficient for now). Later: host tools, parsers, daemons.

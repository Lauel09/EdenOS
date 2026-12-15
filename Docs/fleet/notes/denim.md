---
name: denim
description: User's language at ~/denim; use in eden via emit-C + cross clang or host build; strict checks; replaces protolang
metadata:
  type: reference
---
Denim lives at ~/denim (compiler in ~/denim/lang, release binary ~/denim/lang/target/release/denim, symlink ~/.local/bin/denim; replaces protolang — never use proto/~/proto). Compiles to portable C (emit-C + cross clang for arm64, or host build). Model-written Denim uses `[checks] unproved = "error"`; exceptions with reason in Docs/fleet/denim-feedback.md.
**Why:** user renamed/evolved protolang to Denim and ruled to always stick to Denim and remove everything proto (2026-12-15).
**How to apply:** primary immediate target (user 2026-12-15): `xcode-select` CLI written in Denim (Apple-compatible `-p`/`-s`/`-r`/`-v` + terminal `--install` to manage/stage the EdenOS Xcode Command Line Tools bundle), shifting effort off `brew --build-from-source` (dropped; prebuilt brew package installs are sufficient for now). Later: host tools, parsers, daemons.

---
name: protolang
description: User's language at ~/proto; use in eden via emit-C + cross clang or host build; strict checks
metadata:
  type: reference
---
protolang lives at ~/proto (read-only unless asked; CLI ~/.local/bin/proto, emits C11). Proven: proto build --emit-c + cross clang for arm64, and host-built macOS binaries run unmodified in the guest. Model-written protolang uses `[checks] unproved = "error"`; exceptions with reason in Docs/fleet/protolang-feedback.md.
**Why:** user wants protolang used in Eden (2026-12-11).
**How to apply:** candidates: host tools, parsers, `xcode-select` (Apple-compatible `-p`/`-s`/`-r`/`-v` + terminal `--install` that fetches/stages the EdenOS CLT bundle for `brew` and self-hosting, user 2026-12-14), later daemons once C interop exists.

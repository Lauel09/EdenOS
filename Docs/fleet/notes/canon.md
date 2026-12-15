---
name: canon
description: Docs/CANON.md is the plan since 2026-12-12; phases 0-5; rpc.h WS / P-lanes / return-0 stubs frozen
metadata:
  type: project
---
Docs/CANON.md is the plan (2026-12-12). Phases: 0 harness -> 1 CLI parity -> 2 net/Security/brew/Xcode CLT (BREW-GATE + CLT + Denim xcode-select) -> 3 headless frameworks -> 4 Apple display stack (UNMODIFIED-COCOA-GATE) -> 5 apps/Swift/Denim desktop. Frozen: ravynOS rpc.h WindowServer patching, host proto/protolang ports, return-0 stubs, and `brew install --build-from-source` (dropped 2026-12-15: prebuilt brew package installs are sufficient; shift effort to Xcode CLT + `xcode-select` CLI in Denim at `~/denim/`). Commits: atomic per verified gate.
**Why:** user replaced ad-hoc milestones with one bottom-up plan.
**How to apply:** queue and judge all work by CANON phase.

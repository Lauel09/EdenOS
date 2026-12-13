---
name: canon
description: User 2026-12-12 adopted Carbon's audit+plan as canon (Docs/CANON.md); bottom-up phases 0-5 replace the desktop-first north star
metadata:
  type: project
---
Docs/CANON.md is the canon plan for eden-os from 2026-12-12. Phase order: 0 harness (worktrees, APFS sysroot clones, warm-VM <1s runner, EDEN_UNIMPL_LOG, atomic commits) -> 1 CLI parity (CORPUS-CLI-100) -> 2 net/Security/brew (BREW-GATE) -> 3 headless frameworks -> 4 real Apple display stack (UNMODIFIED-COCOA-GATE) -> 5 apps/Swift/protolang desktop.
Frozen: ravynOS rpc.h WindowServer patching, host protolang ports (P lanes), return-0 stubs. Parked lanes A13 A20 A22 A23 A24 P12 P13 C3 (pre-canon tree snapshot: git stash "pre-canon snapshot 2026-12-12" + fleet/parked/precanon-untracked-20261212.tgz).
Commits: atomic per verified gate (supersedes [[commit-on-milestones]]).

**How to apply:** queue/judge all work by CANON phases; fleet = H1-H2, B1-B3, F1-F3, W1-W2 + BULKTEST x2 + COORD ([[fleet-size]]).

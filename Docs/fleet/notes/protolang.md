---
name: protolang
description: User's own language protolang (~/proto, CLI `proto`) — wants it used in eden-os; hello world path proven host-side
metadata:
  type: project
---

User's language protolang lives at ~/proto (compiler in Rust, CLI ~/.local/bin/proto, emits portable C11). User wants to employ it in eden-os (2026-12-11); C interop (M9) and other parts not built yet. Treat ~/proto as read-only unless asked.

Path proven 2026-12-11: `proto build --emit-c hello.c` -> cross clang `--target=aarch64-apple-darwin --sysroot=<ravynOS-arm64.sdk> -lSystem` -> Mach-O arm64 for the guest (artifacts eden-os/out/protohello/). No --target flag in proto; cross-compile the emitted C. Guest run PASSED BULKTEST cycle319 (2026-12-11): printed in eden arm64 guest, rc 0; staged as sysroot-arm64/usr/local/bin/protohello.

Candidate uses, ordered: kcgen.py rewrite (host tool, no interop), terminal VT parser / FDT parser (needs C export + .h), UEFI loader/daemons (needs M9 + freestanding). Related: [[eden-worker-workflow]].
PROTO2 PASS cycle340 (2026-12-11): HOST-built binary (macOS SDK 26.2, chained fixups, minos 26.0) runs unmodified in eden guest -> proto build on Mac + copy works, no cross step.

STRICT MODE (user 2026-12-11): protolang written by models uses `[checks] unproved = "error"` (strictest) in package.toml unless practically impossible; exceptions narrow + reason in Docs/fleet/protolang-feedback.md. In preamble PROTOLANG STRICT rule.

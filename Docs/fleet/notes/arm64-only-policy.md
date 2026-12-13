---
name: arm64-only-policy
description: Build/test arm64 only; x86_64 build + one tester x86_64 boot at each MAJOR milestone
metadata:
  type: feedback
---
Build and boot arm64 only (qemu-system-aarch64 -accel hvf). x86_64 code paths stay intact behind arch guards. At each MAJOR milestone: build x86_64 and have a tester boot it to login once (create ../fleet/x86-boot-allowed for that run, delete after; the qemu-system-x86_64 shim refuses otherwise).
**Why:** x86_64 guests run under slow TCG on Apple Silicon (user 2026-12-10, milestone rule 2026-12-11).
**How to apply:** fleet.sh exports TARGET_ARCH=arm64; see [[portable-any-machine]].

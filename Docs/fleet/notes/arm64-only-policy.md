---
name: arm64-only-policy
description: eden-os builds and tests arm64 only; x86_64 never booted by lanes, built only at major milestones
metadata:
  type: project
---

From 2026-12-10 the user ruled: build and test arm64 only (qemu-system-aarch64 -accel hvf). Never boot x86_64; x86_64 is built/checked only at a "major major milestone", by the coordinator. Keep x86_64 code paths intact behind arch guards.

**Why:** x86_64 guests run under TCG emulation on this Apple Silicon Mac (slow); arm64 runs native via HVF.

**How to apply:** fleet.sh exports TARGET_ARCH=arm64 and puts fleet/bin first in PATH, where a qemu-system-x86_64 shim exits 97. AGENTS.md "Architecture policy" + fleet/preamble.txt say the same. x86-era lanes N3/O/P/Q/S are parked in fleet/parked/ for the next x86 milestone. arm64 port lanes A1 kernel, A2 loader+platform (owns Docs/arm64/BOOT-CONTRACT.md), A3 userland (../build/sysroot-arm64), A4 image+harness, A5 kexts. Lanes nohup their gates: when stopping lanes, also kill orphaned runner scripts (scratchpad/*.sh) and their QEMU. Related: [[eden-worker-workflow]].

UPDATE 2026-12-11 (user: "Yes once a MAJOR milestone"): at every MAJOR milestone, build x86_64 (lane authorized in its prompt, like X1) AND have BULKTEST boot an x86_64 guest to login: once. fleet/bin/qemu-system-x86_64 shim now execs real QEMU only for LANE_ROLE=bulktest while fleet/x86-boot-allowed exists — coordinator creates it for the milestone run and deletes it after. Related: [[portable-any-machine]].

---
name: portable-any-machine
description: "eden-os code must work flawlessly on ANY machine, amd64 or arm64 (real hw too); no QEMU-only hardcoding"
metadata:
  node_type: memory
  type: feedback
  originSessionId: 739aa9a8-c6c6-4471-b4b4-eef31c97f115
  modified: 2026-12-11T10:22:20.837Z
---

From 2026-12-11 every eden-os change must keep the OS working on any machine, amd64 or arm64, real hardware as well as QEMU. Arch-neutral code preferred; machine-dependent code in arch files or behind `__x86_64__`/`__arm64__` guards; fix shared bugs for both arches; discover addresses/IRQs/CPU counts/RAM/devices from DT/ACPI/PCI (QEMU values only as documented fallbacks); no test-only hacks.

**Why:** user, after the arm64 R9 login milestone: "from now on we must write code in a manner that OS could work flawlessly on ANY machine either amd64 or arm64".

**How to apply:** rule is in fleet/preamble.txt (PORTABILITY) and eden-os/AGENTS.md "Architecture policy"; put it in lane GOALs and check diffs for QEMU-only constants when reviewing. Builds/boots stay arm64-only per [[arm64-only-policy]] unless the user changes that; x86_64 checked at milestones.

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

From 2026-12-14 (user): **the build system and host tools must also work out-of-the-box on both Linux and macOS, on both Intel/AMD (x86_64) and arm64 hosts** ("it just works"). Never hardcode macOS-only or Homebrew-only paths/flags (`/opt/homebrew`, `stat -f`, `sed -i ''`, `cp -cR`, `shasum`, `sysctl -n`, `taskpolicy`) without portable Linux/x86_64 fallbacks (`stat -c`, `cp --reflink=auto -a`, `sha256sum`, `nproc`, etc.) in `CMakeLists.txt`, `CMakePresets.json`, `tools/*.sh`, `tools/image/*`, or `tools/fleet/*`.

**Why:** user, after the arm64 R9 login milestone: "from now on we must write code in a manner that OS could work flawlessly on ANY machine either amd64 or arm64".

**How to apply:** rule is in fleet/preamble.txt (PORTABILITY) and eden-os/AGENTS.md "Architecture policy"; put it in lane GOALs and check diffs for QEMU-only constants when reviewing. Builds/boots stay arm64-only per [[arm64-only-policy]] unless the user changes that; x86_64 checked at milestones.

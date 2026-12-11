---
name: macos-binary-compat
description: eden-os must be binary compatible with macOS in every form; WindowServer must work precisely like Apple's
metadata:
  type: project
---

User 2026-12-11: "We need to mimic and be binary compatible in all forms and manners with mac os. So we need a Window Server, and need to work precisely as they do."

**Why:** the goal is running unmodified macOS arm64 binaries, not a look-alike OS.

**How to apply:** never accept invented private protocols where Apple has one (ravynOS WindowServer with libinput/own rpc is to be re-targeted to Apple's SkyLight/Mach-service/IOHID architecture). Learn interfaces from public headers, docs and host exports/behaviour; clean room, never copy Apple code or ship Apple binaries. The /dev/fb desktop (ravyndesk) + libvterm are diagnostics only; the commit-gate desktop runs through WindowServer + AppKit with a Cocoa terminal (GNUstep Terminal port). Decisive compat test: binaries built on the host with the real macOS SDK run in the guest (PROTO2, lane A15). Mandate is in fleet/preamble.txt. Related: [[portable-any-machine]], [[commit-on-milestones]].

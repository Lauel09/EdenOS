# Fleet notes index
Read Docs/fleet/STATE.md first, then these. Protocol: [notes-protocol](notes-protocol.md).
- [Notes protocol](notes-protocol.md) — where/how any model records notes (this folder only)
- [Hard blockers](../HARD-BLOCKERS.md) — live list of Phase 0–5 blockers needing a smarter model (maintained by COORD)
- [Coordinator role](coordinator-role.md) — delegate, verify cheaply, silent, stay in lane
- [Fleet operations](fleet-operations.md) — size, engines/models, isolation, heat, cost
- [CANON](canon.md) — Docs/CANON.md phases 0-5; frozen items
- [arm64-only](arm64-only-policy.md) — arm64 builds/boots; x86_64 at MAJOR milestones
- [Portable](portable-any-machine.md) — amd64+arm64, real hw; no QEMU-only constants
- [macOS binary compat](macos-binary-compat.md) — unmodified macOS binaries; Apple-exact WindowServer
- [Freedom policy](freedom-policy.md) — user-first freedom & privacy: no signing/Gatekeeper/SIP/TCC lockdown, and all AI/location/privacy-sensitive features strictly OFF / opt-in by default
- [License](eden-license.md) — MPL-2.0 for Eden-original files; SPDX headers
- [xnu-12377](xnu-12377-move.md) — kernel move via patch stack; no KDK
- [Denim](denim.md) — ~/denim; emit-C or host build; strict checks; xcode-select CLI
- [Unified logging](logging.md) — all new daemons/frameworks/apps log via Denim logd (`os_log`/`elog`)
- [OS scope (no custom apps)](os-scope-no-custom-apps.md) — solid macOS-compatible OS + real hardware drivers (Ethernet, Wi-Fi, GPU, NVMe, USB, Audio); never build custom GUI apps
- [Hardware drivers](drivers.md) — port/adapt proven BSD/ISC/IOKit drivers (IntelMausi, OpenBSD net80211/iwm/iwx/re) instead of reinventing bare-metal NIC quirks
- [Docs minimal](docs-minimal.md) — no code in md, CHANGELOG per commit
- [Clean when not needed](clean-when-not-needed.md) — delete stale outputs; keep baselines

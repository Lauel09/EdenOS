---
name: os-scope-no-custom-apps
description: Build a solid macOS-compatible base OS + hardware drivers (Ethernet, Wi-Fi, GPU, NVMe, USB, Audio) — never build custom EdenOS GUI apps
metadata:
  type: policy
---
EdenOS is a **bare-minimum, rock-solid macOS-compatible base OS** with real hardware drivers (Ethernet, Wi-Fi, GPU/display, NVMe/VirtIO storage, USB xHCI, HID, Audio) so users can download and run whatever unmodified macOS apps and tools they want.
**Why:** user ruling (2026-12-17) — do NOT spend fleet or model effort building custom EdenOS GUI apps (`Dock`, `Filer`, `Terminal.app`, `TextEdit`, etc.).
**How to apply:**
- **BANNED:** Never queue, design, or build custom EdenOS end-user GUI applications (`W-eden-dock`, `W-eden-filer`, `HB-L6-terminal-app`, custom browsers/editors/launchers).
- **FOCUS:** Spend 100% of effort on OS layers that unmodified macOS software and real hardware require: kernel & SMP stability, real PCIe/VirtIO/USB/NVMe/Ethernet/Wi-Fi/GPU/Audio drivers, core daemons (`launchd`, `logd`, `cfprefsd`, `distnoted`, `lsd`, `ReportCrash`, `SkyLightServer`), system frameworks (`Network`, `Security`, `Foundation`, `CoreGraphics`, `CoreText`, `CoreAudio`, `Metal`, `AppKit`), and unmodified macOS CLI/GUI binary compatibility gates.

---
name: os-scope-no-custom-apps
description: Build a solid macOS-compatible base OS + hardware drivers (Ethernet, Wi-Fi, GPU, NVMe, USB, Audio) — never build custom EdenOS GUI apps
metadata:
  type: policy
---
EdenOS is a **rock-solid macOS-compatible OS** with real hardware drivers (Ethernet, Wi-Fi, GPU/display, NVMe/VirtIO storage, USB xHCI, HID, Audio) and the **authentic macOS core desktop shell (`CoreServices`)** so unmodified macOS apps interact with the same system UI surfaces (login screen, menu bar + `NSStatusBar`, `Dock` + `NSDockTile`, `SkyLight` window management, `Cmd+Tab`, `LaunchServices`) with minimal difference.
**Why:** user rulings (2026-12-17) — do NOT build custom end-user GUI apps (`TextEdit`, custom `Terminal.app`, browsers, editors); DO build the core macOS `CoreServices` desktop shell (`loginwindow` UI, `WindowServer`/`SkyLightServer`, `Dock.app`, `SystemUIServer`) so real macOS apps behave identically to macOS, and ship unmodified upstream `Alacritty.app` as the default terminal.
**How to apply:**
- **BANNED:** Custom end-user GUI applications (custom `Terminal.app`, `TextEdit`, browsers, editors, bespoke non-macOS shells).
- **IN SCOPE (CoreServices OS desktop shell):**
  - `loginwindow` (macOS-style login screen + user session handoff, keeping an auto-login boot-arg/flag for automated CI gates)
  - `SkyLightServer` / `WindowServer` (macOS window management: traffic-light buttons, resize, focus/z-order, `Cmd+Tab`, active-app menu bar switching, damage-driven 1280x800+ / HiDPI compositing)
  - `/System/Library/CoreServices/Dock.app` (macOS-style Dock: pinned + running apps, launch/focus/minimize, `NSDockTile`, `LaunchServices`)
  - `/System/Library/CoreServices/SystemUIServer` (right-side menu bar clock, network, audio, and `NSStatusBar` host for third-party menu bar extras)
- **FOCUS:** OS kernel/SMP, real hardware drivers, core daemons, system frameworks, macOS `CoreServices` desktop shell, and unmodified macOS CLI/GUI app compatibility (`Alacritty.app` + real app corpus).

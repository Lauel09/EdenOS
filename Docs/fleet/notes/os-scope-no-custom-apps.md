---
name: os-scope-no-custom-apps
description: Build a solid macOS-compatible base OS, CoreServices desktop shell, and approved clean-room first-party utilities — no unapproved custom GUI apps
metadata:
  type: policy
---
EdenOS is a **rock-solid macOS-compatible OS** with real hardware drivers (Ethernet, Wi-Fi, GPU/display, NVMe/VirtIO storage, USB xHCI, HID, Audio), the **authentic macOS core desktop shell (`CoreServices`)**, and an explicitly approved set of **clean-room macOS-parity first-party apps** so unmodified macOS apps and core system workflows behave with minimal difference from macOS.

**How to apply:**
- **BANNED:** Unapproved custom end-user GUI applications (custom browsers, bespoke non-macOS shells, or unapproved custom apps outside the approved list below).
- **IN SCOPE — CoreServices OS desktop shell:**
  - `loginwindow` (macOS-style login screen + user session handoff, keeping an auto-login boot-arg/flag for automated CI gates)
  - `SkyLightServer` / `WindowServer` (macOS window management: round red, yellow, and green window buttons allowed in both Modern and Classic; resize, focus/z-order, `Cmd+Tab`, active-app menu bar switching, damage-driven 1280x800+ / HiDPI compositing)
  - `/System/Library/CoreServices/Dock.app` (macOS-style Dock: pinned + running apps, launch/focus/minimize, `NSDockTile`, `LaunchServices`)
  - `/System/Library/CoreServices/SystemUIServer` (right-side menu bar clock, network, audio, and `NSStatusBar` host for third-party menu bar extras)
  - File Manager = **Atlas** (Eden name for Finder), Global Search = **Beacon** (Eden name for Spotlight), Preview Panel = **Glance** (Eden name for QuickLook in UI and documents; keep `QuickLook` API/framework and `quicklookd` daemon names unchanged for Mac app compatibility), System Monitor = **Pulse** (Eden name for Activity Monitor). List any other Apple brand name that needs a decision; do not invent one.
- **IN SCOPE — Approved first-party apps (generic names kept):**
  - **Disk Utility**, **System Information**, **Console**, **TextEdit**, and **Journal** are in scope and keep these generic names.
  - Their layout, menus, shortcuts, sheets, states, and behaviour must match the macOS apps as closely as possible.
  - **Clean-room rule:** These are clean-room rewrites.
    - *Allowed:* using the host macOS app, screenshots (never committed to the repo), measurements, the accessibility tree, public documentation and SDK headers, and host comparison.
    - *Not allowed:* disassembly, decompiling, leaked source, or copying nibs, artwork, icons, sounds, or help text from Apple's apps.
  - **Brand & artwork ban:** Apple logos, app icons, and SF Symbols artwork stay banned.
- **FOCUS:** OS kernel/SMP, real hardware drivers, core daemons, system frameworks, macOS `CoreServices` desktop shell, the approved first-party apps above, and unmodified macOS CLI/GUI app compatibility (`Alacritty.app` + real app corpus).

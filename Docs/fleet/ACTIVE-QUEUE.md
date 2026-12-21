# EdenOS Active Track A Queue

Updated: 2026-12-21. **Director & workers: read this file + `HARD-BLOCKERS.md` + `SUBSYSTEM-MAP.md` instead of `ROADMAP-ARCHIVE.md`.**

## Fleet Configuration
- **6 Neon Build Slots** (#1–#5, #7): **100% Track A** (Modern macOS App & Desktop Parity), strictly disjoint directories per active wave, **1 vertical slice per prompt (~200–600 LOC, 2–6 files, 1 gate)**.
- **1 Research Slot** (#6): **FROZEN** (`fleet/gemini-desk/freeze-research`) — 52 tracks already specced in `Docs/research/`.
- **1 Adversarial Desktop QA Slot** (#8): Read-only live QEMU testing (`arm64` + `amd64`) via `earzu-qemu-mcp` -> reports bugs to Director -> `HARD-BLOCKERS.md`.

---

## Priority 0 — Live QEMU Desktop & Kernel Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
Dispatch these **first** whenever a slot is free:
1. **`P0-LIVE-1`** — Kernel panic in `_xts_start` (NULL fn ptr in encrypted swap) + desktop RAM/Jetsam storm + HFS+ LowDisk (~128 MB free).
2. **`P0-LIVE-2`** — Global text Y-coordinate/flip bug across `O2Font`/`AppKit`/`SystemUIServer`/`Dock` + broken `Atlas.app` fonts (`O2Font: no exact match for Inter-SemiBold`).
3. **`P0-LIVE-3`** — `SystemUIServer` top-bar hit-testing off-by-one (Wi-Fi opens Sound, View opens Window), broken Light/Wi-Fi/Sound controls, missing clock.
4. **`P0-LIVE-4`** — `SkyLightServer` drag pointer grab leak (`Atlas.app` drag bleeds into `Alacritty.app` underneath).
5. **`P0-LIVE-5`** — Remove internal test harnesses (`HBStatusApp`, `HB-L5-StoryboardGate`, `HBPhase4Cocoa`, `WMAlpha`, `WMBeta`) from user `/Applications` & Dock + fix `Alacritty.app` blank window & `SIGSEGV`.

---

## Priority 1–5 — Active Track A Queue
*(Always split large tickets into 200–600 LOC vertical slices before dispatching!)*

| Pri | Ticket | Scope & Spec | Status / Dependency |
|---:|---|---|---|
| **1a** | **`P8-FONT-3`** | HarfBuzz 14.4 (`MIT`) + ICU 78.3 `CoreText` + `COLRv1`, delete `KTShaping.m` / `fontconfig` / GPL `gperf` (`Docs/research/macos-font-rendering-architecture.md`) | Unblocked (`P8-FONT-1/2` DONE); unblocks WebKit |
| **1b** | **`P8-FONT-4`** | Delete legacy `AppKit/{KTFont_FT,O2Font_FT,O2Context_builtin_FT}.*`, route `NSWindow` -> `O2Context_builtin`, `13pt` defaults, typography gate | After `P8-FONT-3` |
| **2** | **`P8-SUI-4`** | Close Stage 4 SwiftUI to 100%: SDK `.swiftinterface`/`.swiftmodule`/`.tbd` + `2x` Retina Light/Dark visual & ABI parity gate (`Docs/research/swiftui-combine-attributegraph-architecture.md`) | Unblocked |
| **3** | **`P8-WEB-2..4`** | Real upstream WPE WebKit 2.54+ (`WPEPlatform-Eden` `IOSurface` -> `WKWPEBridge.mm` -> ANGLE Vulkan + media), replacing `WKHTMLDOM`/`WKLayoutRender`/`WKJSBridge` (`Docs/research/webkit-wkwebview-architecture.md`) | After `P8-FONT-3` |
| **4** | **`P8-APPKIT-1..4`** | `amoeba` Cassowary Auto Layout (`1`), view-based `NSTableView`/`NSOutlineView`/`NSCollectionView` + `NSDiffableDataSource` (`2`, split into 2–3 slices), unified NIB/Storyboard (`3`), Harmony chrome (`4`) (`Docs/research/appkit-autolayout-modern-views-nib-architecture.md`) | Unblocked (strictly 1 slot in `Frameworks/AppKit` at a time!) |
| **5** | **`CLEANUP-upstream-auth-dir`** | Replace hand-rolled `Frameworks/{Kerberos,GSS,LDAP}` with upstream **Heimdal** + **OpenLDAP** behind exact Apple `.tbd` ABI (`arm64` + `amd64`) | Unblocked sidecar |
| **6** | **`P8-FND-2..5` / `P8-CG-2..4`** | Direct AppKit/SwiftUI/WebKit Foundation & CoreGraphics foundations | Overflow only if 0–5 are occupied |

---

## Strictly Paused (DO NOT DISPATCH)
- Track B (`P8-DEV-2..4` self-hosted toolchain / Homebrew)
- Track C (`P8-HW-2..5`, `P8-PERIPH-*`, `P8-KERN-2..5` bare-metal/Wi-Fi/kernel)
- `P8-DAEMON-*`, `P8-ABI-*`, `P8-RT-*`, and all new Research tracks

*Full historical 35-stage specs live in [ROADMAP-ARCHIVE.md](ROADMAP-ARCHIVE.md) — open only a specific line range via `grep -n` when slicing a queued ticket.*

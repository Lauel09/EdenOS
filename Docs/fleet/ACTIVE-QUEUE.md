# EdenOS Active Track A Queue

Updated: 2026-12-22. **Director & workers: read this file + `HARD-BLOCKERS.md` + `SUBSYSTEM-MAP.md` instead of `ROADMAP-ARCHIVE.md`.**

## Fleet Configuration
- **5 Active Neon Build Slots** (#2–#4, #7, #9): **100% Track A** (Modern macOS App & Desktop Parity), strictly disjoint directories per active wave, **1 vertical slice per prompt (~200–600 LOC, 2–6 files, 1 gate)**.
- **1 Research Slot** (#6): **FROZEN** (`fleet/gemini-desk/freeze-research`) — 52 tracks already specced in `Docs/research/`.
- **Adversarial Desktop QA** (#8): one run per 10 completed build tasks, not a permanent slot. Read-only live QEMU testing (`arm64`; one `amd64` boot per day) via `earzu-qemu-mcp` -> reports bugs to Director -> `HARD-BLOCKERS.md`.

---

## Priority 0 — Live QEMU Desktop & Kernel Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
*(None open — all `P0-LIVE-1..20` cleared on `main`! Prioritize open `P1-LIVE-*` desktop stability/responsiveness items alongside Track A P1–P4.)*

---

## Priority 1–5 — Active Track A Queue
*(Always split large tickets into 200–600 LOC vertical slices before dispatching!)*

| Pri | Ticket | Scope & Spec | Status / Dependency |
|---:|---|---|---|
| **1a** | **`P8-FONT-3`** | HarfBuzz 14.4 (`MIT`) + ICU 78.3 `CoreText` + `COLRv1`, deleted `KTShaping.m` / `gperf` / `gettext-tiny` / `xz` | **DONE** (`18/18` dual-arch bit-identical PASS); unblocks `P8-FONT-4` & `P8-WEB-2..4` |
| **1b** | **`P8-FONT-4`** | Delete legacy `AppKit/{KTFont_FT,O2Font_FT,O2Context_builtin_FT}.*`, route `NSWindow` -> `O2Context_builtin`, `13pt` defaults, typography gate | **DONE** (`32/32` dual-arch `diff-oracle` PASS; closes `P0-LIVE-2`/`P0-LIVE-9`!) |
| **2** | **`P8-SUI-4`** | Close Stage 4 SwiftUI to 100%: SDK `.swiftinterface`/`.swiftmodule`/`.tbd` + `2x` Retina Light/Dark visual & ABI parity gate (`Docs/research/swiftui-combine-attributegraph-architecture.md`) | **DONE** (dual-arch SDK + ABI audit 234/234 + live `arm64@2x` & `amd64@1x` Light/Dark PASS) |
| **3** | **`P8-WEB-2..4`** | Real upstream WPE WebKit 2.54+ (`WPEPlatform-Eden` `IOSurface` -> `WKWPEBridge.mm` -> ANGLE Vulkan + media), replacing `WKHTMLDOM`/`WKLayoutRender`/`WKJSBridge` (`Docs/research/webkit-wkwebview-architecture.md`) | **`P8-WEB-2` 100% DONE** (dual-arch WPE WebKit 2.54.5 + `.tar.zst` cache); **`P8-WEB-3` 100% DONE** (`3a` closes `CLEANUP-upstream-webkit`, `3b` input/reply/cookies/UI/history, `3c` content rules/find/PDF/legacy `WebView`/Retina showcase); `P8-WEB-4` next |
| **4** | **`P8-APPKIT-1..4`** | AutoLayout, modern views, NIB, split views, unified toolbar, arrowed/detachable `NSPopover`, `NSDraggingSession`, `NSOpenPanel`/`NSSavePanel` `allowedContentTypes` (`Docs/research/appkit-autolayout-modern-views-nib-architecture.md`) | **100% DONE** (`P8-APPKIT-1`, `2`, `3a`, `3b`, `4a`, `4b` `75/75`, `4c` `71/71` dual-arch `diff-oracle` PASS!) |
| **5** | **`P8-FND-2..5` / `P8-CG-3..4`** | Direct AppKit/SwiftUI/WebKit Foundation & CoreGraphics foundations (`P8-FND-1` DONE `47ecdf8a7`; `P8-FND-2` 100% DONE; `P8-FND-3` 100% DONE `57/57`+`111/111` `diff-oracle`; `P8-FND-5a` DONE `39/39` `diff-oracle`; `P8-CG-2` DONE `24e78323d`; `CLEANUP-upstream-auth-dir` DONE `c67d18379`) | `P8-FND-4a` (`libxpc`) in flight; `P8-FND-5b` warm-chained on Slot #4 (round 3/3); `P8-CG-3a` in flight |

---

## Strictly Paused (DO NOT DISPATCH)
- Track B (`P8-DEV-2..4` self-hosted toolchain / Homebrew)
- Track C (`P8-HW-2..5`, `P8-PERIPH-*`, `P8-KERN-2..5` bare-metal/Wi-Fi/kernel)
- `P8-DAEMON-*`, `P8-ABI-*`, `P8-RT-*`, and all new Research tracks

*Full historical 35-stage specs live in [ROADMAP-ARCHIVE.md](ROADMAP-ARCHIVE.md) — open only a specific line range via `grep -n` when slicing a queued ticket.*

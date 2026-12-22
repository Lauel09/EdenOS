# EdenOS Active Track A Queue

Updated: 2026-12-22. **Director & workers: read this file + `HARD-BLOCKERS.md` + `SUBSYSTEM-MAP.md` instead of `ROADMAP-ARCHIVE.md`.**

## Fleet Configuration
- **5 Active Neon Build Slots** (#2–#4, #7, #9): **100% Track A** (Modern macOS App & Desktop Parity), strictly disjoint directories per active wave, **1 vertical slice per prompt (~200–600 LOC, 2–6 files, 1 gate)**.
- **1 Research Slot** (#6): **FROZEN** (`fleet/gemini-desk/freeze-research`) — 52 tracks already specced in `Docs/research/`.
- **1 Adversarial Desktop QA Slot** (#8): Read-only live QEMU testing (`arm64` + `amd64`) via `earzu-qemu-mcp` -> reports bugs to Director -> `HARD-BLOCKERS.md`.

---

## Priority 0 — Live QEMU Desktop & Kernel Blockers (`Docs/fleet/HARD-BLOCKERS.md`)
Dispatch these **first** whenever a slot is free:
1. **`P0-LIVE-11`** — Resolution- & HiDPI-independent desktop across `1280x800@1x`, `1920x1080@1x`, `2560x1600@2x` (`arm64` + `amd64`; `SystemUIServer`, `SkyLightServer` cursor centering, `System Settings` Displays scale, & `AppKit`/`OpenGL` 2x HiDPI viewport DONE; `SkyLightServer` 2x CSD hitboxes in Slot #3, `Dock` in Slot #9).
2. **`P0-LIVE-17` (`QA-68`)** — `Eden -> Lock Screen` menu click does not lock (`SystemUIServer.m:3038` posts `notify_post("org.edenos.loginwindow.lockScreen")`, while `loginwindow.c` only listens on `/var/run/eden-loginwindow.sock` `LOCK` / `SIGUSR1`; in flight in Slot #7).
3. **`P0-LIVE-18` (`QA-70`)** — Deterministic `System Settings` `SIGABRT` (2/2) on `arm64` `2560x1600@2x` when clicking sidebar panes (`Displays`, `Appearance`; non-repro in `QA-DESKTOP-19`, watch in Slot #4).
4. **`P0-LIVE-19` (`QA-38`, escalated from `P1-LIVE-20`)** — `virtio-keyboard-pci` GUI keystrokes leak plaintext into serial console `login:` TTY (including Lock Screen passwords on `arm64` and Alacritty typing on `amd64`).
*(Recently CLOSED: `P0-LIVE-3`, `P0-LIVE-5`, `P0-LIVE-6`, `P0-LIVE-8`, `P0-LIVE-12`, `P0-LIVE-14`, `P0-LIVE-15`, `P0-LIVE-16`!)*

---

## Priority 1–5 — Active Track A Queue
*(Always split large tickets into 200–600 LOC vertical slices before dispatching!)*

| Pri | Ticket | Scope & Spec | Status / Dependency |
|---:|---|---|---|
| **1a** | **`P8-FONT-3`** | HarfBuzz 14.4 (`MIT`) + ICU 78.3 `CoreText` + `COLRv1`, deleted `KTShaping.m` / `gperf` / `gettext-tiny` / `xz` | **DONE** (`18/18` dual-arch bit-identical PASS); unblocks `P8-FONT-4` & `P8-WEB-2..4` |
| **1b** | **`P8-FONT-4`** | Delete legacy `AppKit/{KTFont_FT,O2Font_FT,O2Context_builtin_FT}.*`, route `NSWindow` -> `O2Context_builtin`, `13pt` defaults, typography gate | **DONE** (`32/32` dual-arch `diff-oracle` PASS; closes `P0-LIVE-2`/`P0-LIVE-9`!) |
| **2** | **`P8-SUI-4`** | Close Stage 4 SwiftUI to 100%: SDK `.swiftinterface`/`.swiftmodule`/`.tbd` + `2x` Retina Light/Dark visual & ABI parity gate (`Docs/research/swiftui-combine-attributegraph-architecture.md`) | Unblocked |
| **3** | **`P8-WEB-2..4`** | Real upstream WPE WebKit 2.54+ (`WPEPlatform-Eden` `IOSurface` -> `WKWPEBridge.mm` -> ANGLE Vulkan + media), replacing `WKHTMLDOM`/`WKLayoutRender`/`WKJSBridge` (`Docs/research/webkit-wkwebview-architecture.md`) | **UNBLOCKED** (`P8-FONT-3` DONE) |
| **4** | **`P8-APPKIT-1,3b,4`** | `amoeba` Cassowary Auto Layout (`1`), Storyboard/Scene segues (`3b`), Harmony chrome (`4`); **`P8-APPKIT-2` & `P8-APPKIT-3a` DONE** (`Docs/research/appkit-autolayout-modern-views-nib-architecture.md`) | Unblocked (strictly 1 slot in `Frameworks/AppKit` at a time!) |
| **5** | **`P8-FND-2..5` / `P8-CG-3..4`** | Direct AppKit/SwiftUI/WebKit Foundation & CoreGraphics foundations (`P8-FND-1` DONE `47ecdf8a7`; `P8-CG-2` DONE `24e78323d`; `CLEANUP-upstream-auth-dir` DONE `c67d18379`) | Overflow only if 0–4 are occupied |

---

## Strictly Paused (DO NOT DISPATCH)
- Track B (`P8-DEV-2..4` self-hosted toolchain / Homebrew)
- Track C (`P8-HW-2..5`, `P8-PERIPH-*`, `P8-KERN-2..5` bare-metal/Wi-Fi/kernel)
- `P8-DAEMON-*`, `P8-ABI-*`, `P8-RT-*`, and all new Research tracks

*Full historical 35-stage specs live in [ROADMAP-ARCHIVE.md](ROADMAP-ARCHIVE.md) — open only a specific line range via `grep -n` when slicing a queued ticket.*

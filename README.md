# macOS Framework API Manifests (Reference Only)

Clean-room API lookup manifests extracted from public macOS 26.3.1 (25D2128) SDK headers, `.swiftinterface` files, and `SkyLight` exported symbol lists.

## Files
- `AppKit-api-manifest.md` — Objective-C classes, categories, protocols, and method signatures (`AppKit` headers).
- `AppKitSwiftOverlay-api-manifest.md` — Swift overlay declarations (`AppKit.swiftinterface`).
- `SkyLight-exports-manifest.md` — Exported `SLS*` symbol names (names only; verify C prototypes and behavior via macOS probes before implementing).
- `Swift-api-manifest.md` — Swift standard library declarations (`Swift.swiftinterface`).
- `SwiftUI-api-manifest.md` — `SwiftUI.swiftinterface` declarations.
- `SwiftUICore-api-manifest.md` — `SwiftUICore.swiftinterface` declarations.
- `Dock/` — Clean-room macOS 26.3.1 Dock architectural study, lightweight porting matrix, read-only `CoreGraphics` window/layer probes (`Dock/probes/`), and symbol/preference manifests (`Dock/api/`).

## Usage
Use these files as an on-demand lookup dictionary when a real app or `tools/tests/desktop-e2e/audit_real_apps.py` reports a missing symbol or method — not as a bulk implementation backlog.

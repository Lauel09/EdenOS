# AppKit (Harmony Application Framework)

These rules add to the root `AGENTS.md` for `Frameworks/AppKit/`.

## Apple ABI & Behavioral Parity
- **Never guess AppKit types, enum values, or selectors:** Verify struct layouts, constants, and enum values against Apple's host `MacOSX.sdk` (`sh tools/tests/abi-check.sh --arch both`) and observe real macOS runtime behavior via `sh tools/tests/diff-oracle.sh`. If neither the SDK nor a host probe answers a question, stop and report `INFO_NEEDED`.
- **Strict test placement:**
  - `tools/tests/apitests/appkit/` — **macOS-clean** behavioral & ABI parity tests (must pass identically on host macOS).
  - `tools/tests/unittests/appkit/` — EdenOS-internal, Harmony-theme, or Freedom-delta tests (tag intentional no-lockdown differences with `FREEDOM <key>: <reason>`).
- **Freedom & Privacy:** Never enforce macOS Gatekeeper, TCC, sandbox, or entitlement blocks in `NSWorkspace`, `NSOpenPanel`, `NSSavePanel`, or `NSApplication`. Keep APIs intact so unmodified macOS apps work seamlessly.

## Resolution, Typography & Harmony Styling
- **Logical points & `HarmonyMetrics.h`:** All view/window layout, control metrics, menu bar items, titlebar chrome, and CoreText font sizing use logical points and `include/eden/HarmonyMetrics.h` (`hm_clamp_scale`, `hm_default_scale_for_pixels`, `hm_pixel_align`, `hm_work_area_pt`, `HM_FONT_*_PT`). Scale backing stores (`NSWindow.backingScaleFactor`) cleanly across `1x` and `2x` displays with zero clipped text or misplaced controls.
- **Harmony Modern & Harmony Classic:** Route all default colors, surfaces, radii, and controls through shared `NSAppearance` / `NSColor` semantic tokens. Round red, yellow, and green window buttons are allowed in both Modern and Classic via shared chrome/tokens; Apple logos, app icons, SF Symbols artwork, and copied Apple assets/nibs stay banned. Heavy translucency/blur stays **OFF by default** (opt-in only). First-party apps in scope (Disk Utility, System Information, Console, TextEdit, Journal) are clean-room rewrites matching the macOS apps' layout, menus, shortcuts, sheets, states, and behaviour as closely as possible using only allowed observation sources (host app, screenshots, measurements, accessibility tree, public docs, SDK headers, and host comparison).

## Verification & Hygiene
- Dual-arch build (`arm64` + `amd64`, zero AVX/AVX2/FMA on `amd64`), `sh tools/fleet/verify-code.sh`, and `sh tools/fleet/verify-bin.sh`.
- Verify live AppKit apps interactively via **`earzu-qemu-mcp`** (`qemu_screenshot` + `qemu_click`/`qemu_type`/`qemu_scroll`) across `1280x800@1x`, `1920x1080@1x`, and `2560x1600@2x` with `0` crashes/corpses.

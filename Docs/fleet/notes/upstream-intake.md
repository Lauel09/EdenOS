---
name: upstream-intake
description: Which outside projects may be used, for what, and the clean-room procedure for code with a mixed origin
metadata:
  type: policy
---
Checked 2026-12-24 against the source of each project. A part is taken only when a scoreboard app or an open ticket needs it; name that ticket in `_PROVENANCE`, with the source commit, licence and files.

**In use or planned**
- Indium/Iridium: `darlinghq/indium` `08a9a88` on `track/metal`. MSL compiler: `darlinghq/mslc` (MIT) is the first candidate in `APP-SHARED-METAL-2`.
- OpenAttributeGraph is at upstream `main`. OpenSwiftUI is pinned to `31bca7acb`. Do not move to a newer version; see the trial below.
- `VibeDarling/darling-cocotron` (MIT): never merge it (1,411 commits ahead of `darlinghq`, 6,523 behind). When an app lacks an API, look there first and take that one fix.
- Wi-Fi: OpenBSD `iwx` (`P2-HW-4`). HTTP/3: `nghttp3` + `ngtcp2` after the shared TLS library (`P8-NET-1`); no app needs it yet.
- AppleALC (BSD-3-Clause): ALC256 codec data only, if `P1-HW-3` fails on the laptop.

**OpenSwiftUI trial, 2026-12-28: keep our own SwiftUI**
- Tried: upstream `2dd4001` on arm64, with the build script on branch `trial/openswiftui-2dd4001-arm64` (`050f2ae69`). It does not build for EdenOS: 496 compile errors in `OpenSwiftUI`, and 507 undefined symbols when linking `OpenSwiftUICore`.
- The missing symbols are mostly in Foundation (338, largely date and duration format styles) and QuartzCore (82, largely `CAFilter`). The 11 test apps import only 4 of the 507: `ImageResource` (CotEditor), `FileHandle.readToEnd()` (Hex Fiend), `CGMutablePath.addQuadCurve(to:control:transform:)` (WhiteGate) and `AXCustomContent` (Firefox, VSCodium).
- `@frozen` SwiftUI types whose layout matches macOS, out of those each app uses:

| App | `main` | Pull request #144 (`13a41229e`) | OpenSwiftUI `2dd4001` |
|---|---|---|---|
| CotEditor | 63 of 95 | 95 of 95 | 82 of 95 |
| WhiteGate | 24 of 34 | 34 of 34 | 33 of 34 |
| iTerm2 | 18 of 30 | 30 of 30 | 30 of 30 |

- This count does not find types that we mark `@frozen` and Apple does not.
- Try again only if upstream has something a test app needs and ours cannot provide.

**pearOS-bsd (BSD-2-Clause): only the parts below. Any other part needs the user's decision first.**
| Part | Source commit | Use |
|---|---|---|
| `WindowServer/src/{blur,region}.c`, `WindowServer/tools` | `2e44b3138` | May be copied after the file check |
| `CoreGraphics/src` | `eebfb072b` | May be copied after the file check; compare with ours on macOS first |
| `UIFoundation/src` | `b3d78b295` | May be copied after the file check; ours is larger |
| `SDK/src/QuickLook.m` | `600357939` | May be copied after the file check |
| Rest of the `WindowServer` compositor | `2e44b3138` | Clean-room only |
| `QuartzCore` | `5d1eeb660` | Clean-room only |
| `LaunchServices` | `f4b0c48d6` | Clean-room only |
| Daemons in `d`; `CoreWLAN` in `SDK` | `f77f9ddb9`, `600357939` | Clean-room only |
| `libxpc` | `e74bd7855` | Clean-room only |
| `IconServices` | `6be0902bc` | Not usable: it calls Apple's own framework to draw |
| `CoreUI` | `30ee3115e` | Not used: `bitmap.c` says it is ported from Apple's vImage, and `CoreGlyphs.car` is GPL-3.0. Keep our own reader |
| `metal2vulkan`, `glyphs`, `icons-gpl`, `ploader` | - | Never copied (GPL/LGPL) |

**File check before copying.** Read the whole file, its README and its history. Reject it if it says or shows that it follows closed Apple code: "decompiled", "disassembled", "ported from" a closed framework, internal Apple function names, or addresses. A keyword search alone is not enough: it missed `CoreUI/bitmap.c`. If in doubt, use the clean-room procedure.

**Clean-room procedure**
1. *Reader* (one session): reads the outside code and writes a spec in `Docs/specs/`. Facts only: message and field layouts, sizes, constants, states, errors, visible behavior. No code, pseudocode, copied comments, internal names or internal structure. The spec names its source and commit.
2. *Reviewer* (another session): rejects anything that describes how the other code works instead of what must happen.
3. *Host check:* confirm every fact with our own probe on macOS. Mark the rest `INFO_NEEDED`; it is not implemented.
4. *Implementer* (a new session): gets the approved spec, our code and the public SDK. It has no copy of the outside code, no link to it and no notes from the reader, and does not search for it.
5. *Record:* list the spec, source commit, probe logs and the three sessions in the ticket. The reviewer then compares the result with the outside code for accidental copying.

**Not used:** `quiche`, `apple-platform-rs` and touchHLE (Rust); Lilu, WhateverGreen and VirtualSMC (they serve Apple's own macOS); HedgehogWSI (macOS on Apple silicon); PureDarwin `xnu-loader` (we have a loader). ProjectMalum is for reference.

**Why:** a BSD licence covers only what its author had the right to license; code that follows closed Apple code stays a risk whatever its licence file says.
**How to apply:** read this before opening an outside project for a ticket. Related: [[eden-license]], [[drivers]].

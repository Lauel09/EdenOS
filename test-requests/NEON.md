# Test request — lane NEON (CANON Phase 4D: CGDirectDisplay off rpc.h + QuartzCore/CARenderServer)

```req
ready: yes
artifacts:
  System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight b4bd76daf16cdcd4b41f428fe9b391526bda2ded39eb2e7cbd014db9bc67467c
  System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics 18883591af849eef43ba11142885ff049ebf9684f5b49e9aa91bb99b085043dc
  System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore 7ce767fc77e3fd0c4accec79f8af9c7f8a4959aab3d63be969011d274ad422e2
  System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface 296d22c0c9a650b8b7b0aa39ff85d2027eb051513f1c27e63930e50ec828ffea
  usr/local/bin/SkyLightServer d807b722e5eadfca59b46995c67ce51959b36f6a994db93b555e79a896f853ed
  usr/local/bin/NEON-cgdisplay-probe eef2cf08df6b857e31e6e680ca45fa66a92bcb0f333763b0937580589a1bca68
  usr/local/bin/NEON-carender-probe 688eba3c32b2432a01b4abfdeafce4efcbd829277c2b903d338b0f508e679766
remove:
  System/Library/LaunchDaemons/com.apple.hidd.plist
  System/Library/LaunchDaemons/org.ravynos.SkyLightServer.plist
extra_qemu: -device ramfb
probes:
  launchctl load /System/Library/LaunchDaemons/com.apple.WindowServer.plist; launchctl start com.apple.WindowServer; sleep 2 => W4SKY ready
  /usr/local/bin/NEON-cgdisplay-probe => NEON-CGD-DONE fail=0
  NEON_CHECK_SERVER=1 /usr/local/bin/NEON-carender-probe => NEON-CA-DONE fail=0
  /usr/local/bin/W6-window-probe => W6-DONE fail=0
  /usr/local/bin/W5-connect-probe => W5-DONE fail=0
```

## What changed (CANON Phase 4D)

- **Part (a) — `CGDirectDisplay` off `rpc.h`, backed by SkyLight runtime `/dev/fb` discovery**:
  - `Frameworks/CoreGraphics/CGDirectDisplay.m`: Moved `CGMainDisplayID`, `CGDisplayBounds`, `CGGetActiveDisplayList`, `CGGetOnlineDisplayList`, `CGDisplayIsMain`, `CGDisplayIsActive`, and `CGDisplayIsOnline` off `_windowServerRPC` (`rpc.h`) onto SkyLight (`SLMainDisplayID`, `SLDisplayBounds`, `SLGetActiveDisplayList`, `SLGetOnlineDisplayList`, `SLDisplayIsMain`, `SLDisplayIsActive`, `SLDisplayIsOnline`). `CoreServices/WindowServer/rpc.h` untouched.
  - `Frameworks/CoreGraphics/CGDirectDisplay.h`: Aligned `IOSurfaceRef` forward typedef with W8 (`struct __IOSurface *`, guarded `#ifndef IOSURFACE_REF_H`).
  - `Frameworks/SkyLight/SkyLight.c`: Removed remaining hardcoded `1280`/`800`/`32`/`10240` fallbacks in `SLSGetWindowBackingStorePixelDimensionsHint`, `SLSGetDisplayDepth`, and `SLSGetDisplayRowBytes`; fixed `sls_display_list` so `maxDisplays == 0` with non-NULL `list` never clobbers `list[0]`; validated display IDs against runtime `/dev/fb` state (`FBIOGTYPE` / `FBIO_GETLINEWIDTH`).
- **Part (b) — Minimal `QuartzCore/CARenderServer` + W8 `IOSurface` compositor + SkyLight `/dev/fb` present**:
  - `CoreServices/SkyLightServer/CARenderProto.h`: Eden-private Mach IPC protocol (IDs `50101..50106`, replies `50201..50206`) for context lifecycle, OOL layer-tree commit, render-to-IOSurface, present-to-`/dev/fb`, and display info.
  - `CoreServices/SkyLightServer/CARenderServerCore.{h,c}` + `SkyLightServer.c` + `Makefile`: Runtime `/dev/fb` discovery (`FBIOGTYPE` / `FBIO_GETLINEWIDTH` + `mmap`), allocates a global compositor W8 `IOSurfaceRef` matching exact runtime display geometry, composites committed layer trees (BGRA SrcOver, `zPosition` stable sort, `hidden`, `opacity`, `masksToBounds`, `backgroundColor`, W8 `IOSurfaceLookup` layer `contents`), and presents to `/dev/fb` (32bpp BGRA and 16bpp RGB565) with FNV-1a checksum (`NEON-CA present seq=...`).
  - `Frameworks/QuartzCore/{CARemoteLayerServer.h,CARemoteLayerClient.h,CAContext.h,CARenderServer.h,CARenderServer.m,CALayer.h,CALayer.m,CATransaction.m,CoreAnimation.h,Makefile}`: Added `CARemoteLayerServer`, `CARemoteLayerClient`, `CAContext`, `CARenderServer*` client IPC, `CALayer` properties (`backgroundColor`, `hidden`, `cornerRadius`, `masksToBounds`, `zPosition`, `contentsScale`, `name`), `renderInContext:`, and `[CATransaction commit]`/`[CATransaction flush]` commit wiring.
- **Host-vs-guest differential probes** (compiled once on macOS arm64 against real Apple SDK frameworks, run unmodified on guest):
  - `tools/tests/NEON-cgdisplay-probe.c` -> `usr/local/bin/NEON-cgdisplay-probe`
  - `tools/tests/NEON-carender-probe.m` -> `usr/local/bin/NEON-carender-probe` (host run: 11/11 `NEON-CA-CHK`, `NEON-CA-DONE fail=0`)

## Expected guest results

- `SkyLightServer` logs `NEON-CA display ready fb=<W>x<H>@<BPP>bpp stride=<S> comp_surf=<ID>` and `W4SKY ready`.
- `NEON-cgdisplay-probe`: `NEON-CGD-DONE fail=0` (runtime display bounds > 0, `CGMainDisplayID == SLMainDisplayID`, `CGDisplayBounds == SLDisplayBounds`, `CGGetActiveDisplayList` edge cases match macOS).
- `NEON_CHECK_SERVER=1 /usr/local/bin/NEON-carender-probe`: `NEON-CA-DONE fail=0` (local `renderInContext:` matches macOS pixels, `CARemoteLayerClient` commits layer tree to `SkyLightServer`, `CARenderServerRenderLayer` composites into W8 `IOSurface` with exact expected BGRA pixels including W8 `IOSurface`-backed child layer, `CARenderServerPresentIOSurface` presents to `/dev/fb` with non-zero FNV-1a CRC and `NEON-CA present seq=...` serial marker).
- Regressions: `W6-DONE fail=0`, `W5-DONE fail=0`.

HANDLED BULKTEST 2026-12-13 18:07 IST: NEON r1 FAIL 4/5 - SkyLightServer/CGDirectDisplay/W6/W5 PASS; NEON-carender-probe SIGABRT rc=134 in CALayer setFrame->actionForKey->KVC valueForKey. fleet/test-results/NEON.md.

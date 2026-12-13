# Progress — lane NEON (CANON Phase 4D)

Worktree: `/Users/solus/Documents/eden/wt/NEON` (branch `lane/NEON`)  
Sysroot: `../build/sysroot-NEON`  
Objdir: `MAKEOBJDIRPREFIX=../build/out/arm64-obj-NEON`

## Status (2026-12-13) — Round 1 READY (`../fleet/test-requests/NEON.md`)

### Part (a): `CGDirectDisplay` off `rpc.h` onto SkyLight runtime display queries
- `Frameworks/CoreGraphics/CGDirectDisplay.m`:
  - Moved `CGMainDisplayID`, `CGDisplayBounds`, `CGGetActiveDisplayList`, `CGGetOnlineDisplayList`, `CGDisplayIsMain`, `CGDisplayIsActive`, and `CGDisplayIsOnline` off ravynOS `_windowServerRPC` (`rpc.h`) onto SkyLight (`SLMainDisplayID`, `SLDisplayBounds`, `SLGetActiveDisplayList`, `SLGetOnlineDisplayList`, `SLDisplayIsMain`, `SLDisplayIsActive`, `SLDisplayIsOnline`).
  - `CoreServices/WindowServer/rpc.h` was **not modified**.
  - Unimplemented display functions continue logging `[EDEN-UNIMPL]` (no silent return-0 stubs added).
- `Frameworks/CoreGraphics/CGDirectDisplay.h`:
  - Aligned `IOSurfaceRef` typedef (`typedef struct __IOSurface *IOSurfaceRef;`, guarded `#ifndef IOSURFACE_REF_H`) with W8 `Frameworks/IOSurface/IOSurfaceRef.h`.
- `Frameworks/SkyLight/SkyLight.c`:
  - Removed hardcoded `1280`/`800`/`32`/`10240` constants in `SLSGetWindowBackingStorePixelDimensionsHint`, `SLSGetDisplayDepth`, and `SLSGetDisplayRowBytes` — all now derived from runtime `/dev/fb` (`FBIOGTYPE` / `FBIO_GETLINEWIDTH`).
  - Fixed `sls_display_list()` edge case observed on macOS host: `maxDisplays == 0` with non-NULL `list` no longer writes `list[0]`.
  - Added `sls_display_matches(display)` checking runtime `/dev/fb` validity so invalid display IDs (`0`, `0xdeadbeef`) return `{0,0,0,0}` and `false`, matching macOS.

### Part (b): Minimal `QuartzCore/CARenderServer` + W8 `IOSurface` + SkyLight `/dev/fb` presentation
- `CoreServices/SkyLightServer/CARenderProto.h`:
  - Eden-private Mach IPC protocol (msg IDs `50101..50106`, replies `50201..50206`) for `CA_MSG_CREATE_CONTEXT`, `CA_MSG_DESTROY_CONTEXT`, `CA_MSG_COMMIT_TREE` (OOL `ca_layer_node_t[]`), `CA_MSG_RENDER_TO_SURF`, `CA_MSG_PRESENT_SURF`, and `CA_MSG_GET_DISPLAY_INFO`.
- `CoreServices/SkyLightServer/CARenderServerCore.{h,c}` + `SkyLightServer.c` + `Makefile`:
  - Discovers display geometry and pixel depth at runtime from `/dev/fb` (`FBIOGTYPE`, `FBIO_GETLINEWIDTH`, `mmap(..., MAP_SHARED, ...)`). Zero hardcoded QEMU display dimensions.
  - Allocates a global W8 `IOSurfaceRef` compositor backing store matching runtime display width/height/depth/stride.
  - Software BGRA SrcOver compositor supporting painter's order, stable `zPosition` sort, `hidden`, hierarchical `opacity`, `masksToBounds` clipping, `backgroundColor`, and W8 `IOSurfaceLookup()` for `IOSurface`-backed layer `contents`.
  - Presents compositor or explicit `IOSurfaceRef` to `/dev/fb` (32bpp BGRA and 16bpp RGB565), computing an FNV-1a checksum and logging `NEON-CA present seq=...`.
  - Wired into `SkyLightServer.c` (`ca_render_server_init()` and `ca_render_server_dispatch()`).
- `Frameworks/QuartzCore/{CARemoteLayerServer.h,CARemoteLayerClient.h,CAContext.h,CARenderServer.h,CARenderServer.m,CALayer.h,CALayer.m,CATransaction.m,CoreAnimation.h,Makefile}`:
  - Implemented `CARemoteLayerServer`, `CARemoteLayerClient`, `CAContext`, and `CARenderServer*` (`CARenderServerIsRunning`, `CARenderServerGetServerPort`, `CARenderServerGetPort`, `CARenderServerGetDisplayLogicalBounds`, `CARenderServerRenderLayer`, `CARenderServerRenderDisplay`, `CARenderServerGetFrameCounter`, `CARenderServerPresentIOSurface`).
  - Added `CALayer` properties (`backgroundColor`, `hidden`, `cornerRadius`, `masksToBounds`, `zPosition`, `contentsScale`, `name`), `renderInContext:`, `+layerWithRemoteClientId:`, and hooked `[CATransaction commit]` / `[CATransaction flush]` to `_CACommitAllClients()`.

### Build & Host Probe Verification
- Build script: `tools/tests/NEON-build.sh` -> **PASS** (uses lane SDK clone at `$OBJDIR/sdk/ravynOS-arm64.sdk`, installs ONLY into `../build/sysroot-NEON`).
- Staged arm64 artifacts & SHA-256:
  - `System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight`: `b4bd76daf16cdcd4b41f428fe9b391526bda2ded39eb2e7cbd014db9bc67467c`
  - `System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics`: `18883591af849eef43ba11142885ff049ebf9684f5b49e9aa91bb99b085043dc`
  - `System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore`: `7ce767fc77e3fd0c4accec79f8af9c7f8a4959aab3d63be969011d274ad422e2`
  - `System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface` (W8 fix from `sysroot-NEON`): `296d22c0c9a650b8b7b0aa39ff85d2027eb051513f1c27e63930e50ec828ffea`
  - `usr/local/bin/SkyLightServer`: `d807b722e5eadfca59b46995c67ce51959b36f6a994db93b555e79a896f853ed`
  - `usr/local/bin/NEON-cgdisplay-probe`: `eef2cf08df6b857e31e6e680ca45fa66a92bcb0f333763b0937580589a1bca68`
  - `usr/local/bin/NEON-carender-probe`: `688eba3c32b2432a01b4abfdeafce4efcbd829277c2b903d338b0f508e679766`
- Host probe verification (`out/NEON/NEON-carender-probe`): **11/11 `NEON-CA-CHK` PASS (`NEON-CA-DONE fail=0`, rc=0)** on macOS host QuartzCore/CoreGraphics (verified red `0xffff0000`, green `0xff00ff00`, 50% blue blend `0xff007f80`, hidden layer exclusion, `CARemoteLayerServer`/`CARemoteLayerClient` + `CATransaction` commit).
- Host probe (`out/NEON/NEON-cgdisplay-probe`): verified edge-case checks (`CGDisplayBounds(0)`, `CGDisplayBounds(0xdeadbeef)`, `maxDisplays=0` buffer preservation, `CG* == SL*` parity) on macOS host; inside the agent Seatbelt sandbox WindowServer is unreachable so live display presence is verified in QEMU guest with `-device ramfb` + `SkyLightServer`.
- Note: baseline `sysroot-arm64-good/System/Library/Kernels/kernelcache` (`5dc23307...`) already has W8 `IOSurfaceRoot.kext` prelinked (6 matches in `kernelcache.manifest.json`).
- H4 dry-run (`sh tools/tests/req-run.sh NEON --dry`): **REQ-RUN NEON DRY-PASS** (`artifacts=7`, `mkimage=96s`, `exit 0`).

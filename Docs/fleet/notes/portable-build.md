---
name: portable-build
description: Out-of-the-box build from a clean clone; state on 2026-12-22 and what remains
metadata:
  type: project
---
A fresh clone must build and boot with no hand-made files in ../build, on any machine (user ruling).

State 2026-12-22, arm64 macOS: `sysroot` target passes over an existing build folder; image boots to the serial login prompt; screen stays black.

Remaining, in order:
1. SkyLightServer, SystemUIServer, loginwindow, Dock and Filer are not in the CMake graph, so the image has no desktop.
2. Test from an empty build folder.
3. SwiftShader builder is not run by the build. Check the same for llama, vImage and Swift SDK scripts.
4. Move OpenSSL, c-ares, nghttp2, nghttp3, ngtcp2 to git submodules under contrib/, pinned to the versions the build uses now; commit the CA bundle (user request).
5. Linux host and x86_64: untested; dependency scripts use xcrun, lipo, otool.
6. ICU data presence in the image is unchecked.

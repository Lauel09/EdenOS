<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS `WebKitEngine` — WPE WebKit 2.54.5 Runtime Dependency Stack

This directory documents the out-of-tree dual-arch (`arm64` + `amd64`) runtime stack required by upstream `WPE WebKit 2.54.5` (`P8-WEB-2b`) and `WebKit.framework` (`P8-WEB-3`). All upstream sources and build trees live out-of-tree under `../build/third_party/wpe-deps/` and are never vendored into the EdenOS git tree.

## Build Command

```sh
bash tools/build-wpewebkit-deps.sh --arch both   # or --arch arm64 | --arch amd64
```

- Uses `ccache` (`CCACHE_DIR=../build/ccache`) and is idempotent on re-runs.
- `amd64` compiles with `-march=penryn -mno-avx -mno-avx2 -mno-fma` (`-cpu Penryn` safe).
- Runs `sh tools/fleet/verify-bin.sh` on every staged `.dylib` and GIO module (`0` host/Homebrew/`@rpath` leaks, `0` AVX on `amd64`, `0` GnuTLS).

## Staged Upstream Components (`P8-WEB-2a`)

All LGPL-2.1 libraries are built and shipped strictly as dynamic `.dylib`s (preserving the LGPL-2.1 relinking boundary). Zero GPL/AGPL or GnuTLS libraries are built or linked.

| Component | Version | SPDX License | Staged Mach-O Binaries (`/usr/lib/...`) | Notes |
| --- | --- | --- | --- | --- |
| `pcre2` | `10.45` | `BSD-3-Clause` | `libpcre2-8.0.dylib`, `libpcre2-posix.3.dylib` | Unicode enabled, JIT disabled (`Penryn`/W^X safe) |
| `libpsl` | `0.21.5` | `MIT` | `libpsl.5.dylib` | Built-in PSL table (`-Druntime=no -Dbuiltin=true`), required by `libsoup 3.6` |
| `GLib` / `GIO` / `GObject` / `GModule` | `2.82.5` | `LGPL-2.1-or-later` | `libglib-2.0.0.dylib`, `libgobject-2.0.0.dylib`, `libgmodule-2.0.0.dylib`, `libgio-2.0.0.dylib`, `libgthread-2.0.0.dylib`, `libgirepository-2.0.0.dylib` | Pure POSIX/BSD backend (no Carbon/AppKit); internal static `proxy-libintl 0.4` (`LGPL-2.1`); `gio_module_dir=/usr/lib/gio/modules` |
| `glib-networking` | `2.80.1` | `LGPL-2.1-or-later` | `gio/modules/libgioopenssl.so`, `gio/modules/libgioenvironmentproxy.so` | **OpenSSL backend only** (`-Dopenssl=enabled -Dgnutls=disabled`), loads `/etc/ssl/cert.pem` |
| `libsoup 3` | `3.6.5` | `LGPL-2.1-or-later` | `libsoup-3.0.0.dylib` | HTTP/1.1 + HTTP/2 (`libnghttp2`), SQLite cookie/HSTS DB; `gssapi`/`brotli`/`sysprof`/`ntlm` disabled |

## Reused EdenOS Sysroot Libraries (Zero Duplicate Vendoring)

`build-wpewebkit-deps.sh` verifies and links these pre-existing `../build/sysroot-{arm64,amd64}/usr/lib` libraries directly (and aborts if any duplicate copy is produced):

- `/usr/lib/libffi.dylib` (`MIT`) — linked by `libgobject-2.0.0.dylib`
- `/usr/lib/libz.1.dylib` (`Zlib`) — linked by `libgio-2.0.0.dylib`, `libsoup-3.0.0.dylib`
- `/usr/lib/libiconv.2.dylib` (`BSD-2-Clause`) — linked by `libglib-2.0.0.dylib`
- `/usr/lib/libresolv.9.dylib` (`BSD-3-Clause`) — linked by `libgio-2.0.0.dylib`
- `/usr/lib/libssl.3.dylib`, `/usr/lib/libcrypto.3.dylib` (OpenSSL `3.5.10`, `Apache-2.0`) — linked by `libgioopenssl.so`
- `/usr/lib/libnghttp2.14.dylib` (`1.71.0`, `MIT`) — linked by `libsoup-3.0.0.dylib`
- `/usr/lib/libsqlite3.dylib` (`3.46.0`, `Public Domain`) — linked by `libsoup-3.0.0.dylib`
- `/usr/lib/libxml2.2.dylib` (`2.9.13`, `MIT`), `/usr/lib/libicucore.A.dylib` (`78.3`, `Unicode-3.0`) — reused directly by `P8-WEB-2b`

## `install_name` & `pkg-config` Layout (for `P8-WEB-2b` CMake)

- **Runtime staging:** `../build/sysroot-{arm64,amd64}/usr/lib/lib*.dylib` (with `install_name` `/usr/lib/<soname>`) and `../build/sysroot-{arm64,amd64}/usr/lib/gio/modules/libgio*.so` (with `install_name` `/usr/lib/gio/modules/<name>`).
- **Development prefix & relocatable `.pc` files:** `../build/wpe-deps-{arm64,amd64}/lib/pkgconfig/` (all `.pc` files use `prefix=${pcfiledir}/../..` with zero `/opt/homebrew` leaks).
- **CMake discovery:** pass `PKG_CONFIG_LIBDIR="../build/wpe-deps-<arch>/lib/pkgconfig:../build/third_party/wpe-deps/sysroot-pc-<arch>"` with `PKG_CONFIG_PATH` unset.

## Verification Gate

```sh
sh tools/tests/HB-P8-WEB-2a-wpe-deps-gate.sh --arch both
sh tools/tests/HB-P8-WEB-2b-wpe-engine-gate.sh --arch both
```

Registered in `tools/tests/regress-manifest.txt` as `tier1 | P8-WEB-2a-wpe-deps` and `tier1 | P8-WEB-2b-wpe-engine`.

## Upstream WPE WebKit 2.54.5 Core Engine & `WPEPlatform-Eden` (`P8-WEB-2b`)

### Build Command

```sh
bash tools/build-wpewebkit.sh --arch both   # or --arch arm64 | --arch amd64
```

- Builds upstream `WPE WebKit 2.54.5` (`-DPORT=WPE`, Skia CPU rasterizer, `-DENABLE_BUBBLEWRAP_SANDBOX=OFF -DENABLE_VIDEO=OFF -DENABLE_WEB_AUDIO=OFF -DENABLE_WEBGL=OFF -DENABLE_GAMEPAD=OFF -DENABLE_JOURNALD_LOG=OFF -DUSE_GSTREAMER=OFF`) out-of-tree in `../build/wpewebkit-{arm64,amd64}/build` with `ccache` (`../build/ccache`).
- Builds `WPEPlatform-Eden` (`Libraries/WebKitEngine/WPEPlatformEden/`, `SPDX-License-Identifier: MPL-2.0`) providing `WPEDisplayEden`, `WPEViewEden`, and `WPEBufferIOSurface` to export `2x` Retina `BGRA8` `IOSurface` frames over UNIX `socketpair()`.
- Additional WPE 2.54.5 runtime deps staged (reusing in-tree `Frameworks/Onyx2D/freetype` & `Libraries/HarfBuzz/src/hb-icu.cc` and sysroot `libxml2`, `libz`, `libwebp`, `liblcms2`, `libicucore`, `libjpeg` with zero duplicate vendoring): `libpng 1.6.47` (`libpng-2.0`), `FreeType 2.14.3` (`FTL`), `HarfBuzz-ICU 14.4.0` (`MIT`), `fontconfig 2.15.0` (`MIT`), `libepoxy 1.5.10` (`MIT`), `libgpg-error 1.51` (`LGPL-2.1`), `libgcrypt 1.11.0` (`LGPL-2.1`), `libtasn1 4.20.0` (`LGPL-2.1`), `libxkbcommon 1.7.0` (`MIT`).

### Staged Engine Binaries & Pkg-Config

- `/usr/lib/libWPEWebKit-2.0.dylib` (`LGPL-2.1` / `BSD-2-Clause`)
- `/usr/lib/libWPEPlatform-2.0.dylib` (`BSD-2-Clause`)
- `/usr/lib/libWPEPlatformEden.dylib` (`MPL-2.0`)
- `/usr/libexec/wpe-webkit-2.0/WPEWebProcess`
- `/usr/libexec/wpe-webkit-2.0/WPENetworkProcess`
- Relocatable `.pc` files in `../build/wpe-deps-{arm64,amd64}/lib/pkgconfig/`: `wpe-webkit-2.0.pc`, `wpe-platform-2.0.pc`, `wpe-platform-eden-2.0.pc`.

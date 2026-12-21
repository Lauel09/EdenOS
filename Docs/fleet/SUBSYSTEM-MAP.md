# EdenOS Fast Subsystem & Build Map

Use this map to jump directly to files and single-component builds. **Never scan `Developer/Default.xctoolchain/llvm`, `Kernel/xnu`, `contrib/`, or `out/` blindly** — use `rg` on the exact directory below.

## Sysroots (Strictly Isolated)
- **`arm64`:** `/Users/ariya/eden-os/build/sysroot-arm64`
- **`amd64`:** `/Users/ariya/eden-os/build/sysroot-amd64`
- **Shared `ccache`:** `/Users/ariya/eden-os/build/ccache` (always enabled; never set `CCACHE_DISABLE=1`)

## Subsystem Directory Map
| Subsystem | Paths | Notes |
|---|---|---|
| **Kernel (XNU) & Kexts** | `Kernel/xnu/`, `Kernel/Extensions/{IOVirtIOGPU,IOVirtIOBlock,IOVirtIOFS,IOVirtIOSound,EdenVirtIOHID,EdenFUSE,EdenXHCIPort,EdenIntelHDA,IOSurface,IOAudioFamily}/` | `MASTER.arm64.qemu_virt` + `MASTER.x86_64`; swap/crypto in `Kernel/xnu/osfmk/vm/` & `bsd/vm/` |
| **Compositor & WM** | `CoreServices/SkyLightServer/`, `Frameworks/SkyLight/` | Window management, drag/focus grabs, Vulkan/CPU compositor, cursor plane |
| **Desktop Shell (Harmony)** | `CoreServices/{SystemUIServer,Dock,Filer,SystemSettings,loginwindow,Installer,DiskImageMounter}/` | `Filer` = **Atlas**, `SystemUIServer` = menu bar/popovers, `Dock` = dock & tooltips |
| **Fonts & 2D Graphics** | `Frameworks/{Onyx2D,CoreGraphics,CoreText,QuartzCore,ColorSync,ImageIO,PDFKit}/`, `Libraries/{HarfBuzz,PlutoSVG}/`, `SystemLibrary/Fonts/` | `O2Font`/`O2Context_builtin` + FreeType + HarfBuzz + ICU |
| **AppKit & SwiftUI** | `Frameworks/AppKit/`, `Frameworks/{SwiftUI,SwiftUICore,AttributeGraph,Combine}/`, `Libraries/SwiftOverlays/` | Harmony theme/tokens in `PrivateFrameworks/CoreUI/` & `Resources/` |
| **WebKit & JSC** | `Frameworks/{WebKit,JavaScriptCore}/`, `Libraries/WebKitEngine/` | WPE WebKit 2.54+ & JSCOnly |
| **Foundation & Core** | `Frameworks/{Foundation,CoreFoundation,CoreServices,UniformTypeIdentifiers}/`, `Libraries/Libsystem/` | Shared libs in `Libraries/{ICU,libxml2,zlib,liblzma,libcompression}/`, `contrib/` |
| **Auth / Net / Security** | `Frameworks/{Security,Network,CFNetwork,Kerberos,GSS,LDAP,SystemConfiguration}/`, `Services/securityd/`, `SysApps/{configd,ipconfigd,mDNSResponder}/` | Shared OpenSSL 3.5 LTS + `libcurl` |
| **Audio / Media / GPU** | `Services/coreaudiod/`, `Frameworks/{CoreAudio,AudioToolbox,CoreMedia,AVFoundation,VideoToolbox,Metal,OpenGL}/`, `Libraries/VulkanMetal/` | Mesa Vulkan 1.3 + Indium/Iridium + shared FFmpeg |
| **Core Daemons** | `CoreServices/{cfprefsd,diskarbitrationd,distnoted,fseventsd,logd,lsd,pboard,ReportCrash,usernoted}/` | LaunchAgents/Daemons in `SystemLibrary/Launch{Daemons,Agents}/` |
| **Apps & Staging** | `Applications/`, `ISO/`, `tools/mkimage.sh`, `tools/qemu/eden-desktop.sh` | Desktop image staging & QEMU launch |
| **Tests & Gates** | `tools/tests/` (`tools/tests/INDEX.md`) | Host-first parity probes + dual-arch gates |

## Standard One-Liner Commands
```sh
# 1. Targeted component build (prefer CMake + Ninja + ccache)
cmake --build --preset arm64 --target <Target>
cmake --build --preset amd64 --target <Target>
# (or bmake/macbuild when a component uses BSD Makefiles: see component Makefile)

# 2. Single-call binary/ABI/zero-AVX hygiene check
sh tools/fleet/verify-bin.sh arm64 ../build/sysroot-arm64/<path/to/bin_or_dylib>
sh tools/fleet/verify-bin.sh amd64 ../build/sysroot-amd64/<path/to/bin_or_dylib>

# 3. Interactive GUI QEMU MCP staging & args (arm64 HVF or amd64 TCG)
sh tools/qemu/eden-desktop.sh --arch arm64 --autologin --reuse-img --prepare-img --print-mcp-args
sh tools/qemu/eden-desktop.sh --arch amd64 --autologin --reuse-img --prepare-img --print-mcp-args
```

## Mandatory Binary Hygiene Invariants
- `lipo -archs` matches target arch (`arm64` or `x86_64`).
- `otool -D` / `otool -L` has **0** `/opt/homebrew`, `/usr/local`, host-path, or stray `@rpath` leaks.
- `amd64` binaries have **0** AVX / AVX2 / FMA instructions (`-mno-avx -mno-avx2 -mno-fma`, TCG `-cpu Penryn` safe).

# CANON (user, 2026-12-12) — supersedes NORTH STAR / desktop-first ordering
Source: Carbon audit + plan, adopted by user as canon. Work strictly bottom-up by phase.

## Diagnosis (stop doing)
- No macOS lockdown (user 2026-12-13, AGENTS.md Freedom policy): no code-signing/Gatekeeper/SIP/TCC enforcement; APIs answer allowed/valid; refusals in parity probes are intended FREEDOM diffs.
- No more patching ravynOS rpc.h WindowServer / message.h / libinput / /dev/fb shm (A13, A16, A18-A24). Keep it frozen as diagnostic fallback only.
- No shared dirty tree + shared sysroot for parallel lanes; no "one mega-commit at desktop".
- No host-Python-to-protolang ports (P lanes frozen) until Phase 4 gate passes.
- No silent `return 0` stubs (C1/C3 style). Every unimplemented API logs.
- Leverage Apple OSS drops (apple-oss-distributions: Security, CF, libxpc headers, copyfile, CommonCrypto; swift-corelibs-foundation) and Mach-O umbrella re-exports before writing code.

## Phase 0 — harness (first, ~48h)
- Per-lane git worktree wt/<LANE> + APFS `cp -cR` clone of build/sysroot-arm64 to build/sysroot-<LANE>; `-MMD -MP` header deps in bmake.
- Warm persistent HVF guest with virtio-9p share + guest exec agent (serial/vsock): <1s test of new dylibs / host Mach-O via DYLD_ROOT_PATH. Cold BULKTEST boots only for kernel/loader/launchd merges.
- EDEN_UNIMPL_LOG(lib,sym): `[EDEN-UNIMPL] pid sym` once per site, trap if EDEN_STRICT_ABI=1; default objc uncaught-exception handler + fatal-signal backtrace on serial.
- COORD commits/merges atomically to `main` (single-branch policy; no separate `integration/arm64` branch) at every green host+guest parity gate with regression floor green.

## Phase 1 — XNU/Mach/dyld/libSystem parity (CORPUS-CLI-100)
- Chained fixups, LC_BUILD_VERSION 11-26, arm64 page-hash/ad-hoc signatures, exact sysctls (kern.ostype, kern.osproductversion, hw.optional.arm64, hw.pagesize 16K vs 4K).
- libc++/libc++abi from matching LLVM; real libxpc + libdispatch (host XPC tests identical); libsystem_kernel/c/info gaps (posix_spawn attrs, clonefile, getattrlistbulk, copyfile, F_GETPATH, proc_pidpath).
- Gate: 100 unmodified macOS arm64 CLI binaries pass differential I/O tests.

## Phase 2 — networking, Security, brew (BREW-GATE)
- virtio-net (+IONetworkingFamily hooks), BSD sockets, DHCP, DNS/mDNSResponder.
- CoreServices umbrella re-exports per Apple .tbd; Apple OSS Security + CommonCrypto/TLS trust vs /etc/ssl/cert.pem → unmodified curl/git HTTPS.
- /opt/homebrew prefix, codesign -s -, install_name_tool/otool, sw_vers bottle target, Portable Ruby.
- Gate: official Homebrew installer; brew install ripgrep jq git neovim python node (bottle + from source).

## Phase 3 — headless frameworks
- Fix -reexport_framework topology (Foundation, CF, ApplicationServices, Cocoa) so compat_audit measures real gaps.
- CF/Foundation host-vs-guest differential probes on top GAPS.md symbols.
- Offscreen CoreGraphics/CoreText/ImageIO/IOSurface: PNG SHA/SSIM vs macOS.

## Phase 4 — real Apple display stack (UNMODIFIED-COCOA-GATE)
- A: IOHIDFamily → com.apple.iohideventsystem (no libinput). B: IOSurface kext+framework Mach ports. C: SkyLight bootstrap endpoints (A14 §11.1) from clean-room Docs/specs/skylight-*.md. D: QuartzCore/CARenderServer compositing → GOP/virtio-gpu, later GPU.
- Gate: stock-SDK Cocoa .app copied verbatim; click, menu, typing screenshots.

## Phase 5 — app corpus, Swift, protolang desktop
- LaunchServices, pboard, CoreUI, libswiftCore; tiered .app corpus.
- Then P lanes: native EdenOS utilities in protolang that also run on macOS.

## Fleet shape
- 10 work slots: H1-H2 (Phase 0 harness), B1-B3 (net/DNS; Security+umbrellas+HTTPS; codesign/sw_vers/syscalls+BREW-GATE), F1-F3 (libc++/libxpc/libdispatch; CF/Foundation; offscreen CG/CT/IOSurface), W1-W2 (SkyLight endpoints+MIG spec; IOHID event stream). + BULKTEST, BULKTEST2, COORD.
- Strongest available model for COORD + specs/probes; free models get single-directory tasks with a <2s differential probe.

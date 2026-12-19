# RavynOS Fork — Roadmap
Active status: `PROGRESS.md`; rules and gates: `Docs/DarwinBoot.md`. Full original
roadmap (phase details, pipeline tables, quick start): `Docs/archive/ROADMAP-full.md`.

**Mission:** a macOS-first fork of RavynOS that (a) builds on this MacBook,
(b) has a portable one-command pipeline — source → bootable IMG/ISO → automated
boot smoke test — identical on macOS and Linux, (c) gains Apple fidelity by
need-driven reverse engineering (smallest subject first).

**Guiding rules**
- Never break the Linux build; macOS support is additive (`uname`/`.MAKE.OS` guards).
- Image pipeline stays portable: no FreeBSD-only tools, no root, no mounts, no chroot.
- Every phase ends with something verifiable (exit-0 command, booting artifact).
- RE answers a concrete gap and ends in a code change or a documented "no change";
  open-source layers (XNU, dyld, launchd, CF, libdispatch) are read, not decompiled.
- Apple's observable behavior is the spec (see policies in `Docs/DarwinBoot.md`).
- **Upstream-first (NEVER reinvent commodity subsystems):** Before writing any non-trivial
  protocol, engine, codec, math/DSP library, or graphics stack from scratch, check for a
  permissively licensed upstream implementation (Apple OSS / BSD / MIT / Apache-2.0 / LGPL)
  and wrap or port it for dual-arch (`arm64` + `amd64`). Never ship toy clean-room
  implementations just to pass a synthetic gate. Also never vendor a duplicate copy of a
  library already present in `Libraries/` or `contrib/`.

## Phases
| Phase | Goal | Status (2026-12-10) |
|---|---|---|
| 0 Fork + env | fork remote, Homebrew tools, rea/Ghidra | done; origin EdenOS, fork/darwin-dev pushed (status.jsonl 12-10) |
| 1 Build on macOS | `bmake world` exits 0 (`tools/macbuild.sh`; x86_64 cross-build, `TARGET_ARCH ?= x86_64`) | `bmake -j6 world` + run-tests ALL PASSED on host (host-only; PROGRESS/status.jsonl) |
| 2 Portable image pipeline | `tools/mkimage.sh` + `tools/bootcheck.sh`, portable writers, no root | stub + L1-laptop PASS; real image stalls before `login:` after launchd (vm_swap_create_file failed); login gate open (status.jsonl 12-10) |
| 3 CI | GitHub Actions on mac + linux, nightly rebuild | real-image structure on push (mac+linux); build/nightly manual (status.jsonl 12-10) |
| 4 RE loop (rea) | gap → smallest probe → note → fix, evidence in `work/<topic>/` | on demand; SkyLight tier 2, CoreUI/nib/M10-1 specs; none open (status.jsonl 12-10) |
| 5 Fidelity | reliable userspace in QEMU then real HW; real Mac apps; arm64; upstream `macbuild:` fixes | not started (status.jsonl 12-10) |

Phase 1: one `macbuild:` fix per commit; `Docs/macOS-Host.md`. Pipeline:
`tools/image/{iso9660,fat,hfs,verify,pe}.py`, `tools/tests/run-tests.sh` (30 tests).

## Forward steps (next 5)
From `PROGRESS.md` sprint-12 steps + open defects; exits are committed gates.

1. **Bare-metal stick / loader log** — read `\ravyn\loader.log` off the laptop USB
   image, check each host line. Exit: `tools/tests/D3-blackbox-gate.sh` →
   `D3-blackbox PASS`.
2. **notifyd SMP + AP bring-up** — fix 4-AP notifyd crash loop, re-apply
   `5d6c00eaff`, clear `D3-ncpu-gate` FAIL. Exit: `tools/tests/E1-smp-login.sh` →
   `E1-smp-login PASS` (login at -smp 4, ncpu/activecpu=4, no crash).
3. **Guest disk nodes** — `/dev/disk1` and `/dev/disk1s1` under `rd=md0`.
   Exit: `tools/tests/E2-disknodes-gate.sh` → `E2-disknodes PASS`.
4. **Kernel crypto clean room** — corecrypto steps 2-4, no vendoring (`actool`
   needs Xcode). Exit: `tools/tests/X4-ccgate.sh` → `X4-ccgate: PASS`
   (18 digests host==guest, symaudit clean).
5. **Catalina-era KPI parity** — D2 gate paths now tree-relative; fix the `kextstat` hang.
   Exits: `tools/tests/E3-kpi-gate.sh` → `E3-kpi-gate: PASS`,
   `tools/tests/E3-kextstat-gate.sh` → `E3-kextstat: PASS`.

### Done since 2026-11-18
- `tools/tests/wsdrawshot.sh` — script present, PASS not recorded (status.jsonl; git log `e940b14711`).
- `tools/tests/inputgate.sh` — script present, PASS not recorded (status.jsonl; git log `5a423bfe03`, wraps `w2-inputgate.sh`).
- `tools/tests/reallogin.sh` — script present, PASS not recorded (status.jsonl; git log `23388aba8a`; login gate open 12-10).
- `.github/workflows/real-image.yml` — script present on push, PASS not recorded (status.jsonl; git log `782d2a5222`).

## Milestones
| # | Milestone | Exit |
|---|---|---|
| M0 | Fork + Mac env | `bmake -n` parses, `rea doctor` green, qemu/xorriso/mtools run |
| M1 | Builds on macOS | `bmake world` exit 0, Linux unaffected |
| M2 | Portable pipeline | mkimage + bootcheck verdict on macOS and Linux, root-free |
| M3 | CI | PRs built on mac+linux, ISO + verdict artifact |
| M4 | RE loop live | one gap → probe → note → merged fix |
| M5 | Parity demo | a real Mac app runs on ravynOS |
Boot milestones D1–D16 (kernel → shell → launchd → XPC → Foundation → graphics): `Docs/DarwinBoot.md`.

## Technical Debt: Replace From-Scratch Implementations with Upstream
These were hand-rolled during fast parity pushes and must be replaced with real upstream
backends (and no new subsystem may repeat this pattern):

| Current From-Scratch Code | Replace With (Upstream) |
|---|---|
| `Frameworks/WebKit/` (`WKHTMLDOM.m`, `WKLayoutRender.m`, `WKJSBridge.m`) | Real WebKit / WPE / WebKitGTK (or real HTML/CSS engine + existing `JavaScriptCore`), never a hand-rolled DOM/layout engine |
| `Frameworks/OpenGL/glstubs.c` (custom GL 3.3 software rasterizer) | Mesa (`zink` over our existing Vulkan 1.3 + SwiftShader stack, or `llvmpipe`) or ANGLE |
| `Frameworks/Kerberos/`, `Frameworks/GSS/`, `Frameworks/LDAP/` (`kerberos_krb5.c`, `gss_core.c`, `ber.c`, `ldap.c`) | Upstream **Heimdal** (what macOS ships) for Kerberos/GSS and **OpenLDAP** for LDAP/BER |
| `Frameworks/Accelerate/` (`cblas.c`, `vDSP.c`, `vImage.c`) & `Frameworks/AudioToolbox/ALACDecoder.c` | **OpenBLAS** + **PocketFFT/KissFFT** for Accelerate; Apple's Apache-2.0 `macosforge/alac` + **FFmpeg** (`libavcodec`/`libavformat`) for AudioToolbox/CoreMedia/AVFoundation codecs |
| `Frameworks/CoreText/{libxml2,libiconv}` | Link against the existing `Libraries/libxml2` and `Libraries/libiconv` — no duplicate vendoring |

## Risks
| Risk | Mitigation |
|---|---|
| Toolchain/LLVM breakage on Darwin host | fix incrementally, cache, check upstream |
| Case-insensitive APFS collisions | case-sensitive sparse bundle for the build dir |
| Loader/kernel needs formats we can't make portably | small portable formatter in `tools/` |
| arm64 host → x86_64 target cross-build gaps | explicit `ARCH_CONFIGS`/triple vars |
| Slow feedback | boot a minimal image in the inner loop; full ISO in CI |
| Upstream drift | regular rebase; contribute generic fixes (Phase 5) |
| RE scope creep | no target without a one-sentence gap |

## Quick start
```
tools/macbuild.sh                      # or: bmake world
tools/xnu-boot.sh --boot-args -s       # boot; verdict in out/<dir>/serial.log
tools/mkimage.sh --stub --format both -o out/stub && tools/bootcheck.sh out/stub.iso --expect RAVYNOS-BOOTCHECK-STUB-OK
tools/tests/run-tests.sh               # pipeline unit tests
```

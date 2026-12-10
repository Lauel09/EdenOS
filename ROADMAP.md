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

## Phases
| Phase | Goal | Status (2026-11-18) |
|---|---|---|
| 0 Fork + env | fork remote, Homebrew tools, rea/Ghidra | done except `gh auth login` for the fork remote |
| 1 Build on macOS | `bmake world` exits 0 (`tools/macbuild.sh`; x86_64 cross-build, `TARGET_ARCH ?= x86_64`) | green: toolchain, XNU, Libraries, BSD, Frameworks through AppKit |
| 2 Portable image pipeline | `tools/mkimage.sh` + `tools/bootcheck.sh` (xorriso/mtools or pure-python writers), no root | stub/UEFI verdicts done; `mkimage --format real --root DIR` builds a 2-partition MBR disk (FAT16 ESP 0x0B + Apple_HFS 0xAF) via `tools/image/disk.py`; `bootcheck --profile real` boots it with OVMF/-cpu Penryn/virtio-rng and a cleaned-log regex verdict. `mkimage` also emits a two-drive bundle (`.hfs.img` + `.esp.img`) that the profile prefers; **verdict PASS** with `BSD root:` / `hfs: mounted` (out/realboot-8-check). Login gate still pending |
| 3 CI | GitHub Actions on mac + linux, nightly rebuild | pipeline/uefi/nightly workflows exist; `build.yml` toolchain build gated by `BUILD_ON_PUSH` |
| 4 RE loop (rea) | gap → smallest probe → note → fix, evidence in `work/<topic>/` | on demand only |
| 5 Fidelity | reliable userspace in QEMU then real HW; run real Mac software; arm64 branch; upstream the `macbuild:` fixes and portable pipeline | long term |

Phase 1 conventions: one fix per commit prefixed `macbuild:`; hosts' quirks in
`Docs/macOS-Host.md`. Pipeline tools: `tools/image/{iso9660,fat,hfs,verify,pe}.py`,
`tools/tests/run-tests.sh` (30 unit tests).

## Forward steps (next 5)
These follow the four current priorities (WindowServer SIGBUS, real PS/2 input,
`d16fbprobe`, portable real image). Each has a verifiable exit.

1. **Compositor draw proof** — finish the WindowServer userland SIGBUS diagnosis
   (one-shot breadcrumbs are staged), remove the breadcrumbs, and make
   `tools/tests/wsdrawshot.sh` pass (`D16WS-DRAW-OK` + magenta pixel readback).
   Exit: compositor pixels visible in the guest framebuffer.
2. **Input gate** — `tools/tests/inputgate.sh` injects keys/motion through QMP
   (`tools/qmp-input.py` -> q35 i8042) and checks the guest evdev queue with
   `evdevtest`. Exit: `EVDEVTEST OK` with real PS/2 events injected.
3. **Real-image login gate** — `tools/tests/reallogin.sh` runs
   `bootcheck --profile real` with `--send`/`--serial-expect login:` and asserts
   `ZSH-MU-VERIFIED` on the two-partition image. Exit: M2 + M1 on one artifact.
4. **CI real-image job** — `.github/workflows/real-image.yml` is manual-only;
   gate it on the disk unit tests and `--format real --print-plan` on mac+linux.
   Exit: green structure job on both hosts.
5. **Doc/hygiene sync** — keep `PROGRESS.md` ≤600 words, move old handoffs to
   `Docs/PROGRESS-archive.md`, and cite the new tools in `Docs/Pipeline.md`.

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

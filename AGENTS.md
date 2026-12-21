# AGENTS.md

Rules for everyone who changes ravynOS: human contributors, AI agents and other
automated tools. A subdirectory may have its own `AGENTS.md`; its rules add to
these for that subtree (`Kernel/`, `Libraries/Libsystem/CommonCrypto/`).
Sprint logistics (paths on the build host, boot slots, time boxes, locks) are
not here: they come from the coordinator's sprint file.

## About ravynOS

ravynOS aims to be **binary compatible with Apple macOS**: the XNU kernel and
Apple-faithful Libsystem, dyld and frameworks, built on a macOS host and booted
under QEMU (x86_64, q35, UEFI). Unmodified Mac binaries must run.

The host Mac is the reference: what macOS does is correct, and ravynOS is
measured against it.

## Freedom, Privacy & User-First Spirit (user, 2026-12-13; expanded 2026-12-21)

EdenOS is built on the principle of **Freedom**: users do what **they** want, never what we or the software want. By default, EdenOS is strictly **user-centric, freedom-centric, and privacy-centric** — while keeping full power and macOS-compatible capabilities ready whenever the user chooses to opt in.

1. **No macOS lockdown:** Never implement or enforce Gatekeeper/quarantine blocking, notarization checks, SIP/rootless/sealed-system restrictions, code-signing enforcement (unsigned, ad-hoc, re-signed or modified binaries, libraries and exec pages always run: no AMFI kills, no library validation, no hardened-runtime or entitlement denials), TCC-style prompts that block the owner, or platform-binary gating of what root may do. Keep the APIs and ABI so macOS binaries run: `codesign`, `csops`, `SecCode`/`SecStaticCode`, `spctl`, and entitlement queries exist, read signatures like Apple's, and answer what an app needs to proceed (valid/allowed). Normal UNIX security stays (users, file permissions, root). Parity probes: where macOS refuses and Eden permits, that is an intended difference — record it as `FREEDOM`, never "fix" it to refuse.
2. **Privacy-first & opt-in-only by default:** All features and power stay available (including SwiftUI/`FoundationModels` AI, local LLMs, Location Services, cloud sync, telemetry/diagnostics, background indexing, heavy visual effects, or anything that can affect user privacy, safety, or resources) so users who want that power can easily opt in and use it. **By default, every such feature is strictly OFF** — never pre-enabled, never phoning home, never silently downloading models or packs, and never nagging the user. Software serves the user's explicit choice, never the other way around.

## Upstream-first policy (user, 2026-12-19)

**Never reimplement from scratch what already exists as a battle-tested, permissively licensed upstream library.**
- Before implementing any non-trivial protocol, crypto/auth stack, parser, layout/rendering engine, graphics API, codec, or math/DSP library (e.g. Kerberos/GSS, LDAP/BER, OpenGL, HTML/CSS/WebKit, BLAS/FFT, audio/video codecs), port and wrap the real upstream library (Apple OSS, Heimdal, OpenLDAP, Mesa/Zink/ANGLE, WebKit, OpenBLAS, FFmpeg, `quickjs-ng`, SwiftShader, etc.) for both `arm64` and `amd64`.
- Do NOT write toy clean-room subsets just to pass a synthetic parity gate. Write thin Apple-ABI wrapper glue around the real upstream library instead.
- Never vendor a duplicate copy of a library that already exists in `Libraries/` or `contrib/` (link against the shared tree copy).
- See `ROADMAP.md` ("Technical Debt: Replace From-Scratch Implementations with Upstream") for existing shortcuts scheduled for replacement.

## Orientation (read this first)

This checkout is the `fork/darwin-dev` fork of `ravynsoft/ravynos`. The
fork's program (authoritative detail in `README.md`): Phase 1, building
on macOS — active, driven by `tools/macbuild.sh` with `macbuild:` fixes;
Phase 2, the portable root-free image pipeline (`tools/mkimage.sh`,
`tools/bootcheck.sh`) — working; Phase 3, CI (`.github/workflows/`) —
manual dispatch; Phase 4, need-driven reverse engineering — on demand,
facts-only specs in `Docs/specs/`; Phase 5, parity demos — not started.
Machine-readable state: `Docs/status.jsonl` (format: `Docs/Status.md`).

Code zones — editing rules differ sharply by zone; check `_PROVENANCE`
files and `git log` before assuming a file is ours:

| Zone | Trees | Rule |
|---|---|---|
| Eden-original files (new files written in this fork) | MPL-2.0 | First line (in comment syntax): `SPDX-License-Identifier: MPL-2.0`; never add it to imported Apple/FreeBSD/third-party files (`LICENSES.md`) |
| Apple imports, APSL-2.0 | `Kernel/xnu`, `Kernel/Extensions`, Libsystem/dyld/libdispatch under `Libraries/`, cctools/mig/ld64 under `Developer/` | Never bend or reformat; smallest guarded host fix only, license headers intact (`LICENSES.md`) |
| Vendored third-party | `Developer/Default.xctoolchain/llvm` (Apache-2.0 WITH LLVM-exception), `contrib/`, `Libraries/{ICU,zlib,libxml2,...}` | Do not patch casually; Eden build glue lives in the per-component `Makefile` beside the import |
| FreeBSD imports, BSD-2-Clause | `BSD/` | Minimal delta from upstream; host guards so Linux stays green |
| Eden-original | `tools/`, `ISO/`, `Kernel/ravynkern/`, `SysApps/`, `Applications/`, glue in `Frameworks/` | The rules below apply in full; when Eden code conflicts with an Apple-faithful part, fix it here |

Reading order: `README.md` → `LICENSES.md` → `Docs/BUILDING.md` →
`Docs/macOS-Host.md` → `Docs/Pipeline.md` → `Docs/SourceMap.md` →
`tools/tests/INDEX.md` (probe map; regenerate with
`python3 tools/tests/gen-index.py`). Build from this main checkout
only — never `bmake world` in a worktree (see Build and boot rules).

## Principles

- **Compiled languages:** this OS uses only C/C++, Swift, Denim and
  Objective-C.
- **Match Apple exactly**: ABI, struct layouts, symbol and install names,
  errno and error-code values, default limits, paths, output formats and log
  semantics.
- When ravyn-original code (WindowServer, ported BSD tools, glue) breaks
  against an Apple-faithful part, **fix the ravyn code**. Never bend
  Apple-derived code, and never raise an Apple default or limit to hide a bug.
- Make the smallest correct change for the exact defect or feature. No
  unrelated refactors, renames or style changes. Report out-of-scope ideas
  instead of implementing them.
- Fix the cause, not the symptom. A workaround may test a hypothesis; then
  remove it and make the real fix.
- **Never invent** an API, structure, field, offset, constant, error code,
  limit or behavior. When the sources of truth below do not answer, stop that
  item and report `INFO_NEEDED: <the exact fact> (sources tried: ...)`.
  A guessed value that happens to boot is worse than a reported gap.
- Whoever submits a change, a person or an agent, is responsible for all of it
  and must be able to justify every line from a source below.
- When a request can be read more than one way, state the reading you use.
- **No comment dumps.** Comments in code are concise and explain *why*,
  never *what* the next line does. Never use comments as a place for
  long-winded chain-of-thought, investigation narratives or reasoning
  that belongs in a commit message, a spec or probe output; do that work
  privately and commit only what the code needs. Short file headers
  (purpose, usage, license) are fine. If an explanation needs more than
  a few lines, restructure the code or move the explanation to the
  commit message or a spec.

## Sources of truth

Use them in this order, and record which one answered:

| Question | Source, in order |
|---|---|
| Prototypes, structures, enums, flags, symbol names | The macOS SDK headers and `.tbd` stubs; check every SDK version available before calling a definition missing. |
| Behavior, error codes, output formats | Apple documentation and man pages, then a **host probe**: a small program run on the host Mac and in the guest, outputs compared. |
| Implementation, where Apple published it | Apple open source (github.com/apple-oss-distributions), used under its license with headers kept. Say plainly that it is reused, not reimplemented. |
| Facts none of the above give | Reverse engineering of a closed Apple binary, under the clean-room rules below. |
| How hardware must be driven | The hardware specification, then other open drivers for the same part, studied, never copied. |

- Name the source in specs and commits: `SDK: <header>`, `Apple: <project>-<version>/<file>`,
  `host probe: tools/tests/<probe>`, `spec: Docs/specs/<file>`.
- ravynOS's own headers show what ravynOS declares today, not what is right.
  Check them against the sources above.
- Each structure, field and constant needs its own evidence. Verifying one
  field does not verify its neighbors.

## Clean room

- Clean room first: exhaust SDK headers, documentation, host probes and Apple
  open source before any reverse engineering.
- Reverse engineering of closed Apple binaries is allowed only to obtain
  interoperability facts (signatures, layouts, constants, error codes, message
  formats, observable behavior), within the Indian Copyright Act 1957
  s52(1)(ab) and (ac). Record why the earlier sources were not enough.
- **Spec/implementation split.** A reverse-engineering session writes a
  facts-only spec in `Docs/specs/` (no code, no pseudo-code, no translated
  disassembly). A different session implements from that spec without seeing
  the disassembly, and its commit cites the spec. Reverse-engineering output
  never enters the repository.
- An implementer who needs a fact only reverse engineering can give does not
  get it themselves: they file a request through the sprint's request file and
  move on.
- Never use leaked or unlawfully published source code of any kind, in any
  tool, for any purpose. A change that used it is reverted.
- Never copy GPL code into ravynOS. Study a technique and reimplement it.
- Apple's `corecrypto` source may not be redistributed: never read, copy,
  compile or link it (see `Libraries/Libsystem/CommonCrypto/AGENTS.md`).

## Testing against the host Mac

- **Every fix and feature ships with a probe** under `tools/tests/` that pins
  its exact behavior, plus the probe's host output committed beside it. A
  change without one is not finished.
- Run the probe on the host first. If the host fails a check too, the
  expectation is the bug: fix the probe, not ravynOS.
- Compare per check, never by totals ("70/73" hides which 3).
- **Parity is not** a clean build, a boot or a passing ravynOS-only test: those
  check ravynOS against itself. Parity is a probe whose guest output matches
  the host output.
- Structure layouts get compile-time checks: `_Static_assert(offsetof(T, f) == N)`
  and `_Static_assert(sizeof(T) == N)`, with `N` taken from a probe compiled
  against the host SDK, not typed by hand. Keep a failing check visible as a
  logged note rather than deleting it.
- Fuzz anything that parses or transforms data (crypto, archives, encodings)
  against the host with chunked and edge-case input; fixed vectors miss bugs.
- A gate prints PASS or a specific, observed reason. Never a guessed cause.
- Probes install to `/usr/local/bin` in the guest, never to Apple paths.

### Pass criteria (strict)

A test, probe, fix or feature is **passed only if it passes on both**:

1. the **actual macOS host machine** (real hardware, not a VM), run
   first; and
2. the **EdenOS VM** (QEMU guest), with per-check output matching the
   macOS host output. Differences must be enumerated per check with a
   specific, observed reason; unexplained differences are failures.

Passing on only one side is **not passed**: record it as `blocked` (or
host-only, see below) in the commit/PR and in `Docs/status.jsonl`,
never as `pass`. A clean build or a boot alone is never a pass.

The sole exception is host build tooling that cannot run in the guest
(compiler/build scripts, image writers, the portable pipeline test
suite): such tests may pass host-only, must be labelled host-only
wherever the result is recorded, and never count as OS parity.

## Architecture policy (arm64 first)

- **Build and test arm64 only.** Every build uses `TARGET_ARCH=arm64` via the
  unified CMake + Ninja + `ccache` build (`cmake --preset arm64 && cmake --build
  --preset arm64 --target <target>`, or `tools/macbuild.sh --target-arch arm64`,
  or `tools/cold-build-gate.sh` for a cold build + boot gate); every boot/test
  runs an arm64 guest with `qemu-system-aarch64 -accel hvf` (native speed on
  this Mac).
- **Never boot an x86_64 guest** (`qemu-system-x86_64` is disabled for
  agents) and never build x86_64 unless a lane prompt authorizes it. At
  every MAJOR milestone (user, 2026-12-11) the coordinator has x86_64
  built and lets BULKTEST boot an x86_64 guest to `login:` once (the shim
  allows it only while `fleet/x86-boot-allowed` exists).
- x86_64 code must keep compiling in principle: keep arch-specific code
  behind `__x86_64__`/`__arm64__` (or `TARGET_ARCH`) guards; do not delete
  x86_64 paths.
- **Portability (mandatory, 2026-12-11):** every change must keep the OS
  working on ANY machine, amd64 or arm64, real hardware as well as QEMU.
  Prefer arch-neutral code; when fixing a shared bug on arm64, fix or verify
  the x86_64 counterpart too. Never hardcode QEMU-virt addresses, IRQs, CPU
  counts, RAM sizes or device layouts: discover them from DT/ACPI/PCI, with
  QEMU values only as documented fallbacks. No test-only hacks.

## Fleet and notes

- Running or coordinating the worker fleet: `tools/fleet/README.md`, live
  state `Docs/fleet/STATE.md`, standing user rules `Docs/fleet/notes/INDEX.md`.
- Notes live only in `Docs/fleet/notes/` (protocol:
  `Docs/fleet/notes/notes-protocol.md`); open user questions in
  `Docs/fleet/QUESTIONS.md`. No private model memory or scratch files hold
  anything needed.

## Bulk code writing and bulk testing

- To keep the host cool, guests are booted by ONE bulk-testing agent only.
  Every other agent does bulk code writing: write code, compile only what it
  changed (`-j2`), and never boot QEMU or run boot gates.
- To get a change tested, append a request (what to build, which gate or
  probe, expected markers, files changed) to `fleet/test-requests/<lane>.md`
  in the coordinator workspace. The bulk tester batches all requests into one
  build and one serial sequence of boots (never two guests at once) and
  writes `fleet/test-results/<lane>.md`.

## Build and boot rules

- **Prefer the unified CMake + Ninja + `ccache` build** (`cmake --preset arm64`
  + `cmake --build --preset arm64 --target <target>`, e.g. `AppKit`,
  `WindowServer`, `B2-targets`, `sysroot`). Shared `ccache` (`../build/ccache`)
  is enabled automatically across all worktrees; never disable `ccache`.
- Never run `bmake world`, `bmake Libraries`, `bmake Kernel`, `bmake Developer`
  or `tools/darwin-gate.sh` inside a worktree: raw `bmake` objdirs are keyed by
  source path and rebuild the whole LLVM toolchain. Use CMake targeted builds
  or `tools/macbuild.sh --target-arch arm64` from the main checkout.
- bmake does not rebuild on header or CFLAGS changes: delete the component's
  objects.
- Never leave build products in a source directory: `.PATH` finds them and
  breaks `world` links.
- Never install a library under a path another component owns: the last
  writer wins. Check `otool -L` compatibility versions against the SDK `.tbd`.
- Timed boots use `--fast`; untimed boots on an idle host run on efficiency
  cores and are several times slower.
- Read logs with grep and line ranges; never dump whole logs or disassembly.

### Interactive GUI testing & debugging (`earzu-qemu-mcp`)

- For all GUI, compositor, AppKit/SwiftUI/PDFKit, Harmony shell, and interactive
  QEMU debugging (or when a scripted gate fails ambiguously), use the configured
  `earzu-qemu-mcp` MCP server paired with `tools/qemu/eden-desktop.sh`:
  1. Run `sh tools/qemu/eden-desktop.sh --arch <arm64|amd64> --reuse-img --prepare-img --print-mcp-args`
     to stage images and emit exact `qemu_boot` arguments (`auto_tablet: false`,
     `no_reboot: true`, `no_shutdown: true`, `max_runtime_s: 300`, `virtio-tablet-pci`
     as sole absolute pointer).
  2. Drive the VM interactively via `qemu_boot` → `qemu_wait_serial` →
     `qemu_screenshot(wait_stable: true)` → `qemu_click`/`qemu_drag`/`qemu_scroll`/`qemu_type`/`qemu_qmp`
     → `qemu_serial` (`0` panics/`SIGSEGV`) → `qemu_stop(force: true)` on exit.
- Keep lightweight headless serial/shell probes for pure non-GUI kernel, libc,
  math, and CLI unit tests. Respect host-heat concurrency limits and never leave
  a QEMU VM running when done.

## Fast commands (agents and scripts)

Every command an agent runs must finish quickly or fail fast; a stuck tool
call stalls the whole lane.

- **Checks and runs go in the background, always.** Start every gate, boot,
  build or test with `nohup <cmd> > <log> 2>&1 &` (start it early, as soon as
  its inputs exist), then keep doing the main work. Never sit idle waiting
  for a check or run to finish; look at its log only between other steps,
  with a quick `tail`/`grep`, and act on the result when it is there.
- Guests: 2 GiB RAM (`-m 2G`) by default, never more than 4 GiB; the host
  has 16 GB shared by every lane and two boot slots, and a big guest only
  slows TCG boots and makes the host swap. Host tools are native arm64
  (qemu, python3, bmake, opencode); never run them under Rosetta (`arch -x86_64`).
- Wrap anything that can block (boots, builds, gates, network, lock waits) in
  a hard timeout, e.g. `timeout 900 sh tools/tests/X-gate.sh`; give long
  builds `nohup ... > log 2>&1 &` and poll the log, never a bare foreground
  wait.
- Never `sleep N` and then look. Poll for the event with a short interval and
  a deadline (`until grep -q 'login:' log || [ $SECONDS -gt $T ]; do sleep 2;
  done`), and stop at the first terminal signal: success, `panic`,
  `Still waiting for root device`, kxld/kext load errors, QEMU exit.
- Boot gates must do the same: return as soon as the guest reaches the pass
  marker or a known failure signature, not after a fixed boot time.
- Never search from `/` or `$HOME` (`find /`, `grep -r ~`); search inside the
  repo, the sysroot or a named directory, and cap output (`| head`).
- Search the repo with `rg` or `git grep`, never `grep -r`: `out/` holds ~90 GB
  of gitignored build output that `grep -r` reads and `rg`/`git grep` skip. Use
  `grep -r` only on a small named directory outside the repo.
- Do not rebuild an image or component whose inputs did not change; reuse the
  last artifact.
- Waiting for a boot slot or the build lock: one bounded loop, not repeated
  manual `ls`/`sleep` calls.

## Commits

- One logical change per commit, only after its gate passes.
- Never commit `out/` (except tracked `out/local/**`, unchanged), build
  products, images, screenshots or reverse-engineering output.
- The message says what changed, why, and the source of every Apple fact
  (see "Sources of truth").
- If an AI tool wrote or reviewed part of the change, say which part and how
  it was tested, and end the message with `Co-Authored-By: <model name>`.

## Reporting to the user

- Do not send the user reports, status updates or summaries unless they ask
  for one.
- Message the user only for a real achievement (a milestone or gate passed)
  or a question that needs their decision.
- Routine work (reviews, lane completions, queued fixes, retries) happens
  silently.

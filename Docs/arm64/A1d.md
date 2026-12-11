# Lane A1d — arm64 XNU past StartIOKit to IOKit matching (successor of A1c)

Machine/boot: see BOOT-CONTRACT.md. Boots are BULKTEST-only
(`fleet/test-requests/A1d.md`); this lane is bulk code writing (arm64 only,
`-j` default gmake, buildlock, `../build/sysroot-arm64` + `out/arm64-*`).
Owned: osfmk, pexpert (except pe_gicv3.c), iokit/Kernel, libkern, kernel
config, this doc. Not: loader/GIC (A2e), IOPCIFamily/AHCI (A7), image (A3c).

## Start state (from A1c, build10 cycle129)

Deterministic to `PE_init_iokit`: serial `…iBoot version: \r\nAB` then
silence. `A`=after iBoot printf, `B`=before StartIOKit, `C` absent.
Kernel text absent because EMBEDDED strip flags macro-remove kprintf/printf
format strings (`pexpert.h:214`, `misc_protos.h:180`).

## Goal 1 landed: bring-up config without the strip flags

`Kernel/xnu/config/MASTER.arm64.bcm2837:24`:
`BSD_RELEASE = [ BSD_BASE no_printf_str no_kprintf_str secure_kernel ]`
→ `[ BSD_BASE secure_kernel ]` (+2-line comment). This is the composition
the `RELEASE^ARM64^BCM2837` build uses (config tool: `config/Makefile`
doconf, deps in `osfmk/conf/Makefile:17-22`). `MASTER.x86_64:24` already
has no strip flags, proving the `#if CONFIG_NO_*_STRINGS` path compiles
with the macros undefined. `MASTER.arm64` (generic) untouched — only the
BCM2837 machine config is built here.

Effect: `kprintf("kernel_bootstrap: …")` (startup.c:227), the Darwin
banner (startup.c:262 area), `pe_arm_map_interrupt_controller: found …`
and every panic/IOLog string reach PL011. Ladder R4/R5 can pass as written
(A64-ladder.sh:285-296) even before the StartIOKit hang is fixed, because
those logs print before/at `PE_init_iokit` entry.

Build note (paid once): never delete objdir `meta_features.h` piecemeal —
doconf appends to it only when creating a *new* option header
(`SETUP/config/mkheaders.c:122-138`), so deleting it alone breaks every
compile (`'meta_features.h' file not found`, build1). For config changes,
delete objects and let the MASTER timestamp drive doconf, or wipe the
whole `RELEASE_ARM64_BCM2837` objdir (build2 does the latter).

## Goal 2: StartIOKit localization (markers, build1/build2)

`RAVYN_LATE_PUTC` single chars (no-op off arm64/BCM2837), after `B`:

| marker | site |
|---|---|
| S | StartIOKit entered (IOStartIOKit.cpp) |
| T / U / V / W | after IOLibInit / OSlibkernInit / IOMachPortInitialize / devsw_init |
| X / Y | after progress-backbuffer symbol+set / interruptAccountingInit |
| Z | after `new IOPlatformExpertDevice` |
| 0 / 1 / 2 | IOPlatformExpertDevice::initWithArgs: entered / DT+super init done / IOWorkLoop done (IOPlatformExpert.cpp) |
| 3 / 4 / 5 / 6 | initWithArgs ok / after attach / after startup-extensions hook / after registerService (then `C` in pe_init.c) |

Static map of the region (IOStartIOKit.cpp:186-217):
IOLibInit (kmem_suballoc pageable map, IOLib.cpp:190) → OSlibkernInit
(OSRuntime.cpp:218: OSMetaClassBase::initialize + OSRuntimeInitializeCPP
runs all C++ constructors incl. `iokit_post_constructor_init`:
IOService/IOCatalogue/IORootParent initialize, global workloop thread) →
IOMachPortInitialize → devsw_init → OSSymbol/OSSet alloc →
interruptAccountingInit → new IOPlatformExpertDevice →
initWithArgs (IODeviceTreeAlloc walk + super init + IOWorkLoop::workLoop
thread start, IOWorkLoop.cpp:185) → attach → registerService.

Interrupts stay masked through all of this (`spllo()` is startup.c:597,
after PE_init_iokit; assert at :585). Any wait on a timer/thread ack inside
would deadlock — but the static candidates above are alloc/thread-create
only. A2e's SMP1 probe now passes TIMER/TVAL/SGI in the stub, so GIC
delivery itself works; the kernel-side question is which call never returns.

### Prime suspect found statically: IOPanicPlatform

There is **no concrete DT platform expert in the plain kernel** (nm on
build10: only abstract `IODTPlatformExpert` + `IOPanicPlatform`). The
in-kernel personality table (`iokit/KernelConfigTables.cpp:38`) contains
exactly one platform-expert personality:

```
'IOClass' = IOPanicPlatform; 'IOProviderClass' = IOPlatformExpertDevice; 'IOProbeScore' = 0:32;
```

`IOPanicPlatform::start` (IOPlatformExpert.cpp:1986-1997) panics
"Unable to find driver for this platform". On a real kc boot a prelinked
expert (higher score) wins instead. `registerService` on the root nub:
provider NULL + options 0 ⇒ `sync=false` (IOService.cpp:999-1001) ⇒
async job (`_IOServiceJob::startJob`, :1039/:1162) — *unless* the
provider-state bits make it synchronous, which the boot will show:
- `6`+`C` present, then panic text ⇒ async job ran after StartIOKit
  returned; StartIOKit itself is innocent.
- `5` present, `6` absent, panic text between ⇒ matching ran
  synchronously inside registerService; panic halts the CPU (serial
  silence in build10 because panic/kprintf strings were stripped).

Either way the *fix* for goal 3 is a ravyn DT platform expert (below);
this round's job is to prove which branch and un-strip the logs.

### Fix landed (round 2, build3): RavynDTPlatformExpert

Separate ravyn file in-tree (Kernel/AGENTS.md style), arm64-only wiring:

- `iokit/Kernel/RavynDTPlatformExpert.{h,cpp}`: concrete
  `IODTPlatformExpert` subclass; `probe()` defers to
  `IODTPlatformExpert::probe` (IOPlatformExpert.cpp:1485, re-checks
  `IONameMatch` against the provider) then sets `*score = 20000`;
  `start()` is a log-only override over the inherited
  `IOPlatformExpert::start` → virtual `configure` →
  `processTopLevel` path; `deleteList()`/`excludeList()` return `""`.
  IODTCompareNubName matches name/compatible/type/model
  (IODeviceTreeSupport.cpp:916-924); loader root compatible is
  `qemu-virt` (uefi_stub_arm64.c:756), so personality
  `IONameMatch = qemu-virt` (hyphen is a valid OSUnserialize symbol
  char, OSUnserialize.cpp:1830).
- Probe-score semantics verified: `20000:32` (and IOPanicPlatform's
  `0:32`) unserialize to 32-bit OSNumbers; `IOServiceObjectOrder`
  (IOService.cpp:3444) reads them and `OSOrderedSet` inserts
  descending (OSOrderedSet.cpp:243-252), so the highest score is
  probed and started first (IOService.cpp:3777,3902-3905). 20000
  beats 0; the probe-side restatement is belt-and-braces.
- Personality registration: **not** in `KernelConfigTables.cpp`
  (Apple file; Kernel/AGENTS.md keeps ravyn hooks in ravyn files).
  `ravyn_register_dt_platform_expert_personality()` unserializes the
  same-format table and calls the public
  `gIOCatalogue->addDrivers(array, false)` (IOCatalogue.cpp:358;
  `addPersonality` itself is private). The single hook in
  IOStartIOKit.cpp is the macro `RAVYN_REGISTER_DT_PLATFORM_PERSONALITY()`
  (no-op off arm64, defined in the ravyn header), called after
  marker `5` and before `registerService()` — the catalogue exists
  by then (initialized during OSlibkernInit constructors) and no
  IOPlatformExpertDevice provider can match earlier. Marker `P` =
  registration returned; `7`/`8` = expert probe entered/matched.
- Build: `iokit/Kernel/RavynDTPlatformExpert.cpp` added to
  `iokit/conf/files.arm64` (arm64-only source list, precedent:
  IONVRAMController.cpp there). x86_64 build untouched.
- Expected publish set from `processTopLevel` (IOPlatformExpert.cpp
  :1550) on the current loader DT: `/cpus` cpu nubs plus top-level
  children chosen, memory-map, cpus, arm-io, psci as IOPlatformDevice
  nubs (uart0/GIC/timer stay under arm-io unpublished — pexpert
  drives them directly). PCIECAM bridge matches the `pci` top-level
  nub when A2e publishes it (A7 §5).
- Remaining async question build2/build3 boots answer: root-nub
  matching is an async `_IOServiceJob` (provider NULL ⇒ sync=false,
  IOService.cpp:999-1039), so expert start/configure runs on the job
  thread. If that thread stalls on the still-masked interrupt state
  (spllo is startup.c:597, after PE_init_iokit) the serial will show
  `P`+`6`+`C` then silence with `7`/`8` absent — that would be a
  scheduling/interrupt item for the kernel thread owner, not IOKit
  matching logic.

## Goal 3 path (R4→R7)

R4 (kernel_bootstrap:/banner) falls out of goal 1 (cycle132 PASS ×2).
R5 needed one more line: `found interrupt-controller` only printed on
the soc_phys≠0 path (pe_identify_machine.c:660); the QEMU-virt branch
(:645) now prints it too — cycle133 PASS, highest rung R5. R6+ are
gated on the A2e loader DT fix above.
R6 needs a kernelcache rebuilt from this kernel + staged kexts (A6b
kcgen; kc currently aside in sysroot as `kernelcache.bulktest-aside`).
R7 additionally needs A2e's loader `pci` DT node (A7 §5 exact spec;
bridge fallbacks cover meanwhile) and then AHCI/HFS via A7/A3b.
`Still waiting for root device` is the expected intermediate state once
matching completes without a root (IOFindBSDRoot wait) — if no expert
exists the boot panics instead, which is the current symptom class.

## Build2 boot result (cycle132a, BULKTEST) — Goal 1 passes; hang localized in IODeviceTreeAlloc

Serial (33 MB, ladder-cycle132a): Darwin banner + all
`kernel_bootstrap:` lines present (R4 passes as written), then
`ABSTUVWXYZ0` followed by 332101 repeats of
`unexpected …/IODeviceTreeSupport.cpp:547` (15 s+ flood; ladder
hang-stop never fires because output is constant). Decode:

- `S T U V W X Y Z` all present: StartIOKit reaches
  `new IOPlatformExpertDevice`; `0` = `initWithArgs` entered;
  `1` absent ⇒ hang inside `IODeviceTreeAlloc` (marker `1` is
  immediately after it, IOPlatformExpert.cpp:1858). The async-vs-sync
  registerService question and the IOPanicPlatform hypothesis are
  moot until this is fixed — matching never starts.
- Line 547 is `IODTGetICellCounts`'s
  `unexpected(*iCellCount = 1)` when `#interrupt-cells` is missing
  (IODeviceTreeSupport.cpp:542-552), called from
  `IODTMapOneInterrupt` (:570/:676) during the post-alloc interrupt
  pass (`IODTMapInterruptsSharing` :220). The loader DT's
  interrupt-bearing nodes (`uart0`, `timer`) have no
  `interrupt-parent`, and the `interrupt-controller` node has no
  `#interrupt-cells`/`#address-cells`/`AAPL,phandle`. So
  `IODTFindInterruptParent` (:496) walks to the DT parent `arm-io`,
  which is neither a controller (no `interrupt-controller` property)
  nor an `interrupt-map` bridge: the do/while at :581-679 never
  clears `parent` and never advances it — infinite loop printing
  line 547. This is ravyn loader DT non-conformance, not an Apple
  bug: on Apple DTs the parent chain always reaches a controller
  node bearing `interrupt-controller` or an interrupt-map bridge.

### Exact change for A2e (loader DT — do not apply from this lane)

In `tools/bootloader/uefi_stub_arm64.c`, `build_device_tree()`:

- `interrupt-controller` node (currently `WU32(4)` props): add
  `wprop_u32("#interrupt-cells", 1)`,
  `wprop_u32("#address-cells", 0)`, `wprop_u32("AAPL,phandle", 1)`;
  bump count 4 → 7. (`AddPHandle` :448 registers a node as an
  interrupt parent only when it has BOTH `#interrupt-cells` and
  `AAPL,phandle`; `gIODTPHandleKey` is `"AAPL,phandle"` :136, not
  `"phandle"`.)
- `uart0` node (currently `WU32(5)`): add
  `wprop_u32("interrupt-parent", 1)`; bump 5 → 6.
- `timer` node (currently `WU32(4)`): add
  `wprop_u32("interrupt-parent", 1)`; bump 4 → 5.
- `#interrupt-cells = 1` matches the current loader encoding
  (uart0 `interrupts = {33}`, timer `{30,27,26,29}` — one cell per
  interrupt, BOOT-CONTRACT §6). A future FDT-style 3-cell GIC
  specifier would need both sides changed together; nothing in the
  plain kernel consumes the specifiers yet (pexpert drives the GIC
  directly), so 1 cell is the conforming minimum.
- Also update BOOT-CONTRACT §6 (A2 owns it) with these properties.

With that DT, `IODTMapOneInterrupt` resolves parent = controller
via `FindPHandle(1)`, the `interrupt-controller` branch terminates
the walk, and `IODeviceTreeAlloc` returns — markers `1 2 3 4 5 P 6`
should then appear and the expert question becomes testable
(build3).

## Handoffs

- A2e: exact loader DT change above (this lane does not edit loader
  files). Existing A7 §5 `pci` DT node ask stands as the R7 item.
- A6b: rebuild kernelcache from build3+ kernel when BULKTEST has two
  plain-kernel results past IODeviceTreeAlloc; until then keep kc aside.

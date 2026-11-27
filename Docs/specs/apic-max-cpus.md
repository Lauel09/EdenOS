Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: Apple OSS xnu-6153.141.1 (`osfmk/i386/machine_routines.c`, `iokit/Kernel/IOCPU.cpp`); the ravynOS tree's own source (`Kernel/xnu/osfmk/i386/machine_routines.c`, `Kernel/xnu/iokit/Kernel/IOCPU.cpp`, `Kernel/Extensions/IOACPIFamily/ACPICPU.cpp`, `Kernel/Extensions/IOACPIFamily/util.cpp`); ravyn tree history; guest boot log `out/D2-L1c-serial/serial.log` recorded in `Docs/handoff/D2.md`. Contains no Apple code and no reverse engineering.

# `max_cpus = 1` with four ACPI CPUs — caller and value

Question (sprint-10 D2 `INFO_NEEDED`, carried into sprint 11): with four ACPI CPUs in the MADT, which caller sets `ml_init_max_cpus()` and with what value, giving `hw.ncpu = 1` in the guest?

## 1. The setter (`Kernel/xnu/osfmk/i386/machine_routines.c`)

- [X1] `ml_init_max_cpus(unsigned long max_cpus)` is defined at line 664 and declared in `machine_routines.h:126`. It takes one unsigned-long argument and returns void.
- [X2] It disables interrupts, and if `max_cpus_initialized != MAX_CPUS_SET` (the static at line 74), and `0 < max_cpus <= MAX_CPUS`, it assigns `machine_info.max_cpus = MIN(max_cpus, max_ncpus)` (line 677). It then wakes any waiter if the state was `MAX_CPUS_WAIT` and sets the state to `MAX_CPUS_SET` (lines 679-682). Subsequent calls are ignored once the state is `MAX_CPUS_SET`; **the first call wins**.
- [X3] `ml_get_max_cpus()` (line 690) returns `machine_info.max_cpus` (line 699); it blocks until a caller has set it. The header comment at line 318 describes it as the maximum set by `ml_init_max_cpus()`.
- [X4] These lines are Apple-faithful: the same function body, line numbers and comments appear in Apple's open-source xnu-6153.141.1 `osfmk/i386/machine_routines.c` (ravyn's `Kernel/xnu/config/MasterVersion` is 19.6.0, the Darwin 19 / Catalina generation). No `cpus=` boot-arg changes this value on the observed boot; `Docs/handoff/D2.md` reports no `cpus=` argument and `max_ncpus = MAX_CPUS`.

## 2. The in-tree caller of `ml_init_max_cpus()`

- [X5] The only direct caller in the tree is `IOCPUInterruptController::initCPUInterruptController(int sources, int cpus)` at `Kernel/xnu/iokit/Kernel/IOCPU.cpp:867`, which passes `numSources`. The one-argument overload at line 831 calls the two-argument form with `sources` for both parameters, so `numSources = sources`.
- [X6] This `IOCPU.cpp` is Apple-faithful: Apple's OSS xnu-6153.141.1 `iokit/Kernel/IOCPU.cpp` has the same method, the same `numSources = sources; numCPUs = cpus;` assignments and the same `ml_init_max_cpus(numSources);` call at the corresponding location. (Apple's current `main` branch renamed the setter to `ml_set_max_cpus(numSources)`; the argument is still `numSources`.)
- [X7] Therefore the value handed to `ml_init_max_cpus()` is exactly the `sources` argument of `initCPUInterruptController`. No other in-tree code calls either function (`grep -rn` over the tree; the only other hit is the staged kernel's `_ml_init_max_cpus` symbol itself).

## 3. The value actually passed on the ACPI boot

- [R1] `ACPICPU::startCommon()` in `Kernel/Extensions/IOACPIFamily/ACPICPU.cpp:43` calls `cpuIC->initCPUInterruptController(1)` — a hard-coded **1**. This is the only in-tree caller of `initCPUInterruptController` (`ACPICPU.cpp:43`); the declaration lives in `Kernel/xnu/iokit/IOKit/IOCPU.h:132,152`.
- [R2] Consequently the first CPU to run `startCommon()` calls `ml_init_max_cpus(1)`. By [X2] the first call wins, so `machine_info.max_cpus = MIN(1, max_ncpus) = 1` and `ml_get_max_cpus()` returns 1 for the life of the boot.
- [R3] `uint32_t ncpus` is declared at `ACPICPU.cpp:30` and incremented once per enabled LAPIC/x2APIC record while parsing the MADT in `Kernel/Extensions/IOACPIFamily/util.cpp:176`. The observed boot has four `ACPICPU::start()` calls (guest log recorded in `Docs/handoff/D2.md`), so `ncpus` would be 4; the hard-coded 1 ignores it.
- [R4] `ACPICPU.cpp` is **not** Apple OSS: its header says it was modified by William Kent in 2017 for PureDarwin. Tree history confirms the hard-coded value is a ravyn-side regression, not Apple behavior: commit `0591177b52` ("Fix cpu counting") changed line 43 from `1` to `ncpus`; commit `e28765ee66` ("More cleanup") changed it back to `1`. `git blame` attributes the current line to `e28765ee66`.
- [R5] `Kernel/Extensions/AppleAPIC/` is built from in-tree source (`AppleAPIC.cpp` and friends); its product in the build tree is a compiled kext. No closed/binary-only Apple kext is needed to establish any fact above, so no reverse engineering was performed.

## 4. Consumer of the value (why `hw.ncpu` is 1)

- [K1] `Docs/handoff/D2.md` reports from `out/D2-L1c-serial/serial.log`: four `ACPICPU::start()`, `mcache: 1 CPU(s)`, `L1-NCPU=1`, and `mcache.c:189` reading `ml_get_max_cpus()`; `cpu_topology.c:219` refuses `cpunum >= ml_get_max_cpus()`. With the value of [R2] this is consistent and is the observed failure.

## 5. Answer

The setter is `ml_init_max_cpus()` in Apple-derived `osfmk/i386/machine_routines.c`; its only caller is `IOCPUInterruptController::initCPUInterruptController()` in Apple-derived `iokit/Kernel/IOCPU.cpp`, which passes its `sources` argument. On the ravynOS ACPI boot that argument is the hard-coded `1` supplied by ravyn's `ACPICPU::startCommon()` (`ACPICPU.cpp:43`), not the CPU count `ncpus` that the MADT parser computed. Because the setter accepts only the first call, `max_cpus` becomes 1 and `hw.ncpu` reports 1 despite four ACPI CPUs. The defect is in ravyn-original `ACPICPU.cpp`, so the fix belongs there; Apple-derived `machine_routines.c` and `IOCPU.cpp` must not be changed.

## 6. Evidence notes / limits

- No REA/Ghidra call was needed; all facts came from source, tree history and the referenced guest log.
- This spec records the fact and its source only. It does not prescribe the implementation change beyond identifying which side is at fault (root `AGENTS.md`: fix ravyn code, never bend Apple-derived code).
- Host macOS was not probed for `ml_init_max_cpus`: no public user-space API exposes it, and Apple's own OSS xnu source plus in-tree source settle the question without a probe.

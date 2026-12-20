<!-- SPDX-License-Identifier: MPL-2.0 -->

# Virtualization (`Hypervisor.framework` / `Virtualization.framework`), `vmnet.framework`, OCI/Linux Containers & Cross-Arch Binary Translation on EdenOS (Dual-Arch `arm64` + `amd64`)

**Status:** Research Track #16 — Architectural Specification (Read-Only Audit)  
**Target Architectures:** Dual-Arch Parity (`arm64` + `amd64`) — QEMU CI + Bare-Metal ARM64/Intel/AMD  
**Policy Compliance:** Upstream-First, Strictly Permissive Licenses (0 GPL/AGPL in System Libraries), Zero Duplicate Vendoring, EdenOS FREEDOM Policy (Zero Entitlement / Code-Signing Denials)

---

## Executive Summary

Modern macOS developer workflows depend on four tightly coupled subsystems: (1) **`Hypervisor.framework`** for hardware-accelerated vCPU execution (`QEMU -accel hvf`, microVMs), (2) **`Virtualization.framework`** (`VZVirtualMachine`) for turnkey Linux/EFI VMs with VirtIO-blk/net/fs/vsock/console (`vfkit`, `Lima`, `Podman machine`, `Colima`, `UTM`, Apple `container`), (3) **`vmnet.framework`** for rootless per-VM NAT/DHCP/DNS and bridged networking, and (4) **OCI Linux containers + cross-architecture execution** without proprietary Rosetta 2.

A full `file:line` audit of `/Users/ariya/eden-os/EdenOS` reveals a stark architectural asymmetry between `amd64` and `arm64`:

1. **`amd64` XNU is already ~60% ready for Intel VT-x, but 0% ready for AMD-V:** `Kernel/xnu/config/MASTER.x86_64:75,81` enables both `CONFIG_VMX` and `HYPERVISOR`. XNU already compiles `osfmk/kern/hv_support.c`, per-CPU VMXON management (`osfmk/i386/vmx/vmx_cpu.c`), 4-level EPT pmaps + `invept` (`osfmk/x86_64/pmap.c`, `osfmk/i386/pmap_x86_common.c`), `hv_task_trap`/`hv_thread_trap` in `machdep_call_table64[0..1]` (`osfmk/i386/machdep_call.c:55-58`), and context-switch/teardown hooks (`pcb.c`, `pcb_native.c`, `machine_task.c`). However, **AMD-V (`SVM`/NPT/ASID/VMCB) is completely absent**, and **no kernel hypervisor kext (`IOHypervisor.kext`) exists** to claim `hv_set_traps()` / `hv_set_callbacks()`.
2. **`arm64` XNU is 0% EL2-aware and 0% `hv_support`-wired:** `tools/bootloader/xnu_handoff_arm64.S:11-14` jumps straight into `start_first_cpu` at whatever Exception Level UEFI leaves the CPU in, and `Kernel/xnu/osfmk/arm64/start.s:702-780` unconditionally programs `VBAR_EL1`, `TCR_EL1`, `TTBR1_EL1`, and `SCTLR_EL1` with zero `CurrentEL` / `HCR_EL2` / `VTTBR_EL2` handling. `MASTER.arm64*` omits `HYPERVISOR`, `osfmk/conf/files.arm64` omits `hv_support.c`, and `osfmk/arm/pmap.c` has no Stage-2 IPA translation tables.
3. **Userspace frameworks are completely absent:** `Frameworks/` contains zero `Hypervisor`, `Virtualization`, or `vmnet` frameworks. `Kernel/Extensions/IOVirtIO*` (`IOVirtIOFamily`, `IOVirtIOBlock`, `IOVirtIOFS`, `IOVirtIOGPU`, `EdenVirtIONet`, `EdenVirtIOConsole`) are exclusively **guest-side** VirtIO drivers for EdenOS running inside a VM, not host-side VMM device models.
4. **XNU BSD networking primitives exist:** `if_utun.c`, `if_bridge.c`, `if_fake.c`, and `pf.c` are all compiled in both `MASTER.x86_64` and `MASTER.arm64*`, though `BSD/sbin/` lacks `pfctl` (scheduled in `P8-SEC-5`) and `bootpd`.

**Recommended Architecture:**
- **Kernel Hypervisor (`IOHypervisor.kext` + XNU `hv_support`):** Port **FreeBSD `bhyve` kernel VMM** (`sys/amd64/vmm/{intel,amd}` + `sys/arm64/vmm`, **`BSD-2-Clause`**) onto XNU's `hv_support` KPI (`APSL-2.0`), adding dual-arch Intel VT-x (VMX/EPT), AMD-V (SVM/NPT), and ARMv8.0–8.4 EL2 (nVHE/VHE + Stage-2 IPA + GICv3 virtual interrupt controller) under EdenOS's FREEDOM policy.
- **VMM Device Engine behind `Virtualization.framework`:** Embed **`libkrun` / `rust-vmm`** (`Apache-2.0` / `BSD-3-Clause`) as the host-side VirtIO device model (VirtIO-blk, VirtIO-net, VirtIO-fs, VirtIO-vsock, VirtIO-console, VirtIO-rng, VirtIO-gpu) invoked directly by a thin ObjC `Virtualization.framework` (`MPL-2.0`) over `Hypervisor.framework` + `vmnet.framework`.
- **Rootless VM Networking (`vmnet.framework`):** Implement `VMNET_SHARED_MODE` over **`libslirp`** (`BSD-3-Clause`) / **`gvproxy`** (`Apache-2.0`) for zero-root, zero-`pf` NAT/DHCP/DNS (`192.168.64.0/24`), and `VMNET_HOST_MODE` / `VMNET_BRIDGED_MODE` over XNU `if_fake`/`if_bridge`/`utun`.
- **OCI Containers & Cross-Arch Execution:** Standard `podman` / `docker` CLI / `lima` (`Apache-2.0`) -> `VirtIO-vsock` -> lightweight Linux microVM (`crun`/`containerd`) + `VirtIO-FS` bind mounts. Cross-arch Linux containers (`x86_64` on `arm64` and vice-versa) use **`FEX-Emu`** (`MIT`) / **`Box64`** (`MIT`) via `binfmt_misc` inside the Linux VM. Native x86_64 Mach-O binary translation on ARM64 EdenOS is explicitly deferred to a separate later phase due to dyld/syscall/Objective-C ABI thunking scope.

---

## 1. Current EdenOS Codebase Audit (`file:line` Evidence)

### 1.1 XNU Kernel `HYPERVISOR` / `hv_support` KPIs (`osfmk/`)

| Component | Exact File & Line Evidence | `amd64` Status | `arm64` Status |
|---|---|---|---|
| **Build Config** | `Kernel/xnu/config/MASTER.x86_64:75` (`CONFIG_VMX`), `:81` (`HYPERVISOR`); `MASTER.arm64`, `MASTER.arm64.qemu_virt`, `MASTER.arm64.bcm2837` | **Enabled** (`CONFIG_VMX` + `HYPERVISOR`) | **Missing** (neither option present) |
| **Source File List** | `Kernel/xnu/osfmk/conf/files.x86_64:98` (`osfmk/kern/hv_support.c optional hypervisor`); `osfmk/conf/files.arm64` | **Compiled** | **Not listed / Not compiled** |
| **Core `hv_support` KPI** | `Kernel/xnu/osfmk/kern/hv_support.h:40-83`, `hv_support.c:42-239` (`hv_support_init`, `hv_get_support`, `hv_set_{task,thread}_target`, `hv_set_traps`, `hv_set_callbacks`, `hv_task_trap`, `hv_thread_trap`, `hv_ast_pending`) | **Present & wired** (`hv_support.c:75` calls `vmx_hv_support()`) | **Unwired** (`hv_support.c:74` `#if defined(__x86_64__) && CONFIG_VMX`; `hv_support_available` stays `0`) |
| **Boot Init** | `Kernel/xnu/osfmk/kern/startup.c:171,556` (`hv_support_init()`) | **Active** (under `#if HYPERVISOR`) | **Skipped** (`HYPERVISOR` undefined) |
| **Task / Thread Fields** | `Kernel/xnu/osfmk/kern/task.h:452-454`, `task.c:1455-1457` (`hv_task_target`); `thread.h:560-563`, `thread.c:369-371` (`hv_thread_target`) | **Present** | **Compiled out** (`#if HYPERVISOR`) |
| **Context Switch & Teardown Hooks** | `Kernel/xnu/osfmk/i386/pcb.c:155-166` (`preempt`/`dispatch`), `:341-345` (`volatile_state`), `:478-480`, `:2086-2088` (`ml_hv_cswitch`); `pcb_native.c:436-440` (`thread_destroy`); `i386/machine_task.c:238-240` (`task_destroy`); `i386/acpi.c:215` (`hv_suspend()`) | **Fully wired** | **Missing** (`osfmk/arm64/pcb.c` & `machine_task.c` have zero `hv_callbacks` hooks) |
| **Machdep Trap Dispatch** | `Kernel/xnu/osfmk/i386/machdep_call.h:78-81`, `machdep_call.c:55-58` (`machdep_call_table64[0] = hv_task_trap`, `[1] = hv_thread_trap`); `osfmk/arm/machdep_call.c:1-91` | **Wired** (indices `0`, `1`) | **Missing** (`arm/machdep_call.c` only exposes `thread_{get,set}_cthread_self`) |
| **Kernel Hypervisor Kext** | `Kernel/Extensions/` (directory listing) | **Missing** (no `AppleHV` / `IOHypervisor.kext`) | **Missing** |

### 1.2 `arm64` Exception Level & Boot Handoff Audit

- **UEFI Bootloader (`tools/bootloader/`):**
  - `tools/bootloader/xnu_handoff_arm64.S:11-14` executes `msr daifset, #0xf; mov sp, x2; br x1` — it performs **zero `CurrentEL` inspection** and **no EL2-to-EL1 drop or EL2 stub installation**.
  - `tools/bootloader/uefi_stub_arm64.c:1388-1402,2597` parses the ACPI GTDT EL2 virtual timer GSIV (fallback PPI 29) and records the PSCI HVC conduit (`:1876-1877,2813`), confirming firmware awareness of EL2 timers/PSCI, but hands control to XNU at whichever EL UEFI runs in.
- **XNU `arm64` Early Boot (`Kernel/xnu/osfmk/arm64/`):**
  - `Kernel/xnu/osfmk/arm64/start.s:71-116` defines macros `MSR_VBAR_EL1_X0`, `MSR_TCR_EL1_X1`, `MSR_TTBR1_EL1_X0`, `MSR_SCTLR_EL1_X0`.
  - `Kernel/xnu/osfmk/arm64/start.s:702-780` (`start_first_cpu`) unconditionally writes `OSLAR_EL1`, `VBAR_EL1`, `TPIDRRO_EL0`, and `SPSel` with **zero `CurrentEL` check**, **zero `HCR_EL2` / `SCTLR_EL2` / `VBAR_EL2` / `VTTBR_EL2` configuration**, and **zero `eret` to EL1**.
  - `Kernel/xnu/osfmk/arm64/locore.s:1126-1252` assumes EL1 kernel execution (`eret` returns only to EL1 or EL0).
  - `Kernel/xnu/osfmk/arm64/cpu.c:96-98` initializes `sysreg_restore.tcr_el1 = TCR_EL1_BOOT`; zero EL2 register save/restore exists.
  - `Kernel/xnu/osfmk/arm/pmap.c` contains **zero Stage-2 (`VTTBR_EL2` / `VTCR_EL2` / `PMAP_CREATE_STAGE2`) page-table support**.
- **Consequence under QEMU `virt,virtualization=on` vs. Bare-Metal ARM64 SoCs:**
  - Under standard QEMU `-M virt` (without `virtualization=on`), EDK2 boots at EL1; EdenOS boots cleanly but **cannot execute guest VMs** (no EL2 access).
  - Under QEMU `-M virt,virtualization=on` or bare-metal ARM64 SoCs (Apple Silicon / Snapdragon / Ampere / RPi4-5) where UEFI enters at **EL2**, `start_first_cpu` currently configures `*_EL1` registers while sitting in EL2 — **turning on `SCTLR_EL1.M` while at EL2 does not enable the EL2 MMU** (unless `HCR_EL2.E2H=1` VHE is configured first), causing immediate boot failure or loss of EL2 ownership if firmware drops to EL1 before handoff.
  - **Architectural fix required:** Add an early `CurrentEL` probe in `start.s` (matching FreeBSD `sys/arm64/arm64/locore.S` / Linux `el2_setup`):
    - If `CurrentEL == EL2` and `ID_AA64MMFR1_EL1.VH != 0` (**ARMv8.1+ VHE**): optionally enable VHE (`HCR_EL2.E2H=1, TGE=1`) OR install a minimal **nVHE EL2 hypervisor stub** (`VBAR_EL2` + `HVC` trampoline) and `eret` to EL1 so XNU's existing EL1 kernel/pmap/PPL code remains 100% intact on **both ARMv8.0 (nVHE-only, e.g., Cortex-A53/A72) and ARMv8.1+ (VHE)**. **Recommendation: nVHE EL2 stub (with VHE fast-path detection)** so all ARMv8.0–8.4 hardware and QEMU TCG/HVF work uniformly without rewriting XNU's EL1 MMU/exception path!

### 1.3 `amd64` VMX (Intel VT-x) vs. SVM (AMD-V) Readiness Audit

- **Intel VT-x (`VMX` / `EPT`) — Substantially Implemented in XNU:**
  - `Kernel/xnu/osfmk/i386/cpuid.h:108`, `cpuid.c:1252`: detects `CPUID_FEATURE_VMX` (leaf 1 ECX bit 5).
  - `Kernel/xnu/osfmk/i386/proc_reg.h:155,535-536,636-655,695-698`: defines `CR4_VMXE`, `MSR_IA32_FEATURE_CONTROL` (`VMXON`), all `MSR_IA32_VMX_*` capability MSRs (including `EPT_VPID_CAP` AD bit), and `HV_VMX_EPTP_*` flags.
  - `Kernel/xnu/osfmk/i386/vmx/vmx_cpu.c:90-115` (`vmx_enable()`): locks `MSR_IA32_FEATURE_CONTROL` with `VMXON` and sets `CR4_VMXE`. Called on every CPU via `i386/cpu.c:195` (`vmx_cpu_init()`), suspended on shutdown/sleep (`pcb.c:498`, `acpi.c:146,241`), and resumed (`i386_init.c:886`, `acpi.c:301`).
  - `Kernel/xnu/osfmk/i386/vmx/vmx_cpu.c:295-362` (`host_vmxon` / `host_vmxoff`): allocates per-CPU 4 KiB VMXON regions and runs `__vmxon` / `__vmxoff` across `CPUMASK_ALL`.
  - `Kernel/xnu/osfmk/i386/vmx/vmx_cpu.c:413-431` (`vmx_hv_support()`): validates VMX + `TRUE_CTLS` + `EPT` + `UNRESTRICTED` guest mode.
  - `Kernel/xnu/osfmk/vm/pmap.h:657-658`, `osfmk/x86_64/pmap.c:263-264,899-900,1406,1517-1518,2709-2774`, `osfmk/i386/pmap_x86_common.c:376-2236`: full 4-level **EPT pmap** (`PMAP_CREATE_EPT`, `pm_eptp`, AD bit handling, and cross-CPU `invept` shootdown!).
- **AMD-V (`SVM` / `NPT` / `ASID`) — Completely Missing:**
  - `Kernel/xnu/osfmk/i386/cpuid.c:312-313,901-974` already identifies `CPUID_VEN_AMD` and AMD Zen 1–5 families (`CPUFAMILY_AMD_ZEN`..`ZEN5`), **but** `cpuid.h`/`cpuid.c` does **not** define `CPUID_EXTFEATURE_SVM` (leaf `0x80000001` ECX bit 2) or query leaf `0x8000000A` (SVM revision, NASID, NPT, DecodeAssists, FlushByASID).
  - `Kernel/xnu/osfmk/i386/proc_reg.h:679-683` defines `MSR_IA32_EFER_{SCE,LME,LMA,NXE}` but omits `MSR_IA32_EFER_SVME` (`0x1000`), `MSR_VM_CR` (`0xC0010114`), and `MSR_VM_HSAVE_PA` (`0xC0010117`).
  - `osfmk/x86_64/pmap.c` has EPT PTE support, whereas AMD NPT uses **standard x86-64 PTE format** (with `PTE_USER` set on every entry) — meaning NPT pmaps are actually *simpler* to add (`PMAP_CREATE_NPT`) than EPT, but currently do not exist.

### 1.4 Frameworks, VirtIO & BSD Networking Audit

- **`Frameworks/`:** Confirmed **zero** `Hypervisor.framework`, **zero** `Virtualization.framework`, and **zero** `vmnet.framework` directories or build targets.
- **`Kernel/Extensions/IOVirtIOFS/` & `IOVirtIOFamily/`:** `IOVirtIOFS.cpp`, `virtiofs_vfs.c`, and `IOVirtIOTransport.cpp` implement **guest-side** VirtIO PCI/MMIO transport and VFS client mounting (`mount_virtiofs`). They provide verified VirtIO/FUSE wire headers (`IOVirtIOFS.h`), but host-side VMMs need a **VirtIO device backend** (userspace `virtiofsd` / `libkrun` / `rust-vmm` serving host directories to guests).
- **XNU BSD Networking (`Kernel/xnu/bsd/net/` & `BSD/`):**
  - `Kernel/xnu/bsd/conf/files:64,71,214,225,248,255` and `MASTER.{x86_64,arm64,arm64.qemu_virt,arm64.bcm2837}` all compile **`if_utun.c`** (`utun` control sockets), **`if_bridge.c`**, **`if_fake.c`** (`feth` Ethernet pairs), and **`pf.c`** (`/dev/pf`).
  - `BSD/sbin/` and `BSD/usr.sbin/` ship `ifconfig`, `route`, `arp`, `ndp`, `netstat`, `mDNSResponder`, `configd`, and `sysctl`, but **no `pfctl`** (already scoped in `P8-SEC-5`) and **no `bootpd`** DHCP server.

---

## 2. Apple / macOS Technical Mechanics (First-Principles Breakdown)

All symbols below are verified directly against `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/System/Library/Frameworks/{Hypervisor,Virtualization,vmnet}.framework/`.

### 2.1 `Hypervisor.framework` C ABI (`arm64` vs. `x86_64`)

From `Hypervisor.tbd` (v259.1.3) and `Headers/{hv.h,hv_vmx.h,hv_vm.h,hv_vcpu.h,hv_gic.h}`, Apple's `Hypervisor.framework` splits into **11 shared symbols** and **strictly divergent per-architecture ABIs**:

| Layer | Shared (`x86_64` + `arm64`) | `x86_64`-Specific (`hv.h`, `hv_vmx.h`) | `arm64`-Specific (`hv_vm.h`, `hv_vcpu.h`, `hv_gic.h`) |
|---|---|---|---|
| **VM Lifecycle** | `hv_vm_create`, `hv_vm_destroy`, `hv_vm_map`, `hv_vm_unmap`, `hv_vm_protect`, `hv_vm_allocate`, `hv_vm_deallocate` | `hv_vm_create(hv_vm_options_t flags)`, `hv_vm_space_{create,destroy}`, `hv_vm_{map,unmap,protect}_space`, `hv_vm_sync_tsc`, `hv_vm_{add,remove}_pio_notifier` | `hv_vm_create(hv_vm_config_t config)`, `hv_vm_config_{create,get/set_ipa_size,get/set_ipa_granule,get/set_el2_enabled}`, `hv_vm_get_max_vcpu_count` |
| **vCPU Lifecycle & Run** | `hv_vcpu_create`, `hv_vcpu_destroy`, `hv_vcpu_run`, `hv_vcpu_get_exec_time` | `hv_vcpu_create(hv_vcpuid_t *vcpu, hv_vcpu_options_t flags)`, `hv_vcpu_run_until(vcpu, deadline)`, `hv_vcpu_interrupt(vcpus, count)`, `hv_vcpu_flush`, `hv_vcpu_invalidate_tlb` | `hv_vcpu_create(hv_vcpu_t *vcpu, hv_vcpu_exit_t **exit, hv_vcpu_config_t config)`, `hv_vcpu_run(vcpu)`, `hv_vcpus_exit(vcpus, count)`, `hv_vcpu_config_{create,get_feature_reg,get_ccsidr_el1_sys_reg_values}` |
| **Registers & VMCS / SysRegs** | *(none — arch-specific)* | `hv_vcpu_{read,write}_register`, `hv_vcpu_{read,write}_fpstate`, `hv_vcpu_{read,write}_msr`, `hv_vcpu_enable_native_msr`, `hv_vmx_vcpu_{read,write}_vmcs`, `hv_vmx_read_capability`, `hv_vmx_get_msr_info` | `hv_vcpu_{get,set}_reg`, `hv_vcpu_{get,set}_simd_fp_reg`, `hv_vcpu_{get,set}_sys_reg`, `hv_vcpu_{get,set}_trap_debug_{exceptions,reg_accesses}` |
| **Timers & Interrupts** | *(none — arch-specific)* | `hv_vcpu_apic_*` (LAPIC), `hv_vm_ioapic_*`, `hv_vm_atpic_*`, `hv_vcpu_inject_extint`, `hv_vm_lapic_msi` | `hv_vcpu_{get,set}_vtimer_{mask,offset}`, `hv_vcpu_{get,set}_pending_interrupt` (IRQ/FIQ), `hv_gic_{create,config_create,reset,set_spi,send_msi,get/set_distributor_reg,get/set_redistributor_reg,get/set_icc_reg}` (macOS 15 GICv3) |

**Critical `amd64` SVM Compatibility Note:**  
Because macOS `x86_64` `Hypervisor.framework` exposes raw VMCS fields (`hv_vmx_vcpu_read_vmcs` / `hv_vmx_vcpu_write_vmcs`, `hv_vmx_read_capability`), **QEMU `-accel hvf` on `x86_64` reads/writes VMCS fields directly**. On Intel CPUs, `IOHypervisor.kext` maps these straight to hardware VMCS (`VMREAD`/`VMWRITE`). On **AMD CPUs (SVM)**, `IOHypervisor.kext` must implement a **VMCS-to-VMCB translation shim** (mapping standard VMCS guest/control/exit fields to AMD VMCB save/control areas — the exact technique proven in Apple-ABI-compatible SVM shims and FreeBSD `bhyve`'s unified `vmm_ops`), so unmodified `x86_64` HVF clients (`QEMU -accel hvf`, `libkrun`) work seamlessly on both Intel and AMD silicon!

### 2.2 Kernel Trap Mechanism, Stage-2/EPT/NPT Lifecycle & IRQ/Timer Injection

- **`x86_64` Fast-Path Traps:** `Hypervisor.framework` invokes Mach machine-dependent traps `0x3000000` (`machdep_call_table64[0] = hv_task_trap`) and `0x3000001` (`machdep_call_table64[1] = hv_thread_trap`), avoiding IOKit serialization overhead on the hot `hv_vcpu_run` path (~1–2 µs round-trip). `IOHypervisor.kext` registers its trap vectors via `hv_set_traps(HV_TASK_TRAP / HV_THREAD_TRAP, ...)` and scheduler hooks via `hv_set_callbacks(...)`.
- **`arm64` Trap Path:** Wire `hv_task_trap` / `hv_thread_trap` into `osfmk/arm/machdep_call.c` + `sleh.c` (matching `x86_64` symmetry) alongside an `IOHypervisorUserClient` IOKit control plane for VM/GIC creation. On `hv_vcpu_run()`, the kext disables preemption, switches to the EL2 stub via `HVC`, loads `VTTBR_EL2` + guest EL1 sysregs + `CNTVOFF_EL2`, executes `ERET` into guest EL1/EL0, and on VM exit returns `hv_vcpu_exit_t` (`HV_EXIT_REASON_{CANCELED,EXCEPTION,VTIMER_ACTIVATED,UNKNOWN}`) directly into the shared per-vCPU page mapped into userspace.
- **Stage-2 / EPT / NPT Memory Lifecycle:** `hv_vm_map(uva, gpa, size, flags)` pins host user pages via `vm_map_wire_kernel()` and enters physical pages into the VM's `pmap_t` (`PMAP_CREATE_EPT` on Intel, `PMAP_CREATE_NPT` on AMD, `PMAP_CREATE_STAGE2` on `arm64`). `hv_vm_unmap` / `hv_vm_protect` triggers hardware TLB invalidation (`invept` on Intel, ASID bump/`invlpga` on AMD, `tlbi vmalls12e1is` in EL2 on `arm64`).
- **Timer & IRQ Injection:**
  - `x86_64`: `hv_vcpu_run_until(vcpu, deadline)` programs the VMX preemption timer (or kernel `timer_call` on SVM) to force a clean VM exit at `deadline`; `hv_vcpu_interrupt()` sends an IPI (`mp_cpus_call`) to kick a running vCPU out of guest mode.
  - `arm64`: Guest virtual timer (`CNTV_CTL_EL0` / `CNTV_CVAL_EL0`) fires EL2 maintenance/vtimer PPI; EL2 masks the vtimer (`hv_vcpu_set_vtimer_mask(true)`) and returns `HV_EXIT_REASON_VTIMER_ACTIVATED` to userspace. `hv_gic_*` provides in-kernel GICv3 Distributor/Redistributor + `ICH_LRn_EL2` list-register injection.

### 2.3 `Virtualization.framework` (`VZVirtualMachine`) API Surface

From `Virtualization.tbd` (v259.1.3), real macOS clients (`vfkit`, `Lima`, `Podman machine`, `Colima`, `Docker Desktop`, `UTM`, Apple `container`) require this exact core ObjC class graph (exported on both `arm64` and `x86_64`):

- **VM & Configuration:** `VZVirtualMachine` (`state`, `canStart`, `canStop`, `canPause`, `canResume`, `startWithCompletionHandler:`, `stopWithCompletionHandler:`, `requestStopWithError:`, `delegate`), `VZVirtualMachineConfiguration` (`CPUCount`, `memorySize`, `bootLoader`, `platform`, `storageDevices`, `networkDevices`, `directorySharingDevices`, `socketDevices`, `serialPorts`, `consoleDevices`, `entropyDevices`, `graphicsDevices`, `validateWithError:`).
- **Boot Loaders & Platform:** `VZLinuxBootLoader` (`kernelURL`, `initialRamdiskURL`, `commandLine`), `VZEFIBootLoader` (`variableStore` -> `VZEFIVariableStore`), `VZGenericPlatformConfiguration` (`machineIdentifier` -> `VZGenericMachineIdentifier`).
- **Storage, Network, FS, Socket, Console, Entropy:**
  - `VZVirtioBlockDeviceConfiguration` + `VZDiskImageStorageDeviceAttachment` (`readOnly`, `cachingMode`, `synchronizationMode`)
  - `VZVirtioNetworkDeviceConfiguration` + `VZNATNetworkDeviceAttachment` / `VZBridgedNetworkDeviceAttachment` / `VZFileHandleNetworkDeviceAttachment` + `VZMACAddress`
  - `VZVirtioFileSystemDeviceConfiguration` + `VZSingleDirectoryShare` / `VZMultipleDirectoryShare` + `VZSharedDirectory` (`tag`, `URL`, `readOnly`)
  - `VZVirtioSocketDeviceConfiguration` -> `VZVirtioSocketDevice` (`connectToPort:completionHandler:`, `setSocketListener:forPort:`) + `VZVirtioSocketListener` + `VZVirtioSocketConnection` (`fileDescriptor`, `sourcePort`, `destinationPort`)
  - `VZVirtioConsoleDeviceSerialPortConfiguration` + `VZFileHandleSerialPortAttachment` / `VZFileSerialPortAttachment`
  - `VZVirtioEntropyDeviceConfiguration`
- **Optional Cross-Arch Linux Translation (`arm64`):** `VZLinuxRosettaDirectoryShare` (on EdenOS, backed by `FEX-Emu`/`Box64` guest `binfmt_misc` mount instead of Apple's proprietary Rosetta binary).

### 2.4 `vmnet.framework` Mechanics & Implementation Strategy

From `vmnet.h` and `vmnet.tbd`, `vmnet.framework` provides an XPC-configured L2 Ethernet frame API:
- **Modes (`vmnet.h:98-100`):** `VMNET_HOST_MODE = 1000` (host-only subnet), `VMNET_SHARED_MODE = 1001` (per-VM NAT + DHCP + DNS, default `192.168.64.0/24`), `VMNET_BRIDGED_MODE = 1002` (L2 bridge onto a physical NIC).
- **Core Functions (`vmnet.h:489-641`):** `vmnet_start_interface(xpc_object_t desc, dispatch_queue_t q, completion)`, `vmnet_interface_set_event_callback(...)`, `vmnet_read(iface, struct vmpktdesc *pkts, int *pktcnt)`, `vmnet_write(iface, struct vmpktdesc *pkts, int *pktcnt)`, `vmnet_stop_interface(...)`, `vmnet_copy_shared_interface_list()`, plus port-forwarding (`vmnet_interface_add_port_forwarding_rule`).
- **EdenOS Implementation Design:**
  - **`VMNET_SHARED_MODE` (Default for `QEMU`, `Virtualization.framework`, `Podman`):** Run **in-process `libslirp` (`BSD-3-Clause`)** (with optional `gvproxy` `Apache-2.0` daemon for multi-VM shared L2 + host port forwarding). This delivers **100% rootless NAT44/NAT66 + built-in DHCP (`192.168.64.2-254`) + DNS forwarder (`192.168.64.1`)** with zero dependency on root privileges, `/dev/pf`, or `bootpd`!
  - **`VMNET_HOST_MODE`:** Attach to an XNU `utun` or `feth` (`if_fake.c`) interface + `if_bridge.c` (`bridge100`) managed by a lightweight `vmnetd` helper, allowing host processes to ping/SSH directly into VM IPs on `192.168.64.0/24`.
  - **`VMNET_BRIDGED_MODE`:** Attach an `feth` pair into `if_bridge.c` alongside the chosen physical interface (`en0`), reading/writing L2 frames via BPF (`/dev/bpf*`).

### 2.5 FREEDOM Policy Integration

| Gate | Apple macOS Behavior | EdenOS FREEDOM Policy Behavior |
|---|---|---|
| `Hypervisor.framework` (`hv_vm_create`) | Fails with `HV_DENIED` unless binary is signed with `com.apple.security.hypervisor` entitlement | **Always allowed** for any local user process (unsigned or signed); zero entitlement or code-signing checks. Optional `/dev/vmm` UNIX group (`vmm`) for multi-user servers. |
| `Virtualization.framework` (`VZVirtualMachine`) | Requires `com.apple.security.virtualization` entitlement | **Always allowed**; zero entitlement checks. |
| `vmnet.framework` (`VMNET_SHARED_MODE` / `BRIDGED`) | `VMNET_BRIDGED_MODE` requires restricted `com.apple.vm.networking` entitlement (Apple approval required) | `VMNET_SHARED_MODE` works **100% rootless** for any user; `VMNET_HOST_MODE` / `VMNET_BRIDGED_MODE` gated only by standard UNIX `uid==0` or `vmnet` group socket permission — zero Apple entitlements. |

---

## 3. Upstream-First & Permissive License Audit (ZERO GPL/AGPL in System Libraries)

### 3.1 Kernel Hypervisor Driver (`IOHypervisor.kext` / XNU `hv_support`)

| Upstream Candidate | Repository | SPDX License | `amd64` Intel VT-x | `amd64` AMD-V (SVM/NPT) | `arm64` EL2 (nVHE/VHE + GICv3) | Integration Fit on EdenOS XNU |
|---|---|---|---|---|---|---|
| **FreeBSD `bhyve` VMM** (`sys/amd64/vmm` + `sys/arm64/vmm`) | `freebsd/freebsd-src` | **`BSD-2-Clause`** | Mature (VMX, EPT, VPID, APICv) | Mature (SVM, NPT, ASID, AVIC) | Upstream in FreeBSD 14/15 (`arm64/vmm`: EL2 nVHE/VHE stub, Stage-2, vGICv3) | **RECOMMENDED.** Clean BSD C, modular `vmm_ops` separating VMX/SVM/ARM64, zero GPL, maps cleanly onto XNU `hv_support` + `pmap`. |
| **OpenBSD `vmm(4)`** | `openbsd/src` | **`ISC`** | Mature | Mature | No `arm64` support | **Rejected** (lacks `arm64` EL2/GICv3). |
| **NetBSD `NVMM`** | `NetBSD/src` | **`BSD-2-Clause`** | Mature | Mature | No `arm64` support | **Rejected** (x86-only; lacks `arm64`). |
| **Apple XNU `hv_support`** | In-tree `Kernel/xnu/osfmk/kern/hv_support.{c,h}` + `i386/vmx/` | **`APSL-2.0`** | Host VMXON + EPT pmap already in-tree | None (must add SVM/NPT) | None (must add EL2 stub + Stage-2) | **REUSE AS KERNEL KPI.** Keep XNU's `hv_support` KPI and EPT pmap, extend for SVM/NPT + `arm64` EL2, and plug FreeBSD `bhyve` VMM core into `IOHypervisor.kext`. |

**Nested Virtualization & Dual-Arch CI Testing Strategy (No Bare Metal Required for CI):**
- **`amd64` CI (QEMU TCG on Apple Silicon or x86 host):** QEMU TCG supports **software-emulated Intel VT-x (`-cpu max,+vmx`) AND AMD-V (`-cpu max,+svm`)** with EPT/NPT! EdenOS `amd64` CI gates can boot EdenOS inside QEMU TCG with `-cpu max,+vmx` (and a second pass with `-cpu EPYC,+svm`), execute real `VMXON`/`VMLAUNCH` and `VMRUN` guest entries, and boot a minimal guest kernel / Linux initrd inside EdenOS with zero bare-metal dependency.
- **`arm64` CI (QEMU HVF on Apple Silicon & QEMU TCG):**
  - On **Apple M3 / M4** (macOS 15+), Apple Silicon hardware + `Hypervisor.framework` supports **nested EL2 virtualization** (`hv_vm_config_set_el2_enabled(true)` -> QEMU `-accel hvf -M virt,virtualization=on`), enabling fast native-speed nested EL2 CI.
  - On **Apple M1 / M2** (no hardware nested EL2 in HVF), QEMU **TCG `-M virt,virtualization=on -cpu max`** emulates full ARMv8.4 EL2 (VHE + nVHE + GICv3) in software, allowing the exact same `IOHypervisor.kext` EL2 boot + Stage-2 + minimal guest kernel CI gate to run deterministically on any developer Mac.

### 3.2 VMM Device Engine behind `Virtualization.framework`

| Upstream Candidate | Repository | SPDX License | Language / Deps | Dual-Arch (`arm64` + `amd64`) | VirtIO Device Coverage | Verdict |
|---|---|---|---|---|---|---|
| **`libkrun` (+ `rust-vmm`)** | `containers/libkrun` + `rust-vmm/*` | **`Apache-2.0`** / **`BSD-3-Clause`** | Rust C-ABI shared library (`libkrun.dylib`) | **Yes** (`arm64` + `x86_64`, already has a macOS `Hypervisor.framework` backend!) | `virtio-blk`, `virtio-net` (TSI/gvproxy/vmnet), `virtio-fs`, `virtio-vsock`, `virtio-console`, `virtio-rng`, `virtio-gpu` | **RECOMMENDED.** Already speaks Apple's `Hypervisor.framework` C ABI! Exposes a clean C ABI (`krun_create_ctx`, `krun_set_vm_config`, `krun_add_virtiofs`, `krun_add_vsock_port`, `krun_start_enter`), sub-300 ms Linux microVM boot, zero GPL. |
| **`vfkit`** | `crc-org/vfkit` | **`Apache-2.0`** | Go (wraps Apple `Virtualization.framework`) | Yes | N/A (client of `VZ`, not an engine) | **Test Client / Compatibility Target** (validates our `Virtualization.framework` ABI!). |
| **`crosvm`** | `google/crosvm` | **`BSD-3-Clause`** | Rust (heavy Linux KVM/seccomp/vhost assumptions) | Linux-centric | Full VirtIO | **Rejected** (deeply coupled to Linux KVM/minijail; high porting friction). |
| **`cloud-hypervisor`** | `cloud-hypervisor/cloud-hypervisor` | **`Apache-2.0`** | Rust (Linux KVM / MSHV) | Linux/Windows | Full VirtIO | **Rejected** (no `Hypervisor.framework` backend; heavier than `libkrun`). |
| **FreeBSD `bhyve` userspace** | `freebsd/freebsd-src/usr.sbin/bhyve` | **`BSD-2-Clause`** | C | `amd64` mature; `arm64` partial | `virtio-blk/net/console/rnd/9p` (no `virtio-fs` or `virtio-vsock`) | **Rejected** for `VZ` backend (missing `virtio-fs` and `virtio-vsock` required by OCI containers). |

### 3.3 OCI / Linux Container Ecosystem (`Docker` / `Podman` / `nerdctl` / `Lima`)

All components in the container pipeline are **100% permissive (`Apache-2.0` / `MIT` / `BSD-3-Clause`)**:
- **Host CLIs:** `podman` CLI (`Apache-2.0`), `docker` CLI (`Apache-2.0`), `lima` (`Apache-2.0`), `vfkit` (`Apache-2.0`), `gvproxy` (`gvisor-tap-vsock`, `Apache-2.0`).
- **Transport & Storage:** Host CLI -> Unix domain socket (`/var/run/docker.sock` or `podman.sock`) -> `VZVirtioSocketDevice` (`vsock` CID 2 <-> guest CID 3) -> guest Linux microVM (`containerd` + `crun`, `Apache-2.0` / `LGPL-2.1` inside Linux guest, never linked into EdenOS host libraries).
- **Bind Mounts & Networking:** Host directories mounted via `VZVirtioFileSystemDeviceConfiguration` (`VirtIO-FS`); outbound internet + `docker run -p 8080:80` port forwarding via `gvproxy` / `vmnet.framework` `VMNET_SHARED_MODE`.
- **Zero-Modification Ecosystem Payoff:** Once `Hypervisor.framework`, `Virtualization.framework`, and `vmnet.framework` match Apple's TBDs, unmodified macOS `qemu-system-{aarch64,x86_64} -accel hvf`, `podman machine`, `colima`, `lima`, and `vfkit` work out of the box on EdenOS.

### 3.4 Rosetta-Free Cross-Arch Binary Translation (`x86_64` <-> `arm64`)

| Project | Repository | SPDX License | Scope & Technical Feasibility | EdenOS Verdict |
|---|---|---|---|---|
| **`FEX-Emu`** | `FEX-Emu/FEX` | **`MIT`** | High-performance x86/x86-64 -> ARM64 JIT + syscall/thunk layer for **Linux ELF**. Supports `binfmt_misc` inside ARM64 Linux VMs. | **RECOMMENDED for x86_64 Linux containers on ARM64 EdenOS** (mounted into Linux microVMs via `VirtIO-FS` + `binfmt_misc`, replacing `VZLinuxRosettaDirectoryShare`). |
| **`Box64`** | `ptitSeb/box64` | **`MIT`** | Lightweight x86-64 -> ARM64 (and RISC-V/LoongArch) dynarec for Linux ELF. Very low memory footprint. | **RECOMMENDED lightweight fallback** for x86_64 Linux containers on ARM64 (and `binfmt_misc` in minimal initrds). |
| **`Blink`** | `jart/blink` | **`ISC`** | Tiny (~220 KiB) portable C x86-64 JIT emulator for Linux ELF. Runs on any host arch. | **RECOMMENDED** for ultra-fast CI / minimal container smoke tests. |
| **`QEMU user-mode` / `Unicorn`** | `qemu/qemu`, `unicorn-engine/unicorn` | **`GPL-2.0`** | Full multi-arch CPU emulation (`arm64` on `amd64` and `x86_64` on `arm64`). | **REJECTED for in-tree EdenOS system libraries** (strict 0-GPL policy). Users may install externally via Homebrew at their own discretion. |

**Critical Architectural Boundary — Linux Containers vs. Native Mach-O Binaries:**
- **(a) Cross-Arch Linux Containers (`x86_64` OCI images on `arm64` EdenOS) — In Scope (`P8-VIRT-5`):** Clean, immediate, 100% permissive. The ARM64 Linux microVM registers `FEXInterpreter` (`MIT`) or `box64` (`MIT`) via `/proc/sys/fs/binfmt_misc/register`, enabling `podman run --platform linux/amd64 alpine uname -m` (`x86_64`) seamlessly. (For `arm64` containers on `amd64` hosts, `Virtualization.framework` can optionally pair with user-installed external tools or a future permissive AArch64->x86_64 translator; no GPL is ever vendored in-tree.)
- **(b) Unmodified `x86_64` Mach-O macOS Binaries on `arm64` EdenOS — Explicitly Deferred (Future Phase 9+):** Translating native Darwin Mach-O binaries requires not just a CPU JIT, but dual-arch `dyld` shared cache, Mach IPC / XNU syscall struct translation, ObjC `objc_msgSend` / `libffi` ABI bridges, and `arm64` 16 KiB vs `x86_64` 4 KiB page-size emulation. Scoping it separately prevents bloating Phase 8 virtualization delivery.

---

## 4. Proposed Dual-Arch (`arm64` + `amd64`) Architecture & Phased Rollout Plan

### 4.1 End-to-End Architecture Diagram

```mermaid
flowchart TB
    subgraph Userspace["EdenOS Userspace (arm64 + amd64, FREEDOM Policy: 0 Entitlement Denials)"]
        CLI["podman / docker CLI / lima / vfkit / QEMU -accel hvf / VZ Apps"]
        VZ["Virtualization.framework (MPL-2.0 ObjC)<br/>VZVirtualMachine, VZLinuxBootLoader, VZVirtio*"]
        KRUN["libkrun / rust-vmm Engine (Apache-2.0)<br/>VirtIO-blk, net, fs, vsock, console, rng, gpu"]
        HVF["Hypervisor.framework (MPL-2.0 C ABI)<br/>x86_64: hv_vmx_* / hv_vcpu_* | arm64: hv_vcpu_* / hv_gic_*"]
        VMNET["vmnet.framework (MPL-2.0 C ABI)<br/>SHARED: libslirp/gvproxy (rootless) | HOST/BRIDGED: feth/bridge/utun"]
    end

    subgraph Kernel["EdenOS XNU Kernel (Kernel/xnu + Kernel/Extensions/IOHypervisor)"]
        HVTRAP["XNU hv_support KPI (APSL-2.0)<br/>hv_task_trap / hv_thread_trap / hv_callbacks"]
        IOHV["IOHypervisor.kext (BSD-2-Clause FreeBSD bhyve VMM core)"]
        X86HV["amd64 Backend<br/>Intel VT-x (VMX + EPT) &<br/>AMD-V (SVM + NPT + VMCS-to-VMCB shim)"]
        ARMHV["arm64 Backend<br/>EL2 nVHE/VHE Stub (start.s) +<br/>Stage-2 IPA (VTTBR_EL2) + vGICv3"]
        NETK["XNU BSD Net<br/>if_utun / if_fake / if_bridge / pf"]
    end

    subgraph Guest["Lightweight Linux / EFI MicroVM"]
        LINUX["Linux Kernel + containerd/crun + VirtIO-FS + vsock"]
        BINFMT["Cross-Arch OCI: FEX-Emu / Box64 (MIT) via binfmt_misc"]
    end

    CLI --> VZ
    CLI --> HVF
    CLI --> VMNET
    VZ --> KRUN
    KRUN --> HVF
    KRUN --> VMNET
    HVF -->|"machdep_call 0/1 (fast path) + IOKit"| HVTRAP
    HVTRAP --> IOHV
    IOHV --> X86HV
    IOHV --> ARMHV
    VMNET --> NETK
    X86HV --> Guest
    ARMHV --> Guest
    LINUX --> BINFMT
```

### 4.2 Strictly Disjoint Work Packages (`P8-VIRT-1`..`P8-VIRT-5`)

All file paths below have **zero overlap** with existing Phase 8 stages (`P8-FONT-*`, `P8-GPU-*`, `P8-NET-*`, `P8-FS-*`, `P8-SEC-*`, `P8-WEB-*`, `P8-DSK-*`).

| Package | Owned File Paths (Strictly Disjoint) | Dependencies | Deliverables | Dual-Arch Verification Gate |
|---|---|---|---|---|
| **`P8-VIRT-1`**<br/>*XNU Dual-Arch Hypervisor Enablement (`arm64` EL2 + `amd64` SVM/NPT)* | `Kernel/xnu/config/MASTER.arm64{,.qemu_virt,.bcm2837}` (add `HYPERVISOR`), `Kernel/xnu/osfmk/conf/files.arm64` (add `hv_support.c`), `Kernel/xnu/osfmk/arm64/{start.s,locore.s,hv_el2.s,pcb.c,machine_task.c}`, `Kernel/xnu/osfmk/arm/{machdep_call.c,pmap.c}` (Stage-2 `VTTBR_EL2`), `Kernel/xnu/osfmk/i386/{cpuid.h,cpuid.c,proc_reg.h,svm/**}`, `Kernel/xnu/osfmk/x86_64/pmap.c` (`PMAP_CREATE_NPT`), `Kernel/xnu/osfmk/kern/hv_support.c`, `tools/tests/HB-P8-VIRT-1-kernel-hv-gate.sh` | None (Foundation) | 1. `arm64`: Detect `CurrentEL == EL2` in `start.s`, install nVHE EL2 stub (`hv_el2.s`), drop to EL1 cleanly; add `PMAP_CREATE_STAGE2` + `hv_support` callbacks & `hv_{task,thread}_trap`.<br/>2. `amd64`: Add AMD-V (`CPUID_EXTFEATURE_SVM`, `EFER_SVME`, `host_svmon/off`, `PMAP_CREATE_NPT`) alongside existing Intel VMX/EPT. | `HB-P8-VIRT-1-kernel-hv-gate.sh --arch both`: Boot `arm64` under QEMU `-M virt,virtualization=on` (HVF on M3+ or TCG) and `amd64` under QEMU TCG `-cpu max,+vmx` AND `-cpu EPYC,+svm`; assert `sysctl kern.hv_support == 1` on all 3 configurations, `0` kernel panics, `FAILS=0`. |
| **`P8-VIRT-2`**<br/>*`IOHypervisor.kext` (`bhyve` VMM Core) & `Hypervisor.framework`* | `Kernel/Extensions/IOHypervisor/**`, `Frameworks/Hypervisor/**`, `tools/tests/HB-P8-VIRT-2-hypervisor-abi-gate.sh` | `P8-VIRT-1` | 1. Port FreeBSD `bhyve` VMM (`BSD-2-Clause`) into `IOHypervisor.kext` supporting Intel VMX, AMD SVM (with VMCS-to-VMCB translation shim), and ARM64 EL2 + vGICv3.<br/>2. Build `Hypervisor.framework` (`MPL-2.0`) matching Apple's `Hypervisor.tbd` C ABI on both `arm64` and `amd64` under FREEDOM policy (0 entitlement checks). | `HB-P8-VIRT-2-hypervisor-abi-gate.sh --arch both`: Run C test binary linking `-framework Hypervisor` that creates a VM, maps 4 MiB guest RAM, loads a minimal real/protected/long-mode (`amd64`) or EL1 (`arm64`) guest payload executing MMIO/PIO/HVC exits and vtimer/APIC IRQs, verifies exact register + exit reason round-trip (`FAILS=0`, `0` leaks on 50 VM create/destroy cycles). |
| **`P8-VIRT-3`**<br/>*`vmnet.framework` (`libslirp` / `gvproxy` + XNU `feth`/`bridge`)* | `contrib/libslirp/**`, `Frameworks/vmnet/**`, `CoreServices/vmnetd/**`, `tools/tests/HB-P8-VIRT-3-vmnet-gate.sh` | None (**Parallel with `P8-VIRT-1` & `P8-VIRT-2`**) | 1. Vendor `libslirp` (`BSD-3-Clause`) dual-arch.<br/>2. Implement `vmnet.framework` (`MPL-2.0`) matching `vmnet.tbd` (`vmnet_start_interface`, `vmnet_read/write`, `VMNET_SHARED_MODE` rootless NAT/DHCP/DNS, `VMNET_HOST_MODE` via `feth`/`utun`, `VMNET_BRIDGED_MODE` via `if_bridge`, port forwarding) under FREEDOM policy. | `HB-P8-VIRT-3-vmnet-gate.sh --arch both`: Start a rootless `VMNET_SHARED_MODE` interface as unprivileged user, inject a synthetic DHCP DISCOVER + ARP + TCP SYN frame via `vmnet_write()`, verify DHCP OFFER (`192.168.64.x`) + TCP handshake + port-forward round-trip via `vmnet_read()` (`FAILS=0`). |
| **`P8-VIRT-4`**<br/>*`Virtualization.framework` (`libkrun`/`rust-vmm` Backend)* | `contrib/libkrun/**`, `Frameworks/Virtualization/**`, `tools/tests/HB-P8-VIRT-4-vz-linux-vm-gate.sh` | `P8-VIRT-2` + `P8-VIRT-3` | 1. Build `libkrun` (`Apache-2.0`) dual-arch targeting EdenOS `Hypervisor.framework` + `vmnet.framework`.<br/>2. Implement ObjC `Virtualization.framework` (`MPL-2.0`) exporting `VZVirtualMachine`, `VZLinuxBootLoader`, `VZEFIBootLoader`, `VZVirtioBlock/Net/FS/Socket/Console/Entropy` backed by `libkrun`. | `HB-P8-VIRT-4-vz-linux-vm-gate.sh --arch both`: Boot a minimal dual-arch Linux kernel + busybox initrd via `VZVirtualMachine`, verify serial console output, `VirtIO-FS` host directory read/write, `vsock` echo round-trip, and `VZNATNetworkDeviceAttachment` outbound HTTP/TCP (`FAILS=0`, boot `< 3s` under HVF). |
| **`P8-VIRT-5`**<br/>*OCI Container Runtime Integration & Cross-Arch `FEX-Emu`/`Box64` Guest Translation* | `contrib/gvproxy/**`, `contrib/fex-guest-rootfs/**` (or `box64` guest stage), `BSD/usr.bin/eden-vm/**`, `tools/tests/HB-P8-VIRT-5-oci-container-gate.sh` | `P8-VIRT-4` | 1. Stage `gvproxy` (`Apache-2.0`) + lightweight Linux OCI VM image (`containerd`/`crun`) + `eden-vm` / `podman` socket bridge over `VZVirtioSocketDevice`.<br/>2. Wire `VZLinuxRosettaDirectoryShare` on `arm64` to mount `FEX-Emu` (`MIT`) / `Box64` (`MIT`) + `binfmt_misc` into the Linux guest for `linux/amd64` containers. | `HB-P8-VIRT-5-oci-container-gate.sh --arch both`: Run native OCI container (`hello-world` + bind-mounted host file + `-p` port forward) on both `arm64` and `amd64`; on `arm64`, additionally execute a `linux/amd64` ELF binary inside the Linux VM via `FEX`/`Box64` `binfmt_misc` and verify output (`FAILS=0`). |

### 4.3 Executive Decision Matrix

| Subsystem | Recommended Choice | Rejected Alternatives | Technical Fidelity (Apple ABI) | `arm64` / `amd64` / Bare-Metal Support | Maintenance Cost | SPDX License |
|---|---|---|---|---|---|---|
| **Kernel Hypervisor Core** | **FreeBSD `bhyve` VMM** on XNU `hv_support` | OpenBSD `vmm(4)`, NetBSD `NVMM`, from-scratch VMM | **High** (100% `Hypervisor.framework` C ABI + VMCS-to-VMCB shim for AMD) | **Full** (Intel VMX, AMD SVM, ARMv8.0–8.4 EL2 nVHE/VHE + GICv3) | **Low–Medium** (reuses proven BSD VMM + XNU EPT) | **`BSD-2-Clause`** + **`APSL-2.0`** |
| **ARM64 EL2 Architecture** | **nVHE EL2 Stub** (`start.s` + `hv_el2.s`, keeping XNU at EL1) | Full XNU VHE-only EL2 rewrite | **High** (zero disruption to XNU EL1 pmap/locore) | **Full** (ARMv8.0–8.4 bare-metal + QEMU TCG/HVF) | **Low** (~1,000 LoC isolated EL2 trampoline) | **`MPL-2.0`** / **`BSD-2-Clause`** |
| **VMM Device Engine (`VZ`)** | **`libkrun` + `rust-vmm`** behind ObjC `Virtualization.framework` | `crosvm`, `cloud-hypervisor`, `bhyve` userspace, from-scratch VirtIO | **High** (already targets `Hypervisor.framework`; full VirtIO-fs/vsock/blk/net) | **Full** (`arm64` + `amd64`, sub-second microVM boot) | **Low** (clean C ABI boundary) | **`Apache-2.0`** / **`BSD-3-Clause`** |
| **VM Networking (`vmnet`)** | **`libslirp`** / **`gvproxy`** (`SHARED`) + XNU `feth`/`bridge`/`utun` (`HOST`/`BRIDGED`) | Kernel-only `pf`+`bootpd` for `SHARED`, GPL `dnsmasq` | **High** (100% `vmnet.tbd` parity + rootless NAT/DHCP/DNS) | **Full** (`arm64` + `amd64`, works unprivileged) | **Low** | **`BSD-3-Clause`** / **`Apache-2.0`** |
| **Cross-Arch Execution** | **`FEX-Emu` / `Box64`** (`binfmt_misc` in Linux VM); defer Mach-O translation | `QEMU user-mode` (`GPL-2.0`), `Unicorn` (`GPL-2.0`), in-tree Rosetta clone | **High** for OCI containers (`VZLinuxRosettaDirectoryShare` compatible) | **Full** (`x86_64` containers on `arm64` immediately) | **Low** (zero dyld/Mach-O thunking debt) | **`MIT`** (0 GPL) |

<!-- SPDX-License-Identifier: MPL-2.0 -->

# Virtualization (`Hypervisor.framework` / `Virtualization.framework`), `vmnet.framework`, OCI/Linux Containers & Cross-Arch Binary Translation on EdenOS (Dual-Arch `arm64` + `amd64`)

**Track:** Research Track #16 (Read-Only Architectural Specification)  
**Target Repository:** `/Users/ariya/eden-os/EdenOS` (`xnu-6153.141.1` base)  
**Target Architectures:** Dual-Arch Parity (`arm64` + `amd64`) — QEMU CI + Bare-Metal ARM64 / Intel / AMD  
**Policy Compliance:** Upstream-First, Strictly Permissive Licenses (Zero GPL/AGPL in System Libraries), Zero Duplicate Vendoring, EdenOS FREEDOM Policy (Zero Entitlement / Code-Signing Denials)

## Executive Summary

Modern macOS developer workflows rely on four interlocking virtualization subsystems: (1) **`Hypervisor.framework`** for hardware-accelerated vCPU execution (`QEMU -accel hvf`, microVMs), (2) **`Virtualization.framework`** (`VZVirtualMachine`) for turnkey Linux and EFI VMs with VirtIO-blk/net/fs/vsock/console (`vfkit`, `Lima`, `Podman machine`, `Colima`, `Docker Desktop`, `UTM`, `OrbStack`, Apple `container`), (3) **`vmnet.framework`** for rootless per-VM NAT/DHCP/DNS and bridged L2 networking, and (4) **OCI Linux containers plus Rosetta-free cross-architecture execution**.

A `file:line` audit of `/Users/ariya/eden-os/EdenOS` shows a sharp asymmetry between `amd64` and `arm64`:

1. **`amd64` XNU is ~60% ready for Intel VT-x, and 0% ready for AMD-V:** `Kernel/xnu/config/MASTER.x86_64:75,81` enables both `CONFIG_VMX` and `HYPERVISOR`. XNU already compiles `osfmk/kern/hv_support.c`, per-CPU VMXON lifecycle (`osfmk/i386/vmx/vmx_cpu.c`), 4-level EPT pmaps (`osfmk/x86_64/pmap.c:1398`, `osfmk/i386/pmap_x86_common.c`), `hv_task_trap`/`hv_thread_trap` in `machdep_call_table64[0..1]` (`osfmk/i386/machdep_call.c:55-58`), and context-switch/teardown callbacks (`pcb.c`, `pcb_native.c`, `machine_task.c`). However, **AMD-V (`SVM`/NPT/VMCB/ASID) is completely absent**, and **no kernel hypervisor kext (`IOHypervisor.kext`) exists** to register via `hv_set_traps()` / `hv_set_callbacks()`.
2. **`arm64` XNU is 0% EL2-aware and 0% `hv_support`-wired:** `tools/bootloader/xnu_handoff_arm64.S:11-14` branches straight into `start_first_cpu` at whatever Exception Level UEFI leaves the CPU in, and `Kernel/xnu/osfmk/arm64/start.s:701-739,1029-1056` unconditionally configures `VBAR_EL1`, `SCTLR_EL1`, `TCR_EL1`, and `TTBR1_EL1` with zero `CurrentEL`, `HCR_EL2`, `VTTBR_EL2`, or VHE/nVHE handling. `MASTER.arm64*` omits `HYPERVISOR`, `osfmk/conf/files.x86_64:98` is the only config compiling `hv_support.c`, and `osfmk/arm64/pmap.c` has zero Stage-2 IPA support.
3. **Userspace frameworks are absent:** `Frameworks/` and `Frameworks/Makefile` contain zero `Hypervisor`, `Virtualization`, or `vmnet` frameworks. All `Kernel/Extensions/IOVirtIO*` and `EdenVirtIO*` kexts are **guest-side** drivers (for EdenOS running as a VM guest), not host-side VMM device models.
4. **Critical CI Discovery (QEMU TCG Nested Virtualization):** On `amd64`, **QEMU TCG does NOT emulate Intel VMX** (`-cpu max,+vmx` emits `warning: TCG doesn't support requested feature: CPUID.01H:ECX.vmx [bit 5]`), whereas **QEMU TCG DOES emulate AMD SVM (`-cpu EPYC` / `-cpu max,+svm`, including `VMRUN`, VMCB, and Nested Page Faults)**. Implementing AMD-V (SVM/NPT) alongside Intel VT-x (VMX/EPT) is therefore not just a bare-metal AMD requirement — it is the **only way** to run real `amd64` VM-entry CI gates inside QEMU TCG on Apple Silicon hosts! On `arm64`, QEMU TCG `-M virt,virtualization=on,gic-version=3 -cpu max` fully emulates ARMv8.4+ EL2 (nVHE/VHE + Stage-2 + GICv3), while Apple Silicon M3/M4+ hosts on macOS 15+ also expose hardware nested EL2 (`hv_vm_config_set_el2_enabled`).

**Recommended Stack (100% Permissive, Upstream-First, Dual-Arch):**
- **Kernel Hypervisor (`IOHypervisor.kext` + XNU `hv_support`):** Port **FreeBSD `bhyve` kernel VMM** (`sys/amd64/vmm/{intel,amd}` + `sys/arm64/vmm`, **`BSD-2-Clause`**) onto XNU's `hv_support` KPI (`APSL-2.0`), supporting Intel VT-x (VMX/EPT), AMD-V (SVM/NPT), and ARMv8.0–8.4 EL2 (nVHE + VHE, Stage-2 IPA, GICv3 virtual interrupt controller).
- **VMM Device Engine behind `Virtualization.framework`:** Embed **`libkrun`** (`Apache-2.0`, Rust `rust-vmm` crates, with `x86_64` HVF backend extension) — **explicitly rejecting `libkrunfw` (`LGPL-2.1-only` + `GPL-2.0-only` Linux binary)** in-tree — behind an EdenOS ObjC/Swift `Virtualization.framework` (`MPL-2.0`) consuming `Hypervisor.framework` and `vmnet.framework`.
- **Rootless VM Networking (`vmnet.framework`):** Implement `VMNET_SHARED_MODE` over **`gvproxy`** (`Apache-2.0`, `containers/gvisor-tap-vsock`) or **`libslirp`** (`BSD-3-Clause`) for zero-root NAT/DHCP/DNS (`192.168.64.0/24`), and `VMNET_HOST_MODE` / `VMNET_BRIDGED_MODE` over XNU `if_fake` (`feth`) + `if_bridge` + `utun` + `pf`.
- **OCI Containers & Cross-Arch Execution:** Unmodified `podman` / `docker` CLI / `lima` / `apple/container` (`Apache-2.0`) -> `VirtIO-vsock` -> lightweight user-fetched Linux guest microVM (`containerd`/`crun`/`vminitd`) + `VirtIO-FS` bind mounts. Cross-arch Linux containers (`linux/amd64` on `arm64` EdenOS) run via **`FEX-Emu`** (`MIT`) or **`Box64`** (`MIT`) registered with Linux `binfmt_misc` inside the guest VM. Native `x86_64` Mach-O macOS binary translation on `arm64` EdenOS is explicitly scoped to a later phase (Phase 9+).

---

## 1. Current EdenOS Codebase Audit (`file:line` Evidence)

### 1.1 XNU Kernel `HYPERVISOR` / `CONFIG_VMX` / `hv_support` KPIs (`Kernel/xnu/osfmk/`)

| Component | Exact EdenOS `file:line` Reference | `amd64` Status | `arm64` Status |
|---|---|---|---|
| Kernel config options | `Kernel/xnu/config/MASTER.x86_64:75` (`CONFIG_VMX`), `:81` (`HYPERVISOR`), `:51` (`MACH_BASE` includes `config_vmx`, `hypervisor`) | **Enabled** | **Absent** (`MASTER.arm64`, `MASTER.arm64.qemu_virt`, `MASTER.arm64.bcm2837` omit `HYPERVISOR`) |
| `hv_support.c` build rule | `Kernel/xnu/osfmk/conf/files.x86_64:98` (`osfmk/kern/hv_support.c optional hypervisor`) | **Compiled** | **Not compiled** (missing from `files.arm64`) |
| `hv_support` KPI exports | `Kernel/xnu/config/Private.x86_64.exports:20-31` (`_hv_ast_pending`, `_hv_ept_pmap_create`, `_hv_get_support`, `_hv_get_task_target`, `_hv_get_thread_target`, `_hv_get_volatile_state`, `_hv_release_callbacks`, `_hv_release_traps`, `_hv_set_callbacks`, `_hv_set_task_target`, `_hv_set_thread_target`, `_hv_set_traps`) | **Exported (12 symbols)** | **Absent** (`Private.arm64.exports` has 0 `hv_*` symbols) |
| `hv_support` core logic | `Kernel/xnu/osfmk/kern/hv_support.h:40-84`, `hv_support.c:42-239` (`hv_support_init()` calls `vmx_hv_support()` under `#if defined(__x86_64__) && CONFIG_VMX` at `:74-76`; `HV_TRAP_DISPATCH` at `:218-233`) | **Present** (Intel VMX only) | **Dead code** (guarded out on `arm64`) |
| Machdep syscall traps | `Kernel/xnu/osfmk/i386/machdep_call.c:54-61` (`machdep_call_table64[0] = hv_task_trap`, `[1] = hv_thread_trap`), `machdep_call.h:78` | **Wired** (`0x3000000`, `0x3000001`) | **Absent** (`arm64` has no `machdep_call_table64` HV traps) |
| Task & thread HV targets | `Kernel/xnu/osfmk/kern/task.h:452-454` (`void *hv_task_target`), `task.c:1455-1457`; `thread.h:560-563` (`void *hv_thread_target`), `thread.c:369-371` | **Wired** | **Compiled out** (`HYPERVISOR` undefined) |
| Context switch & teardown | `Kernel/xnu/osfmk/i386/pcb.c:98-99,155-165` (`ml_hv_cswitch` calls `preempt`/`dispatch`), `:341-346` (`HV_DEBUG_STATE`), `:478-480,2086-2088`; `pcb_native.c:436-441` (`thread_destroy`); `machine_task.c:238-240` (`task_destroy`) | **Wired** | **Absent** in `osfmk/arm64/pcb.c` & `machine_task.c` |
| Kernel hypervisor kext | `Kernel/Extensions/` (38 entries audited; zero `IOHypervisor` / `AppleHV` kext) | **Missing** (traps return `KERN_INVALID_ARGUMENT`) | **Missing** |

### 1.2 `arm64` Exception Level & Boot Handoff Audit

Inspection of `tools/bootloader/` and `Kernel/xnu/osfmk/arm64/` confirms that EdenOS `arm64` currently assumes **EL1-only** execution and performs **no EL2 initialization or EL2-to-EL1 drop**:

- **Bootloader handoff (`tools/bootloader/xnu_handoff_arm64.S:10-14` & `uefi_stub_arm64.c:3612-3619`):** After `bs->ExitBootServices()`, `uefi_stub_arm64.c:3617` calls `ravyn_handoff_arm64(ba_phys, entry, boot_stack_top)`, which executes only three instructions: `msr daifset, #0xf`, `mov sp, x2`, and `br x1`. It does **not** read `CurrentEL` or touch `HCR_EL2` / `SCTLR_EL2` / `SPSR_EL2`.
- **GTDT EL2 timer awareness (partial metadata only):** `tools/bootloader/uefi_stub_arm64.c:1579-1593,2797` parses the ACPI 6.5 GTDT EL2 virtual timer GSIV (fallback PPI 29 on QEMU `virt`), showing firmware timer plumbing is already clean, but no EL2 CPU mode switch exists.
- **XNU `start_first_cpu` & `start_cpu` (`Kernel/xnu/osfmk/arm64/start.s:70-114,546-552,701-739,1029-1056`):** `start_first_cpu` immediately writes `OSLAR_EL1` (`:705`), `VBAR_EL1` (`:719`), `SCTLR_EL1` (`:1029-1031`), `TCR_EL1` (`:1039`), and `TTBR1_EL1` (`:1056`). `Kernel/xnu/osfmk/arm64/locore.s:359-418` defines exclusively EL1 exception vectors (`el1_sp0_*`, `el1_sp1_*`). Zero occurrences of `CurrentEL`, `HCR_EL2`, `VTTBR_EL2`, `VTCR_EL2`, or `VHE` exist in `start.s`, `locore.s`, `cpu.c`, or `pmap.c`.
- **Behavior under QEMU `virt,virtualization=on` vs. bare-metal ARM64 SoCs:**
  - Under **QEMU `-M virt` (default, `virtualization=off`)**, EDK2/OVMF boots at **EL1**, so `start.s` works cleanly, but hardware virtualization is impossible (EL2 does not exist).
  - Under **QEMU `-M virt,virtualization=on`** or **bare-metal ARM64 SoCs (Ampere, Raspberry Pi 4/5, Snapdragon X, Graviton, Apple Silicon via m1n1)** where UEFI hands off at **EL2**: writing `VBAR_EL1`/`SCTLR_EL1`/`TTBR1_EL1` from EL2 without enabling VHE (`HCR_EL2.E2H=1, TGE=1`) leaves the EL2 MMU (`SCTLR_EL2`) disabled and EL2 exception vectors (`VBAR_EL2`) unset, causing an **immediate boot fault/hang** as soon as virtual addressing or the first exception occurs!
  - **Required Fix (in `P8-VIRT-1`):** Add an early `CurrentEL` check at the top of `start_first_cpu` and `start_cpu` (`arm64/start.s`):
    - If `CurrentEL == EL2` and `ID_AA64MMFR1_EL1.VH != 0` (ARMv8.1+ **VHE** — QEMU `-cpu max`, M1–M4, Cortex-A76+, Neoverse): enable `HCR_EL2.{E2H, TGE} = 1` so XNU runs natively in EL2 while existing `*_EL1` instructions transparently alias to `*_EL2` (matching Apple Silicon XNU and Linux VHE).
    - If `CurrentEL == EL2` and `VH == 0` (ARMv8.0 **nVHE** — e.g., BCM2837/Cortex-A53): install a minimal EL2 hyp-stub (`VBAR_EL2`) supporting `HVC` hypercalls to load the Stage-2 hypervisor vector table later, configure `HCR_EL2.RW=1` + `CNTHCTL_EL2`, and `eret` cleanly to EL1h.

### 1.3 `amd64` Intel VT-x (`VMX`) & AMD-V (`SVM`) Readiness Audit

- **Intel VT-x (`VMX`) & EPT (Substantially Present):**
  - `Kernel/xnu/osfmk/i386/cpuid.h:108` defines `CPUID_FEATURE_VMX` (`_HBit(5)`); `cpuid.c:1252` logs `"VMX"`.
  - `Kernel/xnu/osfmk/i386/proc_reg.h:155,533-536,636-655,695-698` defines `CR4_VMXE` (`0x2000`), `MSR_IA32_FEATURE_CONTROL` (`0x3a`), all `MSR_IA32_VMX_*` (`0x480..0x491`), and `HV_VMX_EPTP_*` constants.
  - `Kernel/xnu/osfmk/i386/vmx/vmx_cpu.c:95-158` (`vmx_enable()`, `vmx_cpu_init()`) locks `MSR_IA32_FEATURE_CONTROL` with `VMXON` enabled, sets `CR4_VMXE`, and exposes refcounted `host_vmxon()` / `host_vmxoff()` (`:306-365`) with per-CPU 4 KiB VMXON regions.
  - `Kernel/xnu/osfmk/i386/vmx/vmx_cpu.c:412-431` (`vmx_hv_support()`) validates `VMX_BASIC_TRUE_CTLS`, `VMX_TRUE_PROCBASED_SECONDARY_CTLS`, `VMX_PROCBASED_CTLS2_EPT`, and `VMX_PROCBASED_CTLS2_UNRESTRICTED`.
  - `Kernel/xnu/osfmk/x86_64/pmap.c:1398` (`hv_ept_pmap_create()`) and `osfmk/i386/pmap_x86_common.c:336-433,688-774,1086-1138,1392-2236` already implement full 4-level Intel EPT page-table management, cache-attribute translation (`INTEL_EPT_WB`/`NCACHE`), and EPT A/D bit emulation.
- **AMD-V (`SVM`) & NPT (0% Present):**
  - `Kernel/xnu/osfmk/i386/cpuid.c:312-313,901-940` already identifies `CPUID_VEN_AMD` and AMD Zen/EPYC families, **but** `cpuid.h:205-217` omits `CPUID_EXTFEATURE_SVM` (leaf `0x80000001` ECX bit 2) and leaf `0x8000000A` (SVM revision, NASID, NPT bit 0, LBR Virt, NRIPS, FlushByASID).
  - `Kernel/xnu/osfmk/i386/proc_reg.h:680-683` defines `MSR_IA32_EFER_{SCE,LME,LMA,NXE}` only — **`MSR_EFER_SVME` (`1ULL << 12`)**, `MSR_VM_CR` (`0xC0010114`), and `MSR_VM_HSAVE_PA` (`0xC0010117`) are absent.
  - `osfmk/i386/pmap_x86_common.c` has **zero** AMD NPT (Nested Page Table) handling (note: AMD NPT uses standard x86-64 PTE format with User-bit required on all levels, unlike Intel EPT's bespoke R/W/X bit layout — making NPT pmap integration even simpler than EPT!).

### 1.4 Frameworks, VirtIO & BSD Networking Primitives Audit

- **Frameworks (`Frameworks/` & `Frameworks/Makefile`):** Confirmed **zero** `Hypervisor.framework`, `Virtualization.framework`, or `vmnet.framework` directories or build targets.
- **VirtIO Extensions (`Kernel/Extensions/`):** `IOVirtIOFamily`, `IOVirtIOBlock`, `IOVirtIOFS` (`IOVirtIOFS.cpp`, `virtiofs_vfs.c`), `IOVirtIOGPU`, `IOVirtIOSound`, `EdenVirtIONet`, `EdenVirtIOConsole`, `EdenVirtIOHID` are **guest-side IOKit drivers** (consuming VirtIO queues exposed by a host VMM). They cannot be reused directly as host-side VMM device emulators, though `IOVirtIOFS`'s FUSE wire protocol knowledge aligns cleanly with host-side `virtiofsd`/`libkrun`.
- **BSD Networking (`Kernel/xnu/bsd/net/` & `Kernel/xnu/config/MASTER*`):**
  - `if_utun.c` (`AF_SYSTEM` / `SYSPROTO_CONTROL` `com.apple.net.utun_control`), `if_fake.c` (`feth` virtual Ethernet pairs, `MASTER:76`), `if_bridge.c` (`MASTER:192`), and `pf.c` (`MASTER:79-81`) are all present and enabled in `NETWORKING` across both `MASTER.x86_64:32` and `MASTER.arm64*:34-40`.
  - `Kernel/xnu/bsd/sys/socket.h` has `AF_SYSTEM` (`32`), but **no `AF_VSOCK`** (consistent with macOS, where `VirtIO-vsock` is exposed to userspace via `VZVirtioSocketDevice` file descriptors / Unix domain sockets rather than a kernel `AF_VSOCK` socket family).

---

## 2. Apple / macOS Technical Mechanics (First-Principles Breakdown)

All symbols and signatures below are verified directly against the host macOS SDK (`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`, `Hypervisor.tbd` `259.1.3`, `Virtualization.tbd` `259.1.3`, and `vmnet.tbd` / `vmnet.h`).

### 2.1 `Hypervisor.framework` (`arm64` vs. `x86_64` ABI)

Apple ships two **distinct, architecture-specific C ABIs** inside `/System/Library/Frameworks/Hypervisor.framework/Versions/A/Hypervisor` (`Headers/Hypervisor.h`), sharing only 11 common lifecycle symbols (`hv_vm_{create,destroy,allocate,deallocate,map,unmap,protect}`, `hv_vcpu_{create,destroy,run,get_exec_time}`):

| Capability | `x86_64` ABI (`hv.h`, `hv_vmx.h`) | `arm64` ABI (`hv_vm.h`, `hv_vcpu.h`, `hv_vm_config.h`, `hv_gic.h`) |
|---|---|---|
| **VM Creation** | `hv_vm_create(hv_vm_options_t flags)` | `hv_vm_create(hv_vm_config_t _Nullable config)` (`hv_vm_config_create`, `hv_vm_config_set_ipa_size`, `hv_vm_config_set_ipa_granule`, `hv_vm_config_set_el2_enabled`) |
| **vCPU Creation** | `hv_vcpu_create(hv_vcpuid_t *vcpu, hv_vcpu_options_t flags)` | `hv_vcpu_create(hv_vcpu_t *vcpu, hv_vcpu_exit_t **exit, hv_vcpu_config_t _Nullable config)` |
| **Register Access** | `hv_vcpu_read_register` / `hv_vcpu_write_register`, `hv_vcpu_read_msr` / `write_msr`, `hv_vcpu_read_fpstate` / `write_fpstate` | `hv_vcpu_get_reg` / `set_reg`, `hv_vcpu_get_sys_reg` / `set_sys_reg`, `hv_vcpu_get_simd_fp_reg` / `set_simd_fp_reg`, `hv_vcpu_config_get_feature_reg` |
| **Hardware Control** | Direct VMCS access: `hv_vmx_vcpu_read_vmcs` / `write_vmcs`, `hv_vmx_read_capability`, `hv_vmx_vcpu_set_apic_address` | Abstracted (no raw EL2 reg exposure): `hv_vcpu_set_trap_debug_exceptions`, `hv_vcpu_set_vtimer_mask` / `offset` |
| **Execution & Cancel** | `hv_vcpu_run(vcpu)`, `hv_vcpu_run_until(vcpu, deadline)`, `hv_vcpu_interrupt(vcpus, count)` | `hv_vcpu_run(vcpu)` (populates shared `hv_vcpu_exit_t`), `hv_vcpus_exit(vcpus, count)` |
| **Interrupt Controller** | In-kernel LAPIC/IOAPIC/ATPIC optional (`hv_vm_lapic_msi`, `hv_vcpu_apic_*`) or userspace | In-kernel **GICv3** (macOS 15+, `hv_gic_create`, `hv_gic_config_*`, `hv_gic_set_spi`, `hv_gic_send_msi`, `hv_gic_state_*`) + `hv_vcpu_set_pending_interrupt(vcpu, HV_INTERRUPT_TYPE_{IRQ,FIQ}, pending)` |
| **Kernel Trap Mechanism** | Fast `machdep_call_table64[0..1]` (`hv_task_trap` / `hv_thread_trap`) via `syscall` (`0x3000000`/`0x3000001`) into `AppleHV.kext` | IOKit `AppleHV` UserClient + `HV_TRAP` fast-path into XNU EL2 `hv_support` + shared per-vCPU exit page (`hv_vcpu_exit_t`) |

**Key `x86_64` AMD-V Compatibility Note:** Apple's `x86_64` `Hypervisor.framework` exposes Intel VMCS field IDs (`hv_vmx_vcpu_read_vmcs` / `write_vmcs`). On Intel hosts, `IOHypervisor.kext` maps these 1:1 to hardware VMCS. On **AMD hosts (and QEMU TCG `-cpu EPYC`)**, `IOHypervisor.kext` translates the ~35 standard VMCS fields used by QEMU HVF and `libkrun` (guest segment selectors/bases/limits/AR, CR0/CR3/CR4, RIP/RSP/RFLAGS, pin/proc/entry/exit controls, exit reason/qualification, IDT/GDT, IRQ injection) directly to/from the **AMD VMCB** (`VMCB` control + state-save areas), plus exposes `hv_capability` / `hv_vmx_read_capability` synthesized masks. This gives unmodified `qemu-system-x86_64 -accel hvf` and `Virtualization.framework` transparent execution on both Intel and AMD hardware!

### 2.2 `Virtualization.framework` (`VZVirtualMachine`)

Verified from `Virtualization.tbd` (`current-version: 259.1.3`, `swift-abi-version: 7`) and `Headers/VZ*.h`, the core ObjC/Swift surface required by `vfkit`, `Lima`, `Podman machine`, `Colima`, `UTM`, `Docker Desktop`, and `apple/container` consists of:

- **Lifecycle & Config:** `VZVirtualMachine` (`initWithConfiguration:queue:`, `startWithCompletionHandler:`, `stopWithCompletionHandler:`, `requestStopWithError:`, `pauseWithCompletionHandler:`, `resumeWithCompletionHandler:`, `state`, `delegate`, `+isSupported`), `VZVirtualMachineConfiguration` (`CPUCount`, `memorySize`, `bootLoader`, `platform`, `storageDevices`, `networkDevices`, `directorySharingDevices`, `socketDevices`, `serialPorts`, `consoleDevices`, `entropyDevices`, `memoryBalloonDevices`, `graphicsDevices`, `validateWithError:`).
- **Boot & Platform:** `VZLinuxBootLoader` (`kernelURL`, `initialRamdiskURL`, `commandLine`), `VZEFIBootLoader` (`variableStore` -> `VZEFIVariableStore`), `VZGenericPlatformConfiguration` (`machineIdentifier` -> `VZGenericMachineIdentifier`, `nestedVirtualizationEnabled`, `+isNestedVirtualizationSupported`).
- **VirtIO Devices:**
  - Storage: `VZVirtioBlockDeviceConfiguration` + `VZDiskImageStorageDeviceAttachment` / `VZDiskBlockDeviceStorageDeviceAttachment`
  - Networking: `VZVirtioNetworkDeviceConfiguration` + `VZNATNetworkDeviceAttachment` / `VZBridgedNetworkDeviceAttachment` / `VZFileHandleNetworkDeviceAttachment` / `VZVmnetNetworkDeviceAttachment` + `VZMACAddress`
  - Filesystem: `VZVirtioFileSystemDeviceConfiguration` (`tag`, `share`) + `VZSingleDirectoryShare` / `VZMultipleDirectoryShare` + `VZSharedDirectory`
  - Host-Guest RPC: `VZVirtioSocketDeviceConfiguration` -> `VZVirtioSocketDevice` (`connectToPort:completionHandler:`, `setSocketListener:forPort:`) -> `VZVirtioSocketConnection` (`fileDescriptor`, `sourcePort`, `destinationPort`) + `VZVirtioSocketListener`
  - Console / Entropy / Balloon / Display: `VZVirtioConsoleDeviceSerialPortConfiguration` (`VZFileHandleSerialPortAttachment`), `VZVirtioEntropyDeviceConfiguration`, `VZVirtioTraditionalMemoryBalloonDeviceConfiguration`, `VZVirtioGraphicsDeviceConfiguration` (optional Phase 2)
  - Cross-arch share (optional): `VZLinuxRosettaDirectoryShare` (on EdenOS, backed by `FEX-Emu`/`Box64` static Linux binary share rather than proprietary Rosetta 2!)

### 2.3 `vmnet.framework` Architecture

Verified from `vmnet.tbd` and `Headers/vmnet.h`:
- **Modes (`vmnet.h:98-100`):** `VMNET_HOST_MODE = 1000` (host-only subnet, no external routing), `VMNET_SHARED_MODE = 1001` (per-VM NAT + DHCP + DNS, default `192.168.64.0/24`), `VMNET_BRIDGED_MODE = 1002` (L2 bridge onto a physical NIC from `vmnet_copy_shared_interface_list()`).
- **Packet I/O (`vmnet.h:489-595`):** `vmnet_start_interface(interface_desc, queue, handler)` returns an `interface_ref` and XPC dictionary containing `vmnet_mac_address_key`, `vmnet_mtu_key`, `vmnet_max_packet_size_key`, `vmnet_start_address_key`, `vmnet_end_address_key`, `vmnet_subnet_mask_key`. VMMs register `vmnet_interface_set_event_callback` (`VMNET_INTERFACE_PACKETS_AVAILABLE`) and transfer Ethernet frames via `vmnet_read()` / `vmnet_write()` (`struct vmpktdesc` scatter-gather `iovec`, optional 12-byte `virtio_net_hdr` when `vmnet_enable_virtio_header_key` is set).
- **EdenOS Implementation Strategy:**
  - **`VMNET_SHARED_MODE` (Rootless by default!):** Embed **`libslirp`** (`BSD-3-Clause`, C library, zero root required, zero kernel `pf` rules needed) directly inside `vmnet.framework` (or connect to a per-user `gvproxy` `Apache-2.0` helper) to provide instant DHCP, DNS forwarding, ICMP/TCP/UDP NAT (`192.168.64.0/24`), and `vmnet_interface_add_port_forwarding_rule()` without requiring `sudo` or a privileged daemon!
  - **`VMNET_HOST_MODE` & `VMNET_BRIDGED_MODE`:** Backed by XNU's existing `if_fake` (`feth`), `if_bridge`, and `if_utun` (`Kernel/xnu/bsd/net/`), managed by a lightweight optional LaunchDaemon (`vmnetd`) using standard UNIX `vmm` group socket permissions.

### 2.4 EdenOS FREEDOM Policy Integration

| Gate | Apple macOS Behavior | EdenOS FREEDOM Policy Behavior |
|---|---|---|
| `com.apple.security.hypervisor` | Kernel kills or returns `HV_DENIED` unless binary is code-signed with Apple entitlement | **Zero entitlement or code-signing check.** Controlled strictly by standard UNIX permissions on `/dev/hv` (e.g., `crw-rw---- root:vmm` or `0666` default for local desktop user). |
| `com.apple.security.virtualization` | Mandatory entitlement for `VZVirtualMachine` | **Not enforced.** Any local binary (`vfkit`, `podman`, `lima`, custom Swift/C tools) works unsigned. |
| `com.apple.vm.networking` | Restricted Apple entitlement (requires paid Developer ID approval for bridged/custom `vmnet`) | **Not enforced.** `VMNET_SHARED_MODE` works rootless for any user; `BRIDGED`/`HOST` uses standard UNIX `vmm` group / `root` privileges. |
| `hv_apple_isa_vm_quota` | Hard-coded XNU limit of 2 simultaneous macOS VMs | **No artificial VM quota.** Resource limits governed solely by host RAM/CPU and `ulimit`. |

---

## 3. Upstream-First & Permissive License Audit (ZERO GPL/AGPL in System Libraries)

### 3.1 Kernel Hypervisor Driver (`IOHypervisor.kext` / XNU `hv_support`)

| Upstream Project | Repository | SPDX License | Intel VT-x (VMX/EPT) | AMD-V (SVM/NPT) | ARM64 EL2 (nVHE/VHE + GICv3) | EdenOS Verdict |
|---|---|---|---|---|---|---|
| **FreeBSD `bhyve` VMM** | `github.com/freebsd/freebsd-src` (`sys/amd64/vmm`, `sys/arm64/vmm`) | **`BSD-2-Clause`** | Mature (EPT, VPID, unrestricted guest, vLAPIC) | Mature (`vmm/amd/svm.c`, NPT, ASID, VMCB) | Active in FreeBSD 15 (`sys/arm64/vmm/`, GICv3 `io/vgic_v3.c`, Stage-2, VHE/nVHE) | **RECOMMENDED** — Only permissive upstream covering Intel VMX + AMD SVM + ARM64 EL2/GICv3 in clean C. |
| **OpenBSD `vmm(4)`** | `github.com/openbsd/src` (`sys/arch/amd64/amd64/vmm.c`) | **`ISC`** | Mature | Mature | Partial / `arm64` not at parity with FreeBSD `sys/arm64/vmm` | **Reference only** — Great clean VMX/SVM state-machine reference, lacks full ARM64 GICv3 VMM. |
| **NetBSD `NVMM`** | `github.com/NetBSD/src` (`sys/dev/nvmm`) | **`BSD-2-Clause`** | Mature (`nvmm_x86_vmx.c`, very clean & compact) | Mature (`nvmm_x86_svm.c`, very clean & compact) | **None** (`x86_64` only) | **Reference for `amd64`** — Exceptionally clean, self-contained VMX/SVM C code (~6K LoC) ideal to cross-check FreeBSD `vmm` on `amd64`. |
| **Apple XNU `hv_support`** | In-tree `Kernel/xnu/osfmk/kern/hv_support.c` | **`APSL-2.0`** | KPI hooks only (no VMX/VMCS driver) | None | None in `xnu-6153.141.1` | **Keep & extend** — Retain XNU `hv_support` KPI on `amd64` and port it to `arm64` so `IOHypervisor.kext` plugs in cleanly. |

**Nested Virtualization & Dual-Arch CI Matrix (Verified):**
- **`arm64` QEMU TCG CI (`-accel tcg -M virt,virtualization=on,gic-version=3 -cpu max`):** Works on **every** host (M1, M2, M3, M4, x86_64 Linux). Fully emulates ARMv8.4+ EL2 (both VHE and nVHE), Stage-2 `VTTBR_EL2`/`VTCR_EL2`, and GICv3 `ICH_LR*_EL2` virtual interrupts — enabling **100% real guest VM entry and Linux microVM boot in CI**.
- **`arm64` Apple Silicon HVF (`-accel hvf`):**
  - **M1 / M2:** Hardware lacks ARMv8.4 `FEAT_NV2`; `hv_vm_config_get_el2_supported()` returns `false`. EdenOS runs at EL1 under HVF (so `IOHypervisor.kext` gracefully reports `hv_get_support() == 0` and unit-tests the userspace/vmnet/VMM layers; real EL2 VM-entry tests run in the TCG EL2 gate).
  - **M3 / M4+ (macOS 15+):** Hardware supports nested EL2 (`hv_vm_config_set_el2_enabled`, `VZGenericPlatformConfiguration.isNestedVirtualizationSupported`). When booted via `Virtualization.framework` or EL2-enabled QEMU HVF, EdenOS receives real EL2 at near-native speed.
- **`amd64` QEMU TCG CI (`-accel tcg -M q35 -cpu EPYC` or `-cpu max,+svm`):**
  - **CRITICAL:** QEMU TCG does **NOT** emulate Intel VMX (`CPUID.01H:ECX.vmx` is unsupported in TCG).
  - **SOLUTION:** QEMU TCG **DOES emulate AMD SVM** (`VMRUN`, VMCB, Nested Page Tables, `VMMCALL`, `VMEXIT_NPF`). Because `IOHypervisor.kext` implements AMD SVM + VMCS-to-VMCB translation, our `amd64` CI gate boots EdenOS under `qemu-system-x86_64 -accel tcg -cpu EPYC` and executes **real hardware-virtualized guest VM entries and Linux microVM boots** with zero KVM/bare-metal requirement!

### 3.2 VMM Backend for `Virtualization.framework` & Lightweight Container VMs

| Upstream Project | Repository | SPDX License | Language / Deps | Dual-Arch + HVF Maturity | Verdict |
|---|---|---|---|---|---|
| **`libkrun`** | `github.com/libkrun/libkrun` | **`Apache-2.0`** | Rust (`rust-vmm` crates) + autogenerated C ABI (`libkrun.h`) | macOS `aarch64` HVF shipping (used by Podman `krunkit`, `crun`, `muvm`); VirtIO-blk, net, fs, vsock, console, rng, gpu (Venus!). Needs thin `x86_64` HVF backend addition. | **RECOMMENDED** as embedded VMM engine behind `Virtualization.framework` (no `libkrunfw`). |
| **`libkrunfw`** | `github.com/containers/libkrunfw` | **`LGPL-2.1-only`** + **`GPL-2.0-only`** Linux binary | C + Linux kernel build | Bundles Linux kernel in dylib | **STRICTLY REJECTED** in-tree (GPL/LGPL violation). Use `libkrun` external `Payload::Kernel` / UEFI (`EDK2` `BSD-2-Clause-Patent`) instead. |
| **`rust-vmm` crates** | `github.com/rust-vmm/*` | **`Apache-2.0`** / **`BSD-3-Clause`** | Rust | Foundation used inside `libkrun` (`vm-memory`, `virtio-queue`, `linux-loader`) | **RECOMMENDED** (consumed transitively via `libkrun`). |
| **`bhyve` userspace** | `github.com/freebsd/freebsd-src` (`usr.sbin/bhyve`) + `hyperMAC` | **`BSD-2-Clause`** | Pure C (no Rust toolchain needed) | `amd64` mature; `arm64` HVF proven by `hyperMAC` (`BSD-2-Clause`, boots FreeBSD/Debian/Windows 11 ARM over `Hypervisor.framework`), lacks native `virtio-fs` and `virtio-vsock` upstream | **Strong Fallback / Reference** if Rust cross-build in EdenOS sysroot is deferred; heavier to add `virtio-fs`/`vsock`. |
| **`crosvm`** | `github.com/google/crosvm` | **`BSD-3-Clause`** | Rust (heavy ChromeOS/Minijail/Linux-centric dep tree) | Linux KVM / Windows WHPX; **no macOS HVF backend** | **REJECTED** — Massive Linux/ChromeOS dependency footprint, no HVF support. |
| **`cloud-hypervisor`** | `github.com/cloud-hypervisor/cloud-hypervisor` | **`Apache-2.0`** | Rust (`rust-vmm`) | Linux KVM / MSHV only; **no macOS HVF backend** | **REJECTED** — Linux/MSHV only. |
| **`vfkit`** | `github.com/crc-org/vfkit` | **`Apache-2.0`** | Go (`Code-Hex/vz`) | Client *consumer* of `Virtualization.framework` (not a backend) | **Primary Compatibility Target** (runs unmodified via Homebrew once `Virtualization.framework` lands!). |
| **Apple `container` / `containerization`** | `github.com/apple/containerization` | **`Apache-2.0`** | Swift 6 (`VZVirtualMachineManager` + `vminitd`) | Client *consumer* of `Virtualization.framework` (Swift 6.2+) | **Primary Compatibility Target** — EdenOS already has Swift 6.2! |

### 3.3 OCI / Linux Container Ecosystem (`Podman` / `Docker` / `Lima` / `apple/container`)

Once `Hypervisor.framework`, `Virtualization.framework`, and `vmnet.framework` match Apple's binary ABI, **zero custom container engine needs to be written from scratch**. Unmodified upstream macOS binaries (installable via Homebrew `brew install podman lima colima vfkit gvproxy`) work directly:

1. **Host CLI (`podman`, `docker` CLI, `nerdctl`, `limactl`, `container` — all `Apache-2.0`):** Talks over a host Unix domain socket tunneled through `VZVirtioSocketDevice` (`VirtIO-vsock`) to the Linux guest daemon (`podman.sock`, `dockerd`/`containerd`, or `vminitd` gRPC).
2. **Guest MicroVM:** Boots a user-downloaded minimal Linux kernel + initramfs (stored in `~/.local/share/containers/` or `~/.lima/`, never in EdenOS `/System`, maintaining 100% zero-GPL hygiene in the OS image) in `< 1.0 s`.
3. **Host-Guest File Sharing:** `VZVirtioFileSystemDeviceConfiguration` (`VirtIO-FS`) backed by `libkrun`'s built-in FUSE/VirtIO-FS server mounts `/Users/<user>` into the Linux VM with native POSIX semantics and zero 9p overhead.
4. **Port Forwarding & Networking:** `gvproxy` (`github.com/containers/gvisor-tap-vsock`, `Apache-2.0`) attaches to `VZFileHandleNetworkDeviceAttachment` (`unixgram` socketpair) or `vmnet.framework` (`VMNET_SHARED_MODE`) to auto-expose `-p 8080:80` on `127.0.0.1` without root.

### 3.4 Rosetta-Free Cross-Arch Binary Translation (`x86_64` ↔ `arm64`)

| Upstream Project | Repository | SPDX License | Target Direction | Architecture & Feasibility | Verdict |
|---|---|---|---|---|---|
| **`FEX-Emu`** | `github.com/FEX-Emu/FEX` | **`MIT`** | `x86_64` / `x86` → `arm64` | Fast LLVM/IR JIT + thunking, ARM64 TSO memory-ordering emulation; Linux ELF userspace | **RECOMMENDED** for `linux/amd64` OCI containers on `arm64` EdenOS (via `binfmt_misc` inside the Linux guest VM). |
| **`Box64`** | `github.com/ptitSeb/box64` | **`MIT`** | `x86_64` → `arm64` (plus RV64) | Lightweight C dynarec, tiny binary footprint, active releases; Linux ELF userspace | **RECOMMENDED** lightweight alternative to `FEX-Emu` inside Linux container VMs (especially on 4K-page Linux guests). |
| **`Blink`** | `github.com/jart/blink` | **`ISC`** | `x86_64` → any POSIX host (JIT on `arm64`/`x86_64`) | ~220 KB C11 binary, zero deps, Linux ELF userspace | **RECOMMENDED** for ultra-minimal CI/static `x86_64` Linux binary execution. |
| **`QEMU user-mode` / `Unicorn`** | `qemu.org` / `unicorn-engine` | **`GPL-2.0`** | Bidirectional (`x86_64` ↔ `arm64`) | Full ISA coverage | **STRICTLY REJECTED** for in-tree EdenOS system libraries (`GPL-2.0`). Users may install externally via Homebrew at their own discretion. |

**Architectural Boundary — Two Distinct Problems:**
1. **Cross-Arch Linux Containers (`linux/amd64` on `arm64` EdenOS, and vice-versa) — IN SCOPE (Phase 8 `P8-VIRT-5`):**
   - `Virtualization.framework` implements `VZLinuxRosettaDirectoryShare` by exposing a read-only VirtIO-FS share (`rosetta` tag) containing static **`FEXInterpreter`** (`MIT`) / **`box64`** (`MIT`) Linux ARM64 binaries plus a `binfmt_misc` registration script.
   - When `podman run --platform linux/amd64` or `docker run --platform linux/amd64` executes inside the ARM64 Linux VM, the Linux kernel invokes `FEX`/`Box64` transparently with zero proprietary Rosetta 2 bits.
2. **Native `x86_64` Mach-O macOS Binaries on `arm64` EdenOS — DEFERRED (Phase 9+ Track):**
   - Translating unmodified `x86_64` Darwin/Mach-O binaries natively on `arm64` EdenOS requires a Mach-O loader, `dyld` fat-binary slice selection, XNU BSD/Mach syscall struct translation (16 KiB vs 4 KiB page alignment, `sigcontext`/`ucontext`), and Objective-C `objc_msgSend` / Cocoa framework ABI thunking (or shipping a full `x86_64` `/System/Library/Frameworks` root alongside `arm64`). That is a multi-quarter project (similar to Rosetta 2 itself) and must NOT be conflated with Phase 8 virtualization/containers.

---

## 4. Proposed Dual-Arch (`arm64` + `amd64`) Architecture & Phased Rollout Plan

### 4.1 End-to-End Architecture Diagram

```text
+---------------------------------------------------------------------------------+
|  Unmodified macOS / Homebrew / Swift Clients (Zero Entitlements — FREEDOM)      |
|  [ podman / docker CLI ]  [ lima / colima ]  [ apple/container ]  [ qemu -hvf ] |
+-------------------+---------------------------+-------------------+-------------+
                    |                           |                   |
                    v                           v                   |
+---------------------------------------+  +---------------------+  |
|   Virtualization.framework (MPL-2.0)  |  |  vmnet.framework    |  |
|   ObjC/Swift VZVirtualMachine API     |  |  (MPL-2.0)          |  |
|   +-------------------------------+   |  |  - SHARED: libslirp |  |
|   | Embedded VMM Engine           |   |  |    / gvproxy (user) |  |
|   | libkrun (Apache-2.0, rust-vmm)|   |  |  - HOST/BRIDGED:    |  |
|   | VirtIO: blk, net, fs, vsock,  |   |  |    feth/bridge/utun |  |
|   |         console, rng, gpu     |   |  +----------+----------+  |
|   +---------------+---------------+   |             |             |
+-------------------|-------------------+             |             |
                    |                                 |             |
                    v                                 |             v
+-----------------------------------------------------+---------------------------+
|             Hypervisor.framework (MPL-2.0, Dual-Arch Apple C ABI)               |
|   amd64: hv_vm_*, hv_vcpu_*, hv_vmx_vcpu_*   |   arm64: hv_vm_*, hv_vcpu_*,     |
|          (machdep_call_table64[0..1])        |          hv_gic_* (IOKit / trap) |
+---------------------------------------+-----------------------------------------+
                                        |
                    ====================|==================== Kernel Boundary
                                        v
+---------------------------------------------------------------------------------+
|             XNU Kernel (APSL-2.0) + IOHypervisor.kext (BSD-2-Clause)            |
|  - XNU hv_support KPI (amd64 + arm64) & EPT / NPT / Stage-2 pmap integration    |
|  - Ported FreeBSD bhyve VMM (sys/amd64/vmm/{intel,amd} + sys/arm64/vmm)         |
|  - /dev/hv UNIX perms (root:vmm / desktop user — NO Apple entitlement checks)   |
+---------------------------------------+-----------------------------------------+
                    |                                       |
                    v                                       v
+---------------------------------------+  +--------------------------------------+
|  amd64 Hardware & CI                  |  |  arm64 Hardware & CI                 |
|  - Bare metal: Intel VT-x (VMX/EPT)   |  |  - Bare metal / M3+ HVF: EL2 VHE     |
|                AMD-V (SVM/NPT)        |  |  - ARMv8.0 SoCs: EL2 nVHE hyp-stub   |
|  - QEMU TCG CI: -cpu EPYC (AMD SVM!)  |  |  - QEMU TCG CI: virt,virt=on,GICv3   |
+---------------------------------------+  +--------------------------------------+
```

### 4.2 Disjoint, Parallelizable Phase 8 Build-Slot Work Packages (`P8-VIRT-1`..`P8-VIRT-5`)

All file paths below are **strictly disjoint** from existing Phase 8 stages (`P8-FONT`, `P8-GPU`, `P8-SUI`, `P8-MEDIA`, `P8-WEB`, `P8-UX`, `P8-NET`, `P8-FS`, `P8-DEV`, `P8-DSK`, `P8-HARM`, `P8-HW`, `P8-IMG`, `P8-APP`, `P8-SEC`).

#### `P8-VIRT-1` — Dual-Arch XNU Kernel Enablement (`arm64` EL2 Boot + `hv_support` + `amd64` SVM/NPT)
- **Owned Paths:** `Kernel/xnu/osfmk/arm64/{start.s,locore.s,pmap.c,pcb.c}`, `Kernel/xnu/osfmk/i386/{cpuid.c,cpuid.h,proc_reg.h,pmap_x86_common.c}`, `Kernel/xnu/osfmk/kern/hv_support.{c,h}`, `Kernel/xnu/osfmk/conf/files.arm64`, `Kernel/xnu/config/{MASTER.arm64*,Private.arm64.exports}`, `tools/tests/P8-VIRT-1-kernel-hv-gate.sh`
- **Dependencies:** None (can start immediately, parallel with `P8-VIRT-3`).
- **Scope:**
  - `arm64`: Add `CurrentEL` detection in `start_first_cpu`/`start_cpu` (enable VHE `HCR_EL2.{E2H,TGE}` when `ID_AA64MMFR1_EL1.VH != 0`, else install nVHE EL2 hyp-stub and `eret` to EL1h); enable `HYPERVISOR` in `MASTER.arm64*`; compile `hv_support.c` on `arm64`; add Stage-2 IPA `pmap` creation/mapping (`VTTBR_EL2`/`VTCR_EL2`); wire `hv_callbacks` in `arm64/pcb.c` and export `hv_*` KPIs in `Private.arm64.exports`.
  - `amd64`: Add `CPUID_EXTFEATURE_SVM` + leaf `0x8000000A` detection, `MSR_EFER_SVME` / `MSR_VM_CR` / `MSR_VM_HSAVE_PA` definitions, `hv_npt_pmap_create()` in `pmap_x86_common.c`, and update `hv_support_init()` to enable `hv_support_available` on either Intel VMX or AMD SVM.
- **Dual-Arch Verification Gate (`P8-VIRT-1-kernel-hv-gate.sh --arch both`):**
  - `arm64`: Boots EdenOS cleanly under BOTH `-M virt` (EL1, `hv_get_support() == 0`, zero regression) AND `-accel tcg -M virt,virtualization=on,gic-version=3 -cpu max` (EL2 VHE active, `sysctl kern.hv_support == 1`, zero panics).
  - `amd64`: Boots EdenOS under `-accel tcg -M q35 -cpu EPYC` (`SVM` + `NPT` detected, `sysctl kern.hv_support == 1`, zero panics). `FAILS=0`.

#### `P8-VIRT-2` — `IOHypervisor.kext` (FreeBSD `bhyve` VMM Port) + `Hypervisor.framework`
- **Owned Paths:** `Kernel/Extensions/IOHypervisor/**`, `Frameworks/Hypervisor/**`, `tools/tests/P8-VIRT-2-hypervisor-abi-gate.sh`
- **Dependencies:** `P8-VIRT-1`.
- **Scope:**
  - Port FreeBSD `sys/amd64/vmm/{intel,amd}` and `sys/arm64/vmm` (`BSD-2-Clause`, including `io/vgic_v3.c`) into `Kernel/Extensions/IOHypervisor` registering via XNU `hv_set_traps()` / `hv_set_callbacks()` (with VMCS↔VMCB translation for AMD SVM hosts and FREEDOM UNIX permissions on `/dev/hv`).
  - Implement `/System/Library/Frameworks/Hypervisor.framework` (`MPL-2.0`) matching Apple's `Hypervisor.tbd` (`259.1.3`) C ABI on both `x86_64` and `arm64` (including `hv_gic_*` and `hv_vm_config_*`).
- **Dual-Arch Verification Gate (`P8-VIRT-2-hypervisor-abi-gate.sh --arch both`):**
  - Run a standalone C test binary linked against `Hypervisor.framework` that creates a VM, maps 2 MiB guest RAM, loads a real minimal guest payload (16-bit/64-bit x86_64 guest executing `OUT` + `HLT` on `amd64` TCG `-cpu EPYC`; AArch64 EL1 guest executing `MMIO` write + `HVC`/`WFI` + GICv3 SPI delivery on `arm64` TCG `virt,virtualization=on`), runs `hv_vcpu_run()`, verifies exact exit reasons/register state, destroys VM with `0` leaked pages/vCPUs. `FAILS=0`.

#### `P8-VIRT-3` — `vmnet.framework` (Rootless `libslirp`/`gvproxy` + XNU `feth`/`bridge`)
- **Owned Paths:** `Frameworks/vmnet/**`, `Services/vmnetd/**`, `Libraries/libslirp/**`, `tools/tests/P8-VIRT-3-vmnet-gate.sh`
- **Dependencies:** None (fully parallel with `P8-VIRT-1` and `P8-VIRT-2`!).
- **Scope:**
  - Vendor `libslirp` (`BSD-3-Clause`, `gitlab.freedesktop.org/slirp/libslirp`) for zero-root `VMNET_SHARED_MODE` (NAT44, DHCP `192.168.64.2-254`, DNS proxy, port forwarding rules).
  - Implement `VMNET_HOST_MODE` and `VMNET_BRIDGED_MODE` via XNU `if_fake` (`feth`) + `if_bridge` + `if_utun` with optional `Services/vmnetd` (`vmm` group socket).
  - Export full `vmnet.tbd` C ABI (`vmnet_start_interface`, `vmnet_stop_interface`, `vmnet_read`, `vmnet_write`, `vmnet_interface_set_event_callback`, `vmnet_copy_shared_interface_list`, port-forwarding APIs).
- **Dual-Arch Verification Gate (`P8-VIRT-3-vmnet-gate.sh --arch both`):**
  - Unprivileged (non-root) test binary starts `VMNET_SHARED_MODE`, injects a raw DHCP Discover + ARP + DNS + TCP SYN Ethernet frame via `vmnet_write()`, receives valid DHCP Offer/Ack (`192.168.64.x`) + TCP SYN-ACK via `vmnet_read()`, tests `VMNET_HOST_MODE` peer frame delivery, cleans up with `0` leaked interfaces/fds. `FAILS=0`.

#### `P8-VIRT-4` — `Virtualization.framework` (`VZVirtualMachine` over `libkrun` / `rust-vmm`)
- **Owned Paths:** `Frameworks/Virtualization/**`, `Libraries/libkrun/**`, `tools/build-libkrun.sh`, `tools/tests/P8-VIRT-4-vz-linux-boot-gate.sh`
- **Dependencies:** `P8-VIRT-2`, `P8-VIRT-3`.
- **Scope:**
  - Build `libkrun` (`Apache-2.0`, without `libkrunfw`) for `arm64` and `amd64` (adding thin `x86_64` HVF backend in `src/hvf/`), providing VirtIO-blk, VirtIO-net, VirtIO-fs, VirtIO-vsock, VirtIO-console, VirtIO-rng.
  - Implement ObjC/Swift `Virtualization.framework` (`MPL-2.0`) exporting the `Virtualization.tbd` (`259.1.3`) core class hierarchy (`VZVirtualMachine`, `VZVirtualMachineConfiguration`, `VZLinuxBootLoader`, `VZEFIBootLoader`, `VZGenericPlatformConfiguration`, `VZVirtioBlock/Network/FileSystem/Socket/Console/EntropyDeviceConfiguration`, `VZNATNetworkDeviceAttachment`, `VZFileHandleNetworkDeviceAttachment`, `VZVmnetNetworkDeviceAttachment`).
- **Dual-Arch Verification Gate (`P8-VIRT-4-vz-linux-boot-gate.sh --arch both`):**
  - ObjC/Swift test program boots a minimal test Linux kernel + busybox initrd via `VZVirtualMachine` + `VZLinuxBootLoader` with serial console (`VZVirtioConsoleDeviceSerialPortConfiguration`), `VirtIO-FS` host directory mount, `VirtIO-vsock` echo round-trip, and `VZNATNetworkDeviceAttachment` DHCP lease; verifies guest prints `EDEN_VZ_BOOT_OK` and shuts down cleanly (`0` panics, `0` leaked tasks/maps). `FAILS=0`.

#### `P8-VIRT-5` — OCI Container Integration (`Podman`/`Lima`/`gvproxy`) & Cross-Arch Linux (`FEX-Emu`/`Box64`)
- **Owned Paths:** `Frameworks/Virtualization/VZLinuxRosettaDirectoryShare.{h,m}`, `tools/tests/P8-VIRT-5-oci-containers-gate.sh`, `Docs/user-guides/containers-and-vms.md`
- **Dependencies:** `P8-VIRT-4`.
- **Scope:**
  - Wire `VZLinuxRosettaDirectoryShare` to provision a read-only VirtIO-FS share containing user-fetched `FEX-Emu` (`MIT`) / `Box64` (`MIT`) static Linux binaries + `binfmt_misc` registration helper (replacing proprietary Rosetta 2 for `linux/amd64` containers on `arm64` EdenOS).
  - Verify unmodified upstream `vfkit` (`Apache-2.0`), `gvproxy` (`Apache-2.0`), `podman` (`Apache-2.0`), and `qemu-system-{aarch64,x86_64} -accel hvf` against EdenOS's `Hypervisor.framework`, `Virtualization.framework`, and `vmnet.framework`.
- **Dual-Arch Verification Gate (`P8-VIRT-5-oci-containers-gate.sh --arch both`):**
  - Native arch: `podman run --rm alpine uname -m` + bind-mount read/write test (`VirtIO-FS`) + published port curl test (`gvproxy`/`vmnet`).
  - Cross-arch (`arm64` host): `podman run --rm --platform linux/amd64 alpine uname -m` outputs `x86_64` via `FEX-Emu`/`Box64` `binfmt_misc` with zero GPL system libraries in EdenOS. `FAILS=0`.

---

### 4.3 Executive Decision Matrix

| Subsystem | Recommended Choice | Rejected Alternatives | Technical Fidelity | `arm64` / `amd64` / Bare-Metal | Maintenance Cost | SPDX License |
|---|---|---|---|---|---|---|
| **Kernel Hypervisor (`IOHypervisor.kext`)** | **FreeBSD `bhyve` VMM** (`sys/amd64/vmm` + `sys/arm64/vmm`) on XNU `hv_support` | OpenBSD `vmm(4)` (no full ARM64 GICv3), NetBSD `NVMM` (`x86_64` only), KVM (`GPL-2.0` — banned) | **High** — Native VMX/EPT, SVM/NPT, EL2 VHE/nVHE, GICv3 | Full dual-arch + Intel/AMD/ARM64 bare-metal + QEMU TCG SVM/EL2 CI | **Medium** (clean C, shared XNU KPI) | **`BSD-2-Clause`** + **`APSL-2.0`** |
| **VMM Device Model (`Virtualization.framework`)** | **`libkrun`** (`rust-vmm`) without `libkrunfw` + EdenOS ObjC wrapper | `libkrunfw` (`LGPL-2.1`+`GPL-2.0`), `crosvm` (no HVF, ChromeOS deps), `cloud-hypervisor` (Linux/MSHV only), `QEMU` (`GPL-2.0`) | **High** — Production VirtIO-blk/net/fs/vsock/gpu used by Podman | `arm64` HVF shipping; thin `x86_64` HVF addition needed | **Low–Medium** (upstream `rust-vmm` + C ABI) | **`Apache-2.0`** / **`BSD-3-Clause`** / **`MPL-2.0`** |
| **`vmnet.framework` Networking** | **`libslirp`** / **`gvproxy`** (`SHARED`) + XNU `feth`/`bridge`/`utun` (`HOST`/`BRIDGED`) | Kernel `pf`+`bootpd`-only `SHARED` mode (requires root daemon for every VM), `VDE` (`GPL-2.0`) | **High** — 100% rootless `SHARED` mode + full L2 `BRIDGED` | Full dual-arch + bare-metal NIC bridging | **Low** (zero kernel patches needed) | **`BSD-3-Clause`** / **`Apache-2.0`** / **`MPL-2.0`** |
| **OCI Container Engine** | **Unmodified `podman` / `lima` / `apple/container`** over `VZVirtualMachine` + `vsock` + `VirtIO-FS` | Custom EdenOS container daemon (high bloat, breaks Docker/Podman ecosystem) | **100%** — Exact macOS developer workflow | Full dual-arch | **Very Low** (upstream Homebrew binaries) | **`Apache-2.0`** |
| **Cross-Arch Translation** | **`FEX-Emu`** / **`Box64`** (`binfmt_misc` inside Linux VM); defer native Mach-O translation to Phase 9+ | `QEMU user-mode` / `Unicorn` (`GPL-2.0` in-tree — banned), proprietary Rosetta 2 | **High** for Linux OCI containers (`linux/amd64` on `arm64`) | `x86_64` on `arm64` (and `Blink` `ISC` fallback) | **Low** (user-fetched Linux static binaries) | **`MIT`** / **`ISC`** |

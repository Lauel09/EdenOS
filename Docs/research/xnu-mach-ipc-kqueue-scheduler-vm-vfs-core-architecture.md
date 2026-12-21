# Research Track #54: XNU Core Internals Architecture — Mach IPC (`mach_msg2`), `kqueue` Workloops & `pthread_workqueue`, Scheduler/QoS/RT, Virtual Memory (`MAP_JIT`/`vm_shared_region`), VFS/UBC & MACF FREEDOM Floor

- **Status:** Read-Only Architecture & Codebase Audit Memo (for Director Review)
- **Target Repository:** `/Users/ariya/eden-os/EdenOS` (`Kernel/xnu/`)
- **Scope Boundary (Zero Overlap):** Strictly covers XNU's 6 core kernel subsystems (`osfmk/ipc/`, `bsd/kern/kern_event.c`, `bsd/pthread/`, `osfmk/kern/sched_*.c` & `work_interval.c`, `osfmk/vm/`, `bsd/vfs/` & `bsd/miscfs/`, `bsd/kern/kern_exec.c`/`proc_info.c`/`tty*.c`, and `Kernel/xnu/security/` + `kern_cs.c`/`kern_csr.c`). Does **not** duplicate:
  - `Docs/research/xnu-iokit-bus-interrupt-power-dma-kxld-architecture.md` (`P8-KERN-1..5`: ACPI/PCIe/GIC/APIC/IOMMU/Power/kxld)
  - `Docs/research/system-performance-boot-memory-compositor-architecture.md` (`P8-PERF-2`: `vm_compressor.c` `CMODE_HYB`, `kern_memorystatus.c` Jetsam, `CONFIG_VNODES=16384`)
  - `Docs/research/darwin-runtime-dyld-objc-dispatch-malloc-architecture.md` (`P8-RT-4`: `SYS_ulock_wait2` in `bsd/kern/sys_ulock.c`)
  - `Docs/research/cpp-libc-unwind-syscall-abi-floor-architecture.md` (`P8-ABI-4`: `preadv`/`pwritev`, commpage, `csops`)
  - `Docs/research/universal-binary-rosetta-translation-architecture.md` (`fourk_pager` for `P_TRANSLATED`)

---

## 1. Executive Summary & Architectural Verdict

### Exact In-Tree XNU Baseline
EdenOS's in-tree kernel (`Kernel/xnu/`) is based on **Apple OSS XNU Catalina (`macOS 10.15`, `xnu-6153` era, `APSL-2.0`)**, with BSD syscalls `0..539` (`bsd/kern/syscalls.master:856-857`, including EdenOS's backports of `task_inspect_for_pid` [538] and `task_read_for_pid` [539], while `535..537` remain `enosys`). The two architectures build from divergent `MASTER` profiles:
- **`arm64` (`Kernel/xnu/config/MASTER.arm64.qemu_virt`):** Embedded-derived `xsmall` profile (`config_embedded`, `CONFIG_VNODES=16384`, `CONFIG_TASK_MAX=1024`, `CONFIG_THREAD_MAX=2560`, `config_library_validation` enabled in `MACH_BASE:59`, omitting `config_volfs`/`nullfs`/`config_firmlinks` from `FILESYS_BASE:33`).
- **`amd64` (`Kernel/xnu/config/MASTER.x86_64`):** Desktop `medium` profile (non-embedded, `CONFIG_VNODES=263168`, `config_volfs`/`nullfs`/`config_firmlinks`/`config_rosv_startup` in `FILESYS_BASE:27`).

### What Already Works Cleanly on Both Arches
1. **Core Mach IPC & Guarded Ports:** `mach_msg_trap` (`-31`), `mach_msg_overwrite_trap` (`-32`), `mach_port_construct` (`-24`) with `MPO_CONTEXT_AS_GUARD`/`MPO_INSERT_SEND_RIGHT`/`MPO_STRICT`/`MPO_IMMOVABLE_RECEIVE`, `MACH_NOTIFY_DEAD_NAME`/`NO_SENDERS`, `ipc_importance.c` priority/importance donation, and zero-copy `MACH_MSG_OOL_DESCRIPTOR` (`vm_map_copyin`) are complete and functional on both arches.
2. **Unified `kqueue` & Workloops:** `kevent_qos` (374), `kevent_id` (375), `EVFILT_MACHPORT` with `MACH_RCV_MSG` direct-receive & turnstile stashing, `EVFILT_WORKLOOP` (`NOTE_WL_THREAD_REQUEST`, `NOTE_WL_SYNC_WAIT`, `NOTE_WL_SYNC_WAKE`, `NOTE_WL_SYNC_IPC`, `NOTE_WL_UPDATE_QOS`), `EVFILT_USER`, `EVFILT_VNODE`, and `EVFILT_PROC` (`NOTE_EXIT`/`NOTE_EXITSTATUS`) are all implemented in-tree.
3. **Real-Time & QoS Scheduling Primitives:** Both arches actually compile and run **`sched_dualq_dispatch`** (`osfmk/kern/sched_prim.h:598-599`), with full 128-level priority bands (`RT 96..127`), `THREAD_TIME_CONSTRAINT_POLICY`, `THREAD_QOS_POLICY`, and `mk_timer` leeway coalescing.
4. **Modern macOS VFS, UBC & POSIX Floor:** UBC coherency (`ubc_msync`/`ubc_setsize_ex`/`ubc_create_upl_kernel`), `getattrlist*`/`getattrlistbulk`, `clonefileat`/`fclonefileat`, `renameatx_np` (`RENAME_SWAP`/`RENAME_EXCL`), `exchangedata`, `F_GETPATH`/`F_PREALLOCATE`/`F_NOCACHE`/`F_FULLFSYNC`, `O_EVTONLY`/`O_SYMLINK`/`O_CLOEXEC`, `posix_spawn` attributes, `proc_info`, and PTY/TTY (`TIOCSWINSZ`/`SIGWINCH`/`IUTF8`) are all present in-tree.
5. **VM `madvise` & 4-Mapping `vm_shared_region`:** `MADV_FREE`, `MADV_FREE_REUSABLE`, `MADV_FREE_REUSE`, `MADV_CAN_REUSE`, `MADV_ZERO_WIRED_PAGES`, and `MADV_ZERO` all work; `shared_region_map_and_slide_np` already accepts up to `SFM_MAX_STACK = 8` mappings (supporting 4-mapping `TEXT`/`DATA`/`DATA_CONST`/`LINKEDIT` caches) and slide info v1–v4.

### Architectural Verdict: Surgical Backports Over Wholesale Rebase
**Do NOT rebase XNU wholesale to macOS 13–15.** A wholesale rebase would break EdenOS's `arm64` QEMU/generic-ARMv8 board layer, `IOKit` bring-up, and `amd64` boot path for months. Instead, **6 surgical, strictly file-disjoint backports (`P8-XNU-1` .. `P8-XNU-6`)** from Apple OSS `xnu-7195` (macOS 11), `xnu-8019` (macOS 12), and `xnu-8792`/`xnu-10002` (macOS 13–14, `APSL-2.0`) close every modern macOS 12–15 ABI, performance, and FREEDOM gap:
1. **`mach_msg2_trap` (`-47`):** Mandatory for Xcode 14–16 `libsystem_kernel`/`libxpc`/`libdispatch` and unmodified macOS 13–15 apps. Both `arm64` and `amd64` trap dispatchers already support 9 64-bit register arguments (`arg1..arg9`), making this a clean, surgical `osfmk/ipc/` backport.
2. **Swift Concurrency Cooperative Workqueue Pool (`WQOPS_QUEUE_REQTHREADS2` / `WORKQ_FEATURE_COOPERATIVE`):** Mandatory for Swift 5.5–6 cooperative global executors without thread explosion.
3. **Unprivileged `os_workgroup` (`work_interval_ctl`) & `sched_clutch` Desktop Scheduler Option:** Unblocks unprivileged `coreaudiod` / Metal / DisplayLink `os_workgroup` creation (`WORK_INTERVAL_FLAG_UNRESTRICTED`) and brings macOS 11+ interactive QoS responsiveness.
4. **FREEDOM Floor Cleanup (Critical `arm64` Fixes):** Fix `osfmk/vm/vm_map.c:2259` (`#if !CONFIG_EMBEDDED` unconditionally stripping `VM_PROT_EXECUTE` on `arm64` `RWX` mappings), strip `config_library_validation` from `MASTER.arm64.qemu_virt:59`, default `cs_system_enforcement_enable = 0` & `cs_library_val_enable = 0` & `panic_on_cs_killed = 0`, neutralize `CS_HARD`/`CS_KILL`/`CS_REQUIRE_LV` enforcement in `kern_exec.c`, and harden `kern_csr.c` against booters passing `csrActiveConfig = 0`.
5. **`shared_region_map_and_slide_2_np` (Syscall 536):** Required for macOS 12+ split `dyld_shared_cache` subcaches (`.01`/`.02`) alongside `P8-RT-1`.
6. **In-Tree `tmpfs` & Dual-Arch VFS Config Parity:** Backport Apple OSS `bsd/miscfs/tmpfs/` (`xnu-8019+`) for fast ephemeral `/tmp` mounts, and align `MASTER.arm64.qemu_virt` `FILESYS_BASE` (`config_volfs`, `nullfs`, `config_firmlinks`) while removing `config_rosv_startup` from `MASTER.x86_64`.

---

## 2. Current EdenOS XNU Codebase Audit (`file:line` Matrix)

| Pillar | Subsystem / Feature | Exact In-Tree Evidence (`Kernel/xnu/...`) | `arm64` Status | `amd64` Status | Gap / Action Required |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **1. Mach IPC** | `mach_msg_trap` (`-31`) & `mach_msg_overwrite_trap` (`-32`) | `osfmk/kern/syscall_sw.c:136-137`, `osfmk/ipc/mach_msg.c:507, 712` | Working | Working | None |
| **1. Mach IPC** | **`mach_msg2_trap` (`-47`)** | `osfmk/kern/syscall_sw.c:152` (`MACH_TRAP(kern_invalid, 0, 0, NULL)`) | **MISSING** | **MISSING** | **Surgical backport (`P8-XNU-1`)** from `xnu-8792+` |
| **1. Mach IPC** | 9-arg 64-bit Mach trap dispatch | `osfmk/arm64/bsd_arm64.c:69-70, 113`; `osfmk/i386/bsd_i386.c:457-458, 588-632` | Ready (`arg1..arg9`) | Ready (`arg1..arg9`) | Verify 8th/9th arg register/stack copy on `amd64` |
| **1. Mach IPC** | `mach_port_construct` (`-24`) & `MPO_*` | `osfmk/mach/port.h:397-404`, `osfmk/ipc/mach_port.c:2496-2577` | Working (10.15 set) | Working (10.15 set) | Add macOS 12–15 `MPO_*` flags (`MPO_CONNECTION_PORT`, `MPO_SERVICE_PORT`, `MPO_PROVISIONAL_ID_PROT_OPTOUT`) |
| **1. Mach IPC** | `MACH_NOTIFY_DEAD_NAME` / `NO_SENDERS` | `osfmk/ipc/mach_port.c:1651-1682` | Working | Working | None |
| **1. Mach IPC** | `ipc_importance` & voucher donation | `osfmk/ipc/ipc_importance.c:161-323`, `MASTER.*:59/51` (`importance_inheritance`) | Enabled | Enabled | None |
| **1. Mach IPC** | `MACH_MSG_OOL_DESCRIPTOR` zero-copy | `osfmk/ipc/ipc_kmsg.c:3022-3111, 4621-5059` (`vm_map_copyin`) | Working | Working | None |
| **2. kqueue/WQ** | `kevent_qos` (374) & `kevent_id` (375) | `bsd/kern/syscalls.master:568-569`, `bsd/kern/kern_event.c:7746, 7881` | Working | Working | None |
| **2. kqueue/WQ** | `EVFILT_MACHPORT` direct-receive (`MACH_RCV_MSG`) | `osfmk/ipc/ipc_pset.c:390, 416, 450, 1048-1151, 1237-1244` | Working | Working | Verify `MACH_RCV_GUARDED_DESC` / `mach_msg2` header compat |
| **2. kqueue/WQ** | `EVFILT_WORKLOOP` (`NOTE_WL_*`) | `bsd/sys/event.h:399-409`, `bsd/kern/kern_event.c:1858-2628` | Working | Working | None |
| **2. kqueue/WQ** | `EVFILT_USER` / `EVFILT_VNODE` / `EVFILT_PROC` | `bsd/kern/kern_event.c:998-1205, 1132, 1787-1827` | Working | Working | None (`NOTE_EXITSTATUS` present at `1132`) |
| **2. kqueue/WQ** | `pthread_workqueue` QoS override & PI | `bsd/pthread/pthread_workqueue.c:1925-2071, 2592-2688` | Working | Working | None |
| **2. kqueue/WQ** | **Swift Cooperative Pool (`WQOPS_QUEUE_REQTHREADS2`)** | `bsd/pthread/pthread_workqueue.c`, `bsd/pthread/workqueue_internal.h` | **MISSING** | **MISSING** | **Surgical backport (`P8-XNU-2`)** from `xnu-8019+` |
| **3. Scheduler** | Active scheduler dispatch | `osfmk/kern/sched_prim.h:588-602` (`sched_dualq_dispatch`) | `dualq` | `dualq` | Evaluate enabling `CONFIG_SCHED_CLUTCH` (`P8-XNU-3`) |
| **3. Scheduler** | `THREAD_TIME_CONSTRAINT_POLICY` & `THREAD_QOS_POLICY` | `osfmk/kern/thread_policy.c:284, 358-391, 517, 1232, 1406` | Working | Working | None |
| **3. Scheduler** | `work_interval_ctl` (499) / `os_workgroup` | `bsd/kern/sys_work_interval.c:42-177`, `osfmk/kern/work_interval.c:67-425` | Priv-gated (`PRIV_WORK_INTERVAL`) | Priv-gated (`PRIV_WORK_INTERVAL`) | Add unprivileged `WORK_INTERVAL_FLAG_UNRESTRICTED` & `os_workgroup` flags (`P8-XNU-3`) |
| **3. Scheduler** | `mk_timer` & coalescing | `osfmk/kern/mk_timer.c:224-255` | Working | Working | Verify `timer_call` leeway coalescing under QEMU/HVF |
| **4. VM** | `MAP_JIT` & W^X (`pthread_jit_write_protect_np`) | `bsd/kern/kern_mman.c:237-245, 320, 571-573`; `osfmk/vm/vm_map.c:2257-2286`; `osfmk/arm/pmap.c:548, 3870-3974` | **BUG (`CONFIG_EMBEDDED` strips W+X without `MAP_JIT`)** | Working | Fix `vm_map.c:2259` `#if !CONFIG_EMBEDDED` asymmetry (`P8-XNU-4`) |
| **4. VM** | `mach_vm_remap` & `mach_make_memory_entry_64` | `osfmk/vm/vm_user.c`, `osfmk/vm/vm_map.c:5786, 12059`, `kern_mman.c:564` | Working | Working | None |
| **4. VM** | `madvise` (`MADV_FREE*`, `CAN_REUSE`, `ZERO_WIRED`) | `bsd/kern/kern_mman.c:1065-1135`, `osfmk/vm/vm_map.c:14905-14981` | Working (`MADV_PAGEOUT` dev-only) | Working (`MADV_PAGEOUT` dev-only) | Enable `MADV_PAGEOUT` in RELEASE if desired |
| **4. VM** | `vm_shared_region` (4-mapping & slide v1–v4) | `bsd/vm/vm_unix.c:2321-2387` (`SFM_MAX_STACK=8`), `osfmk/vm/vm_shared_region.c:1132, 2053-2190` | 4-mapping works; **syscall 536 missing** | 4-mapping works; **syscall 536 missing** | Backport `shared_region_map_and_slide_2_np` (536) (`P8-XNU-5`) |
| **5. VFS/UBC** | UBC coherency (`mmap`/`read`/`write`/`ftruncate`/`F_FULLFSYNC`) | `bsd/kern/ubc_subr.c:1120, 1683, 2445`, `bsd/kern/kern_descrip.c:1805` | Working | Working | None |
| **5. VFS/UBC** | macOS VFS syscalls (`getattrlist*`, `clonefile*`, `renameatx_np`, `exchangedata`, `fcntl`) | `bsd/vfs/vfs_attrlist.c:3284-4735`, `bsd/vfs/vfs_syscalls.c:7949-9823`, `bsd/kern/kern_descrip.c:1281-1805` | Working | Working | None |
| **5. VFS/UBC** | Virtual FS (`devfs`, `tmpfs`, `volfs`, `nullfs`, firmlinks) | `bsd/vfs/vfs_conf.c:149-226`, `MASTER.arm64.qemu_virt:33` vs `MASTER.x86_64:27` | **`tmpfs` missing; `volfs`/`nullfs`/`firmlinks` omitted** | **`tmpfs` missing; `config_rosv_startup` listed** | Backport `tmpfs`, align `MASTER.arm64.qemu_virt`, drop `config_rosv_startup` (`P8-XNU-6`) |
| **6. POSIX/Sec** | `posix_spawn`, `proc_info`, PTY/TTY (`ptmx`, `IUTF8`, `SIGWINCH`) | `bsd/kern/kern_exec.c:1396-3441`, `bsd/kern/proc_info.c:268-2183`, `bsd/kern/tty.c:654, 1486, 1562-1568, 2665`, `bsd/kern/tty_ptmx.c:197-226` | Working | Working | None |
| **6. POSIX/Sec** | **FREEDOM Floor (`CS_*`, `LV`, `CSR`, `MACF`, `TFP`, Telemetry)** | `bsd/kern/kern_cs.c:102-289`, `kern_csr.c:60-120`, `kern_exec.c:1066-1085, 6331`, `MASTER.arm64.qemu_virt:59` | **Gaps (`config_library_validation`, `cs_system_enforcement=1`, `vm_map.c` W^X)** | **Gaps (`cs_system_enforcement=1`, `panic_on_cs_killed=1`, `config_32bit_telemetry`)** | **Full FREEDOM cleanup (`P8-XNU-4`)** |

---

## 3. Deep Technical Analysis (Pillars 1–6)

### Pillar 1 — Mach IPC, `mach_msg2_trap` (`-47`), Guarded Ports & Priority Inheritance

#### 1.1 `mach_msg2_trap` (`-47`) ABI & Surgical Backport (`xnu-8792+`, macOS 13 Ventura+)
In macOS 13 (`xnu-8792`), Apple replaced `mach_msg_trap` (`-31`) as the primary userland IPC entry point with **`mach_msg2_trap` (`-47`)** in `osfmk/kern/syscall_sw.c`. Xcode 14–16 SDKs emit calls to `mach_msg2_internal()` -> `mach_msg2_trap()` directly from `libsystem_kernel`, `libxpc`, `libdispatch`, and Foundation/CoreFoundation. Currently, `Kernel/xnu/osfmk/kern/syscall_sw.c:152` maps slot 47 to `kern_invalid`, which raises `EXC_SYSCALL` on any modern macOS 13+ binary invoking it directly.

- **Exact Trap Slot & Signature (`xnu-8792` / `xnu-10002` `osfmk/mach/mach_traps.h` & `osfmk/ipc/mach_msg.c`):**
  - Trap number: **`-47`** (`MACH_TRAP(mach_msg2_trap, 8, 8, ...)` — 8 64-bit register arguments on both `arm64` and `x86_64`).
  - Packed argument struct (`struct mach_msg2_trap_args`):
    1. `void *data` (`user_addr_t` — pointer to `mach_msg_header_t` or `mach_msg_vector_t` when `MACH64_MSG_VECTOR` is set)
    2. `mach_msg_option64_t options` (`uint64_t` — 64-bit options: `MACH64_SEND_MSG`, `MACH64_RCV_MSG`, `MACH64_MSG_VECTOR`, `MACH64_SEND_KOBJECT_CALL`, `MACH64_SEND_MQ_CALL`, `MACH64_SEND_ANY`, `MACH64_RCV_LINEAR_VECTOR`, `MACH64_PEEK_MSG`)
    3. `uint64_t msgh_bits_and_send_size` (low 32: `msgh_bits`, high 32: `send_size`)
    4. `uint64_t msgh_remote_and_local_port` (low 32: `msgh_remote_port`, high 32: `msgh_local_port`)
    5. `uint64_t msgh_voucher_and_id` (low 32: `msgh_voucher_port`, high 32: `msgh_id`)
    6. `uint64_t desc_count_and_rcv_name` (low 32: `desc_count`, high 32: `rcv_name`)
    7. `uint64_t rcv_size_and_priority` (low 32: `rcv_size`, high 32: `priority`/`override`)
    8. `uint64_t timeout` (`mach_msg_timeout_t` zero-extended)
- **Dual-Arch Register Passing Parity:**
  - **`arm64`:** `osfmk/arm64/bsd_arm64.c:113` executes `bcopy(saved_state64(state), dest, trapp->mach_trap_arg_count * sizeof(uint64_t))`, copying `x0..x7` directly into `args.arg1..arg8` (up to 9 args). Zero `arm64` assembly changes required.
  - **`amd64`:** `osfmk/i386/bsd_i386.c:588-632` (`mach_call_munger64`) copies 6 register args (`rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`) and pulls `arg7`/`arg8` from the user stack (`copyin` of `regs->isf.rsp + 8`). Verify `mach_call_munger64` handles `argc == 8` cleanly (it already does for `mach_msg_overwrite_trap` at slot 32, which has `argc = 8`, `osfmk/kern/syscall_sw.c:137`!).
- **Surgical Implementation Strategy:** Unpack the 8 arguments in `mach_msg2_trap()` (`osfmk/ipc/mach_msg.c`), translate `MACH64_*` option bits into `mach_msg_option_t` (ignoring macOS 13+ strict security-only enforcement bits like `MACH64_SEND_FILTER_NONFATAL` under FREEDOM while preserving `MACH64_SEND_MSG`/`MACH64_RCV_MSG`/`MACH64_MSG_VECTOR`), and dispatch through the existing `ipc_kmsg_get` / `ipc_kmsg_copyin` / `ipc_kmsg_send` / `mach_msg_receive` pipeline (`osfmk/ipc/mach_msg.c:526-710`). For `MACH64_MSG_VECTOR`, iterate the 2-element auxiliary vector (`data[0]` message + `data[1]` auxiliary data) so `libxpc` and `libdispatch` Mach channels work natively.

#### 1.2 Guarded Ports, Notifications, Vouchers & OOL Zero-Copy
- **Guarded Ports:** `mach_port_construct()` (`osfmk/ipc/mach_port.c:2496-2577`) already implements `MPO_CONTEXT_AS_GUARD`, `MPO_QLIMIT`, `MPO_TEMPOWNER`, `MPO_IMPORTANCE_RECEIVER`, `MPO_INSERT_SEND_RIGHT`, `MPO_STRICT`, `MPO_DENAP_RECEIVER`, and `MPO_IMMOVABLE_RECEIVE` (`osfmk/mach/port.h:397-404`). Add tolerance/support for macOS 12–14 `MPO_PROVISIONAL_ID_PROT_OPTOUT` (`0x100`), `MPO_SERVICE_PORT` (`0x200`), and `MPO_CONNECTION_PORT` (`0x400`) in `osfmk/mach/port.h` and `mach_port_construct()` so modern `launchd`/`libxpc` callers never receive `KERN_INVALID_ARGUMENT`.
- **Notifications & Importance Donation:** `MACH_NOTIFY_NO_SENDERS` (`osfmk/ipc/mach_port.c:1651`) and `MACH_NOTIFY_DEAD_NAME` (`1682`) are intact. `importance_inheritance` is enabled in both `MASTER.arm64.qemu_virt:59` and `MASTER.x86_64:51`, driving `osfmk/ipc/ipc_importance.c` across `mach_voucher` IPC calls.
- **OOL Zero-Copy:** `ipc_kmsg_copyin_ool_descriptor()` (`osfmk/ipc/ipc_kmsg.c:3022-3111`) uses `vm_map_copyin()` for `MACH_MSG_VIRTUAL_COPY` (COW virtual copy without physical page copying for large buffers used by `WindowServer`/`SkyLightServer`, `coreaudiod`, `IOSurface`, and `libxpc`), and `ipc_kmsg_copyout_ool_descriptor()` (`4621-5059`) maps them directly into the receiver's `vm_map`.

---

### Pillar 2 — Unified `kqueue` (`kevent_qos`, `kevent_id`), `EVFILT_MACHPORT`, `EVFILT_WORKLOOP` & `pthread_workqueue`

#### 2.1 `kqueue` Workloops & Mach Port Direct-Receive
EdenOS's `bsd/kern/kern_event.c` and `osfmk/ipc/ipc_pset.c` already carry the full Catalina unified kqueue engine:
- **Syscalls:** `kevent` (363), `kevent64` (369), `kevent_qos` (374), and `kevent_id` (375) (`bsd/kern/syscalls.master:546-569`, `bsd/kern/kern_event.c:7746, 7881`).
- **`EVFILT_MACHPORT` Direct-Receive:** `osfmk/ipc/ipc_pset.c:1048-1151` (`filt_machportprocess`) supports `MACH_RCV_MSG` direct-receive into userspace buffers passed via `kevent_qos` `data_out`, plus turnstile priority inheritance (`filt_machport_stash_port` at `ipc_pset.c:450`).
- **`EVFILT_WORKLOOP`:** Full turnstile-backed workloop filter in `bsd/kern/kern_event.c:1858-2628` supporting `NOTE_WL_THREAD_REQUEST` (`0x1`), `NOTE_WL_SYNC_WAIT` (`0x4`), `NOTE_WL_SYNC_WAKE` (`0x8`), `NOTE_WL_SYNC_IPC` (`0x80000000`), `NOTE_WL_UPDATE_QOS` (`0x10`), `NOTE_WL_END_OWNERSHIP` (`0x20`), `NOTE_WL_DISCOVER_OWNER` (`0x80`), and `NOTE_WL_IGNORE_ESTALE` (`0x100`) (`bsd/sys/event.h:399-409`).
- **Standard Filters:** `EVFILT_USER` (`kern_event.c:1787-1827`), `EVFILT_VNODE`, and `EVFILT_PROC` with `NOTE_EXIT` and `NOTE_EXITSTATUS` (`kern_event.c:998-1205, 1132`) are all intact.

#### 2.2 Critical Gap: Swift Concurrency Cooperative Thread Pool (`xnu-8019+`, macOS 12+)
`bsd/pthread/pthread_workqueue.c` supports QoS overrides (`workq_thread_add_dispatch_override`, lines `1925-2071`), `WQOPS_QUEUE_NEWSPISUPP`, `WQOPS_QUEUE_REQTHREADS`, `WQOPS_SET_EVENT_MANAGER_PRIORITY`, `WQOPS_THREAD_KEVENT_RETURN`, `WQOPS_THREAD_WORKLOOP_RETURN`, `WQOPS_THREAD_RETURN`, `WQOPS_SHOULD_NARROW`, and `WQOPS_SETUP_DISPATCH` (`2592-2688`).
However, it **completely lacks** Apple's macOS 12+ (`xnu-8019`) **Cooperative Workqueue Pool** used by Swift Concurrency (`libswift_Concurrency` + `libdispatch` cooperative global executor):
- Missing `WQOPS_QUEUE_REQTHREADS2` (`0x030`) / `WQOPS_QUEUE_REQCOOPTHREADS` (`_pthread_workqueue_add_cooperativethreads`) in `bsd/pthread/workqueue_syscalls.h` and `bsd/pthread/pthread_workqueue.c`.
- Missing `WORKQ_FEATURE_COOPERATIVE` capability bit in `WQOPS_SETUP_DISPATCH` negotiation and per-QoS cooperative thread tracking (`wq_cooperative_queue_scheduled_count` bounded to `ncpu` to prevent overcommit/context-switch thrashing).
- **Backport Spec (`P8-XNU-2`):** Surgically backport the cooperative bucket (`wq_cooperative_queue`, `WQ_TR_FLAG_COOPERATIVE`, `WQOPS_QUEUE_REQTHREADS2` / cooperative request path, and `WORKQ_FEATURE_COOPERATIVE` flag) from Apple OSS `xnu-8019` / `xnu-8792` `bsd/pthread/pthread_workqueue.c` + `workqueue_internal.h` + `workqueue_syscalls.h`.

---

### Pillar 3 — XNU Scheduler, QoS, Real-Time Deadlines & `os_workgroup`

#### 3.1 Actual Compiled Scheduler (`sched_dualq` vs `sched_clutch`)
A key codebase audit finding: although `MASTER.arm64.qemu_virt:63` and `MASTER.x86_64:55` list `config_sched_traditional config_sched_multiq`, **`osfmk/kern/sched_prim.h:588-602` hard-wires `SCHED(f)` to `sched_dualq_dispatch` on both `arm64` (non-AMP) and `amd64`** whenever `CONFIG_SCHED_CLUTCH` is not set:
```c
#if CONFIG_SCHED_CLUTCH
#define SCHED(f) (sched_clutch_dispatch.f)
#else
#define SCHED(f) (sched_dualq_dispatch.f)
#endif
```
- `sched_dualq` (`osfmk/kern/sched_dualq.c`) works cleanly on SMP for both `arm64` and `amd64` with `THREAD_TIME_CONSTRAINT_POLICY` (`osfmk/kern/thread_policy.c:358-391`, RT priority levels `96..127` in `osfmk/kern/sched.h:91-97, 144-145`) and `THREAD_QOS_POLICY` (`thread_policy.c:284, 517, 1406`).
- **Interactive Desktop Upgrade (`sched_clutch`):** `osfmk/kern/sched_clutch.c` is **already in-tree** (Apple's modern macOS 11+ hierarchical thread-group + QoS-bucket interactive scheduler with EDF-style bucket urgency and anti-starvation warp). Enabling `CONFIG_SCHED_CLUTCH` (behind a `MASTER` option or boot-arg-selectable default) directly improves 60Hz/120Hz `SkyLightServer` frame pacing and `< 15 ms` `coreaudiod` jitter under heavy background compilation.

#### 3.2 `work_interval` / `os_workgroup` Unprivileged Creation Gap
`work_interval_ctl` (syscall `499`, `bsd/kern/sys_work_interval.c:42-177`) supports `WORK_INTERVAL_OPERATION_CREATE2`, `DESTROY`, `NOTIFY`, and `JOIN`, and `bsd/sys/work_interval.h:109-122` defines `WORK_INTERVAL_FLAG_JOINABLE`, `WORK_INTERVAL_FLAG_GROUP`, and types `COREAUDIO`, `COREANIMATION`, `CA_RENDER_SERVER`, `CA_CLIENT`, `HID_DELIVERY`, and `COREMEDIA`.
- **Gap:** `bsd/kern/sys_work_interval.c:68` enforces `priv_check_cred(kauth_cred_get(), PRIV_WORK_INTERVAL, 0)` on **all** `CREATE2` calls. On macOS 11+ (`xnu-7195+`), Apple's `os_workgroup` (`AudioWorkgroup`, Metal/DisplayLink, UI animators) allows **unprivileged** processes to create joinable work intervals using `WORK_INTERVAL_FLAG_UNRESTRICTED` (`0x4`), `WORK_INTERVAL_FLAG_FINISH_AT_DEADLINE` (`0x8`), `WORK_INTERVAL_FLAG_ENABLE_AUTO_JOIN` (`0x20`), and `WORK_INTERVAL_OPERATION_GET_FLAGS` (`0x6`).
- **Backport Spec (`P8-XNU-3`):** Backport `WORK_INTERVAL_FLAG_UNRESTRICTED` and `WORK_INTERVAL_OPERATION_GET_FLAGS` in `bsd/kern/sys_work_interval.c`, `bsd/sys/work_interval.h`, and `osfmk/kern/work_interval.c` so unprivileged audio/graphics apps can create and join `os_workgroup_t` without `EPERM`.

#### 3.3 Timer Coalescing (`mk_timer` & `call_entry`)
`osfmk/kern/mk_timer.c:224-255` implements `mk_timer_create_trap`, `mk_timer_destroy_trap`, `mk_timer_arm_trap`, and `mk_timer_arm_leeway_trap` (`MK_TIMER_CRITICAL` vs leeway-coalesced `timer_call_enter_with_leeway`). Both `arm64` (Generic Timer CNTV) and `amd64` (LAPIC TSC-deadline/oneshot, `P8-KERN-3`) feed into `etimer_resync_deadlines()`, keeping idle CPU wakeups minimal.

---

### Pillar 4 — XNU Virtual Memory, `MAP_JIT` FREEDOM, `mach_vm_remap`, `madvise` & `vm_shared_region`

#### 4.1 `MAP_JIT` & Critical `arm64` `CONFIG_EMBEDDED` W^X Bug
- **mmap Path:** `bsd/kern/kern_mman.c:237-245` validates `MAP_JIT` (must be `MAP_ANON`, non-`MAP_FIXED`, non-`MAP_SHARED`), `kern_mman.c:320` invokes `mac_proc_check_map_anon` (returns `0` when no lockdown MAC policy is loaded), and `kern_mman.c:571-573` sets `vmk_flags.vmkf_map_jit = TRUE`.
- **CRITICAL `arm64` ASYMMETRY (`osfmk/vm/vm_map.c:2257-2286`):**
  ```c
  if ((cur_protection & VM_PROT_WRITE) &&
      (cur_protection & VM_PROT_EXECUTE) &&
  #if !CONFIG_EMBEDDED
      map != kernel_map &&
      (cs_process_global_enforcement() || ... cs_process_enforcement(NULL)) &&
  #endif /* !CONFIG_EMBEDDED */
      !entry_for_jit) {
      cur_protection &= ~VM_PROT_EXECUTE;
  ```
  Because `MASTER.arm64.qemu_virt:19` sets `config_embedded` (`CONFIG_EMBEDDED=1`), **`arm64` unconditionally strips `VM_PROT_EXECUTE` from any `PROT_WRITE | PROT_EXECUTE` mapping that omits `MAP_JIT`**, even though `cs_process_enforcement_enable == 0`! This breaks legacy JITs (LuaJIT, older V8/LLVM, Mono, FEXCore scratch thunks) on `arm64` while they succeed on `amd64`.
- **`pthread_jit_write_protect_np` & `APRR`/`SPRR`:** `osfmk/arm/pmap.c:548, 1953, 3870-3974, 7330-7342` only activates `APRR_EL0`/`APRR_USER_JIT_INDEX` when `__APRR_SUPPORTED__` (Apple Silicon H11/M-series bare metal). On QEMU `virt` and standard ARMv8.x CPUs without Apple proprietary APRR/SPRR MSRs, `MAP_JIT` maps clean `RWX` pages and `commpage` advertises non-APRR so `pthread_jit_write_protect_np()` is a safe no-op without trapping on unimplemented Apple MSRs. On `amd64`, `MAP_JIT` maps standard `RWX` PTEs with zero entitlement gate.

#### 4.2 `mach_vm_remap`, `mach_make_memory_entry_64` & `madvise`
- **Cross-Process Shared Rings:** `mach_vm_remap` (`osfmk/vm/vm_user.c`, `osfmk/vm/vm_map.c:5786, 12059`) and `mach_make_memory_entry_64` (`osfmk/vm/vm_user.c`) are complete on both arches, including `VM_FLAGS_OVERWRITE` (`bsd/kern/kern_mman.c:564`) used by `coreaudiod`, `IOSurface`, `SkyLightServer`, and `notifyd`.
- **`madvise`:** `bsd/kern/kern_mman.c:1065-1108` implements `MADV_FREE`, `MADV_ZERO_WIRED_PAGES`, `MADV_FREE_REUSABLE`, `MADV_FREE_REUSE`, `MADV_CAN_REUSE`, and `MADV_ZERO` (`osfmk/vm/vm_map.c:14905-14981`). Note that `MADV_PAGEOUT` (`kern_mman.c:1080-1086`) currently returns `ENOTSUP` unless `MACH_ASSERT` is set; relaxing that `#if MACH_ASSERT` guard allows `libmalloc`/bmalloc/PartitionAlloc to use `MADV_PAGEOUT` in `RELEASE` builds too.

#### 4.3 `vm_shared_region` & Split Subcache Syscall `536` (`P8-RT-1` Dependency)
- **4-Mapping Support Already Works:** `bsd/vm/vm_unix.c:2321-2387` (`shared_region_map_and_slide_np`) sets `SFM_MAX_STACK = 8` (`2331`), and `osfmk/vm/vm_shared_region.c:1132-1438` maps all requested `shared_file_mapping_np` entries (`TEXT`, `DATA`, `DATA_CONST`, `LINKEDIT`) and supports slide info versions **v1, v2, v3, and v4** (`osfmk/vm/vm_shared_region.c:2053-2190`).
- **Missing Syscall `536` (`shared_region_map_and_slide_2_np`):** `bsd/kern/syscalls.master:854` has `536 enosys`. macOS 12+ `dyld` uses syscall `536` (`shared_region_map_and_slide_2_np(uint32_t files_count, const struct shared_file_np *files, uint32_t mappings_count, const struct shared_file_mapping_slide_np *mappings)`) to map split subcaches (`.01`/`.02`) in a single atomic call. Backporting syscall `536` (`P8-XNU-5`, from `xnu-8019`/`xnu-8792` `bsd/vm/vm_unix.c` + `osfmk/vm/vm_shared_region.c`) unblocks modern `dyld_shared_cache` layouts on both `arm64` and `amd64` (including strict bounds checks on slide chain pointers to avoid CVE-2026-43724-class OOB writes).

---

### Pillar 5 — XNU VFS, UBC (Unified Buffer Cache), Virtual Filesystems & Writable-Root FREEDOM

#### 5.1 UBC Coherency & macOS VFS Syscalls
- **UBC Coherency:** `bsd/kern/ubc_subr.c` provides full unified page-cache coherency between `mmap(2)` and `read`/`write`/`ftruncate`/`fsync`/`F_FULLFSYNC` via `ubc_setsize_ex()` (`1120`, zeroing tail page via UPL at `1177` and invalidating truncated pages at `1208`), `ubc_msync()` (`1683`), and `ubc_create_upl_kernel()` (`2445`). `F_FULLFSYNC` (`bsd/kern/kern_descrip.c:1805`) flushes both UBC and underlying device write cache (`DKIOCSYNCHRONIZE`) for `SQLite3` WAL and `APFS`/`HFS+` durability.
- **macOS VFS Syscalls:** All key Darwin VFS syscalls are present in-tree on both arches:
  - `getattrlist` (220), `setattrlist` (221), `fgetattrlist` (228), `fsetattrlist` (229), `getattrlistbulk` (461), `getattrlistat` (476), `setattrlistat` (524) (`bsd/vfs/vfs_attrlist.c:3284-4735`).
  - `clonefileat` (462) & `fclonefileat` (517) (`bsd/vfs/vfs_syscalls.c:7949, 7984`), `renameatx_np` with `RENAME_SWAP`/`RENAME_EXCL` (`vfs_syscalls.c:8068, 8767`), `exchangedata` (223, `vfs_syscalls.c:9823`).
  - `F_PREALLOCATE` (`kern_descrip.c:1281`), `F_NOCACHE` (`1549`), `F_GETPATH` / `F_GETPATH_NOFIRMLINK` (`1744-1745`), `F_FULLFSYNC` (`1805`), `O_EVTONLY` (`vfs_syscalls.c:3958`), `O_CLOEXEC` (`kern_descrip.c:5905`), and `O_SYMLINK`.

#### 5.2 Virtual Filesystems (`devfs`, `tmpfs`, `volfs`, `nullfs`) & Writable-Root FREEDOM
- **`devfs`:** Registered on both arches (`bsd/vfs/vfs_conf.c:149-166`), providing `/dev/ptmx` (`bsd/kern/tty_ptmx.c:226`), `/dev/random` & `/dev/urandom` (`bsd/dev/random/randomdev.c:96`), `/dev/bpf*`, and `/dev/dtrace`.
- **`tmpfs` Missing:** `bsd/miscfs/` contains only `deadfs`, `devfs`, `fifofs`, `mockfs`, `nullfs`, `routefs`, `specfs`, `union` — **zero `tmpfs`**. Backporting Apple OSS `bsd/miscfs/tmpfs/` (`xnu-8019+`, `APSL-2.0`) gives EdenOS fast, RAM/compressor-backed ephemeral `/tmp` and `/var/run` mounts on both `arm64` and `amd64`.
- **Dual-Arch `FILESYS_BASE` Parity Gap:** `MASTER.arm64.qemu_virt:33` omits `config_volfs`, `nullfs`, `config_firmlinks`, `config_searchfs`, and `config_appledouble` that `MASTER.x86_64:27` enables. Add `config_volfs`, `nullfs`, `config_firmlinks`, and `tmpfs` to both `MASTER.arm64.qemu_virt` and `MASTER.x86_64` for full dual-arch VFS parity.
- **Writable-Root FREEDOM:** `Kernel/xnu/config/MASTER:149` comments out `#options CONFIG_ROSV_STARTUP`, and `bsd/vfs/vfs_subr.c:1300-1350` only mounts ROSV if `VOL_CAP_FMT_VOL_GROUPS` is advertised. However, `MASTER.x86_64:27` still lists `config_rosv_startup` in `FILESYS_BASE` — remove it explicitly so SSV/ROSV read-only root lockdown can never be inadvertently activated against the machine owner.

---

### Pillar 6 — POSIX Process/Signal Lifecycle, PTY/TTY Discipline & `security/` FREEDOM Floor

#### 6.1 POSIX Lifecycle, `proc_info` & PTY/TTY Discipline
- **`posix_spawn`:** `bsd/kern/kern_exec.c` implements `POSIX_SPAWN_START_SUSPENDED` (`1396`), `POSIX_SPAWN_CLOEXEC_DEFAULT` (`2285, 3191`), `POSIX_SPAWN_SETEXEC` (`2991`), `POSIX_SPAWN_RESETIDS` (`3248`), `_POSIX_SPAWN_DISABLE_ASLR` (`3300`), `_POSIX_SPAWN_HIGH_BITS_ASLR` (`3306`), `_POSIX_SPAWN_ALLOW_DATA_EXEC` (`3315`), `POSIX_SPAWN_SETPGROUP` (`3396`), `POSIX_SPAWN_SETSID` (`3409`), `POSIX_SPAWN_SETSIGMASK` (`3431`), and `POSIX_SPAWN_SETSIGDEF` (`3441`). Note: `POSIX_SPAWN_NP_SETCRASHBEHAVIOR_NP` (macOS 12+ `posix_spawnattr_set_crashbehavior_np`) is not yet in `bsd/sys/spawn.h` — can be accepted as a benign no-op attribute if newer apps pass it.
- **`proc_info`:** `bsd/kern/proc_info.c` implements `PROC_INFO_CALL_LISTPIDS` (`268`), `PROC_INFO_CALL_PIDINFO` (`271`), `PROC_PIDLISTFDS` (`1858, 2032`), `PROC_PIDTASKALLINFO` (`1870, 2105`), and `PROC_PIDPATHINFO` (`1894, 2183`), covering `Pulse`, `lsof`, `ps`, `lldb`, and Electron.
- **PTY/TTY & Buffer Init:** `bsd/kern/tty_ptmx.c:197-226, 359` creates cloning `/dev/ptmx` and slave `/dev/ttysNNN`; `bsd/kern/tty.c` handles `TIOCSWINSZ` + `SIGWINCH` (`1562-1568`), `IUTF8` multibyte UTF-8 erase (`654, 2665`), and `TIOCSPGRP` job control (`1486`) for `Alacritty`/`zsh`/`MacVim`. `bsd/dev/unix_startup.c:112-143` auto-sizes `nbuf_headers` to 2% of RAM (capped at `16384`).

---

## 4. FREEDOM, Privacy & Opt-In-by-Default Kernel Audit Table

Every code-signing (`CS_*`), AMFI, SIP (`CSR_*`), `MAP_JIT`, `MACF`, `task_for_pid`, telemetry/kdebug, and SSV/ROSV hook found in `Kernel/xnu/` is itemized below with its exact `file:line`, current behavior, and required FREEDOM surgical patch:

| # | Hook / Mechanism | Exact `file:line` | Current In-Tree Behavior | FREEDOM Verdict & Required Surgical Patch |
| :--- | :--- | :--- | :--- | :--- |
| **1** | **Library Validation (`arm64`)** | `config/MASTER.arm64.qemu_virt:59`, `bsd/kern/kern_cs.c:109, 124-129, 153, 189` | `MASTER.arm64.qemu_virt` enables `config_library_validation` -> `CONFIG_ENFORCE_LIBRARY_VALIDATION=1` -> forces `cs_library_val_enable = 1` and hides sysctl/boot-arg! | **MUST FIX (`P8-XNU-4`):** Remove `config_library_validation` from `MASTER.arm64.qemu_virt:59`; default `cs_library_val_enable = 0` in `kern_cs.c:109, 125`. |
| **2** | **System CS Enforcement (`dyld_shared_cache`)** | `bsd/kern/kern_cs.c:102, 118, 121` | `cs_system_enforcement_enable = 1` by default on both arches (requires signed `dyld_shared_cache`). | **MUST FIX (`P8-XNU-4`):** Default `cs_system_enforcement_enable = 0` (unless user explicitly opts in via boot-arg `eden_cs_enforce=1`). |
| **3** | **CS Kill Panic (`x86_64` DEV/DEBUG)** | `bsd/kern/kern_cs.c:164-166` | `panic_on_cs_killed = 1` on `MACH_ASSERT && __x86_64__`. | **MUST FIX (`P8-XNU-4`):** Default `panic_on_cs_killed = 0` on all configs/arches. |
| **4** | **`cs_invalid_page()`** | `bsd/kern/kern_cs.c:241-289` | **Already patched for FREEDOM** (`256-265`): clears `CS_VALID` for `csops` reporting, never sets `send_kill`, returns `0` (allows page). | **OK — Keep.** Add unit test gate verifying modified executable pages never `SIGKILL`. |
| **5** | **`vm_fault` CS Enforcement** | `osfmk/vm/vm_fault.c:2585-2587` | **Already patched** (`cs_enforcement_enabled = 0; //cs_process_enforcement(NULL);`). | **OK — Keep.** Clean up comment and gate behind `cs_process_enforcement` (default `0`). |
| **6** | **`arm64` W^X Unconditional Strip** | `osfmk/vm/vm_map.c:2257-2286` | `#if !CONFIG_EMBEDDED` omits `cs_process_enforcement` check on `arm64` (`config_embedded=1`), unconditionally stripping `VM_PROT_EXECUTE` on non-`MAP_JIT` `RWX` mappings! | **MUST FIX (`P8-XNU-4`):** Remove `#if !CONFIG_EMBEDDED` bypass so `arm64` checks `cs_process_enforcement(NULL)` (default `0`) identically to `amd64`. |
| **7** | **`MAP_JIT` Entitlement Check** | `bsd/kern/kern_mman.c:237-245, 320, 571-573` | Calls `mac_proc_check_map_anon` (`320`); with no AMFI policy loaded, returns `0` (allows `MAP_JIT` without `com.apple.security.cs.allow-jit`). | **OK — Verify.** Ensure no future MAC policy ever denies `MAP_JIT` for owner processes. |
| **8** | **`exec` CS Flags & `switch_protect`** | `bsd/kern/kern_exec.c:1066-1085, 6331-6333` | Propagates `CS_HARD \| CS_KILL \| CS_ENFORCEMENT \| CS_REQUIRE_LV \| CS_FORCED_LV \| CS_RUNTIME` from signed Mach-O headers and calls `vm_map_switch_protect(..., TRUE)`. | **MUST FIX (`P8-XNU-4`):** Mask off enforcement bits (`CS_HARD \| CS_KILL \| CS_ENFORCEMENT \| CS_REQUIRE_LV \| CS_FORCED_LV`) when `cs_process_enforcement_enable == 0`, and skip `vm_map_switch_protect` so signed macOS apps remain debuggable/modifiable by the owner. |
| **9** | **UBC CS Blob & `CS_KILL`** | `bsd/kern/ubc_subr.c:3465, 3492, 3925` | Calls `mac_vnode_check_signature` (no-op without AMFI) and sets `blob->csb_flags |= CS_KILL` if `cs_force_kill` is set. | **OK (Guard):** Ensure `cs_force_kill` remains `0` and `CS_KILL` is never forced on unsigned/ad-hoc blobs. |
| **10** | **SIP / `csr_check()`** | `bsd/kern/kern_csr.c:60-120` | **Partially patched for FREEDOM** (`69-89`): returns `CSR_VALID_FLAGS` / `0` when booter provides no `kBootArgsFlagCSRActiveConfig`, **but** if an `amd64` booter passes `kBootArgsFlagCSRActiveConfig` with `0`, SIP enforces `EPERM`! | **HARDEN (`P8-XNU-4`):** Default `csr_get_active_config` / `csr_check` to `CSR_VALID_FLAGS` (`0` = allow) unless user explicitly passes `eden_sip_enforce=1` boot-arg. |
| **11** | **`task_for_pid` / `task_inspect_for_pid` / `task_read_for_pid`** | `bsd/vm/vm_unix.c:710, 730-952, 971-1171` | `tfp_policy = KERN_TFP_POLICY_DEFAULT` (UNIX same-UID / root check via `task_for_pid_posix_check`); upcalls `taskgated` only if `tfpport != IPC_PORT_NULL`. | **OK — Verify.** Normal UNIX UID/root isolation intact; never require Apple `com.apple.system-task-ports` entitlement; never register a denying `taskgated` port by default. |
| **12** | **MACF (`Kernel/xnu/security/`)** | `security/mac_base.c`, `mac_process.c`, `mac_vfs.c`, `MASTER.*` | `CONFIG_MACF` is compiled in (required for ABI & `seatbelt`/opt-in sandboxing), with **zero** lockdown policies (no AMFI, no AppleMobileFileIntegrity, no Quarantine, no TCC/DataVault kernel policy) registered by default. | **OK — Keep `CONFIG_MACF` passive.** Zero built-in lockdown policies; all MAC hooks return `0` unless user explicitly loads an opt-in sandbox. |
| **13** | **ROSV / SSV Writable Root** | `config/MASTER:149`, `config/MASTER.x86_64:27`, `bsd/vfs/vfs_subr.c:1300-1350` | `MASTER:149` comments out `CONFIG_ROSV_STARTUP`, but `MASTER.x86_64:27` still references `config_rosv_startup` in `FILESYS_BASE`. | **MUST CLEAN (`P8-XNU-6`):** Remove `config_rosv_startup` from `MASTER.x86_64:27` so writable-root FREEDOM is permanent. |
| **14** | **Telemetry & `kdebug`** | `osfmk/kern/telemetry.c:89-99, 168-169, 403`; `bsd/kern/kdebug.c:325`; `MASTER.x86_64:23` | `kdebug_enable = 0` and `telemetry_active_tasks = 0` by default (good — zero passive collection), but `MASTER.x86_64:23` enables `config_32bit_telemetry`. | **MUST CLEAN (`P8-XNU-4`):** Remove `config_32bit_telemetry` from `MASTER.x86_64:23`; keep `kdebug_enable = 0` and `telemetry_active_tasks = 0` strictly opt-in. |

---

## 5. Recommended Phased Work Packages (`P8-XNU-1` .. `P8-XNU-6`)

All 6 work packages are **strictly file-disjoint** from each other and from `P8-KERN-1..5` (ACPI/PCI/GIC/APIC/IOMMU/Power/kxld), `P8-PERF-2` (`vm_compressor.c`, `kern_memorystatus.c`), `P8-RT-4` (`sys_ulock.c`), `P8-ABI-4` (`preadv`/`pwritev`/commpage/`csops`), and `fourk_pager`.

### `P8-XNU-1`: Mach IPC `mach_msg2_trap` (`-47`) & Modern `MPO_*` Port Flags
- **Owned Files:**
  - `Kernel/xnu/osfmk/kern/syscall_sw.c` (slot 47 entry only)
  - `Kernel/xnu/osfmk/mach/syscall_sw.h`, `Kernel/xnu/osfmk/mach/mach_traps.h`, `Kernel/xnu/osfmk/mach/message.h`, `Kernel/xnu/osfmk/mach/port.h`
  - `Kernel/xnu/osfmk/ipc/mach_msg.c`, `Kernel/xnu/osfmk/ipc/mach_port.c`
- **Scope:** Backport `mach_msg2_trap` (`-47`, 8-arg packed ABI, `MACH64_SEND_MSG`/`MACH64_RCV_MSG`/`MACH64_MSG_VECTOR`) from Apple OSS `xnu-8792` (`APSL-2.0`); add macOS 12–14 `MPO_*` flag compatibility in `mach_port_construct()`.
- **Dual-Arch Parity Gate (`arm64` HVF + `amd64` TCG):** Serial test binary invoking `mach_msg2_trap` (`-47`) directly for inline send/receive, OOL zero-copy descriptor transfer, and `MACH64_MSG_VECTOR` auxiliary data on both `arm64` and `amd64` with 0 panics.

### `P8-XNU-2`: `pthread_workqueue` Swift Concurrency Cooperative Pool (`WQOPS_QUEUE_REQTHREADS2`)
- **Owned Files:**
  - `Kernel/xnu/bsd/pthread/pthread_workqueue.c`
  - `Kernel/xnu/bsd/pthread/workqueue_internal.h`, `Kernel/xnu/bsd/pthread/workqueue_syscalls.h`
- **Scope:** Backport `WORKQ_FEATURE_COOPERATIVE`, `WQOPS_QUEUE_REQTHREADS2` / cooperative request handling, and `ncpu`-bounded cooperative thread pool accounting from Apple OSS `xnu-8019`/`xnu-8792`.
- **Dual-Arch Parity Gate (`arm64` HVF + `amd64` TCG):** Serial stress test spawning cooperative workqueue requests across QoS classes (`USER_INTERACTIVE`..`BACKGROUND`) verifying active cooperative threads stay bounded to `ncpu` and QoS overrides propagate cleanly on both arches.

### `P8-XNU-3`: Unprivileged `os_workgroup` (`work_interval_ctl`) & `sched_clutch` Evaluation
- **Owned Files:**
  - `Kernel/xnu/bsd/kern/sys_work_interval.c`, `Kernel/xnu/bsd/sys/work_interval.h`
  - `Kernel/xnu/osfmk/kern/work_interval.c`, `Kernel/xnu/osfmk/kern/work_interval.h`
  - `Kernel/xnu/osfmk/kern/sched_prim.h` (if `CONFIG_SCHED_CLUTCH` enabled per Director decision)
- **Scope:** Backport `WORK_INTERVAL_FLAG_UNRESTRICTED` (`0x4`), `WORK_INTERVAL_FLAG_FINISH_AT_DEADLINE` (`0x8`), `WORK_INTERVAL_FLAG_ENABLE_AUTO_JOIN` (`0x20`), and `WORK_INTERVAL_OPERATION_GET_FLAGS` (`0x6`) so unprivileged `coreaudiod`/Metal/UI apps can create/join `os_workgroup_t` without `PRIV_WORK_INTERVAL`. Optionally enable `CONFIG_SCHED_CLUTCH` on both arches.
- **Dual-Arch Parity Gate (`arm64` HVF + `amd64` TCG):** Unprivileged test process creates/joins/notifies a `WORK_INTERVAL_TYPE_COREAUDIO` workgroup + `THREAD_TIME_CONSTRAINT_POLICY` RT thread meeting `< 15 ms` deadline wakeup targets under CPU load on both arches.

### `P8-XNU-4`: XNU FREEDOM Floor & `arm64` `MAP_JIT` / W^X Parity Cleanup
- **Owned Files:**
  - `Kernel/xnu/bsd/kern/kern_cs.c`, `Kernel/xnu/bsd/kern/kern_csr.c`
  - `Kernel/xnu/bsd/kern/kern_exec.c` (CS flag propagation & `vm_map_switch_protect` lines only)
  - `Kernel/xnu/osfmk/vm/vm_map.c` (`#if !CONFIG_EMBEDDED` W^X check at `2257-2286` only)
  - `Kernel/xnu/config/MASTER.arm64.qemu_virt` (`config_library_validation` removal; coordinate with `P8-XNU-6` for `FILESYS_BASE`)
  - `Kernel/xnu/config/MASTER.x86_64` (`config_32bit_telemetry` removal; coordinate with `P8-XNU-6` for `config_rosv_startup`)
- **Scope:** Execute all **MUST FIX** & **HARDEN** items from Section 4 (items #1, #2, #3, #6, #8, #10, #14).
- **Dual-Arch Parity Gate (`arm64` HVF + `amd64` TCG):** Serial FREEDOM verification suite on both arches confirming: (a) unsigned & modified Mach-O binaries + unsigned dylibs load and execute with 0 `SIGKILL`; (b) both `MAP_JIT` and plain `PROT_READ|PROT_WRITE|PROT_EXEC` anon `mmap` succeed on `arm64` and `amd64`; (c) `csr_check(CSR_VALID_FLAGS) == 0`; (d) same-UID `task_for_pid` succeeds; (e) `kdebug_enable == 0` and `telemetry_active_tasks == 0` at idle boot.

### `P8-XNU-5`: `shared_region_map_and_slide_2_np` (Syscall `536`) for Split `dyld_shared_cache`
- **Dependencies:** Coordinates with `P8-RT-1` (`dyld` shared cache) and `P8-PERF-4` (`build_dyld_shared_cache.sh`).
- **Owned Files:**
  - `Kernel/xnu/bsd/kern/syscalls.master` (slot `536` only)
  - `Kernel/xnu/bsd/vm/vm_unix.c` (`shared_region_map_and_slide_2_np` addition)
  - `Kernel/xnu/osfmk/vm/vm_shared_region.c` (multi-file subcache mapping + strict slide chain bounds validation)
- **Scope:** Backport syscall `536` (`shared_region_map_and_slide_2_np`) from Apple OSS `xnu-8019`/`xnu-8792` (`APSL-2.0`), preserving strict per-step page bounds checks in all slide walkers.
- **Dual-Arch Parity Gate (`arm64` HVF + `amd64` TCG):** Test binary maps a 4-mapping + 2-subcache synthetic shared region via syscall `536` and verifies read/execute/slide integrity on both arches.

### `P8-XNU-6`: In-Tree `tmpfs` & Dual-Arch VFS Config Parity (Writable-Root FREEDOM)
- **Owned Files:**
  - `Kernel/xnu/bsd/miscfs/tmpfs/` (new directory backported from Apple OSS `xnu-8019+`, `APSL-2.0`)
  - `Kernel/xnu/bsd/vfs/vfs_conf.c` (`tmpfs` registration)
  - `Kernel/xnu/config/MASTER`, `MASTER.arm64.qemu_virt`, `MASTER.x86_64` (`tmpfs`, `config_volfs`, `nullfs`, `config_firmlinks` parity; remove `config_rosv_startup` from `MASTER.x86_64`)
- **Scope:** Backport Apple OSS `tmpfs`, align `arm64` and `amd64` VFS feature sets, and permanently remove `config_rosv_startup`.
- **Dual-Arch Parity Gate (`arm64` HVF + `amd64` TCG):** Mount `tmpfs` at `/tmp`, run `mmap`+`write`+`ftruncate`+`F_FULLFSYNC` UBC coherency + `SQLite3` WAL + `renameatx_np(RENAME_SWAP)` + writable `/System` touch tests on both arches.

---

## 6. Key Risks & Open Architectural Decisions for the Director

1. **Scheduler Selection (`P8-XNU-3`): `sched_dualq` (current) vs. `sched_clutch` (in-tree, disabled).**
   - *Recommendation:* Keep `sched_dualq` as the stable Phase 8 bring-up baseline while enabling `CONFIG_SCHED_CLUTCH` behind a testable build/boot-arg path, then promote `sched_clutch` to default once `SkyLightServer` 60Hz/120Hz + `coreaudiod` `< 15 ms` benchmarks verify zero regressions on both `arm64` HVF and `amd64` TCG.
2. **Legacy `arm64` Non-`MAP_JIT` `RWX` Policy (`P8-XNU-4`):**
   - *Recommendation:* Remove the `#if !CONFIG_EMBEDDED` bypass in `osfmk/vm/vm_map.c:2259` so `arm64` matches `amd64` FREEDOM behavior (allowing both `MAP_JIT` and legacy `PROT_WRITE|PROT_EXECUTE` when `cs_process_enforcement_enable == 0`), while still honoring `MAP_JIT` + `APRR` on Apple Silicon hardware where present.
3. **`MASTER.arm64.qemu_virt` `xsmall` / `config_embedded` Long-Term Parity:**
   - *Note:* Several subtle `arm64` divergences (`config_library_validation`, `vm_map.c` W^X, missing `volfs`/`nullfs`/`firmlinks`, `MAP_32BIT` returning `ENOMEM` at `kern_mman.c:586-589`) stem from `MASTER.arm64.qemu_virt` inheriting iOS `config_embedded`! Long-term, EdenOS should evaluate migrating `arm64` to a desktop `medium` non-embedded profile (`macOS arm64` style, as Apple did in `xnu-7195` Big Sur for Apple Silicon Macs).
4. **Execution Priority Order:**
   - **Wave 1 (Immediate High-Impact):** `P8-XNU-4` (FREEDOM Floor & `arm64` W^X fix) + `P8-XNU-1` (`mach_msg2_trap` `-47`).
   - **Wave 2 (Runtime & Audio/Desktop):** `P8-XNU-2` (Swift Cooperative Pool) + `P8-XNU-3` (Unprivileged `os_workgroup`).
   - **Wave 3 (Shared Cache & VFS):** `P8-XNU-5` (`shared_region_map_and_slide_2_np` `536`) + `P8-XNU-6` (`tmpfs` & VFS parity).

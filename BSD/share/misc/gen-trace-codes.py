#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Generate BSD/share/misc/trace.codes from XNU kdebug.h + syscalls.master.
# Format (compatible with macOS /usr/share/misc/trace.codes):
#   <hex_eventid> <name>
# where hex_eventid is (class << 24) | (subclass << 16) | (code << 2) (low 2 func bits = 0).

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../.."))
KDEBUG_H = os.path.join(ROOT, "Kernel/xnu/bsd/sys/kdebug.h")
SYSCALLS_MASTER = os.path.join(ROOT, "Kernel/xnu/bsd/kern/syscalls.master")
OUT_PATH = os.path.join(ROOT, "BSD/share/misc/trace.codes")


def eventid(cls, sub, code):
    return ((cls & 0xFF) << 24) | ((sub & 0xFF) << 16) | ((code & 0x3FFF) << 2)


def parse_kdebug_h(path):
    """Extract numeric #define constants from kdebug.h."""
    consts = {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.match(r"^\s*#define\s+([A-Za-z_][A-Za-z0-9_]*)\s+\(?\s*(0x[0-9a-fA-F]+|\d+)[uUlL]*\s*\)?", line)
            if m:
                name, val = m.group(1), m.group(2)
                consts[name] = int(val, 0)
    return consts


def parse_syscalls_master(path):
    """Extract (num, name) pairs from syscalls.master."""
    syscalls = {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.match(r"^\s*(\d+)\s+\S+\s+\S+\s+\{[^}]*\b([A-Za-z_][A-Za-z0-9_]*)\s*\(", line)
            if m:
                num = int(m.group(1))
                name = m.group(2)
                if num not in syscalls or syscalls[num] in ("nosys", "enosys"):
                    syscalls[num] = name
    return syscalls


def build_entries(consts, syscalls):
    entries = {}

    def add(cls, sub, code, name):
        eid = eventid(cls, sub, code)
        if eid not in entries:
            entries[eid] = name

    DBG_MACH = consts.get("DBG_MACH", 1)
    DBG_NETWORK = consts.get("DBG_NETWORK", 2)
    DBG_FSYSTEM = consts.get("DBG_FSYSTEM", 3)
    DBG_BSD = consts.get("DBG_BSD", 4)
    DBG_IOKIT = consts.get("DBG_IOKIT", 5)
    DBG_TRACE = consts.get("DBG_TRACE", 7)
    DBG_DYLD = consts.get("DBG_DYLD", 31)
    DBG_APPS = consts.get("DBG_APPS", 33)

    # 1. DBG_MACH subclasses and known codes
    mach_subclasses = [
        ("DBG_MACH_EXCP_KTRAP_x86", "MACH_EXCP_KTRAP_x86"),
        ("DBG_MACH_EXCP_DFLT", "MACH_EXCP_DFLT"),
        ("DBG_MACH_EXCP_IFLT", "MACH_EXCP_IFLT"),
        ("DBG_MACH_EXCP_INTR", "MACH_EXCP_INTR"),
        ("DBG_MACH_EXCP_ALNG", "MACH_EXCP_ALNG"),
        ("DBG_MACH_EXCP_UTRAP_x86", "MACH_EXCP_UTRAP_x86"),
        ("DBG_MACH_EXCP_FP", "MACH_EXCP_FP"),
        ("DBG_MACH_EXCP_DECI", "MACH_EXCP_DECI"),
        ("DBG_MACH_SIGNPOST", "MACH_SIGNPOST"),
        ("DBG_MACH_EXCP_SC", "MACH_EXCP_SC"),
        ("DBG_MACH_EXCP_TRACE", "MACH_EXCP_TRACE"),
        ("DBG_MACH_EXCP_EMUL", "MACH_EXCP_EMUL"),
        ("DBG_MACH_IHDLR", "MACH_IHDLR"),
        ("DBG_MACH_IPC", "MACH_IPC"),
        ("DBG_MACH_RESOURCE", "MACH_RESOURCE"),
        ("DBG_MACH_VM", "MACH_VM"),
        ("DBG_MACH_LEAKS", "MACH_LEAKS"),
        ("DBG_MACH_SCHED", "MACH_SCHED"),
        ("DBG_MACH_LOCKS", "MACH_LOCKS"),
        ("DBG_MACH_PMAP", "MACH_PMAP"),
        ("DBG_MACH_CLOCK", "MACH_CLOCK"),
        ("DBG_MACH_MP", "MACH_MP"),
        ("DBG_MACH_VM_PRESSURE", "MACH_VM_PRESSURE"),
        ("DBG_MACH_STACKSHOT", "MACH_STACKSHOT"),
        ("DBG_MACH_SFI", "MACH_SFI"),
        ("DBG_MACH_ENERGY_PERF", "MACH_ENERGY_PERF"),
        ("DBG_MACH_SYSDIAGNOSE", "MACH_SYSDIAGNOSE"),
        ("DBG_MACH_ZALLOC", "MACH_ZALLOC"),
        ("DBG_MACH_THREAD_GROUP", "MACH_THREAD_GROUP"),
        ("DBG_MACH_COALITION", "MACH_COALITION"),
        ("DBG_MACH_SHAREDREGION", "MACH_SHAREDREGION"),
        ("DBG_MACH_SCHED_CLUTCH", "MACH_SCHED_CLUTCH"),
        ("DBG_MACH_IO", "MACH_IO"),
    ]
    for macro, label in mach_subclasses:
        if macro in consts:
            add(DBG_MACH, consts[macro], 0, label)

    # DBG_MACH_EXCP_INTR codes
    sub_intr = consts.get("DBG_MACH_EXCP_INTR", 0x05)
    for k in ("DBG_INTR_TYPE_UNKNOWN", "DBG_INTR_TYPE_IPI", "DBG_INTR_TYPE_TIMER",
              "DBG_INTR_TYPE_OTHER", "DBG_INTR_TYPE_PMI"):
        if k in consts:
            add(DBG_MACH, sub_intr, consts[k], k)

    # DBG_MACH_SCHED codes
    sub_sched = consts.get("DBG_MACH_SCHED", 0x40)
    for k, v in consts.items():
        if k.startswith("MACH_") and not k.startswith(("MACH_IPC_", "MACH_TASK_",
            "MACH_THREAD_", "MACH_COALITION_", "MACH_EPOCH_", "MACH_BRIDGE_",
            "MACH_MULTIQ_", "MACH_SCHED_CLUTCH_")):
            add(DBG_MACH, sub_sched, v, k)

    # DBG_MACH_VM codes
    sub_vm = consts.get("DBG_MACH_VM", 0x30)
    vm_codes = [
        (0, "VM_fault"),
        (1, "VM_zero_fill_fault"),
        (2, "VM_pagein_fault"),
        (3, "VM_cow_fault"),
        (4, "VM_cache_hit_fault"),
        (5, "VM_nzf_page_fault"),
        (6, "VM_guard_fault"),
        (7, "VM_pageinv_fault"),
        (8, "VM_pageind_fault"),
        (9, "VM_compressor_fault"),
        (10, "VM_compressor_swapin_fault"),
    ]
    for code, label in vm_codes:
        add(DBG_MACH, sub_vm, code, label)

    # DBG_MACH_IPC codes
    sub_ipc = consts.get("DBG_MACH_IPC", 0x20)
    for k, v in consts.items():
        if k.startswith(("MACH_TASK_", "MACH_THREAD_SET_VOUCHER", "MACH_IPC_")):
            add(DBG_MACH, sub_ipc, v, k)

    # DBG_MACH_PMAP codes
    sub_pmap = consts.get("DBG_MACH_PMAP", 0x70)
    for k, v in consts.items():
        if k.startswith("PMAP__"):
            add(DBG_MACH, sub_pmap, v, k)

    # DBG_MACH_EXCP_SC common Mach traps
    sub_msc = consts.get("DBG_MACH_EXCP_SC", 0x0C)
    mach_traps = {
        10: "mach_trap_kernelrpc_mach_vm_allocate",
        12: "mach_trap_kernelrpc_mach_vm_deallocate",
        14: "mach_trap_kernelrpc_mach_vm_protect",
        15: "mach_trap_kernelrpc_mach_vm_map",
        16: "mach_trap_kernelrpc_mach_port_allocate",
        18: "mach_trap_kernelrpc_mach_port_deallocate",
        19: "mach_trap_kernelrpc_mach_port_mod_refs",
        26: "mach_trap_mach_reply_port",
        27: "mach_trap_thread_self_trap",
        28: "mach_trap_task_self_trap",
        29: "mach_trap_host_self_trap",
        31: "mach_trap_mach_msg_trap",
        32: "mach_trap_mach_msg_overwrite_trap",
        33: "mach_trap_semaphore_signal_trap",
        36: "mach_trap_semaphore_wait_trap",
        38: "mach_trap_semaphore_timedwait_trap",
        43: "mach_trap_mach_generate_activity_id",
        44: "mach_trap_task_name_for_pid",
        45: "mach_trap_task_for_pid",
        46: "mach_trap_pid_for_task",
        59: "mach_trap_swtch_pri",
        60: "mach_trap_swtch",
        61: "mach_trap_thread_switch",
        62: "mach_trap_clock_sleep_trap",
        89: "mach_trap_mach_timebase_info",
        90: "mach_trap_mach_wait_until",
        91: "mach_trap_mk_timer_create",
        92: "mach_trap_mk_timer_destroy",
        93: "mach_trap_mk_timer_arm",
        94: "mach_trap_mk_timer_cancel",
    }
    for num, label in mach_traps.items():
        add(DBG_MACH, sub_msc, num, label)

    # 2. DBG_NETWORK subclasses
    for k, v in consts.items():
        if k.startswith("DBG_NET"):
            add(DBG_NETWORK, v, 0, k)

    # 3. DBG_FSYSTEM subclasses & common VFS/FS codes
    fs_subclasses = [
        ("DBG_FSRW", "FS_RW"),
        ("DBG_DKRW", "DK_RW"),
        ("DBG_FSVN", "FS_VN"),
        ("DBG_FSLOOOKUP", "FS_LOOKUP"),
        ("DBG_JOURNAL", "FS_JOURNAL"),
        ("DBG_IOCTL", "FS_IOCTL"),
        ("DBG_BOOTCACHE", "FS_BOOTCACHE"),
        ("DBG_HFS", "FS_HFS"),
        ("DBG_APFS", "FS_APFS"),
        ("DBG_SMB", "FS_SMB"),
        ("DBG_MOUNT", "FS_MOUNT"),
        ("DBG_EXFAT", "FS_EXFAT"),
        ("DBG_MSDOS", "FS_MSDOS"),
        ("DBG_THROTTLE", "FS_THROTTLE"),
        ("DBG_DECMP", "FS_DECMP"),
        ("DBG_VFS", "FS_VFS"),
        ("DBG_LIVEFS", "FS_LIVEFS"),
    ]
    for macro, label in fs_subclasses:
        if macro in consts:
            add(DBG_FSYSTEM, consts[macro], 0, label)

    sub_fsrw = consts.get("DBG_FSRW", 0x1)
    fsrw_codes = [
        (36, "VFS_LOOKUP"),
        (39, "VFS_LOOKUP_DONE"),
        (1, "VFS_READ"),
        (2, "VFS_WRITE"),
        (3, "VFS_OPEN"),
        (4, "VFS_CLOSE"),
        (5, "VFS_STAT"),
        (6, "VFS_FSYNC"),
        (7, "VFS_IOCTL"),
        (8, "VFS_UNLINK"),
        (9, "VFS_RENAME"),
        (10, "VFS_MKDIR"),
        (11, "VFS_RMDIR"),
        (12, "VFS_GETATTR"),
        (13, "VFS_SETATTR"),
        (14, "VFS_READDIR"),
    ]
    for code, label in fsrw_codes:
        add(DBG_FSYSTEM, sub_fsrw, code, label)

    sub_dkrw = consts.get("DBG_DKRW", 0x2)
    dkrw_codes = [
        (0x00, "DKIO_WRITE"),
        (0x01, "DKIO_WRITE_DONE"),
        (0x02, "DKIO_READ"),
        (0x03, "DKIO_READ_DONE"),
        (0x04, "DKIO_WRITE_ASYNC"),
        (0x06, "DKIO_READ_ASYNC"),
        (0x08, "DKIO_WRITE_META"),
        (0x0A, "DKIO_READ_META"),
        (0x10, "DKIO_WRITE_PAGING"),
        (0x12, "DKIO_READ_PAGING"),
    ]
    for code, label in dkrw_codes:
        add(DBG_FSYSTEM, sub_dkrw, code, label)

    # 4. DBG_BSD subclasses, proc/memstat/kevent codes, and ALL syscalls from syscalls.master
    for k, v in consts.items():
        if k.startswith("DBG_BSD_"):
            add(DBG_BSD, v, 0, k)
    sub_bsd_proc = consts.get("DBG_BSD_PROC", 0x01)
    for k, v in consts.items():
        if k.startswith("BSD_PROC_"):
            add(DBG_BSD, sub_bsd_proc, v, k)
    sub_bsd_ms = consts.get("DBG_BSD_MEMSTAT", 0x02)
    for k, v in consts.items():
        if k.startswith("BSD_MEMSTAT_"):
            add(DBG_BSD, sub_bsd_ms, v, k)
    sub_bsd_kq = consts.get("DBG_BSD_KEVENT", 0x03)
    for k, v in consts.items():
        if k.startswith("BSD_KEVENT_"):
            add(DBG_BSD, sub_bsd_kq, v, k)

    sub_bsc = consts.get("DBG_BSD_EXCP_SC", 0x0C)
    for num, name in sorted(syscalls.items()):
        add(DBG_BSD, sub_bsc, num, f"BSC_{name}")

    # 5. DBG_IOKIT subclasses
    for k, v in consts.items():
        if k.startswith("DBG_IO") and k not in ("DBG_IOKIT", "DBG_IOCTL", "DBG_IOPOINTING", "DBG_IODISK"):
            add(DBG_IOKIT, v, 0, k)

    # 6. DBG_TRACE events
    trace_codes = [
        (0, 1, "TRACE_DATA_NEWTHREAD"),
        (0, 2, "TRACE_DATA_EXEC"),
        (0, 3, "TRACE_DATA_THREAD_TERMINATE"),
        (0, 4, "TRACE_DATA_THREAD_TERMINATE_PID"),
        (1, 0, "TRACE_STRING_GLOBAL"),
        (1, 1, "TRACE_STRING_NEWTHREAD"),
        (1, 2, "TRACE_STRING_EXEC"),
        (1, 3, "TRACE_STRING_PROC_EXIT"),
        (1, 4, "TRACE_STRING_THREADNAME"),
        (1, 5, "TRACE_STRING_THREADNAME_PREV"),
        (2, 0, "TRACE_PANIC"),
        (2, 1, "TRACE_TIMESTAMPS"),
        (2, 2, "TRACE_LOST_EVENTS"),
        (2, 3, "TRACE_WRITING_EVENTS"),
        (2, 4, "TRACE_INFO_STRING"),
        (2, 5, "TRACE_RETROGRADE_EVENTS"),
    ]
    for sub, code, label in trace_codes:
        add(DBG_TRACE, sub, code, label)

    # 7. DBG_DYLD codes
    sub_dyld = consts.get("DBG_DYLD_UUID", 5)
    for k, v in consts.items():
        if k.startswith("DBG_DYLD_UUID_"):
            add(DBG_DYLD, sub_dyld, v, k)

    # 8. DBG_APPS subclasses
    for k, v in consts.items():
        if k.startswith("DBG_APP_"):
            add(DBG_APPS, v, 0, k)

    return entries


def main():
    consts = parse_kdebug_h(KDEBUG_H)
    syscalls = parse_syscalls_master(SYSCALLS_MASTER)
    entries = build_entries(consts, syscalls)
    os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
    with open(OUT_PATH, "w", encoding="utf-8") as f:
        f.write("# SPDX-License-Identifier: MPL-2.0\n")
        f.write("# EdenOS /usr/share/misc/trace.codes\n")
        f.write("# Generated from Kernel/xnu/bsd/sys/kdebug.h and Kernel/xnu/bsd/kern/syscalls.master\n")
        for eid in sorted(entries.keys()):
            f.write(f"0x{eid:08x}\t{entries[eid]}\n")
    print(f"Generated {len(entries)} trace codes -> {OUT_PATH}")


if __name__ == "__main__":
    main()

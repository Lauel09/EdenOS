// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Vali0004. From PureDarwin/xnu-loader, see ../LICENSE.
#ifndef JUMP_H
#define JUMP_H

#include "common.h"

#if defined(XNU_LOADER_EDENOS)
// built as a PE image, so the assembly's SysV registers have to be asked for
#define PD_SYSV __attribute__((sysv_abi))
#else
#define PD_SYSV
#endif

VOID PD_SYSV jump_to_xnu(VOID *entry, UINT64 boot_args_phys, VOID *stack_top) __attribute__((noreturn));

#if defined(__riscv)
// s-mode with satp = 0 and interrupts off, a0 = physical boot_args, a1 = boot hart id
VOID riscv64_jump_to_xnu(UINT64 entry_phys, UINT64 boot_args_phys, UINT64 hartid)
    __attribute__((noreturn));
#endif

#if defined(PD_ARCH_X86)
// switch to `new_sp` and call fn(arg), to leave the firmware stack before low memory is overwritten
VOID PD_SYSV pd_call_on_stack(VOID *new_sp, VOID (PD_SYSV *fn)(VOID *), VOID *arg)
    __attribute__((noreturn));
#endif

#endif
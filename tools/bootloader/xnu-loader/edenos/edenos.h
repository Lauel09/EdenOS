// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// EdenOS additions to PureDarwin's xnu-loader: our ESP layout, booter kexts, the
// rd=md0 RAM disk inside boot_args.ksize, and \ravyn\loader.log.
#ifndef EDENOS_LOADER_H
#define EDENOS_LOADER_H

#include "common.h"

// the same files EdenBoot reads, so one stick layout serves both loaders
#define EDEN_KERNEL_PATH L"\\System\\Library\\Kernels\\kernel"

VOID eden_log_put16(CONST CHAR16 *s);
VOID eden_log_memmap(AppContext *ctx);
VOID eden_log_flush(AppContext *ctx);

// built-in arguments plus \boot-args
VOID eden_read_cmdline(AppContext *ctx, CONST CHAR8 **cmdline, BOOLEAN *owned);

// \System\Library\Extensions (unless the kernel is a collection) and \ravyn\root.img,
// read into one region above the boot-info block
EFI_STATUS eden_stage_booter(AppContext *ctx, BOOLEAN with_kexts);

// log every memory-map descriptor that overlaps [start, end)
VOID eden_log_conflicts(AppContext *ctx, UINT64 start, UINT64 end);

// whether the post-ExitBootServices copy of the kernel to [dst, dst+len) is safe: the
// firmware calls the range free memory and it holds nothing the copy still needs
EFI_STATUS eden_check_kernel_dst(AppContext *ctx, UINT64 dst, UINT64 len, UINT64 staging,
                                 UINT64 staging_len, UINT64 stack, UINT64 stack_len);

// VendorTable of a configuration table entry, 0 if absent
UINT64 eden_config_table(AppContext *ctx, CONST EFI_GUID *guid);

#endif

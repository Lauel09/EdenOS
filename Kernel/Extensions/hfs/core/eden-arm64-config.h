/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

#ifndef _ravyn_arm64_config_
#define _ravyn_arm64_config_
/* arm64 only (force-included by hfs/Makefile after kext-config.h):
 * the BCM2837 kernel config has no quota option
 * (Kernel/xnu/config/MASTER.arm64.bcm2837 FILESYS_BASE), so pair this
 * hfs with the quota-less kernel, as iOS does (kext-config.h QUOTA=0).
 * Also pre-include hfs_encodings.h with TARGET_OS_IPHONE temporarily
 * 0: its declarations are guarded by #if !TARGET_OS_IPHONE, which the
 * eden-arm64-embedded.h shim (padding 0) would hide; its include
 * guard then makes hfs.h's later inclusion a no-op. */
#undef QUOTA
#define QUOTA 0
#undef TARGET_OS_IPHONE
#define TARGET_OS_IPHONE 0
#include "../hfs_encodings/hfs_encodings.h"
#undef TARGET_OS_IPHONE
#define TARGET_OS_IPHONE 1
#endif /* _ravyn_arm64_config_ */

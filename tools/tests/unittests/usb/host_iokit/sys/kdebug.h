// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_SYS_KDEBUG_H
#define _HOST_SYS_KDEBUG_H
#define KERNEL_DEBUG_CONSTANT(x, a, b, c, d, e)                                                    \
    do {                                                                                           \
    } while (0)
#define KERNEL_DEBUG(x, a, b, c, d, e)                                                             \
    do {                                                                                           \
    } while (0)
#define KDBG_CODE(c, s, code) (0)
#define DBG_FUNC_START 0x1
#define DBG_FUNC_END 0x2
#define DBG_FUNC_NONE 0x0
#endif

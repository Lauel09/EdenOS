/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Host types for the OpenBSD I2C bus code, and the check every transfer passes. */
#ifndef EDEN_I2C_OS_H
#define EDEN_I2C_OS_H

#include <stddef.h>
#include <stdint.h>

/* 7-bit address, and something to send or a place to receive */
static inline int
eden_i2c_args_ok(uint32_t addr, const void *cmd, size_t cmdlen, const void *buf, size_t len)
{
    if (addr > 0x7f || (cmdlen == 0 && len == 0))
        return 0;
    if ((cmdlen != 0 && cmd == NULL) || (len != 0 && buf == NULL))
        return 0;
    return cmdlen <= 0x10000 && len <= 0x10000;
}

#endif

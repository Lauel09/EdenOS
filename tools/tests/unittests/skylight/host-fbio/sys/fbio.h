/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Minimal EdenOS sys/fbio.h for host builds of SkyLight.c on macOS.
 */
#ifndef _SYS_FBIO_H_
#define _SYS_FBIO_H_

#include <stdint.h>

struct fbtype {
    int32_t fb_type;
    int32_t fb_width;
    int32_t fb_height;
    int32_t fb_depth;
    int32_t fb_cmsize;
    int32_t fb_size;
    int32_t fb_widthbytes;
};

#define FBIOGTYPE 0
#define FBIO_GETLINEWIDTH 1

#endif

/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * virtio_blk gives the status byte its own descriptor. A data buffer that ends
 * on the page boundary where the status byte starts must not be joined to it:
 * the device then gets a chain with no readable or no writable part.
 */
#include "IOVirtIOCompat.h"

int printf(const char *, ...) __asm__("_printf");

int main(void) {
    struct sglist_seg segs[4];
    struct sglist sg = {segs, 0, 4};

    sglist_append_phys(&sg, 0x541bc000, 16);     /* header */
    sglist_append_phys(&sg, 0x541fe000, 0x2000); /* data */
    sglist_append_phys(&sg, 0x54200000, 1);      /* status */

    int ok = sg.sg_nseg == 3 && segs[1].ss_len == 0x2000 && segs[2].ss_paddr == 0x54200000 &&
             segs[2].ss_len == 1;
    printf("CHECK virtio_sglist_status_descriptor: %d (%d segments)\n", ok, sg.sg_nseg);
    return ok ? 0 : 1;
}

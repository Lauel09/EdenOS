/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * virtio_blk gives the status byte its own descriptor. A data buffer that ends
 * on the page boundary where the status byte starts must not be joined to it:
 * the device then gets a chain with no readable or no writable part.
 *
 * Loading a bio is on the path of every read and write, so it must not allocate.
 */
#include "IOVirtIOCompat.h"
#include "IOVirtIOBridge.h"

int printf(const char *, ...) __asm__("_printf");
void *host_malloc(size_t) __asm__("_malloc");
void host_free(void *) __asm__("_free");

static int allocations;

void *eden_io_alloc(size_t size, int zero) {
    (void)zero;
    allocations++;
    return host_malloc(size);
}

void eden_io_free_mem(void *ptr, size_t size) {
    (void)size;
    host_free(ptr);
}

void eden_io_barrier(void) {}
void eden_io_dma_free(void *handle) {
    (void)handle;
}

int eden_io_mem_segments(void *mem, uint64_t offset, size_t len, struct eden_io_seg *segs,
                         int maxsegs, int *out_segs) {
    (void)mem;
    (void)offset;
    if (maxsegs < 2)
        return 1;
    segs[0].addr = 0x1000;
    segs[0].len = len / 2;
    segs[1].addr = 0x8000;
    segs[1].len = len - len / 2;
    *out_segs = 2;
    return 0;
}

int eden_io_va_segments(const void *vaddr, size_t len, struct eden_io_seg *segs, int maxsegs,
                        int *out_segs) {
    return eden_io_mem_segments((void *)vaddr, 0, len, segs, maxsegs, out_segs);
}

static int loaded;

static void loaded_cb(void *arg, bus_dma_segment_t *segs, int nsegs, int error) {
    (void)arg;
    loaded = !error && nsegs == 2 && segs[0].ds_addr == 0x1000 && segs[1].ds_addr == 0x8000 &&
             segs[0].ds_len + segs[1].ds_len == 0x2000;
}

static int check_load_bio(void) {
    bus_dma_tag_t tag;
    bus_dmamap_t map;
    struct bio bp = {0};
    static char mem;

    if (bus_dma_tag_create(NULL, 1, 0, BUS_SPACE_MAXADDR, BUS_SPACE_MAXADDR, NULL, NULL, 0x20000,
                           33, 0x20000, 0, NULL, NULL, &tag) ||
        bus_dmamap_create(tag, 0, &map))
        return 0;
    bp.bio_mem = &mem;
    bp.bio_bcount = 0x2000;
    int before = allocations;
    int err = bus_dmamap_load_bio(tag, map, &bp, loaded_cb, NULL, BUS_DMA_NOWAIT);
    int used = allocations - before;
    bus_dmamap_destroy(tag, map);
    bus_dma_tag_destroy(tag);
    printf("CHECK virtio_dmamap_load_bio: %d (%d allocations)\n", !err && loaded && !used, used);
    return !err && loaded && !used;
}

int main(void) {
    struct sglist_seg segs[4];
    struct sglist sg = {segs, 0, 4};

    sglist_append_phys(&sg, 0x541bc000, 16);     /* header */
    sglist_append_phys(&sg, 0x541fe000, 0x2000); /* data */
    sglist_append_phys(&sg, 0x54200000, 1);      /* status */

    int ok = sg.sg_nseg == 3 && segs[1].ss_len == 0x2000 && segs[2].ss_paddr == 0x54200000 &&
             segs[2].ss_len == 1;
    printf("CHECK virtio_sglist_status_descriptor: %d (%d segments)\n", ok, sg.sg_nseg);
    ok &= check_load_bio();
    return ok ? 0 : 1;
}

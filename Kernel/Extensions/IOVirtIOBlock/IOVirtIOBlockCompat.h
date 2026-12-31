/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * C bridge between the FreeBSD virtio_blk driver and the IOKit disk nub.
 */
#ifndef _IOVIRTIO_BLOCK_COMPAT_H
#define _IOVIRTIO_BLOCK_COMPAT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct eden_block_io;
typedef void (*eden_block_io_done)(void *ctx, int error,
    struct eden_block_io *io);

struct eden_block_io *eden_block_io_alloc(void);
void eden_block_io_free(struct eden_block_io *io);
void eden_block_io_submit(struct eden_block_io *io, void *disk, int cmd,
    uint64_t byte_offset, uint64_t byte_len, void *mem,
    eden_block_io_done done, void *ctx);

#define EDEN_BLOCK_READ 1
#define EDEN_BLOCK_WRITE 2
#define EDEN_BLOCK_DELETE 3
#define EDEN_BLOCK_FLUSH 5

void *eden_block_get_disk(void *child);
int eden_block_reset_device(void *child);
void eden_block_poll(void *child);
int eden_block_queue_size(void *child);
int eden_block_slot_count(void *child);

uint64_t eden_block_disk_media_size(void *disk);
uint32_t eden_block_disk_sector_size(void *disk);
uint64_t eden_block_disk_max_size(void *disk);
uint32_t eden_block_disk_flags(void *disk);
uint64_t eden_block_disk_delmax_size(void *disk);
uint32_t eden_block_disk_max_segs(void *disk);

#ifdef __cplusplus
}
#endif
#endif

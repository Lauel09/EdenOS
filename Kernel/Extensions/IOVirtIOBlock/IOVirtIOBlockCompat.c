/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * GEOM disk/bio compatibility glue for the ported FreeBSD virtio_blk driver.
 */
#include "IOVirtIOCompat.h"
#include "IOVirtIOBlockCompat.h"
#include "IOVirtIOFreeBSD.h"

#include <dev/virtio/virtio.h>
#include <dev/virtio/block/virtio_blk.h>

int hz = 1000;

extern struct disk *vtblk_get_disk(device_t dev);
extern driver_t *__eden_driver_virtio_blk_virtio_pci;
extern int vtblk_reset_device(device_t dev);
extern void vtblk_poll_device(device_t dev);
extern int vtblk_get_queue_size(device_t dev);
extern int vtblk_get_slot_count(device_t dev);


struct disk *
disk_alloc(void)
{
	return (struct disk *)eden_malloc(sizeof(struct disk),
	    M_WAITOK | M_ZERO);
}

void
disk_create(struct disk *dp, int version)
{
	(void)version;
	if (dp != NULL)
		dp->d_priv = (void *)1;
}

void
disk_destroy(struct disk *dp)
{
	if (dp != NULL)
		eden_free(dp);
}

int
disk_resize(struct disk *dp, int mflags)
{
	(void)dp;
	(void)mflags;
	return (0);
}

void
disk_err(struct bio *bp, const char *what, off_t offset, int flags)
{
	(void)flags;
	if (bp != NULL) {
		printf("vtblk: %s offset %lld cmd %d error %d\n", what,
		    (long long)offset, bp->bio_cmd, bp->bio_error);
	}
}

void
g_reset_bio(struct bio *bp)
{
	if (bp != NULL)
		bzero(bp, sizeof(*bp));
}

void
biodone(struct bio *bp)
{
	if (bp != NULL && bp->bio_done != NULL)
		bp->bio_done(bp->bio_ctx, bp->bio_error);
}

struct eden_block_io {
	struct bio bio;
	eden_block_io_done done;
	void *user_ctx;
};

static void
eden_block_io_biodone(void *ctx, int error)
{
	struct eden_block_io *io = (struct eden_block_io *)ctx;
	if (io != NULL && io->done != NULL)
		io->done(io->user_ctx, error, io);
}

struct eden_block_io *
eden_block_io_alloc(void)
{
	return (struct eden_block_io *)eden_malloc(
	    sizeof(struct eden_block_io), M_WAITOK | M_ZERO);
}

void
eden_block_io_free(struct eden_block_io *io)
{
	if (io != NULL)
		eden_free(io);
}

void
eden_block_io_submit(struct eden_block_io *io, void *disk, int cmd,
    uint64_t byte_offset, uint64_t byte_len, void *mem,
    eden_block_io_done done, void *ctx)
{
	struct disk *dp = (struct disk *)disk;
	if (io == NULL)
		return;
	bzero(&io->bio, sizeof(io->bio));
	io->done = done;
	io->user_ctx = ctx;
	io->bio.bio_cmd = cmd;
	io->bio.bio_offset = (off_t)byte_offset;
	io->bio.bio_bcount = byte_len;
	io->bio.bio_mem = mem;
	io->bio.bio_data = NULL;
	io->bio.bio_disk = dp;
	io->bio.bio_ctx = io;
	io->bio.bio_done = eden_block_io_biodone;
	if (dp == NULL || dp->d_strategy == NULL) {
		io->bio.bio_error = ENXIO;
		io->bio.bio_resid = byte_len;
		eden_block_io_biodone(io, ENXIO);
		return;
	}
	dp->d_strategy(&io->bio);
}

void *
eden_block_get_disk(void *child)
{
	return vtblk_get_disk((device_t)child);
}

int
eden_block_reset_device(void *child)
{
	return vtblk_reset_device((device_t)child);
}

void
eden_block_poll(void *child)
{
	vtblk_poll_device((device_t)child);
}

int
eden_block_queue_size(void *child)
{
	return vtblk_get_queue_size((device_t)child);
}

int
eden_block_slot_count(void *child)
{
	return vtblk_get_slot_count((device_t)child);
}

uint64_t
eden_block_disk_media_size(void *disk)
{
	struct disk *dp = (struct disk *)disk;
	return dp != NULL ? dp->d_mediasize : 0;
}

uint32_t
eden_block_disk_sector_size(void *disk)
{
	struct disk *dp = (struct disk *)disk;
	return dp != NULL ? dp->d_sectorsize : 0;
}

uint64_t
eden_block_disk_max_size(void *disk)
{
	struct disk *dp = (struct disk *)disk;
	return dp != NULL ? dp->d_maxsize : 0;
}

uint32_t
eden_block_disk_flags(void *disk)
{
	struct disk *dp = (struct disk *)disk;
	return dp != NULL ? dp->d_flags : 0;
}

uint64_t
eden_block_disk_delmax_size(void *disk)
{
	struct disk *dp = (struct disk *)disk;
	return dp != NULL ? dp->d_delmaxsize : 0;
}

uint32_t
eden_block_disk_max_segs(void *disk)
{
	struct disk *dp = (struct disk *)disk;
	if (dp == NULL || dp->d_maxsize == 0)
		return 128;
	uint64_t segs = dp->d_maxsize / PAGE_SIZE + 3;
	if (segs > 256)
		segs = 256;
	return (uint32_t)segs;
}

void
eden_block_register_driver(void)
{
	eden_vio_register_driver("virtio_pci",
	    __eden_driver_virtio_blk_virtio_pci);
}

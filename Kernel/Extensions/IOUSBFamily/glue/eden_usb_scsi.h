/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The disk side of the CAM shim umass.c attaches to: each logical unit
 * becomes a disk that reads and writes through SCSI commands (SPC-4, SBC-3).
 */
#ifndef EDEN_USB_SCSI_H
#define EDEN_USB_SCSI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    EDEN_DISK_OK,
    EDEN_DISK_NODEV,
    EDEN_DISK_IOERR,
    EDEN_DISK_WRITE_PROTECTED,
    EDEN_DISK_NOMEM,
    EDEN_DISK_INVAL,
};

struct eden_usb_disk;

struct eden_usb_disk_info {
    void *controller;       /* ctx of the controller's eden_usb_hw, or NULL */
    uint64_t blocks;
    uint32_t block_size;
    uint32_t location_id;
    uint16_t vendor_id;
    uint16_t product_id;
    int removable;
    int write_protected;
    uint8_t lun;
    char vendor[9];
    char product[17];
    char revision[5];
};

/* Ends a submitted request; "bytes" were transferred. */
typedef void eden_usb_disk_done_fn(void *ctx, int error, uint64_t bytes);
/* Copies between "data" and the request's buffer at "offset"; 0 on success. */
typedef int eden_usb_disk_copy_fn(void *ctx, uint64_t offset, void *data,
    size_t length, int to_data);

/*
 * Implemented by the IOKit side; called from the host's thread. The handle is
 * valid until the nub releases it.
 */
void *eden_usb_disk_added(struct eden_usb_disk *disk,
    const struct eden_usb_disk_info *info);
void eden_usb_disk_removed(void *nub);

void eden_usb_disk_retain(struct eden_usb_disk *disk);
void eden_usb_disk_release(struct eden_usb_disk *disk);
/*
 * Queues a read or write of "count" blocks. When 0 (EDEN_DISK_OK) is returned
 * "done" is called exactly once, from the host's thread.
 */
int eden_usb_disk_submit(struct eden_usb_disk *disk, int write, uint64_t lba,
    uint64_t count, eden_usb_disk_copy_fn *copy, eden_usb_disk_done_fn *done,
    void *ctx);
/* Writes the device's cache out; waits. */
int eden_usb_disk_sync(struct eden_usb_disk *disk);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_USB_SCSI_H */

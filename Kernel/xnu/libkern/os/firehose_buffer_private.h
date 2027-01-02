#ifndef __OS_FIREHOSE_BUFFER_PRIVATE_H__
#define __OS_FIREHOSE_BUFFER_PRIVATE_H__

/*
 * Eden bring-up shim: the kernel-side firehose buffer interface is
 * KDK-private.  Only the pieces required by the OSS call sites
 * (libkern/os/log.c, bsd/kern/subr_log.c, libkern/c++/OSKext.cpp) are
 * declared here; the buffer engine itself is inert until a KDK is
 * available (see firehose_bringup.c).
 */

#include <firehose/firehose_types_private.h>
#include <firehose/tracepoint_private.h>
#include <firehose/chunk_private.h>
#include <firehose/ioctl_private.h>

#define FIREHOSE_BUFFER_KERNEL_DEFAULT_CHUNK_COUNT 64
#define FIREHOSE_BUFFER_KERNEL_DEFAULT_IO_PAGES 1
#define FIREHOSE_BUFFER_KERNEL_CHUNK_COUNT FIREHOSE_BUFFER_KERNEL_DEFAULT_CHUNK_COUNT

struct firehose_buffer_range_s {
	uint16_t fbr_offset;
	uint16_t fbr_length;
};

extern uint8_t __firehose_buffer_kernel_chunk_count;
extern uint8_t __firehose_num_kernel_io_pages;

extern bool __firehose_kernel_configuration_valid(uint32_t chunk_count, uint32_t io_pages);
extern void *__firehose_buffer_create(size_t *size);
extern bool __firehose_merge_updates(firehose_push_reply_t update);
extern firehose_tracepoint_t __firehose_buffer_tracepoint_reserve(uint64_t stamp,
    firehose_stream_t stream, uint16_t pubsize, uint16_t privsize, uint8_t **priv_data);
extern void __firehose_buffer_tracepoint_flush(firehose_tracepoint_t ft,
    firehose_tracepoint_id_u ftid);

#endif

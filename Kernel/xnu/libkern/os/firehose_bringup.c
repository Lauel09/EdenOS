/*
 * Eden bring-up: the firehose buffer engine normally comes from the
 * kernel-side libfirehose shipped in the KDK, which is not available on
 * this host.  These are inert placeholders so the kernel links: logging
 * stays on the early-boot chunk path (libkern/firehose OSS code) and is
 * never handed to logd.
 */
#include <libkern/libkern.h>
#include <firehose/private.h>
#include <os/firehose_buffer_private.h>

bool
__firehose_kernel_configuration_valid(uint32_t chunk_count, uint32_t io_pages)
{
	(void)chunk_count;
	(void)io_pages;
	return true;
}

void *
__firehose_buffer_create(size_t *size)
{
	*size = 0;
	printf("[EDEN] firehose buffer engine unavailable (KDK not present); logging stays on the boot chunk\n");
	return NULL;
}

bool
__firehose_merge_updates(firehose_push_reply_t update)
{
	(void)update;
	return false;
}

firehose_tracepoint_t
__firehose_buffer_tracepoint_reserve(uint64_t stamp, firehose_stream_t stream,
    uint16_t pubsize, uint16_t privsize, uint8_t **priv_data)
{
	(void)stamp;
	(void)stream;
	(void)pubsize;
	(void)privsize;
	*priv_data = NULL;
	return NULL;
}

void
__firehose_buffer_tracepoint_flush(firehose_tracepoint_t ft, firehose_tracepoint_id_u ftid)
{
	(void)ft;
	(void)ftid;
}

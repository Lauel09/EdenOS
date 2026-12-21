/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pbzx.h -- Streaming Apple PBZX encoder & decoder (<= 64 KiB I/O buffer)
 * delegating all XZ/zlib compression to in-tree liblzma.5.dylib (0BSD) and libz.1.dylib.
 */

#ifndef _EDEN_PBZX_H
#define _EDEN_PBZX_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Encode raw stream from in_fd into Apple pbzx+xz stream on out_fd. */
int pbzx_encode_fd(int in_fd, int out_fd);

/* Decode Apple pbzx (xz/zlib/uncompressed chunks), raw xz, gzip, or plain stream
 * from in_fd into out_fd using <= 64 KiB streaming I/O buffers. */
int pbzx_decode_fd(int in_fd, int out_fd);

/* Convenience file-path wrappers. */
int pbzx_encode_file(const char *in_path, const char *out_path);
int pbzx_decode_file(const char *in_path, const char *out_path);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_PBZX_H */

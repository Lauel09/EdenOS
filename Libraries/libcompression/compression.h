/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __COMPRESSION_HEADER__
#define __COMPRESSION_HEADER__

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#if __has_feature(assume_nonnull)
    _Pragma("clang assume_nonnull begin")
#else
#   ifndef __nullable
#       define __nullable
#   endif
#endif

typedef enum {
    COMPRESSION_LZ4      = 0x100,
    COMPRESSION_ZLIB     = 0x205,
    COMPRESSION_LZMA     = 0x306,
    COMPRESSION_LZ4_RAW  = 0x101,
    COMPRESSION_BROTLI   = 0xB02,
    COMPRESSION_LZFSE    = 0x801,
    COMPRESSION_LZBITMAP = 0x702,
} compression_algorithm;

extern size_t
compression_encode_scratch_buffer_size(compression_algorithm algorithm);

extern size_t
compression_encode_buffer(uint8_t * __restrict dst_buffer, size_t dst_size,
                          const uint8_t * __restrict src_buffer, size_t src_size,
                          void * __restrict __nullable scratch_buffer,
                          compression_algorithm algorithm);

extern size_t
compression_decode_scratch_buffer_size(compression_algorithm algorithm);

extern size_t
compression_decode_buffer(uint8_t * __restrict dst_buffer, size_t dst_size,
                          const uint8_t * __restrict src_buffer, size_t src_size,
                          void * __restrict __nullable scratch_buffer,
                          compression_algorithm algorithm);

typedef struct {
    uint8_t       * dst_ptr;
    size_t          dst_size;
    const uint8_t * src_ptr;
    size_t          src_size;
    void          * __nullable state;
} compression_stream;

typedef enum {
    COMPRESSION_STREAM_ENCODE = 0,
    COMPRESSION_STREAM_DECODE = 1,
} compression_stream_operation;

typedef enum {
    COMPRESSION_STREAM_FINALIZE = 0x0001,
} compression_stream_flags;

typedef enum {
    COMPRESSION_STATUS_OK     = 0,
    COMPRESSION_STATUS_ERROR  = -1,
    COMPRESSION_STATUS_END    = 1,
} compression_status;

extern compression_status
compression_stream_init(compression_stream * stream,
                        compression_stream_operation operation,
                        compression_algorithm algorithm);

extern compression_status
compression_stream_init_with_state_buffer(compression_stream * stream,
                                          compression_stream_operation operation,
                                          compression_algorithm algorithm,
                                          void * state_buffer,
                                          size_t state_size);

extern compression_status
compression_stream_process(compression_stream * stream,
                           int flags);

extern compression_status
compression_stream_destroy(compression_stream * stream);

extern size_t
compression_stream_get_state_size(compression_algorithm algorithm);

extern size_t
compression_stream_get_encode_state_size(compression_algorithm algorithm);

extern size_t
compression_stream_get_decode_state_size(compression_algorithm algorithm);

extern int
compression_stream_is_state_valid(const void * __nullable state);

extern compression_status
compression_stream_reinit(compression_stream * stream,
                          compression_stream_operation operation,
                          compression_algorithm algorithm);

extern compression_algorithm
compression_stream_identify_algorithm(const uint8_t * src_buffer,
                                      size_t src_size,
                                      int flags);

#if __has_feature(assume_nonnull)
    _Pragma("clang assume_nonnull end")
#endif

#ifdef __cplusplus
}
#endif

#endif /* __COMPRESSION_HEADER__ */

/* CAST-128 (RFC 2144) clean-room interface for the CommonCryptor bridge. */
#ifndef D3_CAST_H
#define D3_CAST_H
#include <stddef.h>
#include <stdint.h>

struct d3_cast { uint32_t Km[32], Kr[16]; int rounds; };
void d3_cast_init(struct d3_cast *c, const void *key, size_t klen);
void d3_cast_crypt(const struct d3_cast *c, const unsigned char in[8],
                   unsigned char out[8], int dec);
#endif

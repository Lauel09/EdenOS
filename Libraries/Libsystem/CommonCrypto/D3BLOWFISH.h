/* Blowfish (Schneier, public algorithm) clean-room interface. */
#ifndef D3_BLOWFISH_H
#define D3_BLOWFISH_H
#include <stddef.h>
#include <stdint.h>

struct d3_bf { uint32_t p[18]; uint32_t s[4][256]; };
void d3_bf_init(struct d3_bf *c, const void *key, size_t klen);
void d3_bf_crypt(const struct d3_bf *c, const unsigned char in[8],
                 unsigned char out[8], int dec);
#endif

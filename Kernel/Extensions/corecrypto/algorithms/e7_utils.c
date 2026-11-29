/*
 * E7 clean-room corecrypto utility functions.
 * Contracts from Apple's published xnu headers cc.h and cc_debug.h (APSL);
 * implementations written from those contracts.  No corecrypto source read.
 */
#include <corecrypto/cc.h>
#include <corecrypto/cc_debug.h>

void cc_clear(size_t len, void *dst)
{
    volatile unsigned char *p = (volatile unsigned char *)dst;
    while (len--) *p++ = 0;
}

int cc_cmp_safe(size_t num, const void *ptr1, const void *ptr2)
{
    const volatile unsigned char *a = (const volatile unsigned char *)ptr1;
    const volatile unsigned char *b = (const volatile unsigned char *)ptr2;
    unsigned int diff = 0;
    for (size_t i = 0; i < num; i++) diff |= (unsigned int)(a[i] ^ b[i]);
    return diff != 0;
}

void cc_print(const char *label, size_t count, const uint8_t *s)
{
    cc_printf("%s[%zu]:", label, count);
    for (size_t i = 0; i < count; i++) cc_printf(" %02x", s[i]);
    cc_printf("\n");
}

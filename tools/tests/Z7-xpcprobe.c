/*
 * Z7 XPC data-accessor parity probe.  Host (Apple SDK) and guest (ravyn SDK)
 * build the SAME source; the Z7XPC lines must match byte for byte.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <xpc/xpc.h>

int main(void)
{
    static const unsigned char d1[5] = { 0x00, 0x01, 0xfe, 0xff, 0x2a };
    static const unsigned char d2[3] = { 0xde, 0xad, 0xbe };
    xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
    const void *p;
    size_t n = 12345;

    xpc_dictionary_set_data(dict, "k", d1, sizeof(d1));
    p = xpc_dictionary_get_data(dict, "k", &n);
    printf("Z7XPC first-n=%zu match=%d\n", n, p && n == sizeof(d1) && !memcmp(p, d1, n));

    /* overwrite an existing key */
    xpc_dictionary_set_data(dict, "k", d2, sizeof(d2));
    p = xpc_dictionary_get_data(dict, "k", &n);
    printf("Z7XPC second-n=%zu match=%d\n", n, p && n == sizeof(d2) && !memcmp(p, d2, n));

    /* missing key: Apple returns NULL and sets length to 0 */
    n = 12345;
    p = xpc_dictionary_get_data(dict, "missing", &n);
    printf("Z7XPC missing-p-null=%d missing-n=%zu\n", p == NULL, n);

    /* NULL length pointer is allowed */
    p = xpc_dictionary_get_data(dict, "k", NULL);
    printf("Z7XPC nulllen-match=%d\n", p && !memcmp(p, d2, sizeof(d2)));
    printf("Z7XPC-DONE\n");
    return 0;
}

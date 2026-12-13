// SPDX-License-Identifier: MPL-2.0
// f19-xpc-ownership: stock-SDK libxpc probe. The create functions copy
// their input (SDK xpc/xpc.h), so overwriting the caller's buffer after
// creation must not change the object.
#include <xpc/xpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    char *dbuf = malloc(16);
    memcpy(dbuf, "data-copy", 10);
    xpc_object_t xd = xpc_data_create(dbuf, 10);
    memset(dbuf, 'Z', 16);
    printf("DATA len=%zu val=%.10s\n", xpc_data_get_length(xd),
        (const char *)xpc_data_get_bytes_ptr(xd));

    char *sbuf = malloc(16);
    strcpy(sbuf, "str-copy");
    xpc_object_t xs = xpc_string_create(sbuf);
    memset(sbuf, 'Y', 16);
    printf("STR len=%zu val=%s\n", xpc_string_get_length(xs),
        xpc_string_get_string_ptr(xs));

    xpc_object_t xf = xpc_string_create_with_format("%s-%d", "fmt", 7);
    printf("FMT val=%s\n", xpc_string_get_string_ptr(xf));

    xpc_object_t xa = xpc_array_create(NULL, 0);
    xpc_array_append_value(xa, xd);
    xpc_array_append_value(xa, xs);
    printf("ARR count=%zu\n", xpc_array_get_count(xa));

    xpc_release(xa);
    xpc_release(xf);
    free(dbuf);
    free(sbuf);
    printf("F19-XPC-DONE\n");
    return 0;
}

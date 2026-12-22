#include <stdio.h>

extern long os_map_128_count(void);
extern long _xpc_dictionary_extract_mach_send(void);

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    long a = os_map_128_count();
    long b = os_map_128_count();
    long c = _xpc_dictionary_extract_mach_send();
    printf("F1UNIMPL sum=%ld (expect 0)\n", a + b + c);
    if (a + b + c == 0) printf("F1UNIMPL-PASS\n");
    else printf("F1UNIMPL-FAIL\n");
    return (a + b + c == 0) ? 0 : 1;
}

/* D4 step 3b probe: RFC 3526 group 5 DH against a host-derived vector. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct CCDHRef_s *CCDHRef;
typedef struct CCDHParameters_s *CCDHParameters;
extern CCDHRef CCDHCreate(CCDHParameters);
extern void CCDHRelease(CCDHRef);
extern void D4DHSetPrivate(CCDHRef, const void *, size_t);
extern int CCDHComputeKey(unsigned char *, size_t *, const void *, size_t, CCDHRef);
extern const CCDHParameters kCCDHRFC3526Group5;
#include "D4-dh-keys.h"
static uint32_t fnv(const unsigned char *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
int main(void) {
    setbuf(stdout, NULL);
    CCDHRef r = CCDHCreate(kCCDHRFC3526Group5);
    printf("CREATE %d\n", r ? 1 : 0);
    D4DHSetPrivate(r, d4_x1, D4_X1_LEN);
    unsigned char shared[256];
    size_t n = sizeof shared;
    int rc = CCDHComputeKey(shared, &n, d4_y2, D4_Y2_LEN, r);
    uint32_t h = fnv(shared, n);
    printf("SHARED %d %zu %08x %d\n", rc, n, h, h == D4_SHARED_FNV ? 1 : 0);
    CCDHRelease(r);
    return 0;
}

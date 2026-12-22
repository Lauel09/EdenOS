// SPDX-License-Identifier: MPL-2.0
/* B66 probe: public Security data constants and algorithm<->OID mapping.
 * Host golden: tools/tests/B66-probe.host.txt (two identical runs). */
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#if !defined(EDEN_BUILD)
#include <Security/oids.h>
#include <Security/cssmapple.h>
#include <Security/SecureTransport.h>
#endif
#include "B66Data.h"
#include <stdio.h>
#include <string.h>

static void hex(const unsigned char *p, size_t n) {
    if (!p) { printf("(null)"); return; }
    for (size_t i = 0; i < n; i++) printf("%02x", p[i]);
}

static void p_ders(void) {
#define X(n, v) do { printf("der.%s=", #n); hex(n.data, n.length); printf("\n"); } while (0);
    B66_DERS(X)
#undef X
}

static void p_cfstrs(void) {
#define X(n, v) do { CFStringRef s = n; char buf[512] = "?"; if (s) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8); printf("cf.%s=%s\n", #n, s ? buf : "(null)"); } while (0);
    B66_CFSTRS(X)
#undef X
}

static void p_guids(void) {
#define G(n, ...) do { printf("guid.%s=%08x%04x%04x", #n, n.Data1, n.Data2, n.Data3); hex(n.Data4, sizeof n.Data4); printf("\n"); } while (0);
    B66_GUIDS(G)
#undef G
}

static void p_algoid(void) {
    for (int a = 0; a <= 4096; a++) {
        const CSSM_OID *o = cssmAlgToOid((CSSM_ALGORITHMS)a);
        if (!o) continue;
        printf("alg.%04x=", (unsigned)a);
        hex(o->Data, o->Length);
        CSSM_ALGORITHMS back = (CSSM_ALGORITHMS)0x7f;
        bool ok = cssmOidToAlg(o, &back);
        printf(" rev=%d:%d\n", (int)ok, (int)back);
    }
    static const CSSM_OID bogus = { 3, (uint8_t *)"\x2a\x03\x04" };
    CSSM_ALGORITHMS back = (CSSM_ALGORITHMS)0x7f;
    bool ok = cssmOidToAlg(&bogus, &back);
    printf("bogus=%d:%d\n", (int)ok, (int)back);
    back = (CSSM_ALGORITHMS)0x7f;
    ok = cssmOidToAlg(NULL, &back);
    printf("nulloid=%d:%d\n", (int)ok, (int)back);
    printf("algtooid.null=%d\n", cssmAlgToOid((CSSM_ALGORITHMS)-1) != NULL);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *one = argc > 1 ? argv[1] : "all";
    if (!strcmp(one, "all") || !strcmp(one, "ders")) p_ders();
    if (!strcmp(one, "all") || !strcmp(one, "cfstrs")) p_cfstrs();
    if (!strcmp(one, "all") || !strcmp(one, "guids")) p_guids();
    if (!strcmp(one, "all") || !strcmp(one, "algoid")) p_algoid();
    return 0;
}

// SPDX-License-Identifier: MPL-2.0
/* Eden Security: public data constants and algorithm<->OID mapping that were
 * absent. Values are host-pinned by tools/tests/B66-probe.host.txt. */
#include "SecEden.h"
#include "Security.h"
#include "B66Data.h"
#include <string.h>

#define X(n, v) const DERItem n = { (uint8_t *)v, sizeof(v) - 1 };
B66_DERS(X)
#undef X

#define X(n, v) CFStringRef n;
B66_CFSTRS(X)
#undef X

__attribute__((constructor)) static void b66_init_constants(void) {
#define X(n, v) n = CFStringCreateWithCString(NULL, v, kCFStringEncodingUTF8);
    B66_CFSTRS(X)
#undef X
}

#define G(n, d1, d2, d3, b0, b1, b2, b3, b4, b5, b6, b7) \
    const CSSM_GUID n = { d1, d2, d3, { b0, b1, b2, b3, b4, b5, b6, b7 } };
B66_GUIDS(G)
#undef G

typedef struct {
    unsigned alg;
    CSSM_OID oid;
} b66_alg_oid;

static const b66_alg_oid s_alg_oids[] = {
#define Y(a, v) { a, { sizeof(v) - 1, (uint8_t *)v } },
    B66_ALGS(Y)
#undef Y
};

const CSSM_OID *cssmAlgToOid(CSSM_ALGORITHMS algId) {
    for (size_t i = 0; i < sizeof(s_alg_oids) / sizeof(s_alg_oids[0]); i++)
        if (s_alg_oids[i].alg == (unsigned)algId) return &s_alg_oids[i].oid;
    return NULL;
}

bool cssmOidToAlg(const CSSM_OID *oid, CSSM_ALGORITHMS *alg) {
    if (!oid || !alg) return false;
    for (size_t i = 0; i < sizeof(s_alg_oids) / sizeof(s_alg_oids[0]); i++) {
        if (s_alg_oids[i].oid.Length != oid->Length) continue;
        if (memcmp(s_alg_oids[i].oid.Data, oid->Data, oid->Length)) continue;
        *alg = (CSSM_ALGORITHMS)s_alg_oids[i].alg;
        return true;
    }
    return false;
}

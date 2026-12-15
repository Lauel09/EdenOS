// SPDX-License-Identifier: MPL-2.0
/* B83: SecInferLabelFromX509Name. Picks the printable label of an X.509
 * name in the host's order (last CN, else first OU, O, email address, else
 * the first field with a printable string type). Pinned by the host probe
 * tools/tests/B83-probe.c. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "Security.h"

/* Private layout of Apple's CSSM_X509_NAME (x509defs.h); the public header
 * only forward-declares it. */
typedef struct {
    CSSM_DATA type;
    uint8_t valueType;
    CSSM_DATA value;
} b83_pair;
typedef struct {
    uint32_t numberOfPairs;
    b83_pair *pairs;
} b83_rdn;
typedef struct {
    uint32_t numberOfRDNs;
    b83_rdn *rdns;
} b83_name;

_Static_assert(sizeof(b83_pair) == 40, "cssm pair layout");
_Static_assert(offsetof(b83_pair, value) == 24, "cssm pair value offset");
_Static_assert(sizeof(b83_rdn) == 16, "cssm rdn layout");
_Static_assert(sizeof(b83_name) == 16, "cssm name layout");

static bool
b83_printable(uint8_t tag)
{
    switch (tag) {
    case 12: /* UTF8String */
    case 19: /* PrintableString */
    case 20: /* T61String */
    case 21: /* VideotexString */
    case 22: /* IA5String */
    case 26: /* ISO646String / VisibleString */
    case 27: /* GeneralString */
    case 28: /* UniversalString */
    case 30: /* BMPString */
        return true;
    default:
        return false;
    }
}

static const CSSM_DATA *
b83_find(const b83_name *name, const CSSM_OID *want, bool last)
{
    const b83_pair *found = NULL;

    for (uint32_t i = 0; i < name->numberOfRDNs; i++) {
        const b83_rdn *rdn = &name->rdns[i];
        for (uint32_t j = 0; j < rdn->numberOfPairs; j++) {
            const b83_pair *pair = &rdn->pairs[j];
            if (want != NULL) {
                if (pair->type.Length != want->Length ||
                    memcmp(pair->type.Data, want->Data, want->Length) != 0)
                    continue;
            }
            if (!b83_printable(pair->valueType))
                continue;
            found = pair;
            if (!last)
                return &pair->value;
        }
    }
    return found ? &found->value : NULL;
}

const CSSM_DATA *
SecInferLabelFromX509Name(const CSSM_X509_NAME *x509Name)
{
    /* The host dereferences NULL; we answer NULL instead. */
    if (x509Name == NULL)
        return NULL;
    const b83_name *name = (const b83_name *)x509Name;
    const CSSM_DATA *value;

    if ((value = b83_find(name, &CSSMOID_CommonName, true)) != NULL)
        return value;
    if ((value = b83_find(name, &CSSMOID_OrganizationalUnitName, false)) != NULL)
        return value;
    if ((value = b83_find(name, &CSSMOID_OrganizationName, false)) != NULL)
        return value;
    if ((value = b83_find(name, &CSSMOID_EmailAddress, false)) != NULL)
        return value;
    return b83_find(name, NULL, false);
}

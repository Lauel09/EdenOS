// SPDX-License-Identifier: MPL-2.0
/* B83 probe: SecInferLabelFromX509Name (SPI exported by Security; declared
 * for us in Apple's libsecurity_keychain). Pins the search order (CN last
 * instance, then OU, O, email, then any printable field), the BER tags
 * treated as printable and the exact OID matching, over hand-built
 * CSSM_X509_NAME values. Output is deterministic: returned pair index,
 * value length and value bytes. Host golden: tools/tests/B83-probe.host.txt
 * (two identical runs). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint32_t Length; uint8_t *Data; } CSSM_DATA;
typedef CSSM_DATA CSSM_OID;
typedef uint8_t CSSM_BER_TAG;
typedef struct {
    CSSM_OID type;
    CSSM_BER_TAG valueType;
    CSSM_DATA value;
} CSSM_X509_TYPE_VALUE_PAIR;
typedef struct {
    uint32_t numberOfPairs;
    CSSM_X509_TYPE_VALUE_PAIR *AttributeTypeAndValue;
} CSSM_X509_RDN;
typedef struct {
    uint32_t numberOfRDNs;
    CSSM_X509_RDN *RelativeDistinguishedName;
} CSSM_X509_NAME;

extern const CSSM_DATA *SecInferLabelFromX509Name(const CSSM_X509_NAME *x509Name);

_Static_assert(sizeof(CSSM_X509_TYPE_VALUE_PAIR) == 40, "pair layout");
_Static_assert(sizeof(CSSM_X509_RDN) == 16, "rdn layout");
_Static_assert(sizeof(CSSM_X509_NAME) == 16, "name layout");

static uint8_t oid_cn[] = { 0x55, 0x04, 0x03 };
static uint8_t oid_ou[] = { 0x55, 0x04, 0x0b };
static uint8_t oid_o[] = { 0x55, 0x04, 0x0a };
static uint8_t oid_email[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x09, 0x01 };
static uint8_t oid_desc[] = { 0x55, 0x04, 0x0d };
static uint8_t oid_unknown[] = { 0x2a, 0x03, 0x04 };

#define OID(a) { sizeof(a), a }
#define VAL(s) { sizeof(s) - 1, (uint8_t *)(s) }

static void
dump(const char *tag, const CSSM_DATA *r,
     const CSSM_X509_TYPE_VALUE_PAIR *pairs, unsigned npairs)
{
    int idx = -1;
    printf("%s: ", tag);
    if (r == NULL) {
        printf("NULL\n");
        return;
    }
    for (unsigned i = 0; i < npairs; i++)
        if (r == &pairs[i].value)
            idx = (int)i;
    printf("idx=%d len=%u hex=", idx, (unsigned)r->Length);
    for (uint32_t i = 0; i < r->Length; i++)
        printf("%02x", r->Data[i]);
    printf("\n");
}

static void
one(const char *tag, CSSM_X509_NAME *n, const CSSM_X509_TYPE_VALUE_PAIR *pairs,
     unsigned npairs)
{
    dump(tag, SecInferLabelFromX509Name(n), pairs, npairs);
}

int
main(void)
{
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 19, VAL("hello") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-printable", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = {
            { OID(oid_cn), 19, VAL("first") },
            { OID(oid_cn), 19, VAL("second") },
        };
        CSSM_X509_RDN r[] = { { 1, &p[0] }, { 1, &p[1] } };
        CSSM_X509_NAME n = { 2, r };
        one("two-rdn-cn-last", &n, p, 2);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = {
            { OID(oid_cn), 4, VAL("bin") },
            { OID(oid_ou), 19, VAL("unit") },
        };
        CSSM_X509_RDN r[] = { { 2, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-octet-then-ou", &n, p, 2);
    }
    {
        CSSM_X509_NAME n = { 0, NULL };
        one("empty", &n, NULL, 0);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_o), 19, VAL("Org") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("org-only", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_email), 22, VAL("a@b.c") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("email-only", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_unknown), 19, VAL("any") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("unknown-printable", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_unknown), 4, VAL("bin") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("unknown-binary", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 12, VAL("utf8") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-utf8", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 30, VAL("bmp") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-bmp", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 20, VAL("t61") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-t61", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 22, VAL("ia5") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-ia5", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 27, VAL("general") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-general", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 28, VAL("universal") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-universal", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 21, VAL("videotex") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-videotex", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 26, VAL("iso646") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-iso646", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 4, VAL("bin") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-octet-only", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = {
            { OID(oid_ou), 19, VAL("unit") },
            { OID(oid_cn), 19, VAL("name") },
        };
        CSSM_X509_RDN r[] = { { 1, &p[0] }, { 1, &p[1] } };
        CSSM_X509_NAME n = { 2, r };
        one("ou-before-cn", &n, p, 2);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_cn), 19, { 0, (uint8_t *)"" } } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-empty-value", &n, p, 1);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = {
            { OID(oid_ou), 19, VAL("a") },
            { OID(oid_ou), 19, VAL("b") },
        };
        CSSM_X509_RDN r[] = { { 2, p } };
        CSSM_X509_NAME n = { 1, r };
        one("ou-first-wins", &n, p, 2);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = {
            { OID(oid_cn), 19, VAL("c1") },
            { OID(oid_ou), 19, VAL("o") },
            { OID(oid_cn), 19, VAL("c2") },
        };
        CSSM_X509_RDN r[] = { { 1, &p[0] }, { 1, &p[1] }, { 1, &p[2] } };
        CSSM_X509_NAME n = { 3, r };
        one("cn-last-with-ou-earlier", &n, p, 3);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = {
            { OID(oid_cn), 19, VAL("a") },
            { OID(oid_cn), 19, VAL("b") },
        };
        CSSM_X509_RDN r[] = { { 2, p } };
        CSSM_X509_NAME n = { 1, r };
        one("cn-two-in-rdn", &n, p, 2);
    }
    {
        CSSM_X509_TYPE_VALUE_PAIR p[] = { { OID(oid_desc), 19, VAL("desc") } };
        CSSM_X509_RDN r[] = { { 1, p } };
        CSSM_X509_NAME n = { 1, r };
        one("description-only", &n, p, 1);
    }
    return 0;
}

// SPDX-License-Identifier: MPL-2.0
/* B70 probe: the ASN.1 structural templates Security exports as data.
 * Each template is dumped as (kind, offset, size, sub) with subs resolved by
 * name or by a canonical anonymous id, so host and eden output compare
 * without addresses. Entry iteration follows the decoder's own rules: a
 * SEQUENCE/SET container (sub == NULL) or a CHOICE lists entries until
 * kind 0, anything else is a single entry.
 * Host golden: tools/tests/B70-probe.host.txt (two identical runs). */
#include <Security/Security.h>
#include "sec_test_isolate.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "B70Asn1Templates.h"

extern const SecAsn1Template kSecAsn1AnyTemplate[];
extern const SecAsn1Template kSecAsn1BitStringTemplate[];
extern const SecAsn1Template kSecAsn1BooleanTemplate[];
extern const SecAsn1Template kSecAsn1GeneralizedTimeTemplate[];
extern const SecAsn1Template kSecAsn1IntegerTemplate[];
extern const SecAsn1Template kSecAsn1NullTemplate[];
extern const SecAsn1Template kSecAsn1ObjectIDTemplate[];
extern const SecAsn1Template kSecAsn1OctetStringTemplate[];
extern const SecAsn1Template kSecAsn1PrintableStringTemplate[];
extern const SecAsn1Template kSecAsn1UTCTimeTemplate[];
extern const SecAsn1Template kSecAsn1UTF8StringTemplate[];
extern const SecAsn1Template kSecAsn1SkipTemplate[];
extern const SecAsn1Template kSecAsn1PointerToAnyTemplate[];
extern const SecAsn1Template kSecAsn1SequenceOfAnyTemplate[];
extern const SecAsn1Template kSecAsn1SetOfAnyTemplate[];

static const struct { const char *name; const SecAsn1Template *t; } known[] = {
    { "kSecAsn1AnyTemplate", kSecAsn1AnyTemplate },
    { "kSecAsn1BitStringTemplate", kSecAsn1BitStringTemplate },
    { "kSecAsn1BooleanTemplate", kSecAsn1BooleanTemplate },
    { "kSecAsn1GeneralizedTimeTemplate", kSecAsn1GeneralizedTimeTemplate },
    { "kSecAsn1IntegerTemplate", kSecAsn1IntegerTemplate },
    { "kSecAsn1NullTemplate", kSecAsn1NullTemplate },
    { "kSecAsn1ObjectIDTemplate", kSecAsn1ObjectIDTemplate },
    { "kSecAsn1OctetStringTemplate", kSecAsn1OctetStringTemplate },
    { "kSecAsn1PrintableStringTemplate", kSecAsn1PrintableStringTemplate },
    { "kSecAsn1UTCTimeTemplate", kSecAsn1UTCTimeTemplate },
    { "kSecAsn1UTF8StringTemplate", kSecAsn1UTF8StringTemplate },
    { "kSecAsn1SkipTemplate", kSecAsn1SkipTemplate },
    { "kSecAsn1PointerToAnyTemplate", kSecAsn1PointerToAnyTemplate },
    { "kSecAsn1SequenceOfAnyTemplate", kSecAsn1SequenceOfAnyTemplate },
    { "kSecAsn1SetOfAnyTemplate", kSecAsn1SetOfAnyTemplate },
};

#define B70_ENTRY(n) { #n, n },
static const struct { const char *name; const SecAsn1Template *t; } b70[] = {
    B70_TEMPLATE_LIST(B70_ENTRY)
};
#define B70_COUNT (sizeof(b70) / sizeof(b70[0]))

static const SecAsn1Template *anon[128];
static int nanon;

static int anon_id(const SecAsn1Template *t) {
    for (int i = 0; i < nanon; i++) if (anon[i] == t) return i;
    if (nanon >= (int)(sizeof(anon) / sizeof(anon[0]))) return -1;
    anon[nanon] = t;
    return nanon++;
}

static const char *resolve(const SecAsn1Template *t) {
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (known[i].t == t) return known[i].name;
    for (size_t i = 0; i < B70_COUNT; i++)
        if (b70[i].t == t) return b70[i].name;
    return NULL;
}

static int lists_entries(const SecAsn1Template *t) {
    if (t->kind & SEC_ASN1_CHOICE) return 1;
    if (t->sub) return 0;
    switch (t->kind & SEC_ASN1_TAG_MASK) {
    case SEC_ASN1_SEQUENCE:
    case SEC_ASN1_SET:
        return 1;
    default:
        return 0;
    }
}

static int dump(const SecAsn1Template *t) {
    int n = 0;
    for (;;) {
        const SecAsn1Template *e = t + n;
        if (e->kind == 0) { printf("%*s{end}\n", 0, ""); return n; }
        printf("{kind=0x%x off=%u size=%u sub=", e->kind, e->offset, e->size);
        if (!e->sub) {
            printf("null}\n");
        } else if (e->kind & SEC_ASN1_DYNAMIC) {
            printf("chooser}\n");
        } else {
            const char *name = resolve(e->sub);
            if (name) printf("&%s}\n", name);
            else {
                int id = anon_id(e->sub);
                if (id < 0) printf("overflow}\n");
                else printf("#%d}\n", id);
            }
        }
        n++;
        if (n == 1 && !lists_entries(e)) return n;
        if (n > 64) { printf("{overrun}\n"); return n; }
    }
}

int main(int argc, char **argv) { sec_test_disable_ui();
    (void)argc; (void)argv;
    setvbuf(stdout, NULL, _IONBF, 0);
    for (size_t i = 0; i < B70_COUNT; i++) {
        printf("T %s\n", b70[i].name);
        dump(b70[i].t);
    }
    for (int i = 0; i < nanon; i++) {
        printf("A#%d\n", i);
        dump(anon[i]);
    }
    return 0;
}

// SPDX-License-Identifier: MPL-2.0
// SecAsn1Coder: BER/DER encode and decode driven by SecAsn1Template arrays,
// with all decoded memory owned by the coder's pool.
#include "SecEden.h"
#include "Security.h"
#include <stdlib.h>
#include <string.h>

#define ASN1_ERR_DECODE (-26275)
#define ASN1_ERR_ALLOCATE (-108)
#define ASN1_ERR_PARAM (-50)

struct Asn1Alloc {
    struct Asn1Alloc *next;
    size_t len;
};

struct SecAsn1Coder {
    struct Asn1Alloc *allocs;
};

static void *asn1_alloc(SecAsn1CoderRef c, size_t len) {
    if (!c) return NULL;
    struct Asn1Alloc *a = malloc(sizeof *a + len);
    if (!a) return NULL;
    a->len = len;
    a->next = c->allocs;
    c->allocs = a;
    return a + 1;
}

OSStatus SecAsn1CoderCreate(SecAsn1CoderRef *coder) {
    if (!coder) return ASN1_ERR_PARAM;
    *coder = calloc(1, sizeof(struct SecAsn1Coder));
    return *coder ? 0 : ASN1_ERR_ALLOCATE;
}

OSStatus SecAsn1CoderRelease(SecAsn1CoderRef coder) {
    if (!coder) return ASN1_ERR_PARAM;
    struct Asn1Alloc *a = coder->allocs;
    while (a) {
        struct Asn1Alloc *n = a->next;
        free(a);
        a = n;
    }
    free(coder);
    return 0;
}

void *SecAsn1Malloc(SecAsn1CoderRef coder, size_t len) {
    return asn1_alloc(coder, len ? len : 1);
}

OSStatus SecAsn1AllocItem(SecAsn1CoderRef coder, SecAsn1Item *item, size_t len) {
    if (!coder || !item) return ASN1_ERR_PARAM;
    void *p = asn1_alloc(coder, len ? len : 1);
    if (!p) return ASN1_ERR_ALLOCATE;
    item->Data = p;
    item->Length = len;
    return 0;
}

OSStatus SecAsn1AllocCopy(SecAsn1CoderRef coder, const void *src, size_t len, SecAsn1Item *dest) {
    if (!coder || !dest || (!src && len)) return ASN1_ERR_PARAM;
    void *p = asn1_alloc(coder, len ? len : 1);
    if (!p) return ASN1_ERR_ALLOCATE;
    if (len) memcpy(p, src, len);
    dest->Data = p;
    dest->Length = len;
    return 0;
}

OSStatus SecAsn1AllocCopyItem(SecAsn1CoderRef coder, const SecAsn1Item *src, SecAsn1Item *dest) {
    if (!src) return ASN1_ERR_PARAM;
    return SecAsn1AllocCopy(coder, src->Data, src->Length, dest);
}

bool SecAsn1OidCompare(const SecAsn1Oid *oid1, const SecAsn1Oid *oid2) {
    if (!oid1 || !oid2) return false;
    if (oid1->Length != oid2->Length) return false;
    if (oid1->Length == 0) return true;
    if (!oid1->Data || !oid2->Data) return false;
    return memcmp(oid1->Data, oid2->Data, oid1->Length) == 0;
}

// ------------------------------------------------------------ encode
typedef struct {
    uint8_t *p;
    size_t len, cap;
} ABuf;

static int ab_reserve(ABuf *b, size_t extra) {
    if (b->len + extra <= b->cap) return 1;
    size_t cap = b->cap ? b->cap : 64;
    while (cap < b->len + extra) cap *= 2;
    uint8_t *np = realloc(b->p, cap);
    if (!np) return 0;
    b->p = np;
    b->cap = cap;
    return 1;
}

static int ab_put(ABuf *b, const void *p, size_t n) {
    if (!ab_reserve(b, n)) return 0;
    if (n) memcpy(b->p + b->len, p, n);
    b->len += n;
    return 1;
}

static int ab_tag_len(ABuf *b, uint8_t tag, size_t len) {
    if (!ab_put(b, &tag, 1)) return 0;
    if (len < 0x80) {
        uint8_t l = (uint8_t)len;
        return ab_put(b, &l, 1);
    }
    uint8_t tmp[8];
    int n = 0;
    for (size_t v = len; v; v >>= 8) tmp[n++] = (uint8_t)(v & 0xff);
    uint8_t l = (uint8_t)(0x80 | n);
    if (!ab_put(b, &l, 1)) return 0;
    while (n) if (!ab_put(b, &tmp[--n], 1)) return 0;
    return 1;
}

static OSStatus enc_item(SecAsn1CoderRef c, const uint8_t *base, const SecAsn1Template *t, ABuf *out);

static OSStatus enc_children(SecAsn1CoderRef c, const uint8_t *base, const SecAsn1Template *t, ABuf *out) {
    for (const SecAsn1Template *f = t + 1; f->kind; f++) {
        OSStatus st = enc_item(c, base, f, out);
        if (st) return st;
    }
    return 0;
}

static int item_empty(const SecAsn1Item *it) {
    return it->Length == 0 && it->Data == NULL;
}

static OSStatus enc_item(SecAsn1CoderRef c, const uint8_t *base, const SecAsn1Template *t, ABuf *out) {
    uint32_t kind = t->kind;
    if (kind & SEC_ASN1_SKIP) return 0;
    if (kind & SEC_ASN1_DYNAMIC) {
        SecAsn1TemplateChooserPtr ch = *(SecAsn1TemplateChooserPtr *)t->sub;
        if (!ch) return ASN1_ERR_PARAM;
        const SecAsn1Template *sub = ch((void *)base, true, NULL, 0, (void *)(base + t->offset));
        if (!sub) return ASN1_ERR_PARAM;
        return enc_item(c, base, sub, out);
    }
    if (kind & SEC_ASN1_POINTER) {
        const void *p = *(const void *const *)(base + t->offset);
        if (!p) return (kind & SEC_ASN1_OPTIONAL) ? 0 : ASN1_ERR_PARAM;
        return enc_item(c, p, (const SecAsn1Template *)t->sub, out);
    }
    if (kind & SEC_ASN1_INLINE) {
        return enc_item(c, base, (const SecAsn1Template *)t->sub, out);
    }
    if (kind & SEC_ASN1_CHOICE) {
        for (const SecAsn1Template *alt = t + 1; alt->kind; alt++) {
            ABuf tmp = { 0 };
            if (enc_item(c, base, alt, &tmp) == 0) {
                int ok = ab_put(out, tmp.p, tmp.len);
                free(tmp.p);
                return ok ? 0 : ASN1_ERR_ALLOCATE;
            }
            free(tmp.p);
        }
        return ASN1_ERR_DECODE;
    }
    if (kind & SEC_ASN1_EXPLICIT) {
        ABuf content = { 0 };
        SecAsn1Template inner = *t;
        inner.kind = kind & ~SEC_ASN1_EXPLICIT;
        OSStatus st = enc_item(c, base, &inner, &content);
        if (st) { free(content.p); return st; }
        uint8_t tag = (uint8_t)(kind & (SEC_ASN1_CLASS_MASK | SEC_ASN1_METHOD_MASK | SEC_ASN1_TAGNUM_MASK)) | SEC_ASN1_CONSTRUCTED;
        int ok = ab_tag_len(out, tag, content.len) && ab_put(out, content.p, content.len);
        free(content.p);
        return ok ? 0 : ASN1_ERR_ALLOCATE;
    }
    uint32_t baseKind = kind & ~(SEC_ASN1_OPTIONAL | SEC_ASN1_GROUP | SEC_ASN1_ANY | SEC_ASN1_INNER | SEC_ASN1_SAVE | SEC_ASN1_SKIP_REST);
    if (kind & SEC_ASN1_ANY) {
        const SecAsn1Item *it = (const SecAsn1Item *)(base + t->offset);
        if (item_empty(it)) return (kind & SEC_ASN1_OPTIONAL) ? 0 : ASN1_ERR_PARAM;
        const uint8_t *p = it->Data;
        size_t n = it->Length;
        if (kind & SEC_ASN1_INNER) {
            // wrap raw contents in nothing: caller supplied contents only
            return ab_put(out, p, n) ? 0 : ASN1_ERR_ALLOCATE;
        }
        return ab_put(out, p, n) ? 0 : ASN1_ERR_ALLOCATE;
    }
    if ((baseKind & ~SEC_ASN1_METHOD_MASK) == SEC_ASN1_SEQUENCE || (baseKind & ~SEC_ASN1_METHOD_MASK) == SEC_ASN1_SET) {
        ABuf content = { 0 };
        OSStatus st;
        if (kind & SEC_ASN1_GROUP) {
            SecAsn1Item *const *arr = *(SecAsn1Item *const *const *)(base + t->offset);
            st = 0;
            if (arr) {
                for (int i = 0; arr[i] && st == 0; i++) st = enc_item(c, (const uint8_t *)arr[i], (const SecAsn1Template *)t->sub, &content);
            }
        } else if (t->sub) {
            st = enc_item(c, base, (const SecAsn1Template *)t->sub, &content);
        } else {
            st = enc_children(c, base, t, &content);
        }
        if (st) { free(content.p); return st; }
        uint8_t tag = (uint8_t)(baseKind & (SEC_ASN1_CLASS_MASK | SEC_ASN1_TAGNUM_MASK)) | SEC_ASN1_CONSTRUCTED;
        int ok = ab_tag_len(out, tag, content.len) && ab_put(out, content.p, content.len);
        free(content.p);
        return ok ? 0 : ASN1_ERR_ALLOCATE;
    }
    const SecAsn1Item *it = (const SecAsn1Item *)(base + t->offset);
    if ((kind & SEC_ASN1_OPTIONAL) && item_empty(it)) return 0;
    uint8_t tag = (uint8_t)(baseKind & (SEC_ASN1_CLASS_MASK | SEC_ASN1_METHOD_MASK | SEC_ASN1_TAGNUM_MASK));
    if (!(kind & SEC_ASN1_PRIMITIVE) && (baseKind & 0xff) == SEC_ASN1_NULL) tag = SEC_ASN1_NULL;
    if ((baseKind & 0xff) == SEC_ASN1_BIT_STRING && (kind & SEC_ASN1_CLASS_MASK) == SEC_ASN1_UNIVERSAL) {
        // SecAsn1Item Length for a BIT STRING counts bits; the first content
        // octet carries the number of unused trailing bits.
        size_t nbytes = (it->Length + 7) / 8;
        uint8_t pad = (uint8_t)(nbytes * 8 - it->Length);
        if (!ab_tag_len(out, tag, nbytes + 1)) return ASN1_ERR_ALLOCATE;
        if (!ab_put(out, &pad, 1)) return ASN1_ERR_ALLOCATE;
        if (nbytes && !ab_put(out, it->Data, nbytes)) return ASN1_ERR_ALLOCATE;
        return 0;
    }
    if (!ab_tag_len(out, tag, it->Length)) return ASN1_ERR_ALLOCATE;
    if (it->Length && !ab_put(out, it->Data, it->Length)) return ASN1_ERR_ALLOCATE;
    return 0;
}

OSStatus SecAsn1EncodeItem(SecAsn1CoderRef coder, const void *src, const SecAsn1Template *templates, SecAsn1Item *dest) {
    if (!coder || !src || !templates || !dest) return ASN1_ERR_PARAM;
    ABuf b = { 0 };
    OSStatus st = enc_item(coder, src, templates, &b);
    if (st) { free(b.p); return st; }
    SecAsn1Item it = { 0, NULL };
    st = SecAsn1AllocCopy(coder, b.p, b.len, &it);
    free(b.p);
    if (st) return st;
    *dest = it;
    return 0;
}

// ------------------------------------------------------------ decode
typedef struct {
    const uint8_t *p;
    const uint8_t *end;
} Cursor;

typedef struct {
    uint8_t first;
    uint32_t number;
    int high;
} Asn1Tag;

static int cur_tlv(Cursor *c, Asn1Tag *tag, const uint8_t **content, size_t *clen) {
    if (c->p >= c->end) return 0;
    uint8_t t = *c->p++;
    tag->first = t;
    tag->number = t & SEC_ASN1_TAGNUM_MASK;
    tag->high = 0;
    if (tag->number == SEC_ASN1_HIGH_TAG_NUMBER) {
        tag->high = 1;
        tag->number = 0;
        uint8_t b;
        int n = 0;
        do {
            if (c->p >= c->end || n >= 4) return 0;
            b = *c->p++;
            tag->number = (tag->number << 7) | (b & 0x7f);
            n++;
        } while (b & 0x80);
    }
    if (c->p >= c->end) return 0;
    size_t len = *c->p++;
    if (len & 0x80) {
        int n = (int)(len & 0x7f);
        if (n == 0 || n > 4 || c->end - c->p < n) return 0;
        len = 0;
        for (int i = 0; i < n; i++) len = (len << 8) | *c->p++;
    }
    if ((size_t)(c->end - c->p) < len) return 0;
    *content = c->p;
    *clen = len;
    c->p += len;
    return 1;
}

// Apple's decoder never matches a multi-byte identifier against a template:
// only ANY and SKIP accept one (host probe, tools/tests/B50-probe.host.txt).
static int tag_matches(uint32_t kind, const Asn1Tag *tag) {
    uint32_t cls = kind & SEC_ASN1_CLASS_MASK;
    if ((tag->first & SEC_ASN1_CLASS_MASK) != cls) return 0;
    if (tag->high) return 0;
    return (tag->first & SEC_ASN1_TAGNUM_MASK) == (kind & SEC_ASN1_TAGNUM_MASK);
}

static OSStatus dec_item(SecAsn1CoderRef c, Cursor *cur, const SecAsn1Template *t, uint8_t *base, int *matched);

static OSStatus dec_sequence(SecAsn1CoderRef c, Cursor *cur, const SecAsn1Template *t, uint8_t *base, uint32_t kind) {
    Asn1Tag tag;
    const uint8_t *content;
    size_t clen;
    if (!cur_tlv(cur, &tag, &content, &clen)) return ASN1_ERR_DECODE;
    if (!tag_matches(kind, &tag)) return ASN1_ERR_DECODE;
    Cursor inner = { content, content + clen };
    if (kind & SEC_ASN1_GROUP) {
        SecAsn1Item **tmp = NULL;
        size_t n = 0, cap = 0;
        OSStatus st = 0;
        while (inner.p < inner.end) {
            SecAsn1Item *elem = asn1_alloc(c, sizeof(SecAsn1Item));
            if (!elem) { st = ASN1_ERR_ALLOCATE; break; }
            memset(elem, 0, sizeof *elem);
            int m = 0;
            st = dec_item(c, &inner, (const SecAsn1Template *)t->sub, (uint8_t *)elem, &m);
            if (st || !m) { if (!st) st = ASN1_ERR_DECODE; break; }
            if (n + 2 > cap) {
                cap = cap ? cap * 2 : 8;
                SecAsn1Item **np = realloc(tmp, cap * sizeof *np);
                if (!np) { st = ASN1_ERR_ALLOCATE; break; }
                tmp = np;
            }
            tmp[n++] = elem;
        }
        if (st) { free(tmp); return st; }
        if (n + 1 > cap) {
            SecAsn1Item **np = realloc(tmp, (n + 1) * sizeof *np);
            if (!np) { free(tmp); return ASN1_ERR_ALLOCATE; }
            tmp = np;
        }
        tmp[n] = NULL;
        SecAsn1Item **pool = asn1_alloc(c, (n + 1) * sizeof *pool);
        if (!pool) { free(tmp); return ASN1_ERR_ALLOCATE; }
        memcpy(pool, tmp, (n + 1) * sizeof *pool);
        free(tmp);
        *(SecAsn1Item ***)(base + t->offset) = pool;
        return 0;
    }
    if (t->sub) {
        int m = 0;
        return dec_item(c, &inner, (const SecAsn1Template *)t->sub, base, &m);
    }
    for (const SecAsn1Template *f = t + 1; f->kind; f++) {
        if (f->kind & SEC_ASN1_SKIP_REST) { inner.p = inner.end; break; }
        if (f->kind & SEC_ASN1_SKIP) {
            Asn1Tag stag; const uint8_t *sc; size_t sl;
            Cursor tmp = inner;
            if (!cur_tlv(&tmp, &stag, &sc, &sl)) return ASN1_ERR_DECODE;
            inner = tmp;
            continue;
        }
        if (f->kind & SEC_ASN1_SAVE) {
            // Fork: stash the encoded TLV in this field, then decode the
            // following field from the same position (host: B50-probe).
            Cursor save = inner;
            SecAsn1Template any = { SEC_ASN1_ANY, f->offset, NULL, sizeof(SecAsn1Item) };
            int sm = 0;
            OSStatus sst = dec_item(c, &inner, &any, base, &sm);
            if (sst) return sst;
            inner = save;
            continue;
        }
        int m = 0;
        OSStatus st = dec_item(c, &inner, f, base, &m);
        if (st) return st;
        if (!m && !(f->kind & SEC_ASN1_OPTIONAL)) return ASN1_ERR_DECODE;
    }
    return 0;
}

static OSStatus dec_item(SecAsn1CoderRef c, Cursor *cur, const SecAsn1Template *t, uint8_t *base, int *matched) {
    *matched = 0;
    uint32_t kind = t->kind;
    if (kind & SEC_ASN1_DYNAMIC) {
        SecAsn1TemplateChooserPtr ch = *(SecAsn1TemplateChooserPtr *)t->sub;
        if (!ch) return ASN1_ERR_PARAM;
        const SecAsn1Template *sub = ch(base, false, (const char *)cur->p, (size_t)(cur->end - cur->p), base + t->offset);
        if (!sub) return ASN1_ERR_DECODE;
        return dec_item(c, cur, sub, base, matched);
    }
    if (kind & SEC_ASN1_POINTER) {
        const SecAsn1Template *sub = (const SecAsn1Template *)t->sub;
        size_t sz = sub ? sub->size : sizeof(SecAsn1Item);
        if (!sz) sz = sizeof(SecAsn1Item);
        uint8_t *mem = asn1_alloc(c, sz);
        if (!mem) return ASN1_ERR_ALLOCATE;
        memset(mem, 0, sz);
        Cursor save = *cur;
        int m = 0;
        OSStatus st = dec_item(c, cur, sub, mem, &m);
        if (st || !m) {
            *cur = save;
            if (kind & SEC_ASN1_OPTIONAL) return 0;
            return st ? st : ASN1_ERR_DECODE;
        }
        *(void **)(base + t->offset) = mem;
        *matched = 1;
        return 0;
    }
    if (kind & SEC_ASN1_INLINE) {
        return dec_item(c, cur, (const SecAsn1Template *)t->sub, base, matched);
    }
    if (kind & SEC_ASN1_CHOICE) {
        for (const SecAsn1Template *alt = t + 1; alt->kind; alt++) {
            Cursor save = *cur;
            size_t sz = t->size ? t->size : 64;
            uint8_t *scratch = calloc(1, sz);
            if (!scratch) return ASN1_ERR_ALLOCATE;
            int m = 0;
            OSStatus st = dec_item(c, cur, alt, scratch, &m);
            if (st == 0 && m) {
                // Apple stores only the decoded item's Data for a CHOICE field.
                SecAsn1Item *got = (SecAsn1Item *)(scratch + alt->offset);
                ((SecAsn1Item *)(base + t->offset))->Data = got->Data;
                free(scratch);
                *matched = 1;
                return 0;
            }
            free(scratch);
            *cur = save;
            if (st && st != ASN1_ERR_DECODE) return st;
        }
        if (kind & SEC_ASN1_OPTIONAL) return 0;
        return ASN1_ERR_DECODE;
    }
    if (kind & SEC_ASN1_EXPLICIT) {
        Asn1Tag tag; const uint8_t *content; size_t clen;
        Cursor save = *cur;
        if (!cur_tlv(cur, &tag, &content, &clen)) return ASN1_ERR_DECODE;
        if (!tag_matches(kind, &tag)) {
            *cur = save;
            if (kind & SEC_ASN1_OPTIONAL) return 0;
            return ASN1_ERR_DECODE;
        }
        Cursor inner = { content, content + clen };
        SecAsn1Template in = *t;
        in.kind = kind & ~SEC_ASN1_EXPLICIT;
        int m = 0;
        OSStatus st = dec_item(c, &inner, &in, base, &m);
        if (st) return st;
        if (!m) return ASN1_ERR_DECODE;
        *matched = 1;
        return 0;
    }
    uint32_t baseKind = kind & ~(SEC_ASN1_OPTIONAL | SEC_ASN1_GROUP | SEC_ASN1_ANY | SEC_ASN1_INNER | SEC_ASN1_SAVE | SEC_ASN1_SKIP_REST);
    if ((baseKind & ~SEC_ASN1_METHOD_MASK) == SEC_ASN1_SEQUENCE || (baseKind & ~SEC_ASN1_METHOD_MASK) == SEC_ASN1_SET) {
        Cursor save = *cur;
        OSStatus st = dec_sequence(c, cur, t, base, kind);
        if (st) {
            *cur = save;
            if (kind & SEC_ASN1_OPTIONAL) return 0;
            return st;
        }
        *matched = 1;
        return 0;
    }
    Asn1Tag tag;
    const uint8_t *content;
    size_t clen;
    Cursor save = *cur;
    if (!cur_tlv(cur, &tag, &content, &clen)) return ASN1_ERR_DECODE;
    if (!(kind & SEC_ASN1_ANY) && !tag_matches(kind, &tag)) {
        *cur = save;
        if (kind & SEC_ASN1_OPTIONAL) return 0;
        return ASN1_ERR_DECODE;
    }
    SecAsn1Item *it = (SecAsn1Item *)(base + t->offset);
    if (kind & SEC_ASN1_ANY) {
        const uint8_t *src = content;
        size_t n = clen;
        if (!(kind & SEC_ASN1_INNER)) {
            src = save.p;
            n = (size_t)(cur->p - save.p);
        }
        OSStatus st = SecAsn1AllocCopy(c, src, n, it);
        if (st) return st;
        *matched = 1;
        return 0;
    }
    OSStatus st = SecAsn1AllocCopy(c, content, clen, it);
    if (st) return st;
    if ((baseKind & 0xff) == SEC_ASN1_BIT_STRING && (kind & SEC_ASN1_CLASS_MASK) == SEC_ASN1_UNIVERSAL) {
        size_t unused = clen ? content[0] : 0;
        size_t nbytes = clen ? clen - 1 : 0;
        size_t bits = nbytes * 8 >= unused ? nbytes * 8 - unused : 0;
        if (clen) memmove(it->Data, it->Data + 1, nbytes);
        it->Length = bits;
    }
    *matched = 1;
    return 0;
}

OSStatus SecAsn1Decode(SecAsn1CoderRef coder, const void *src, size_t len, const SecAsn1Template *templates, void *dest) {
    if (!coder || !src || !templates || !dest) return ASN1_ERR_PARAM;
    Cursor cur = { src, (const uint8_t *)src + len };
    int m = 0;
    OSStatus st = dec_item(coder, &cur, templates, dest, &m);
    if (st) return st;
    if (!m) return ASN1_ERR_DECODE;
    return 0;
}

OSStatus SecAsn1DecodeData(SecAsn1CoderRef coder, const SecAsn1Item *src, const SecAsn1Template *templ, void *dest) {
    if (!src) return ASN1_ERR_PARAM;
    return SecAsn1Decode(coder, src->Data, src->Length, templ, dest);
}

// -------------------------------------------------------- templates
#define ASN1_SIMPLE_T(name, kind) \
    const SecAsn1Template kSecAsn1##name##Template[] = { { kind, 0, NULL, sizeof(SecAsn1Item) } }
#define ASN1_PTR_T(name, sub) \
    const SecAsn1Template kSecAsn1PointerTo##name##Template[] = { { SEC_ASN1_POINTER, 0, sub, sizeof(SecAsn1Item) } }
#define ASN1_SEQOF_T(name, sub) \
    const SecAsn1Template kSecAsn1SequenceOf##name##Template[] = { { SEC_ASN1_SEQUENCE_OF, 0, sub, 0 } }
#define ASN1_SETOF_T(name, sub) \
    const SecAsn1Template kSecAsn1SetOf##name##Template[] = { { SEC_ASN1_SET_OF, 0, sub, 0 } }

ASN1_SIMPLE_T(Any, SEC_ASN1_ANY);
ASN1_SIMPLE_T(BitString, SEC_ASN1_BIT_STRING);
ASN1_SIMPLE_T(BMPString, SEC_ASN1_BMP_STRING);
ASN1_SIMPLE_T(Boolean, SEC_ASN1_BOOLEAN);
ASN1_SIMPLE_T(Enumerated, SEC_ASN1_ENUMERATED);
ASN1_SIMPLE_T(GeneralizedTime, SEC_ASN1_GENERALIZED_TIME);
ASN1_SIMPLE_T(IA5String, SEC_ASN1_IA5_STRING);
ASN1_SIMPLE_T(Integer, SEC_ASN1_INTEGER);
ASN1_SIMPLE_T(UnsignedInteger, SEC_ASN1_INTEGER);
ASN1_SIMPLE_T(Null, SEC_ASN1_NULL);
ASN1_SIMPLE_T(ObjectID, SEC_ASN1_OBJECT_ID);
ASN1_SIMPLE_T(OctetString, SEC_ASN1_OCTET_STRING);
ASN1_SIMPLE_T(PrintableString, SEC_ASN1_PRINTABLE_STRING);
ASN1_SIMPLE_T(T61String, SEC_ASN1_T61_STRING);
ASN1_SIMPLE_T(UniversalString, SEC_ASN1_UNIVERSAL_STRING);
ASN1_SIMPLE_T(UTCTime, SEC_ASN1_UTC_TIME);
ASN1_SIMPLE_T(UTF8String, SEC_ASN1_UTF8_STRING);
ASN1_SIMPLE_T(VisibleString, SEC_ASN1_VISIBLE_STRING);
ASN1_SIMPLE_T(TeletexString, SEC_ASN1_T61_STRING);

ASN1_PTR_T(Any, kSecAsn1AnyTemplate);
ASN1_PTR_T(BitString, kSecAsn1BitStringTemplate);
ASN1_PTR_T(BMPString, kSecAsn1BMPStringTemplate);
ASN1_PTR_T(Boolean, kSecAsn1BooleanTemplate);
ASN1_PTR_T(Enumerated, kSecAsn1EnumeratedTemplate);
ASN1_PTR_T(GeneralizedTime, kSecAsn1GeneralizedTimeTemplate);
ASN1_PTR_T(IA5String, kSecAsn1IA5StringTemplate);
ASN1_PTR_T(Integer, kSecAsn1IntegerTemplate);
ASN1_PTR_T(Null, kSecAsn1NullTemplate);
ASN1_PTR_T(ObjectID, kSecAsn1ObjectIDTemplate);
ASN1_PTR_T(OctetString, kSecAsn1OctetStringTemplate);
ASN1_PTR_T(PrintableString, kSecAsn1PrintableStringTemplate);
ASN1_PTR_T(T61String, kSecAsn1T61StringTemplate);
ASN1_PTR_T(UniversalString, kSecAsn1UniversalStringTemplate);
ASN1_PTR_T(UTCTime, kSecAsn1UTCTimeTemplate);
ASN1_PTR_T(UTF8String, kSecAsn1UTF8StringTemplate);
ASN1_PTR_T(VisibleString, kSecAsn1VisibleStringTemplate);
ASN1_PTR_T(TeletexString, kSecAsn1TeletexStringTemplate);

ASN1_SEQOF_T(Any, kSecAsn1AnyTemplate);
ASN1_SEQOF_T(BitString, kSecAsn1BitStringTemplate);
ASN1_SEQOF_T(BMPString, kSecAsn1BMPStringTemplate);
ASN1_SEQOF_T(Boolean, kSecAsn1BooleanTemplate);
ASN1_SEQOF_T(Enumerated, kSecAsn1EnumeratedTemplate);
ASN1_SEQOF_T(GeneralizedTime, kSecAsn1GeneralizedTimeTemplate);
ASN1_SEQOF_T(IA5String, kSecAsn1IA5StringTemplate);
ASN1_SEQOF_T(Integer, kSecAsn1IntegerTemplate);
ASN1_SEQOF_T(Null, kSecAsn1NullTemplate);
ASN1_SEQOF_T(ObjectID, kSecAsn1ObjectIDTemplate);
ASN1_SEQOF_T(OctetString, kSecAsn1OctetStringTemplate);
ASN1_SEQOF_T(PrintableString, kSecAsn1PrintableStringTemplate);
ASN1_SEQOF_T(T61String, kSecAsn1T61StringTemplate);
ASN1_SEQOF_T(UniversalString, kSecAsn1UniversalStringTemplate);
ASN1_SEQOF_T(UTCTime, kSecAsn1UTCTimeTemplate);
ASN1_SEQOF_T(UTF8String, kSecAsn1UTF8StringTemplate);
ASN1_SEQOF_T(VisibleString, kSecAsn1VisibleStringTemplate);
ASN1_SEQOF_T(TeletexString, kSecAsn1TeletexStringTemplate);

ASN1_SETOF_T(Any, kSecAsn1AnyTemplate);
ASN1_SETOF_T(BitString, kSecAsn1BitStringTemplate);
ASN1_SETOF_T(BMPString, kSecAsn1BMPStringTemplate);
ASN1_SETOF_T(Boolean, kSecAsn1BooleanTemplate);
ASN1_SETOF_T(Enumerated, kSecAsn1EnumeratedTemplate);
ASN1_SETOF_T(GeneralizedTime, kSecAsn1GeneralizedTimeTemplate);
ASN1_SETOF_T(IA5String, kSecAsn1IA5StringTemplate);
ASN1_SETOF_T(Integer, kSecAsn1IntegerTemplate);
ASN1_SETOF_T(Null, kSecAsn1NullTemplate);
ASN1_SETOF_T(ObjectID, kSecAsn1ObjectIDTemplate);
ASN1_SETOF_T(OctetString, kSecAsn1OctetStringTemplate);
ASN1_SETOF_T(PrintableString, kSecAsn1PrintableStringTemplate);
ASN1_SETOF_T(T61String, kSecAsn1T61StringTemplate);
ASN1_SETOF_T(UniversalString, kSecAsn1UniversalStringTemplate);
ASN1_SETOF_T(UTCTime, kSecAsn1UTCTimeTemplate);
ASN1_SETOF_T(UTF8String, kSecAsn1UTF8StringTemplate);
ASN1_SETOF_T(VisibleString, kSecAsn1VisibleStringTemplate);
ASN1_SETOF_T(TeletexString, kSecAsn1TeletexStringTemplate);

const SecAsn1Template kSecAsn1SkipTemplate[] = { { SEC_ASN1_SKIP, 0, NULL, 0 } };

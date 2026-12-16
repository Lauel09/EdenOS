// SPDX-License-Identifier: MPL-2.0
// B48 Security breadth probe: SecAsn1Coder, SecACL simple contents and
// SecImportExport simple formats. One key=value line per check; deterministic.
#include <Security/Security.h>
#include "sec_test_isolate.h"
#if __has_include(<Security/SecAsn1Coder.h>)
#include <Security/SecAsn1Coder.h>
#include <Security/SecAsn1Templates.h>
#endif
#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "B45-cert.h"

static void hex(const char *k, const void *p, size_t n) {
    const unsigned char *b = p;
    printf("%s=", k);
    for (size_t i = 0; i < n; i++) printf("%02x", b[i]);
    printf("\n");
}

static void cfstr(const char *k, CFStringRef s) {
    char buf[256] = "<null>";
    if (s) CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
    printf("%s='%s'\n", k, buf);
}

// ---------------------------------------------------------------- SecACL
static void print_auths(const char *k, CFArrayRef a) {
    if (!a) { printf("%s=NULL\n", k); return; }
    CFIndex n = CFArrayGetCount(a);
    printf("%s.count=%ld\n", k, (long)n);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef v = CFArrayGetValueAtIndex(a, i);
        char key[128], buf[256] = "?";
        snprintf(key, sizeof key, "%s.%ld", k, (long)i);
        if (v && CFGetTypeID(v) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8);
        printf("%s='%s'\n", key, buf);
    }
}

static void section_acl(void) {
    SecAccessRef acc = NULL;
    OSStatus st = SecAccessCreate(CFSTR("B48 access"), NULL, &acc);
    printf("acl.access.create=%d\n", (int)st);
    if (st || !acc) return;
    CFArrayRef initial = NULL;
    OSStatus sti = SecAccessCopyACLList(acc, &initial);
    printf("acl.list.initial=%d count=%ld\n", (int)sti, initial ? (long)CFArrayGetCount(initial) : -1L);
    if (initial) CFRelease(initial);
    SecACLRef acl = NULL;
    st = SecACLCreateWithSimpleContents(acc, NULL, CFSTR("desc1"), 0x10, &acl);
    printf("acl.create_with_simple=%d\n", (int)st);
    if (acl) {
        CFArrayRef apps = NULL; CFStringRef desc = NULL; SecKeychainPromptSelector sel = 0;
        st = SecACLCopyContents(acl, &apps, &desc, &sel);
        printf("acl.copy_contents=%d apps=%ld sel=0x%x\n", (int)st, apps ? (long)CFArrayGetCount(apps) : -1L, (unsigned)sel);
        cfstr("acl.copy_contents.desc", desc);
        if (apps) CFRelease(apps);
        if (desc) CFRelease(desc);
        CFArrayRef au = SecACLCopyAuthorizations(acl);
        print_auths("acl.auths0", au);
        if (au) CFRelease(au);
        const void *one[] = { kSecACLAuthorizationAny };
        CFArrayRef a1 = CFArrayCreate(NULL, one, 1, &kCFTypeArrayCallBacks);
        st = SecACLUpdateAuthorizations(acl, a1);
        printf("acl.update_auths=%d\n", (int)st);
        CFRelease(a1);
        au = SecACLCopyAuthorizations(acl);
        print_auths("acl.auths1", au);
        if (au) CFRelease(au);
        st = SecACLRemove(acl);
        printf("acl.remove=%d\n", (int)st);
        CFArrayRef list = NULL;
        st = SecAccessCopyACLList(acc, &list);
        printf("acl.list.after_remove=%d count=%ld\n", (int)st, list ? (long)CFArrayGetCount(list) : -1L);
        if (list) CFRelease(list);
        CFRelease(acl);
    }
    // CSSM simple-contents variants
    SecACLRef acl2 = NULL;
    CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR ps = { 7, 0x20 };
    st = SecACLCreateFromSimpleContents(acc, NULL, CFSTR("desc2"), &ps, &acl2);
    printf("acl.create_from_simple=%d\n", (int)st);
    if (acl2) {
        CFArrayRef apps = NULL; CFStringRef desc = NULL; CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR ps2 = { 9, 9 };
        st = SecACLCopySimpleContents(acl2, &apps, &desc, &ps2);
        printf("acl.copy_simple=%d apps=%ld ver=%u flags=0x%x\n", (int)st, apps ? (long)CFArrayGetCount(apps) : -1L, (unsigned)ps2.version, (unsigned)ps2.flags);
        cfstr("acl.copy_simple.desc", desc);
        if (apps) CFRelease(apps);
        if (desc) CFRelease(desc);
        CSSM_ACL_AUTHORIZATION_TAG tags[8]; uint32 ntags = 99;
        memset(tags, 0xAA, sizeof tags);
        st = SecACLGetAuthorizations(acl2, tags, &ntags);
        printf("acl.get_auths=%d n=%u tag0=%d\n", (int)st, (unsigned)ntags, ntags ? (int)tags[0] : -1);
        CSSM_ACL_AUTHORIZATION_TAG set2[2] = { 1, 0x10000 };
        st = SecACLSetAuthorizations(acl2, set2, 2);
        printf("acl.set_auths=%d\n", (int)st);
        ntags = 99;
        st = SecACLGetAuthorizations(acl2, tags, &ntags);
        printf("acl.get_auths2=%d n=%u tag0=%d tag1=%d\n", (int)st, (unsigned)ntags, ntags > 0 ? (int)tags[0] : -1, ntags > 1 ? (int)tags[1] : -1);
        // unknown tag round-trip
        CSSM_ACL_AUTHORIZATION_TAG odd[1] = { 999 };
        st = SecACLSetAuthorizations(acl2, odd, 1);
        printf("acl.set_auths_odd=%d\n", (int)st);
        CFArrayRef au = SecACLCopyAuthorizations(acl2);
        print_auths("acl.auths_odd", au);
        if (au) CFRelease(au);
        // short tag buffer: count still reports the real number
        ntags = 1;
        memset(tags, 0xAA, sizeof tags);
        st = SecACLGetAuthorizations(acl2, tags, &ntags);
        printf("acl.get_auths_short=%d n=%u tag0=%d tag1=%d\n", (int)st, (unsigned)ntags, (int)tags[0], (int)tags[1]);
        st = SecACLSetAuthorizations(acl2, set2, 2);
        printf("acl.set_auths_again=%d\n", (int)st);
        au = SecACLCopyAuthorizations(acl2);
        print_auths("acl.auths2", au);
        if (au) CFRelease(au);
        CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR ps3 = { 0, 0x40 };
        st = SecACLSetSimpleContents(acl2, NULL, CFSTR("desc3"), &ps3);
        printf("acl.set_simple=%d\n", (int)st);
        CFRelease(acl2);
    }
    CFRelease(acc);
}

// -------------------------------------------------------------- SecAsn1
static void dump_item(const char *k, const SecAsn1Item *it) {
    if (!it) { printf("%s=NULL\n", k); return; }
    printf("%s.len=%ld\n", k, (long)it->Length);
    if (it->Data) hex(k, it->Data, it->Length < 32 ? it->Length : 32);
    else printf("%s.data=NULL\n", k);
}

struct Asn1Seq {
    SecAsn1Item name;
    SecAsn1Item value;
};

static const SecAsn1Template seqTemplate[] = {
    { SEC_ASN1_SEQUENCE, 0, NULL, sizeof(struct Asn1Seq) },
    { SEC_ASN1_UTF8_STRING, offsetof(struct Asn1Seq, name), NULL, 0 },
    { SEC_ASN1_INTEGER, offsetof(struct Asn1Seq, value), NULL, 0 },
    { 0, 0, NULL, 0 }
};

struct Asn1Opt {
    SecAsn1Item opt;
    SecAsn1Item num;
};

static const SecAsn1Template optTemplate[] = {
    { SEC_ASN1_SEQUENCE, 0, NULL, sizeof(struct Asn1Opt) },
    { SEC_ASN1_OPTIONAL | SEC_ASN1_OCTET_STRING, offsetof(struct Asn1Opt, opt), NULL, 0 },
    { SEC_ASN1_INTEGER, offsetof(struct Asn1Opt, num), NULL, 0 },
    { 0, 0, NULL, 0 }
};

struct Asn1SeqOf {
    SecAsn1Item **items;
};
static const SecAsn1Template seqOfTemplate[] = {
    { SEC_ASN1_SEQUENCE_OF, offsetof(struct Asn1SeqOf, items), kSecAsn1IntegerTemplate, 0 }
};

struct Asn1Choice {
    SecAsn1Item chosen;
};
static const SecAsn1Template choiceTemplate[] = {
    { SEC_ASN1_CHOICE, offsetof(struct Asn1Choice, chosen), NULL, sizeof(struct Asn1Choice) },
    { SEC_ASN1_INTEGER, offsetof(struct Asn1Choice, chosen), NULL, 0 },
    { SEC_ASN1_OCTET_STRING, offsetof(struct Asn1Choice, chosen), NULL, 0 },
    { 0, 0, NULL, 0 }
};

static void decode_hex(SecAsn1CoderRef c, const char *k, const uint8_t *der, size_t n, const SecAsn1Template *t, void *dst, size_t dstlen) {
    memset(dst, 0, dstlen);
    OSStatus st = SecAsn1Decode(c, der, n, t, dst);
    printf("%s.decode=%d\n", k, (int)st);
}

static void section_asn1(void) {
    SecAsn1CoderRef c = NULL;
    OSStatus st = SecAsn1CoderCreate(&c);
    printf("asn1.create=%d\n", (int)st);
    if (!c) return;

    // encode INTEGER 0x7f
    uint8_t iv[] = { 0x7f };
    SecAsn1Item in = { sizeof iv, iv }, out = { 0, NULL };
    st = SecAsn1EncodeItem(c, &in, kSecAsn1IntegerTemplate, &out);
    printf("asn1.enc.int=%d\n", (int)st);
    dump_item("asn1.enc.int", &out);
    // encode INTEGER 0x80 (unsigned -> leading zero)
    uint8_t iv2[] = { 0x80 };
    in.Data = iv2; in.Length = 1; out.Data = NULL; out.Length = 0;
    st = SecAsn1EncodeItem(c, &in, kSecAsn1IntegerTemplate, &out);
    printf("asn1.enc.int80=%d\n", (int)st);
    dump_item("asn1.enc.int80", &out);
    // encode OCTET STRING
    uint8_t ov[] = { 1, 2, 3, 4 };
    in.Data = ov; in.Length = 4; out.Data = NULL; out.Length = 0;
    st = SecAsn1EncodeItem(c, &in, kSecAsn1OctetStringTemplate, &out);
    printf("asn1.enc.oct=%d\n", (int)st);
    dump_item("asn1.enc.oct", &out);
    // encode OID 1.2.840.113549
    uint8_t oidv[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d };
    in.Data = oidv; in.Length = sizeof oidv; out.Data = NULL; out.Length = 0;
    st = SecAsn1EncodeItem(c, &in, kSecAsn1ObjectIDTemplate, &out);
    printf("asn1.enc.oid=%d\n", (int)st);
    dump_item("asn1.enc.oid", &out);
    // encode NULL
    in.Data = NULL; in.Length = 0; out.Data = NULL; out.Length = 0;
    st = SecAsn1EncodeItem(c, &in, kSecAsn1NullTemplate, &out);
    printf("asn1.enc.null=%d\n", (int)st);
    dump_item("asn1.enc.null", &out);
    // encode BOOLEAN true
    uint8_t bv = 0xff;
    in.Data = &bv; in.Length = 1; out.Data = NULL; out.Length = 0;
    st = SecAsn1EncodeItem(c, &in, kSecAsn1BooleanTemplate, &out);
    printf("asn1.enc.bool=%d\n", (int)st);
    dump_item("asn1.enc.bool", &out);

    // decode the INTEGER back
    uint8_t di[] = { 0x02, 0x01, 0x2a };
    SecAsn1Item dec = { 0, NULL };
    st = SecAsn1Decode(c, di, sizeof di, kSecAsn1IntegerTemplate, &dec);
    printf("asn1.dec.int=%d\n", (int)st);
    dump_item("asn1.dec.int", &dec);
    // decode via DecodeData
    SecAsn1Item src = { sizeof di, di }, dec2 = { 0, NULL };
    st = SecAsn1DecodeData(c, &src, kSecAsn1IntegerTemplate, &dec2);
    printf("asn1.dec.data=%d\n", (int)st);
    dump_item("asn1.dec.data", &dec2);
    // decode ANY
    SecAsn1Item any = { 0, NULL };
    st = SecAsn1Decode(c, di, sizeof di, kSecAsn1AnyTemplate, &any);
    printf("asn1.dec.any=%d\n", (int)st);
    dump_item("asn1.dec.any", &any);
    // malformed: truncated
    SecAsn1Item bad = { 0, NULL };
    st = SecAsn1Decode(c, di, 2, kSecAsn1IntegerTemplate, &bad);
    printf("asn1.dec.trunc=%d\n", (int)st);
    // malformed: wrong tag
    uint8_t wrong[] = { 0x04, 0x01, 0x00 };
    st = SecAsn1Decode(c, wrong, sizeof wrong, kSecAsn1IntegerTemplate, &bad);
    printf("asn1.dec.wrongtag=%d\n", (int)st);

    // SEQUENCE { utf8 "hi", INTEGER 5 }
    uint8_t sq[] = { 0x30, 0x07, 0x0c, 0x02, 'h', 'i', 0x02, 0x01, 0x05 };
    struct Asn1Seq s;
    decode_hex(c, "asn1.seq", sq, sizeof sq, seqTemplate, &s, sizeof s);
    dump_item("asn1.seq.name", &s.name);
    dump_item("asn1.seq.value", &s.value);
    // re-encode the decoded SEQUENCE
    SecAsn1Item seqOut = { 0, NULL };
    st = SecAsn1EncodeItem(c, &s, seqTemplate, &seqOut);
    printf("asn1.seq.enc=%d equal=%d\n", (int)st, seqOut.Length == sizeof sq && seqOut.Data && !memcmp(seqOut.Data, sq, sizeof sq));
    // BIT STRING decode: Length is in bits, Data is the payload after the pad byte
    uint8_t bs[] = { 0x03, 0x03, 0x04, 0xa0, 0xb0 };
    SecAsn1Item bsi = { 0, NULL };
    st = SecAsn1Decode(c, bs, sizeof bs, kSecAsn1BitStringTemplate, &bsi);
    printf("asn1.dec.bits=%d\n", (int)st);
    printf("asn1.dec.bits.len=%ld\n", (long)bsi.Length);
    hex("asn1.dec.bits", bsi.Data, bsi.Data ? (((size_t)bsi.Length + 7) / 8) : 0);

    // SEQUENCE with optional octet string absent: { INTEGER 7 }
    uint8_t so[] = { 0x30, 0x03, 0x02, 0x01, 0x07 };
    struct Asn1Opt so2;
    decode_hex(c, "asn1.opt.absent", so, sizeof so, optTemplate, &so2, sizeof so2);
    printf("asn1.opt.absent.opt.len=%ld\n", (long)so2.opt.Length);
    dump_item("asn1.opt.absent.num", &so2.num);
    // present
    uint8_t so3[] = { 0x30, 0x06, 0x04, 0x01, 0x09, 0x02, 0x01, 0x07 };
    decode_hex(c, "asn1.opt.present", so3, sizeof so3, optTemplate, &so2, sizeof so2);
    dump_item("asn1.opt.present.opt", &so2.opt);
    dump_item("asn1.opt.present.num", &so2.num);

    // SEQUENCE OF INTEGER
    uint8_t sqi[] = { 0x30, 0x06, 0x02, 0x01, 0x01, 0x02, 0x01, 0x02 };
    struct Asn1SeqOf sf;
    decode_hex(c, "asn1.seqof", sqi, sizeof sqi, seqOfTemplate, &sf, sizeof sf);
    if (sf.items) {
        printf("asn1.seqof.n0=%ld\n", (long)(sf.items[0]->Length));
        printf("asn1.seqof.v0=%d\n", sf.items[0]->Data ? sf.items[0]->Data[0] : -1);
        printf("asn1.seqof.n1=%ld\n", (long)(sf.items[1]->Length));
        printf("asn1.seqof.v1=%d\n", sf.items[1]->Data ? sf.items[1]->Data[0] : -1);
        printf("asn1.seqof.term=%d\n", sf.items[2] == NULL);
    } else printf("asn1.seqof.items=NULL\n");

    // CHOICE picks INTEGER
    uint8_t ch[] = { 0x02, 0x01, 0x33 };
    struct Asn1Choice cd;
    decode_hex(c, "asn1.choice", ch, sizeof ch, choiceTemplate, &cd, sizeof cd);
    dump_item("asn1.choice.item", &cd.chosen);

    // alloc helpers
    SecAsn1Item ai = { 0, NULL };
    st = SecAsn1AllocItem(c, &ai, 5);
    printf("asn1.alloc_item=%d len=%ld\n", (int)st, (long)ai.Length);
    SecAsn1Item ac = { 0, NULL };
    st = SecAsn1AllocCopy(c, "abcd", 4, &ac);
    printf("asn1.alloc_copy=%d len=%ld\n", (int)st, (long)ac.Length);
    hex("asn1.alloc_copy.data", ac.Data, 4);
    SecAsn1Item aci = { 0, NULL };
    SecAsn1Item srci = { 3, (uint8_t *)"xyz" };
    st = SecAsn1AllocCopyItem(c, &srci, &aci);
    printf("asn1.alloc_copy_item=%d len=%ld\n", (int)st, (long)aci.Length);
    hex("asn1.alloc_copy_item.data", aci.Data, 3);
    void *m = SecAsn1Malloc(c, 3);
    printf("asn1.malloc=%s\n", m ? "ok" : "null");
    // oid compare
    uint8_t o1[] = { 0x2a, 0x86, 0x48 }, o2[] = { 0x2a, 0x86, 0x48 }, o3[] = { 0x2a, 0x86, 0x49 };
    SecAsn1Oid oid1 = { 3, o1 }, oid2 = { 3, o2 }, oid3 = { 3, o3 };
    printf("asn1.oid.eq=%d\n", (int)SecAsn1OidCompare(&oid1, &oid2));
    printf("asn1.oid.ne=%d\n", (int)SecAsn1OidCompare(&oid1, &oid3));

    st = SecAsn1CoderRelease(c);
    printf("asn1.release=%d\n", (int)st);
}

// ------------------------------------------------------- SecImportExport
static void section_import(void) {
    CFDataRef der = CFDataCreate(NULL, kB45CertDer, sizeof kB45CertDer);
    CFArrayRef items = NULL;
    SecExternalFormat fmt = kSecFormatUnknown;
    SecExternalItemType itype = kSecItemTypeUnknown;
    OSStatus st = SecItemImport(der, NULL, &fmt, &itype, 0, NULL, NULL, &items);
    printf("imp.der=%d fmt=%u type=%u count=%ld\n", (int)st, (unsigned)fmt, (unsigned)itype, items ? (long)CFArrayGetCount(items) : -1L);
    if (items && CFArrayGetCount(items) > 0) {
        CFTypeRef it = CFArrayGetValueAtIndex(items, 0);
        printf("imp.der.item_cert=%d\n", it && CFGetTypeID(it) == SecCertificateGetTypeID());
        if (it && CFGetTypeID(it) == SecCertificateGetTypeID()) {
            CFDataRef back = SecCertificateCopyData((SecCertificateRef)it);
            printf("imp.der.cert_roundtrip=%d\n", back && CFEqual(back, der));
            if (back) CFRelease(back);
        }
    }
    if (items) { CFRelease(items); items = NULL; }

    // DER certificate with an explicit format hint
    SecExternalFormat hint = kSecFormatX509Cert;
    SecExternalItemType hintType = kSecItemTypeUnknown;
    items = NULL;
    st = SecItemImport(der, NULL, &hint, &hintType, 0, NULL, NULL, &items);
    printf("imp.der.hint=%d fmt=%u type=%u count=%ld\n", (int)st, (unsigned)hint, (unsigned)hintType, items ? (long)CFArrayGetCount(items) : -1L);
    if (items) { CFRelease(items); items = NULL; }

    // Export the DER cert back
    SecCertificateRef cert = SecCertificateCreateWithData(NULL, der);
    CFDataRef outd = NULL;
    if (cert) {
        st = SecItemExport(cert, kSecFormatX509Cert, 0, NULL, &outd);
        printf("exp.der=%d len=%ld equal=%d\n", (int)st, outd ? (long)CFDataGetLength(outd) : -1L, outd ? CFEqual(outd, der) : 0);
        if (outd) { CFRelease(outd); outd = NULL; }
        st = SecItemExport(cert, kSecFormatX509Cert, kSecItemPemArmour, NULL, &outd);
        printf("exp.pem=%d len=%ld\n", (int)st, outd ? (long)CFDataGetLength(outd) : -1L);
        if (outd) {
            const char *p = (const char *)CFDataGetBytePtr(outd);
            CFIndex l = CFDataGetLength(outd);
            printf("exp.pem.head=%.20s\n", p ? p : "");
            printf("exp.pem.tail=%.15s\n", p ? p + (l > 15 ? l - 15 : 0) : "");
            // re-import the PEM
            CFArrayRef items2 = NULL;
            SecExternalFormat fmt2 = kSecFormatUnknown;
            SecExternalItemType it2 = kSecItemTypeUnknown;
            OSStatus st2 = SecItemImport(outd, NULL, &fmt2, &it2, 0, NULL, NULL, &items2);
            printf("imp.pem=%d fmt=%u type=%u count=%ld\n", (int)st2, (unsigned)fmt2, (unsigned)it2, items2 ? (long)CFArrayGetCount(items2) : -1L);
            if (items2 && CFArrayGetCount(items2) > 0) {
                CFTypeRef it = CFArrayGetValueAtIndex(items2, 0);
                printf("imp.pem.item_cert=%d\n", it && CFGetTypeID(it) == SecCertificateGetTypeID());
            }
            if (items2) CFRelease(items2);
            CFRelease(outd);
        }
        CFRelease(cert);
    }
    // Unknown input
    uint8_t junk[] = { 0x01, 0x02, 0x03 };
    CFDataRef jd = CFDataCreate(NULL, junk, sizeof junk);
    items = NULL; fmt = kSecFormatUnknown; itype = kSecItemTypeUnknown;
    st = SecItemImport(jd, NULL, &fmt, &itype, 0, NULL, NULL, &items);
    printf("imp.junk=%d fmt=%u type=%u count=%ld\n", (int)st, (unsigned)fmt, (unsigned)itype, items ? (long)CFArrayGetCount(items) : -1L);
    if (items) CFRelease(items);
    CFRelease(jd);

    // RSA private key: PEM in, DER and PEM out, DER back in
    static const char rsaPem[] =
        "-----BEGIN RSA PRIVATE KEY-----\n"
        "MIICWwIBAAKBgQDcibZNmm6iZLxa1mnvc6uZrBIMajFxkmq5ijt0G/TZq7DdfWwq\n"
        "Z10fikJGaVMDsi64fJDllRXQCaU1feu1e8uItzVoh6+SjfjaP7IP1cMuofmvieCp\n"
        "HKOlhiNHmBF92K8z2+yLboxBSmlYAzv6KxhmbKHc9CEUALTni+hK7u3KjwIDAQAB\n"
        "AoGANTEl/lu0OYjwgTxb+rw8dGkzRTlLyafWBABaTKv9h47IrvN0Zlnd9SCE0bTP\n"
        "qAGPEUJCNI2b4DyjU16WvoQoV9OxXFfin4a0pMCY2ECSUKQ2eQlFkfBbgU0s32VW\n"
        "pGBrsPgkhuzWPUJr0Cz30YuIy+puFnGl6l9cE3jBRBe5ecECQQDu8MHM5CRngaf0\n"
        "vxjB0CULylVDCq2Vb/BDVMm9BdUvDHBR/JlbcdAsHNc89sexX+7JksIKE0tfPkJP\n"
        "H4TI6e3hAkEA7EiaNOh+iN2oNQ86fhF/WcpnJ/lRQFcRau+V70oD/LuqfL8I1uLj\n"
        "5n0MCrppLXvGqqeR/J/EsNd/FXt+A7hmbwJAAiiKl5839Pdm3P8c6iNHMmQRgRmH\n"
        "l+H6+aC6ccqrslEacqMlf333s25PQ223QBLtxUReHFkwRRv63VwbhvUWAQJAfzm4\n"
        "jrSBLYDsiWVhwW/6eoaZdNSyA0refg3zVZ0s+HC0I+dZAxu4SusaCMzGxU7Ychs4\n"
        "aCY+6lmefBq6h5ZK0QJACM9VpXlcAPmPmXZYys6HGvni2rZKhGXUK9rZM+f+HiSo\n"
        "hd0n0AvCBSZLrfEcjRxhu1A4uNIuJBlRfJ2I2+2t/A==\n"
        "-----END RSA PRIVATE KEY-----\n";
    CFDataRef kpem = CFDataCreate(NULL, (const uint8_t *)rsaPem, (CFIndex)strlen(rsaPem));
    items = NULL; fmt = kSecFormatUnknown; itype = kSecItemTypeUnknown;
    st = SecItemImport(kpem, NULL, &fmt, &itype, 0, NULL, NULL, &items);
    printf("imp.key.pem=%d fmt=%u type=%u count=%ld\n", (int)st, (unsigned)fmt, (unsigned)itype, items ? (long)CFArrayGetCount(items) : -1L);
    if (items && CFArrayGetCount(items) > 0) {
        CFTypeRef it = CFArrayGetValueAtIndex(items, 0);
        printf("imp.key.item_key=%d\n", it && CFGetTypeID(it) == SecKeyGetTypeID());
        CFDataRef kder = NULL;
        st = SecItemExport(it, kSecFormatWrappedOpenSSL, 0, NULL, &kder);
        printf("exp.key.der=%d len=%ld\n", (int)st, kder ? (long)CFDataGetLength(kder) : -1L);
        if (kder) {
            CFArrayRef kitems = NULL;
            SecExternalFormat kfmt = kSecFormatWrappedOpenSSL;
            SecExternalItemType ktype = kSecItemTypeUnknown;
            OSStatus kst = SecItemImport(kder, NULL, &kfmt, &ktype, 0, NULL, NULL, &kitems);
            printf("imp.key.der=%d fmt=%u type=%u count=%ld\n", (int)kst, (unsigned)kfmt, (unsigned)ktype, kitems ? (long)CFArrayGetCount(kitems) : -1L);
            if (kitems) CFRelease(kitems);
            CFRelease(kder);
        }
        CFDataRef kpem2 = NULL;
        st = SecItemExport(it, kSecFormatWrappedOpenSSL, kSecItemPemArmour, NULL, &kpem2);
        printf("exp.key.pem=%d equal=%d\n", (int)st, kpem2 ? CFEqual(kpem2, kpem) : 0);
        if (kpem2) CFRelease(kpem2);
    }
    if (items) CFRelease(items);
    CFRelease(kpem);
    CFRelease(der);
}

int main(int argc, char **argv) { sec_test_disable_ui();
    const char *what = argc > 1 ? argv[1] : "all";
    if (!strcmp(what, "all") || !strcmp(what, "acl")) section_acl();
    if (!strcmp(what, "all") || !strcmp(what, "asn1")) section_asn1();
    if (!strcmp(what, "all") || !strcmp(what, "import")) section_import();
    fflush(stdout);
    return 0;
}

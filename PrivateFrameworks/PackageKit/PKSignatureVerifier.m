/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKSignatureVerifier.m -- XAR CMS/X.509 signature inspection via libxar + OpenSSL 3.5.
 * FREEDOM Policy: Transparently reports signature status & certificate chain; NEVER blocks.
 */

#import "PKSignatureVerifier.h"

#include <openssl/asn1.h>
#include <openssl/bio.h>
#include <openssl/cms.h>
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xar/xar.h>

static NSString *x509_name_field(X509_NAME *name, int nid) {
    if (!name) return @"";
    char buf[512];
    int len = X509_NAME_get_text_by_NID(name, nid, buf, (int)sizeof(buf));
    if (len <= 0) return @"";
    return [NSString stringWithUTF8String:buf] ?: @"";
}

static NSString *asn1_time_to_string(const ASN1_TIME *t) {
    if (!t) return @"";
    BIO *bio = BIO_new(BIO_s_mem());
    if (!bio) return @"";
    ASN1_TIME_print(bio, t);
    char *data = NULL;
    long len = BIO_get_mem_data(bio, &data);
    NSString *s = (len > 0 && data) ? [[NSString alloc] initWithBytes:data length:(NSUInteger)len encoding:NSUTF8StringEncoding] : @"";
    BIO_free(bio);
    return s ?: @"";
}

static NSString *x509_sha256_fingerprint(X509 *cert) {
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int md_len = 0;
    if (!X509_digest(cert, EVP_sha256(), md, &md_len) || md_len == 0)
        return @"";
    NSMutableString *hex = [NSMutableString stringWithCapacity:md_len * 3];
    for (unsigned int i = 0; i < md_len; i++) {
        if (i > 0) [hex appendString:@" "];
        [hex appendFormat:@"%02X", md[i]];
    }
    return hex;
}

static PKCertificateInfo *cert_info_from_x509(X509 *cert) {
    PKCertificateInfo *ci = [[PKCertificateInfo alloc] init];
    X509_NAME *subj = X509_get_subject_name(cert);
    ci.commonName = x509_name_field(subj, NID_commonName);
    ci.organization = x509_name_field(subj, NID_organizationName);
    ci.organizationalUnit = x509_name_field(subj, NID_organizationalUnitName);
    ci.notBefore = asn1_time_to_string(X509_get0_notBefore(cert));
    ci.notAfter = asn1_time_to_string(X509_get0_notAfter(cert));
    ci.sha256Fingerprint = x509_sha256_fingerprint(cert);
    int cmp = X509_cmp_current_time(X509_get0_notAfter(cert));
    ci.isExpired = (cmp < 0);
    return ci;
}

@implementation PKCertificateInfo
@end

@implementation PKSignatureInfo

- (NSString *)formattedReportForPackagePath:(NSString *)packagePath {
    NSMutableString *out = [NSMutableString string];
    [out appendFormat:@"Package \"%@\":\n", packagePath.lastPathComponent ?: packagePath];
    [out appendFormat:@"   Status: %@\n", self.statusDescription ?: @"package is unsigned"];
    if (self.certificateChain.count > 0) {
        [out appendString:@"   Certificate Chain:\n"];
        NSUInteger idx = 1;
        for (PKCertificateInfo *ci in self.certificateChain) {
            [out appendFormat:@"    %lu. %@\n", (unsigned long)idx,
                ci.commonName.length > 0 ? ci.commonName : @"(no CN)"];
            if (ci.organization.length > 0)
                [out appendFormat:@"       Organization: %@\n", ci.organization];
            if (ci.organizationalUnit.length > 0)
                [out appendFormat:@"       Team/OU: %@\n", ci.organizationalUnit];
            [out appendFormat:@"       Expires: %@%@\n",
                ci.notAfter ?: @"", ci.isExpired ? @" (EXPIRED)" : @""];
            [out appendFormat:@"       SHA256 Fingerprint:\n           %@\n",
                ci.sha256Fingerprint ?: @""];
            idx++;
        }
    }
    return out;
}

@end

@implementation PKSignatureVerifier

+ (PKSignatureInfo *)verifyPackageAtPath:(NSString *)packagePath {
    PKSignatureInfo *info = [[PKSignatureInfo alloc] init];
    info.status = PKSignatureStatusUnsigned;
    info.statusDescription = @"package is unsigned";
    info.signatureType = @"none";
    info.signatureCryptographicallyValid = NO;
    info.certificateChain = @[];

    if (!packagePath || packagePath.length == 0) return info;

    xar_t x = xar_open(packagePath.fileSystemRepresentation, READ);
    if (!x) return info;

    /* Prefer CMS signature if multiple signatures exist */
    xar_signature_t chosen = NULL;
    for (xar_signature_t s = xar_signature_first(x); s; s = xar_signature_next(s)) {
        if (!chosen) chosen = s;
        const char *st = xar_signature_type(s);
        if (st && strcasecmp(st, "CMS") == 0) {
            chosen = s;
            break;
        }
    }

    if (!chosen) {
        xar_close(x);
        return info;
    }

    const char *stype = xar_signature_type(chosen);
    info.signatureType = stype ? [NSString stringWithUTF8String:stype] : @"unknown";

    /* Extract embedded X.509 certificate chain from XAR TOC */
    NSMutableArray *chain = [NSMutableArray array];
    STACK_OF(X509) *cert_stack = sk_X509_new_null();
    int32_t ncerts = xar_signature_get_x509certificate_count(chosen);
    BOOL any_expired = NO;

    for (int32_t i = 0; i < ncerts; i++) {
        const uint8_t *cdata = NULL;
        uint32_t clen = 0;
        if (xar_signature_get_x509certificate_data(chosen, i, &cdata, &clen) == 0 && cdata && clen > 0) {
            const unsigned char *p = cdata;
            X509 *cert = d2i_X509(NULL, &p, (long)clen);
            if (cert) {
                PKCertificateInfo *ci = cert_info_from_x509(cert);
                if (ci.isExpired) any_expired = YES;
                [chain addObject:ci];
                sk_X509_push(cert_stack, cert);
            }
        }
    }

    uint8_t *data = NULL;
    uint32_t data_len = 0;
    uint8_t *sig_data = NULL;
    uint32_t sig_len = 0;
    off_t sig_off = 0;
    uint8_t copy_rc = xar_signature_copy_signed_data(chosen, &data, &data_len, &sig_data, &sig_len, &sig_off);

    BOOL crypto_ok = NO;
    BOOL trusted_ok = NO;

    if (copy_rc == 0 && data && data_len > 0 && sig_data && sig_len > 0) {
        if (stype && strcasecmp(stype, "CMS") == 0) {
            const unsigned char *sp = sig_data;
            CMS_ContentInfo *cms = d2i_CMS_ContentInfo(NULL, &sp, (long)sig_len);
            if (cms) {
                /* If TOC had no certs, extract signers from CMS itself */
                if (chain.count == 0) {
                    STACK_OF(X509) *signers = CMS_get0_signers(cms);
                    if (signers) {
                        for (int i = 0; i < sk_X509_num(signers); i++) {
                            X509 *sc = sk_X509_value(signers, i);
                            if (sc) {
                                PKCertificateInfo *ci = cert_info_from_x509(sc);
                                if (ci.isExpired) any_expired = YES;
                                [chain addObject:ci];
                            }
                        }
                        sk_X509_free(signers);
                    }
                }

                /* 1. Verify cryptographic digest/signature (ignoring trust store) */
                BIO *content_bio = BIO_new_mem_buf(data, (int)data_len);
                if (content_bio) {
                    if (CMS_verify(cms, cert_stack, NULL, content_bio, NULL,
                                   CMS_BINARY | CMS_NO_SIGNER_CERT_VERIFY) == 1) {
                        crypto_ok = YES;
                    }
                    BIO_free(content_bio);
                }

                /* 2. Check chain trust against system CA bundle (/etc/ssl/cert.pem) */
                if (crypto_ok && !any_expired) {
                    X509_STORE *store = X509_STORE_new();
                    if (store) {
                        if (access("/etc/ssl/cert.pem", R_OK) == 0) {
                            X509_STORE_load_locations(store, "/etc/ssl/cert.pem", NULL);
                        }
                        BIO *tbio = BIO_new_mem_buf(data, (int)data_len);
                        if (tbio) {
                            if (CMS_verify(cms, cert_stack, store, tbio, NULL, CMS_BINARY) == 1) {
                                trusted_ok = YES;
                            }
                            BIO_free(tbio);
                        }
                        X509_STORE_free(store);
                    }
                }
                CMS_ContentInfo_free(cms);
            }
        } else if (sk_X509_num(cert_stack) > 0) {
            /* RSA signature fallback verification */
            X509 *leaf = sk_X509_value(cert_stack, 0);
            EVP_PKEY *pkey = X509_get0_pubkey(leaf);
            if (pkey) {
                EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new(pkey, NULL);
                if (pctx && EVP_PKEY_verify_init(pctx) == 1) {
                    const EVP_MD *md = (data_len == 32) ? EVP_sha256() : EVP_sha1();
                    EVP_PKEY_CTX_set_signature_md(pctx, md);
                    if (EVP_PKEY_verify(pctx, sig_data, sig_len, data, data_len) == 1) {
                        crypto_ok = YES;
                    }
                }
                if (pctx) EVP_PKEY_CTX_free(pctx);
            }
        }
    }

    free(data);
    free(sig_data);
    sk_X509_pop_free(cert_stack, X509_free);
    xar_close(x);

    info.certificateChain = [chain copy];
    info.signatureCryptographicallyValid = crypto_ok;

    if (trusted_ok && !any_expired) {
        info.status = PKSignatureStatusSignedTrusted;
        info.statusDescription = @"signed by a developer certificate";
    } else if (crypto_ok || chain.count > 0) {
        info.status = PKSignatureStatusSignedUntrusted;
        info.statusDescription = @"signed (untrusted / self-signed / expired certificate)";
    } else {
        info.status = PKSignatureStatusSignedInvalid;
        info.statusDescription = @"signed (untrusted / self-signed / expired certificate)";
    }
    return info;
}

@end

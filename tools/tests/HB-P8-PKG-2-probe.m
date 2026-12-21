/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-PKG-2-probe.m -- In-guest LaunchServices UTI + LSRegisterURL verification probe
 * (and OpenSSL 3.5 CMS flat-pkg signing helper) for P8-PKG-2.
 */

#import <CoreFoundation/CoreFoundation.h>
#import <CoreServices/CoreServices.h>
#import <Foundation/Foundation.h>
#import <PackageKit/PackageKit.h>
#include "LaunchServices.h"

#include <xar/xar.h>
#include <openssl/bio.h>
#include <openssl/cms.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        printf("PASS: %s%s%s\n", name, detail ? " " : "", detail ? detail : "");
    } else {
        printf("FAIL: %s%s%s\n", name, detail ? " " : "", detail ? detail : "");
        fails++;
    }
}

struct probe_cms_ctx {
    X509     *cert;
    EVP_PKEY *pkey;
    size_t    sig_len;
};

static int32_t probe_cms_signer(xar_signature_t sig, void *context,
                                uint8_t *data, uint32_t length,
                                uint8_t **signed_data, uint32_t *signed_length) {
    (void)sig;
    struct probe_cms_ctx *sc = (struct probe_cms_ctx *)context;
    BIO *in = BIO_new_mem_buf(data, (int)length);
    if (!in) return -1;
    CMS_ContentInfo *cms = CMS_sign(sc->cert, sc->pkey, NULL, in,
                                    CMS_DETACHED | CMS_BINARY | CMS_NOSMIMECAP | CMS_NOATTR);
    BIO_free(in);
    if (!cms) return -1;
    int der_len = i2d_CMS_ContentInfo(cms, NULL);
    if (der_len <= 0 || (size_t)der_len > sc->sig_len) {
        CMS_ContentInfo_free(cms);
        return -1;
    }
    uint8_t *buf = calloc(1, sc->sig_len);
    unsigned char *p = buf;
    i2d_CMS_ContentInfo(cms, &p);
    CMS_ContentInfo_free(cms);
    *signed_data = buf;
    *signed_length = (uint32_t)sc->sig_len;
    return 0;
}

static int add_dir_to_xar(xar_t x, const char *rel) {
    DIR *dp = opendir(rel);
    if (!dp) return -1;
    struct dirent *de;
    int rc = 0;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char child[PATH_MAX];
        if (strcmp(rel, ".") == 0)
            snprintf(child, sizeof(child), "%s", de->d_name);
        else
            snprintf(child, sizeof(child), "%s/%s", rel, de->d_name);
        struct stat st;
        if (lstat(child, &st) != 0) continue;
        if (!xar_add(x, child)) { rc = -1; break; }
        if (S_ISDIR(st.st_mode)) {
            if (add_dir_to_xar(x, child) != 0) { rc = -1; break; }
        }
    }
    closedir(dp);
    return rc;
}

static int sign_expanded_dir(const char *src_dir, const char *cert_path,
                             const char *key_path, const char *out_pkg) {
    FILE *cfp = fopen(cert_path, "r");
    FILE *kfp = fopen(key_path, "r");
    if (!cfp || !kfp) {
        if (cfp) fclose(cfp);
        if (kfp) fclose(kfp);
        return 1;
    }
    struct probe_cms_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.cert = PEM_read_X509(cfp, NULL, NULL, NULL);
    ctx.pkey = PEM_read_PrivateKey(kfp, NULL, NULL, NULL);
    fclose(cfp);
    fclose(kfp);
    if (!ctx.cert || !ctx.pkey) return 1;

    uint8_t dummy[32] = {0};
    BIO *dbio = BIO_new_mem_buf(dummy, sizeof(dummy));
    CMS_ContentInfo *dcms = CMS_sign(ctx.cert, ctx.pkey, NULL, dbio,
                                     CMS_DETACHED | CMS_BINARY | CMS_NOSMIMECAP | CMS_NOATTR);
    BIO_free(dbio);
    int est = dcms ? i2d_CMS_ContentInfo(dcms, NULL) : 0;
    if (dcms) CMS_ContentInfo_free(dcms);
    if (est <= 0) return 1;
    ctx.sig_len = (size_t)est;

    xar_t x = xar_open(out_pkg, WRITE);
    if (!x) return 1;
    xar_opt_set(x, XAR_OPT_TOCCKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_FILECKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_COMPRESSION, XAR_OPT_VAL_NONE);

    xar_signature_t xsig = xar_signature_new_extended(x, "CMS", (int32_t)ctx.sig_len, probe_cms_signer, &ctx);
    if (xsig) {
        int clen = i2d_X509(ctx.cert, NULL);
        if (clen > 0) {
            unsigned char *cder = malloc((size_t)clen);
            unsigned char *cp = cder;
            i2d_X509(ctx.cert, &cp);
            xar_signature_add_x509certificate(xsig, cder, (uint32_t)clen);
            free(cder);
        }
    }

    char oldcwd[PATH_MAX];
    if (!getcwd(oldcwd, sizeof(oldcwd))) oldcwd[0] = '\0';
    int rc = 0;
    if (chdir(src_dir) != 0 || add_dir_to_xar(x, ".") != 0) rc = 1;
    if (oldcwd[0]) (void)chdir(oldcwd);
    if (xar_close(x) != 0) rc = 1;

    X509_free(ctx.cert);
    EVP_PKEY_free(ctx.pkey);
    return rc;
}

int main(int argc, char *argv[]) {
    @autoreleasepool {
        if (argc == 6 && strcmp(argv[1], "--sign-dir") == 0) {
            return sign_expanded_dir(argv[2], argv[3], argv[4], argv[5]);
        }

        printf("=== HB-P8-PKG-2-probe starting ===\n");

        /* 1. Verify pkg & mpkg UTI mappings and conformance in LaunchServices */
        CFStringRef pkgUTI = UTTypeCreatePreferredIdentifierForTag(
            kUTTagClassFilenameExtension, CFSTR("pkg"), NULL);
        check(pkgUTI != NULL &&
              CFStringCompare(pkgUTI, CFSTR("com.apple.installer-package-archive"), 0) == kCFCompareEqualTo,
              "uti.pkg_extension_maps_to_installer_package_archive", NULL);

        CFStringRef mpkgUTI = UTTypeCreatePreferredIdentifierForTag(
            kUTTagClassFilenameExtension, CFSTR("mpkg"), NULL);
        check(mpkgUTI != NULL &&
              CFStringCompare(mpkgUTI, CFSTR("com.apple.installer-meta-package"), 0) == kCFCompareEqualTo,
              "uti.mpkg_extension_maps_to_installer_meta_package", NULL);

        check(pkgUTI != NULL && UTTypeConformsTo(pkgUTI, CFSTR("public.archive")) &&
              UTTypeConformsTo(pkgUTI, CFSTR("public.data")),
              "uti.pkg_conforms_to_archive_and_data", NULL);

        check(mpkgUTI != NULL && UTTypeConformsTo(mpkgUTI, CFSTR("com.apple.package")) &&
              UTTypeConformsTo(mpkgUTI, CFSTR("public.directory")),
              "uti.mpkg_conforms_to_package_and_directory", NULL);

        if (pkgUTI) CFRelease(pkgUTI);
        if (mpkgUTI) CFRelease(mpkgUTI);

        /* 2. Verify installed .app was registered via LSRegisterURL */
        const char *bundleID = (argc > 1) ? argv[1] : "org.edenos.pkg2.demoapp";
        CFStringRef bid = CFStringCreateWithCString(kCFAllocatorDefault, bundleID, kCFStringEncodingUTF8);
        CFArrayRef urls = LSCopyApplicationURLsForBundleIdentifier(bid, NULL);
        int found_app = 0;
        if (urls && CFArrayGetCount(urls) > 0) {
            CFURLRef u = (CFURLRef)CFArrayGetValueAtIndex(urls, 0);
            char pbuf[1024] = {0};
            if (CFURLGetFileSystemRepresentation(u, true, (UInt8 *)pbuf, sizeof(pbuf))) {
                found_app = (strstr(pbuf, "Pkg2Demo.app") != NULL);
            }
        }
        check(found_app, "launchservices.installed_app_registered_via_LSRegisterURL", bundleID);
        if (urls) CFRelease(urls);
        if (bid) CFRelease(bid);

        printf("=== HB-P8-PKG-2-probe done (fails=%d) ===\n", fails);
        return fails == 0 ? 0 : 1;
    }
}

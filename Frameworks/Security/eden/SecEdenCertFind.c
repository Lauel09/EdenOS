/* SPDX-License-Identifier: MPL-2.0 */
/* SecCertificateFindByEmail / SecCertificateFindBySubjectKeyID: search the
   given keychain(s) for a certificate matching an rfc822 SAN or a subject
   key identifier.  The keychain item search is Eden's SecItemCopyMatching. */
#include "SecEden.h"
#include "Security.h"
#include <string.h>

static CFArrayRef certs_in_keychain(CFTypeRef keychain) {
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!q) return NULL;
    CFDictionarySetValue(q, kSecClass, kSecClassCertificate);
    CFDictionarySetValue(q, kSecReturnRef, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitAll);
    if (keychain) CFDictionarySetValue(q, kSecUseKeychain, keychain);
    CFTypeRef res = NULL;
    OSStatus st = SecItemCopyMatching(q, &res);
    CFRelease(q);
    if (st != 0 || !res) return NULL;
    if (CFGetTypeID(res) == CFArrayGetTypeID()) return (CFArrayRef)res;
    CFArrayRef one = CFArrayCreate(kCFAllocatorDefault, &res, 1, &kCFTypeArrayCallBacks);
    CFRelease(res);
    return one;
}

static CFIndex keychain_count(CFTypeRef keychainOrArray) {
    if (!keychainOrArray) return 0;
    if (CFGetTypeID(keychainOrArray) == CFArrayGetTypeID()) return CFArrayGetCount((CFArrayRef)keychainOrArray);
    return 1;
}

static CFTypeRef keychain_at(CFTypeRef keychainOrArray, CFIndex i) {
    if (!keychainOrArray) return NULL;
    if (CFGetTypeID(keychainOrArray) == CFArrayGetTypeID()) return CFArrayGetValueAtIndex((CFArrayRef)keychainOrArray, i);
    return i == 0 ? keychainOrArray : NULL;
}

OSStatus SecCertificateFindByEmail(CFTypeRef keychainOrArray, const char *emailAddress, SecCertificateRef *certificate) {
    if (!certificate) return -50;
    *certificate = NULL;
    if (!keychainOrArray || !emailAddress) return -50;
    CFStringRef want = CFStringCreateWithCString(kCFAllocatorDefault, emailAddress, kCFStringEncodingUTF8);
    if (!want) return -50;
    CFIndex n = keychain_count(keychainOrArray);
    for (CFIndex k = 0; k < n && !*certificate; k++) {
        CFArrayRef certs = certs_in_keychain(keychain_at(keychainOrArray, k));
        if (!certs) continue;
        for (CFIndex i = 0; i < CFArrayGetCount(certs); i++) {
            SecCertificateRef cert = (SecCertificateRef)CFArrayGetValueAtIndex(certs, i);
            CFArrayRef emails = SecCertificateCopyRFC822NamesFromSAN(cert);
            bool hit = false;
            if (emails) {
                for (CFIndex j = 0; j < CFArrayGetCount(emails) && !hit; j++)
                    hit = CFStringCompare((CFStringRef)CFArrayGetValueAtIndex(emails, j), want, kCFCompareCaseInsensitive) == kCFCompareEqualTo;
                CFRelease(emails);
            }
            if (hit) { *certificate = cert; CFRetain(cert); break; }
        }
        CFRelease(certs);
    }
    CFRelease(want);
    return *certificate ? 0 : -25300;
}

OSStatus SecCertificateFindBySubjectKeyID(CFTypeRef keychainOrArray, const CSSM_DATA *subjectKeyID, SecCertificateRef *certificate) {
    if (!certificate) return -50;
    *certificate = NULL;
    if (!keychainOrArray) return -50;
    /* The host answers 4 (not -50) when the keychain list is usable but the
       key ID pointer is NULL. */
    if (!subjectKeyID || !subjectKeyID->Data) return 4;
    CFIndex n = keychain_count(keychainOrArray);
    for (CFIndex k = 0; k < n && !*certificate; k++) {
        CFArrayRef certs = certs_in_keychain(keychain_at(keychainOrArray, k));
        if (!certs) continue;
        for (CFIndex i = 0; i < CFArrayGetCount(certs); i++) {
            SecCertificateRef cert = (SecCertificateRef)CFArrayGetValueAtIndex(certs, i);
            CFDataRef skid = SecCertificateGetSubjectKeyID(cert);
            if (skid && (size_t)CFDataGetLength(skid) == subjectKeyID->Length &&
                memcmp(CFDataGetBytePtr(skid), subjectKeyID->Data, subjectKeyID->Length) == 0) {
                *certificate = cert;
                CFRetain(cert);
                CFRelease(skid);
                break;
            }
            if (skid) CFRelease(skid);
        }
        CFRelease(certs);
    }
    return *certificate ? 0 : -25300;
}

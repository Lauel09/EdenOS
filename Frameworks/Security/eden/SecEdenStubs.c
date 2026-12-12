#include "SecEden.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

void sec_unimpl_once(const char *sym) {
    static char seen[256][64];
    static int nseen = 0;
    for (int i = 0; i < nseen; i++) if (strcmp(seen[i], sym) == 0) return;
    if (nseen < 256) { strncpy(seen[nseen], sym, 63); seen[nseen][63] = 0; nseen++; }
    fprintf(stderr, "[EDEN-UNIMPL] Security %s\n", sym);
    fflush(stderr);
}

#define UNIMPL_OSSTATUS(fn) OSStatus fn(void *a1, void *a2, void *a3) { (void)a1; (void)a2; (void)a3; sec_unimpl_once(#fn); return -4; }

UNIMPL_OSSTATUS(SecKeychainOpen)
UNIMPL_OSSTATUS(SecKeychainCreate)
UNIMPL_OSSTATUS(SecKeychainClose)
UNIMPL_OSSTATUS(SecKeychainUnlock)
UNIMPL_OSSTATUS(SecKeychainLock)
UNIMPL_OSSTATUS(SecKeychainGetStatus)
UNIMPL_OSSTATUS(SecKeychainSetUserInteractionAllowed)
UNIMPL_OSSTATUS(SecKeychainFindGenericPassword)
UNIMPL_OSSTATUS(SecKeychainFindInternetPassword)
UNIMPL_OSSTATUS(SecKeychainAddGenericPassword)
UNIMPL_OSSTATUS(SecKeychainItemCopyContent)
UNIMPL_OSSTATUS(SecTrustCopyCertificateChain)

void *SecKeyCreateRandomKey(void *a1, void *a2) { (void)a1; (void)a2; sec_unimpl_once("SecKeyCreateRandomKey"); return NULL; }
void *SecKeyCreateFromData(void *a1, void *a2, void *a3) { (void)a1; (void)a2; (void)a3; sec_unimpl_once("SecKeyCreateFromData"); return NULL; }
void *SecKeyCopyPublicKey(void *a1) { (void)a1; sec_unimpl_once("SecKeyCopyPublicKey"); return NULL; }
void *SecKeyCopyPrivateKey(void *a1) { (void)a1; sec_unimpl_once("SecKeyCopyPrivateKey"); return NULL; }
CFDictionaryRef SecCertificateCopyValues(SecCertificateRef cert, CFArrayRef keys, CFErrorRef *error) {
    (void)cert; (void)keys; if (error) *error = NULL;
    sec_unimpl_once("SecCertificateCopyValues");
    return NULL;
}

OSStatus SecRandomCopyBytes(CFTypeRef alloc, CFIndex count, uint8_t *bytes) {
    (void)alloc;
    if (!bytes || count < 0) return -50;
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return -4;
    CFIndex done = 0;
    while (done < count) {
        ssize_t r = read(fd, bytes + done, count - done);
        if (r <= 0) { close(fd); return -4; }
        done += r;
    }
    close(fd);
    return 0;
}

CFStringRef SecCopyErrorMessageString(OSStatus err, void *reserved) {
    (void)reserved;
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("OSStatus error %d"), (int)err);
}

CFStringRef kSecClass, kSecReturnRef, kSecReturnData, kSecReturnAttributes, kSecReturnPersistentRef;
CFStringRef kSecMatchLimit, kSecMatchLimitOne, kSecMatchLimitAll;
CFStringRef kSecClassCertificate, kSecClassKey, kSecClassIdentity, kSecClassGenericPassword, kSecClassInternetPassword;
CFStringRef kSecAttrAccount, kSecAttrService, kSecAttrLabel;
CFStringRef kSecValueRef, kSecValueData;
CFStringRef kSecAttrApplicationLabel, kSecAttrPublicKeyHash, kSecImportItemIdentity, kSecMatchPolicy;

__attribute__((constructor)) static void sec_init_constants(void) {
    kSecClass = CFStringCreateWithCString(NULL, "class", kCFStringEncodingUTF8);
    kSecReturnRef = CFStringCreateWithCString(NULL, "r_Ref", kCFStringEncodingUTF8);
    kSecReturnData = CFStringCreateWithCString(NULL, "r_Data", kCFStringEncodingUTF8);
    kSecReturnAttributes = CFStringCreateWithCString(NULL, "r_Attributes", kCFStringEncodingUTF8);
    kSecReturnPersistentRef = CFStringCreateWithCString(NULL, "r_PersistentRef", kCFStringEncodingUTF8);
    kSecMatchLimit = CFStringCreateWithCString(NULL, "m_Limit", kCFStringEncodingUTF8);
    kSecMatchLimitOne = CFStringCreateWithCString(NULL, "m_LimitOne", kCFStringEncodingUTF8);
    kSecMatchLimitAll = CFStringCreateWithCString(NULL, "m_LimitAll", kCFStringEncodingUTF8);
    kSecClassCertificate = CFStringCreateWithCString(NULL, "cert", kCFStringEncodingUTF8);
    kSecClassKey = CFStringCreateWithCString(NULL, "keys", kCFStringEncodingUTF8);
    kSecClassIdentity = CFStringCreateWithCString(NULL, "idnt", kCFStringEncodingUTF8);
    kSecClassGenericPassword = CFStringCreateWithCString(NULL, "genp", kCFStringEncodingUTF8);
    kSecClassInternetPassword = CFStringCreateWithCString(NULL, "inet", kCFStringEncodingUTF8);
    kSecAttrAccount = CFStringCreateWithCString(NULL, "acct", kCFStringEncodingUTF8);
    kSecAttrService = CFStringCreateWithCString(NULL, "svce", kCFStringEncodingUTF8);
    kSecAttrLabel = CFStringCreateWithCString(NULL, "labl", kCFStringEncodingUTF8);
    kSecValueRef = CFStringCreateWithCString(NULL, "v_Ref", kCFStringEncodingUTF8);
    kSecValueData = CFStringCreateWithCString(NULL, "v_Data", kCFStringEncodingUTF8);
    kSecAttrApplicationLabel = CFStringCreateWithCString(NULL, "klbl", kCFStringEncodingUTF8);
    kSecAttrPublicKeyHash = CFStringCreateWithCString(NULL, "pkhh", kCFStringEncodingUTF8);
    kSecImportItemIdentity = CFStringCreateWithCString(NULL, "identity", kCFStringEncodingUTF8);
    kSecMatchPolicy = CFStringCreateWithCString(NULL, "m_Policy", kCFStringEncodingUTF8);
}

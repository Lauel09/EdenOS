#ifndef EDEN_SECURITY_H
#define EDEN_SECURITY_H
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdbool.h>

typedef uint32_t SecTrustResultType;
enum {
    kSecTrustResultInvalid = 0,
    kSecTrustResultProceed = 1,
    kSecTrustResultDeny = 3,
    kSecTrustResultUnspecified = 4,
    kSecTrustResultRecoverableTrustFailure = 5,
    kSecTrustResultFatalTrustFailure = 6,
    kSecTrustResultOtherError = 7
};
typedef struct __SecCertificate *SecCertificateRef;
typedef struct __SecPolicy *SecPolicyRef;
typedef struct __SecTrust *SecTrustRef;
typedef struct __SecKey *SecKeyRef;
typedef const struct AuthorizationOpaqueRef *AuthorizationRef;

CFTypeID SecCertificateGetTypeID(void);
SecCertificateRef SecCertificateCreateWithData(CFAllocatorRef allocator, CFDataRef data);
CFDataRef SecCertificateCopyData(SecCertificateRef certificate);
CFDataRef SecCertificateCopyIssuerSequence(SecCertificateRef certificate);
CFDataRef SecCertificateCopySubjectSequence(SecCertificateRef certificate);
OSStatus SecCertificateCopyCommonName(SecCertificateRef certificate, CFStringRef *commonName);
CFStringRef SecCertificateCopySubjectSummary(SecCertificateRef certificate);
SecKeyRef SecCertificateCopyPublicKey(SecCertificateRef certificate);
CFDictionaryRef SecCertificateCopyValues(SecCertificateRef certificate, CFArrayRef keys, CFErrorRef *error);

CFTypeID SecPolicyGetTypeID(void);
SecPolicyRef SecPolicyCreateBasicX509(void);
SecPolicyRef SecPolicyCreateSSL(Boolean server, CFStringRef hostname);

CFTypeID SecTrustGetTypeID(void);
OSStatus SecTrustCreateWithCertificates(CFTypeRef certificates, CFTypeRef policies, SecTrustRef *trust);
OSStatus SecTrustSetPolicies(SecTrustRef trust, CFTypeRef policies);
OSStatus SecTrustCopyPolicies(SecTrustRef trust, CFArrayRef *policies);
OSStatus SecTrustSetAnchorCertificates(SecTrustRef trust, CFArrayRef anchors);
OSStatus SecTrustSetAnchorCertificatesOnly(SecTrustRef trust, Boolean only);
OSStatus SecTrustCopyCustomAnchorCertificates(SecTrustRef trust, CFArrayRef *anchors);
OSStatus SecTrustSetVerifyDate(SecTrustRef trust, CFDateRef verifyDate);
bool SecTrustEvaluateWithError(SecTrustRef trust, CFErrorRef *error);
OSStatus SecTrustEvaluate(SecTrustRef trust, SecTrustResultType *result);
OSStatus SecTrustGetTrustResult(SecTrustRef trust, SecTrustResultType *result);
CFIndex SecTrustGetCertificateCount(SecTrustRef trust);
SecCertificateRef SecTrustGetCertificateAtIndex(SecTrustRef trust, CFIndex ix);
Boolean SecTrustGetAnchorCertificatesOnly(SecTrustRef trust);

OSStatus SecRandomCopyBytes(CFTypeRef alloc, CFIndex count, uint8_t *bytes);
CFStringRef SecCopyErrorMessageString(OSStatus err, void *reserved);

extern CFStringRef kSecClass, kSecReturnRef, kSecReturnData, kSecReturnAttributes, kSecReturnPersistentRef;
extern CFStringRef kSecMatchLimit, kSecMatchLimitOne, kSecMatchLimitAll;
extern CFStringRef kSecClassCertificate, kSecClassKey, kSecClassIdentity, kSecClassGenericPassword, kSecClassInternetPassword;
extern CFStringRef kSecAttrAccount, kSecAttrService, kSecAttrLabel;
extern CFStringRef kSecValueRef, kSecValueData;
extern CFStringRef kSecAttrApplicationLabel, kSecAttrPublicKeyHash, kSecImportItemIdentity, kSecMatchPolicy;

SecKeyRef SecCertificateCopyKey(SecCertificateRef certificate);
SecKeyRef SecTrustCopyPublicKey(SecTrustRef trust);
SecKeyRef SecTrustCopyKey(SecTrustRef trust);
CFDataRef SecKeyCopyExternalRepresentation(SecKeyRef key, CFErrorRef *error);
typedef struct __SecIdentity *SecIdentityRef;
OSStatus SecIdentityCreateWithCertificate(CFTypeRef keychainOrArray, SecCertificateRef certificateRef, SecIdentityRef *identityRef);
OSStatus SecIdentityCopyCertificate(SecIdentityRef identityRef, SecCertificateRef *certificateRef);
OSStatus SecIdentityCopyPrivateKey(SecIdentityRef identityRef, SecKeyRef *privateKeyRef);
CFTypeID SecKeyGetTypeID(void);
CFTypeID SecIdentityGetTypeID(void);
CFStringRef SecCertificateCopyLongDescription(SecCertificateRef certificate);
typedef uint32_t SecExternalFormat;
typedef struct SecItemImportExportKeyParameters *SecItemImportExportKeyParameters;
OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result);
OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result);
OSStatus SecItemDelete(CFDictionaryRef query);
OSStatus SecItemUpdate(CFDictionaryRef query, CFDictionaryRef attributesToUpdate);
OSStatus SecItemImport(CFDataRef data, SecExternalFormat inputFormat, SecItemImportExportKeyParameters *keyParams, CFTypeRef *outItems);
OSStatus SecItemExport(CFTypeRef query, CFDataRef *data, void *a3, void *a4);

typedef struct SSLContext *SSLContextRef;
typedef void *SSLConnectionRef;
typedef uint32_t SSLCipherSuite;
typedef int SSLProtocol;
typedef int SSLProtocolSide;
typedef int SSLConnectionType;
typedef int SSLSessionOption;
typedef OSStatus (*SSLReadFunc)(const void *connection, void *data, size_t *dataLength);
typedef OSStatus (*SSLWriteFunc)(const void *connection, const void *data, size_t *dataLength);
typedef SSLReadFunc SSLReadFunction;
typedef SSLWriteFunc SSLWriteFunction;
enum {
    kSSLServerSide = 0,
    kSSLClientSide = 1,
    kSSLStreamType = 0,
    kSSLDatagramType = 1,
    kSSLSessionOptionBreakOnServerAuth = 0,
    kSSLSessionOptionBreakOnCertRequested = 1,
    kSSLSessionOptionBreakOnClientAuth = 2,
    kSSLSessionOptionFalseStart = 3,
    kSSLSessionOptionSendOneByteRecord = 4,
    kSSLSessionOptionAllowServerIdentityChange = 5,
    kSSLSessionOptionFallback = 6,
    kSSLSessionOptionBreakOnClientHello = 7,
    kSSLSessionOptionAllowRenegotiation = 8,
    kSSLSessionOptionEnableSessionTickets = 9,
    kSSLProtocolUnknown = 0,
    kSSLProtocol2 = 1,
    kSSLProtocol3 = 2,
    kTLSProtocol1 = 4,
    kTLSProtocol11 = 7,
    kTLSProtocol12 = 8,
    kTLSProtocol13 = 10
};
#ifndef EDEN_ERRSSL_DEFINED
#define EDEN_ERRSSL_DEFINED
#define errSSLProtocol (-9800)
#define errSSLNegotiation (-9801)
#define errSSLFatalAlert (-9802)
#define errSSLWouldBlock (-9803)
#define errSSLClosedGraceful (-9805)
#define errSSLClosedAbort (-9806)
#define errSSLXCertChainInvalid (-9807)
#define errSSLBadCert (-9808)
#define errSSLCrypto (-9809)
#define errSSLInternal (-9810)
#define errSSLUnknownRootCert (-9812)
#define errSSLNoRootCert (-9813)
#define errSSLCertExpired (-9814)
#define errSSLCertNotYetValid (-9815)
#define errSSLClosedNoNotify (-9816)
#define errSSLBufferOverflow (-9817)
#define errSSLBadCipherSuite (-9818)
#define errSSLPeerUnexpectedMsg (-9819)
#define errSSLPeerBadRecordMac (-9820)
#define errSSLPeerDecryptionFail (-9821)
#define errSSLRecordOverflow (-9822)
#define errSSLPeerRecordOverflow (-9822)
#define errSSLPeerHandshakeFail (-9824)
#define errSSLPeerBadCert (-9825)
#define errSSLHostNameMismatch (-9843)
#define errSSLConnectionRefused (-9844)
#define errSSLPeerAuthCompleted (-9841)
#define errSSLClientCertRequested (-9842)
#endif

SSLContextRef SSLCreateContext(CFAllocatorRef allocator, SSLProtocolSide protocolSide, SSLConnectionType connectionType);
OSStatus SSLDisposeContext(SSLContextRef context);
CFTypeID SSLContextGetTypeID(void);
OSStatus SSLSetConnection(SSLContextRef context, SSLConnectionRef connection);
OSStatus SSLGetConnection(SSLContextRef context, SSLConnectionRef *connection);
OSStatus SSLSetIOFuncs(SSLContextRef context, SSLReadFunction readFunc, SSLWriteFunction writeFunc);
OSStatus SSLSetPeerDomainName(SSLContextRef context, const char *peerName, size_t peerNameLen);
OSStatus SSLGetPeerDomainNameLength(SSLContextRef context, size_t *peerNameLen);
OSStatus SSLGetPeerDomainName(SSLContextRef context, char *peerName, size_t *peerNameLen);
OSStatus SSLSetCertificate(SSLContextRef context, CFArrayRef certRefs);
OSStatus SSLSetSessionOption(SSLContextRef context, SSLSessionOption option, Boolean value);
OSStatus SSLGetSessionOption(SSLContextRef context, SSLSessionOption option, Boolean *value);
OSStatus SSLSetPeerID(SSLContextRef context, const void *peerID, size_t peerIDLen);
OSStatus SSLSetProtocolVersionMin(SSLContextRef context, SSLProtocol minVersion);
OSStatus SSLSetProtocolVersionMax(SSLContextRef context, SSLProtocol maxVersion);
OSStatus SSLGetProtocolVersionMin(SSLContextRef context, SSLProtocol *minVersion);
OSStatus SSLGetProtocolVersionMax(SSLContextRef context, SSLProtocol *maxVersion);
OSStatus SSLSetProtocolVersion(SSLContextRef context, SSLProtocol version);
OSStatus SSLSetEnableCertVerify(SSLContextRef context, Boolean verify);
OSStatus SSLGetEnableCertVerify(SSLContextRef context, Boolean *verify);
OSStatus SSLHandshake(SSLContextRef context);
OSStatus SSLRead(SSLContextRef context, void *data, size_t dataLength, size_t *processed);
OSStatus SSLWrite(SSLContextRef context, const void *data, size_t dataLength, size_t *processed);
OSStatus SSLClose(SSLContextRef context);
OSStatus SSLSetEnabledCiphers(SSLContextRef context, const SSLCipherSuite *ciphers, size_t numCiphers);
OSStatus SSLGetNumberSupportedCiphers(SSLContextRef context, size_t *numCiphers);
OSStatus SSLGetSupportedCiphers(SSLContextRef context, SSLCipherSuite *ciphers, size_t *numCiphers);
OSStatus SSLGetNumberEnabledCiphers(SSLContextRef context, size_t *numCiphers);
OSStatus SSLGetEnabledCiphers(SSLContextRef context, SSLCipherSuite *ciphers, size_t *numCiphers);
OSStatus SSLGetNegotiatedCipher(SSLContextRef context, SSLCipherSuite *cipherSuite);
OSStatus SSLGetNegotiatedProtocolVersion(SSLContextRef context, SSLProtocol *protocolVersion);
OSStatus SSLCopyPeerTrust(SSLContextRef context, SecTrustRef *peerTrust);
OSStatus SSLCopyPeerCertificates(SSLContextRef context, CFArrayRef *certs);
OSStatus SSLSetALPNProtocols(SSLContextRef context, CFArrayRef alpnProtocols);
OSStatus SSLCopyALPNProtocols(SSLContextRef context, CFArrayRef *alpnProtocols);
OSStatus SSLGetBufferedReadSize(SSLContextRef context, size_t *bufferedSize);

#endif

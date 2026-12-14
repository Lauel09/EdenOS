#ifndef EDEN_SECURITY_H
#define EDEN_SECURITY_H
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/types.h>
#if __has_include(<mach/message.h>)
#include <mach/message.h>
#else
typedef struct { uint32_t val[8]; } audit_token_t;

#endif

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

/* Minimal CSSM compatibility types (macOS declares these in cssmtype.h). */
#ifndef EDEN_CSSM_TYPES
#define EDEN_CSSM_TYPES
typedef struct cssm_data { size_t Length; uint8_t *Data; } CSSM_DATA, *CSSM_DATA_PTR;
typedef CSSM_DATA CSSM_OID;
typedef uint32_t CSSM_CERT_TYPE;
typedef uint32_t CSSM_CERT_ENCODING;
typedef uint32_t CSSM_CL_HANDLE;
typedef uint32_t CSSM_TP_HANDLE;
typedef uint32_t CSSM_TP_ACTION;
typedef struct cssm_x509_name CSSM_X509_NAME;
typedef struct cssm_x509_algorithm_identifier CSSM_X509_ALGORITHM_IDENTIFIER;
typedef struct cssm_tp_apple_evidence_info CSSM_TP_APPLE_EVIDENCE_INFO;
typedef struct cssm_tp_verify_context_result *CSSM_TP_VERIFY_CONTEXT_RESULT_PTR;
typedef struct OpaquePolicySearchRef *SecPolicySearchRef;
enum {
    CSSM_CERT_X_509v3 = 0x03,
    CSSM_CERT_ENCODING_DER = 0x03,
    CSSM_TP_ACTION_FETCH_CERT_FROM_NET = 0x00000004
};
#endif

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
CFDataRef SecCertificateCopySerialNumberData(SecCertificateRef certificate, CFErrorRef *error);
CFDateRef SecCertificateCopyNotValidBeforeDate(SecCertificateRef certificate);
CFDateRef SecCertificateCopyNotValidAfterDate(SecCertificateRef certificate);
OSStatus SecCertificateCopyEmailAddresses(SecCertificateRef certificate, CFArrayRef *emailAddresses);

CFTypeID SecPolicyGetTypeID(void);
SecPolicyRef SecPolicyCreateBasicX509(void);
SecPolicyRef SecPolicyCreateSSL(Boolean server, CFStringRef hostname);
SecPolicyRef SecPolicyCreateRevocation(uint64_t revocationFlags);
SecPolicyRef SecPolicyCreateWithOID(CFTypeRef policyOID);
SecPolicyRef SecPolicyCreateWithProperties(CFTypeRef policyIdentifier, CFDictionaryRef properties);
OSStatus SecPolicyGetOID(SecPolicyRef policy, CSSM_OID *oid);
enum {
    kSecRevocationOCSPMethod = (1 << 0),
    kSecRevocationCRLMethod = (1 << 1),
    kSecRevocationPreferCRL = (1 << 2),
    kSecRevocationRequirePositiveResponse = (1 << 3),
    kSecRevocationNetworkAccessDisabled = (1 << 4),
    kSecRevocationUseAnyAvailableMethod = (kSecRevocationOCSPMethod | kSecRevocationCRLMethod)
};

CFTypeID SecTrustGetTypeID(void);
OSStatus SecTrustCreateWithCertificates(CFTypeRef certificates, CFTypeRef policies, SecTrustRef *trust);
OSStatus SecTrustSetPolicies(SecTrustRef trust, CFTypeRef policies);
OSStatus SecTrustCopyPolicies(SecTrustRef trust, CFArrayRef *policies);
OSStatus SecTrustSetAnchorCertificates(SecTrustRef trust, CFArrayRef anchors);
OSStatus SecTrustSetAnchorCertificatesOnly(SecTrustRef trust, Boolean only);
OSStatus SecTrustCopyCustomAnchorCertificates(SecTrustRef trust, CFArrayRef *anchors);
OSStatus SecTrustSetVerifyDate(SecTrustRef trust, CFDateRef verifyDate);
CFAbsoluteTime SecTrustGetVerifyTime(SecTrustRef trust);
bool SecTrustEvaluateWithError(SecTrustRef trust, CFErrorRef *error);
#if __has_include(<dispatch/dispatch.h>)
#include <dispatch/dispatch.h>
#else
typedef void *dispatch_queue_t;
#endif
typedef void (^SecTrustCallback)(SecTrustRef trustRef, SecTrustResultType trustResult);
typedef void (^SecTrustWithErrorCallback)(SecTrustRef trustRef, bool result, CFErrorRef error);
OSStatus SecTrustEvaluateAsync(SecTrustRef trust, dispatch_queue_t queue, SecTrustCallback result);
OSStatus SecTrustEvaluateAsyncWithError(SecTrustRef trust, dispatch_queue_t queue, SecTrustWithErrorCallback result);
OSStatus SecTrustEvaluate(SecTrustRef trust, SecTrustResultType *result);
OSStatus SecTrustGetTrustResult(SecTrustRef trust, SecTrustResultType *result);
CFIndex SecTrustGetCertificateCount(SecTrustRef trust);
SecCertificateRef SecTrustGetCertificateAtIndex(SecTrustRef trust, CFIndex ix);
Boolean SecTrustGetAnchorCertificatesOnly(SecTrustRef trust);
OSStatus SecTrustSetNetworkFetchAllowed(SecTrustRef trust, Boolean allowFetch);
OSStatus SecTrustGetNetworkFetchAllowed(SecTrustRef trust, Boolean *allowFetch);
typedef uint32_t SecTrustOptionFlags;
enum {
    kSecTrustOptionAllowExpired = 0x00000001,
    kSecTrustOptionLeafIsCA = 0x00000002,
    kSecTrustOptionFetchIssuerFromNet = 0x00000004,
    kSecTrustOptionAllowExpiredRoot = 0x00000008,
    kSecTrustOptionRequireRevPerCert = 0x00000010,
    kSecTrustOptionUseTrustSettings = 0x00000020,
    kSecTrustOptionImplicitAnchors = 0x00000040
};
OSStatus SecTrustSetOptions(SecTrustRef trust, SecTrustOptionFlags options);
OSStatus SecTrustCopyAnchorCertificates(CFArrayRef *anchors);
CFDataRef SecTrustCopyExceptions(SecTrustRef trust);
bool SecTrustSetExceptions(SecTrustRef trust, CFDataRef exceptions);
OSStatus SecTrustSetSignedCertificateTimestamps(SecTrustRef trust, CFArrayRef sctArray);
typedef uint64_t SecAccessControlCreateFlags;
typedef struct __SecAccessControl *SecAccessControlRef;
typedef struct __SecAccess *SecAccessRef;
typedef struct __SecACL *SecACLRef;
typedef struct __SecTrustedApplication *SecTrustedApplicationRef;
typedef uint16_t SecKeychainPromptSelector;
typedef uint32_t SecAccessOwnerType;
enum {
    kSecAccessControlUserPresence = 1u << 0,
    kSecAccessControlBiometryAny = 1u << 1,
    kSecAccessControlTouchIDAny = 1u << 1,
    kSecAccessControlBiometryCurrentSet = 1u << 3,
    kSecAccessControlTouchIDCurrentSet = 1u << 3,
    kSecAccessControlDevicePasscode = 1u << 4,
    kSecAccessControlCompanion = 1u << 5,
    kSecAccessControlOr = 1u << 14,
    kSecAccessControlAnd = 1u << 15,
    kSecAccessControlPrivateKeyUsage = 1u << 30,
    kSecAccessControlApplicationPassword = 1u << 31
};
CFTypeID SecAccessControlGetTypeID(void);
SecAccessControlRef SecAccessControlCreateWithFlags(CFAllocatorRef allocator, CFTypeRef protection, SecAccessControlCreateFlags flags, CFErrorRef *error);
CFTypeID SecAccessGetTypeID(void);
OSStatus SecAccessCreate(CFStringRef descriptor, CFArrayRef trustedlist, SecAccessRef *accessRef);
OSStatus SecAccessCopyACLList(SecAccessRef accessRef, CFArrayRef *aclList);
OSStatus SecAccessCopyOwnerAndACL(SecAccessRef accessRef, uid_t *userId, gid_t *groupId, SecAccessOwnerType *ownerType, CFArrayRef *aclList);
CFTypeID SecACLGetTypeID(void);
OSStatus SecACLCreateWithSimpleContents(SecAccessRef access, CFArrayRef applicationList, CFStringRef description, SecKeychainPromptSelector promptSelector, SecACLRef *newAcl);
OSStatus SecACLCopyContents(SecACLRef acl, CFArrayRef *applicationList, CFStringRef *description, SecKeychainPromptSelector *promptSelector);
OSStatus SecACLRemove(SecACLRef aclRef);
CFTypeID SecTrustedApplicationGetTypeID(void);
OSStatus SecTrustedApplicationCreateFromPath(const char *path, SecTrustedApplicationRef *app);

OSStatus SecRandomCopyBytes(void *rnd, size_t count, uint8_t *bytes);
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
CFStringRef SecCertificateCopyLongDescription(CFAllocatorRef alloc, SecCertificateRef certificate, CFErrorRef *error);
CFStringRef SecCertificateCopyShortDescription(CFAllocatorRef alloc, SecCertificateRef certificate, CFErrorRef *error);
CFDataRef SecCertificateCopyNormalizedIssuerSequence(SecCertificateRef certificate);
CFDataRef SecCertificateCopyNormalizedSubjectSequence(SecCertificateRef certificate);
typedef uint32_t SecExternalFormat;
typedef struct SecItemImportExportKeyParameters *SecItemImportExportKeyParameters;
OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result);
OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result);
OSStatus SecItemDelete(CFDictionaryRef query);
OSStatus SecItemUpdate(CFDictionaryRef query, CFDictionaryRef attributesToUpdate);
typedef uint32_t SecExternalItemType;
OSStatus SecItemImport(CFDataRef data, CFStringRef fileNameOrExtension, SecExternalFormat *inputFormat, SecExternalItemType *itemType, uint32_t flags, const void *keyParams, void *importKeychain, CFArrayRef *outItems);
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

CFArrayRef SecTrustCopyCertificateChain(SecTrustRef trust);
CFArrayRef SecTrustCopyProperties(SecTrustRef trust);
CFDictionaryRef SecTrustCopyResult(SecTrustRef trust);
OSStatus SecTrustSetOCSPResponse(SecTrustRef trust, CFDictionaryRef response);
CFDictionaryRef SecPolicyCopyProperties(SecPolicyRef policy);
typedef uint32_t SecTrustSettingsDomain;
enum { kSecTrustSettingsDomainUser = 0, kSecTrustSettingsDomainAdmin = 1, kSecTrustSettingsDomainSystem = 2 };
OSStatus SecTrustSettingsCopyTrustSettings(SecCertificateRef cert, SecTrustSettingsDomain domain, CFArrayRef *trustSettings);
OSStatus SecTrustSettingsSetTrustSettings(SecCertificateRef cert, SecTrustSettingsDomain domain, CFTypeRef settings);
OSStatus SecTrustSettingsRemoveTrustSettings(SecCertificateRef cert, SecTrustSettingsDomain domain);
OSStatus SecTrustSettingsCopyCertificates(SecTrustSettingsDomain domain, CFArrayRef *certArray);
OSStatus SecTrustSettingsCopyModificationDate(SecCertificateRef cert, SecTrustSettingsDomain domain, CFDateRef *date);
typedef CFStringRef SecKeyAlgorithm;
extern CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA224, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA384, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA512;
extern CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA1, kSecKeyAlgorithmRSASignatureMessagePSSSHA224, kSecKeyAlgorithmRSASignatureMessagePSSSHA256, kSecKeyAlgorithmRSASignatureMessagePSSSHA384, kSecKeyAlgorithmRSASignatureMessagePSSSHA512;
extern CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA224, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA384, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA512;
extern CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA1, kSecKeyAlgorithmECDSASignatureMessageX962SHA224, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, kSecKeyAlgorithmECDSASignatureMessageX962SHA384, kSecKeyAlgorithmECDSASignatureMessageX962SHA512;
extern CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA1, kSecKeyAlgorithmECDSASignatureDigestX962SHA224, kSecKeyAlgorithmECDSASignatureDigestX962SHA256, kSecKeyAlgorithmECDSASignatureDigestX962SHA384, kSecKeyAlgorithmECDSASignatureDigestX962SHA512;
SecKeyRef SecKeyCreateWithData(CFDataRef keyData, CFDictionaryRef attributes, CFErrorRef *error);
SecKeyRef SecKeyCreateRandomKey(CFDictionaryRef parameters, CFErrorRef *error);
SecKeyRef SecKeyCopyPublicKey(SecKeyRef key);
CFDictionaryRef SecKeyCopyAttributes(SecKeyRef key);
CFDataRef SecKeyCreateSignature(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef dataToSign, CFErrorRef *error);
Boolean SecKeyVerifySignature(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef signedData, CFDataRef signature, CFErrorRef *error);
extern CFStringRef kSecKeyAlgorithmRSAEncryptionPKCS1, kSecKeyAlgorithmRSAEncryptionOAEPSHA1, kSecKeyAlgorithmRSAEncryptionOAEPSHA224, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, kSecKeyAlgorithmRSAEncryptionOAEPSHA384, kSecKeyAlgorithmRSAEncryptionOAEPSHA512;
extern CFStringRef kSecKeyAlgorithmRSASignatureRaw, kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw;
extern CFStringRef kSecKeyAlgorithmRSASignatureDigestPSSSHA1, kSecKeyAlgorithmRSASignatureDigestPSSSHA224, kSecKeyAlgorithmRSASignatureDigestPSSSHA256, kSecKeyAlgorithmRSASignatureDigestPSSSHA384, kSecKeyAlgorithmRSASignatureDigestPSSSHA512;
extern CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962, kSecKeyAlgorithmECDSASignatureDigestRFC4754, kSecKeyAlgorithmECDSASignatureRFC4754;
extern CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA1, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA224, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA256, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA384, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA512;
extern CFStringRef kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA1, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA224, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA384, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA512;
extern CFStringRef kSecKeyAlgorithmRSAEncryptionRaw;
extern CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA1AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA224AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA384AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA512AESGCM;
extern CFStringRef kSecKeyAlgorithmECIESEncryptionStandardX963SHA1AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA512AESGCM;
extern CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorX963SHA1AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA512AESGCM;
extern CFStringRef kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA512AESGCM;
extern CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA512AESGCM;
extern CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandard, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA1, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA224, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA384, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA512;
extern CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactor, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA1, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA224, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA256, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA384, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA512;
typedef CFStringRef SecKeyKeyExchangeParameter;
extern SecKeyKeyExchangeParameter kSecKeyKeyExchangeParameterRequestedSize, kSecKeyKeyExchangeParameterSharedInfo;
CFDataRef SecKeyCopyKeyExchangeResult(SecKeyRef privateKey, SecKeyAlgorithm algorithm, SecKeyRef publicKey, CFDictionaryRef parameters, CFErrorRef *error);
#ifndef SEC_KEY_OPERATION_TYPE_DEFINED
#define SEC_KEY_OPERATION_TYPE_DEFINED
typedef CFIndex SecKeyOperationType;
enum { kSecKeyOperationTypeSign = 0, kSecKeyOperationTypeVerify = 1, kSecKeyOperationTypeEncrypt = 2, kSecKeyOperationTypeDecrypt = 3, kSecKeyOperationTypeKeyExchange = 4 };
#endif
size_t SecKeyGetBlockSize(SecKeyRef key);
Boolean SecKeyIsAlgorithmSupported(SecKeyRef key, SecKeyOperationType operation, SecKeyAlgorithm algorithm);
CFDataRef SecKeyCreateEncryptedData(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef plaintext, CFErrorRef *error);
CFDataRef SecKeyCreateDecryptedData(SecKeyRef key, SecKeyAlgorithm algorithm, CFDataRef ciphertext, CFErrorRef *error);
SecIdentityRef SecIdentityCreate(CFAllocatorRef allocator, SecCertificateRef certificate, SecKeyRef privateKey);
SecIdentityRef SecIdentityCopyPreferred(CFStringRef name, CFArrayRef keyUsage, CFArrayRef validIssuers);
typedef struct __SecTask *SecTaskRef;
CFTypeID SecTaskGetTypeID(void);
SecTaskRef SecTaskCreateFromSelf(CFAllocatorRef allocator);
SecTaskRef SecTaskCreateWithAuditToken(CFAllocatorRef allocator, audit_token_t token);
CFTypeRef SecTaskCopyValueForEntitlement(SecTaskRef task, CFStringRef entitlement, CFErrorRef *error);
CFDictionaryRef SecTaskCopyValuesForEntitlements(SecTaskRef task, CFArrayRef entitlements, CFErrorRef *error);
CFStringRef SecTaskCopySigningIdentifier(SecTaskRef task, CFErrorRef *error);
CFStringRef SecTaskCopyTeamIdentifier(SecTaskRef task, CFErrorRef *error);
typedef struct __SecKeychain *SecKeychainRef;
typedef struct __SecKeychainItem *SecKeychainItemRef;
typedef uint32_t SecKeychainStatus;
CFTypeID SecKeychainGetTypeID(void);
CFTypeID SecKeychainItemGetTypeID(void);
OSStatus SecKeychainOpen(const char *pathName, SecKeychainRef *keychain);
OSStatus SecKeychainCreate(const char *pathName, uint32_t passwordLength, const void *password, Boolean promptUser, void *initialAccess, SecKeychainRef *keychain);
OSStatus SecKeychainGetStatus(SecKeychainRef keychain, SecKeychainStatus *status);
OSStatus SecKeychainLock(SecKeychainRef keychain);
OSStatus SecKeychainUnlock(SecKeychainRef keychain, uint32_t passwordLength, const void *password, Boolean usePassword);
OSStatus SecKeychainSetUserInteractionAllowed(Boolean state);
OSStatus SecKeychainFindGenericPassword(SecKeychainRef keychain, uint32_t serviceNameLength, const char *serviceName, uint32_t accountNameLength, const char *accountName, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef);
OSStatus SecKeychainAddGenericPassword(SecKeychainRef keychain, uint32_t serviceNameLength, const char *serviceName, uint32_t accountNameLength, const char *accountName, uint32_t passwordLength, const void *passwordData, SecKeychainItemRef *itemRef);
OSStatus SecKeychainFindInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef);
OSStatus SecKeychainAddInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t passwordLength, const void *passwordData, SecKeychainItemRef *itemRef);
extern CFStringRef kSecMatchItemList, kSecMatchSearchList;
extern CFStringRef kSecAttrServer, kSecAttrProtocol, kSecAttrPort, kSecAttrPath, kSecAttrSecurityDomain, kSecAttrAuthenticationType, kSecAttrAuthenticationTypeDefault, kSecAttrAuthenticationTypeHTTPBasic, kSecAttrAuthenticationTypeHTTPDigest, kSecAttrAuthenticationTypeNTLM, kSecAttrAuthenticationTypeRPA, kSecAttrAuthenticationTypeHTMLForm, kSecAttrAuthenticationTypeMSN, kSecAttrAuthenticationTypeDPA;
extern CFStringRef kSecAttrAccessible, kSecAttrAccessibleWhenUnlocked, kSecAttrAccessibleAfterFirstUnlock, kSecAttrAccessibleAlways, kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly, kSecAttrAccessibleWhenUnlockedThisDeviceOnly, kSecAttrAccessibleAlwaysThisDeviceOnly;
extern CFStringRef kSecAttrSynchronizable, kSecAttrSynchronizableAny, kSecAttrCreationDate, kSecAttrModificationDate, kSecAttrDescription, kSecAttrComment, kSecAttrCreator, kSecAttrType, kSecAttrIsInvisible, kSecAttrIsNegative, kSecAttrGeneric, kSecAttrAccess, kSecAttrAccessControl, kSecAttrAccessGroup;
extern CFStringRef kSecAttrKeyType, kSecAttrKeyClass;
extern CFStringRef kSecAttrKeyTypeRSA, kSecAttrKeyTypeEC, kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyTypeECDSA, kSecAttrKeyTypeAES, kSecAttrKeyTypeDES, kSecAttrKeyType3DES, kSecAttrKeyTypeRC4, kSecAttrKeyTypeRC2, kSecAttrKeyTypeCAST, kSecAttrKeyTypeDSA;
extern CFStringRef kSecAttrKeyClassPublic, kSecAttrKeyClassPrivate, kSecAttrKeyClassSymmetric, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrApplicationTag, kSecAttrIsSensitive, kSecAttrIsExtractable;
extern CFStringRef kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap;
extern CFStringRef kSecAttrSubject, kSecAttrIssuer, kSecAttrSerialNumber, kSecAttrSubjectKeyID, kSecAttrCertificateType, kSecAttrCertificateEncoding;
extern CFStringRef kSecAttrTokenID, kSecAttrTokenIDSecureEnclave, kSecAttrPRF, kSecAttrPRFHmacAlgSHA1, kSecAttrPRFHmacAlgSHA224, kSecAttrPRFHmacAlgSHA256, kSecAttrPRFHmacAlgSHA384, kSecAttrPRFHmacAlgSHA512, kSecAttrSalt, kSecAttrRounds, kSecAttrSyncViewHint;
extern CFStringRef kSecAttrProtocolAFP, kSecAttrProtocolAppleTalk, kSecAttrProtocolDAAP, kSecAttrProtocolEPPC, kSecAttrProtocolFTP, kSecAttrProtocolFTPAccount, kSecAttrProtocolFTPProxy, kSecAttrProtocolFTPS, kSecAttrProtocolHTTP, kSecAttrProtocolHTTPProxy, kSecAttrProtocolHTTPS, kSecAttrProtocolHTTPSProxy, kSecAttrProtocolIMAP, kSecAttrProtocolIMAPS, kSecAttrProtocolIPP, kSecAttrProtocolIRC, kSecAttrProtocolIRCS, kSecAttrProtocolLDAP, kSecAttrProtocolLDAPS, kSecAttrProtocolNNTP, kSecAttrProtocolNNTPS, kSecAttrProtocolPOP3, kSecAttrProtocolPOP3S, kSecAttrProtocolRTSP, kSecAttrProtocolRTSPProxy, kSecAttrProtocolSMB, kSecAttrProtocolSMTP, kSecAttrProtocolSOCKS, kSecAttrProtocolSSH, kSecAttrProtocolTelnet, kSecAttrProtocolTelnetS;
extern CFStringRef kSecValuePersistentRef, kSecUseKeychain, kSecUseDataProtectionKeychain, kSecUseItemList, kSecUseAuthenticationUI, kSecUseAuthenticationUIAllow, kSecUseAuthenticationUIFail, kSecUseAuthenticationUISkip, kSecUseNoAuthenticationUI, kSecUseAuthenticationContext, kSecUseOperationPrompt;
extern CFStringRef kSecMatchCaseInsensitive, kSecMatchDiacriticInsensitive, kSecMatchWidthInsensitive, kSecMatchSubjectContains, kSecMatchSubjectStartsWith, kSecMatchSubjectEndsWith, kSecMatchSubjectWholeString, kSecMatchIssuers, kSecMatchValidOnDate, kSecMatchTrustedOnly, kSecMatchEmailAddressIfPresent, kSecMatchHostOrSubdomainOfHost;
extern CFStringRef kSecPolicyOid, kSecPolicyName, kSecPolicyAppleSSL, kSecPolicyAppleX509Basic, kSecPolicyAppleRevocation, kSecPolicyClient, kSecPolicyRevocationFlags, kSecPolicyTeamIdentifier;
extern CFStringRef kSecTrustEvaluationDate, kSecTrustExtendedValidation, kSecTrustOrganizationName, kSecTrustResultValue, kSecTrustResultDetails, kSecTrustRevocationChecked, kSecTrustRevocationValidUntilDate, kSecTrustCertificateTransparency, kSecTrustCertificateTransparencyWhiteList, kSecTrustQCStatements, kSecTrustQWACValidation;
extern CFStringRef kSecPropertyKeyType, kSecPropertyKeyLabel, kSecPropertyKeyLocalizedLabel, kSecPropertyKeyValue;
extern CFStringRef kSecPropertyTypeString, kSecPropertyTypeData, kSecPropertyTypeNumber, kSecPropertyTypeArray, kSecPropertyTypeDate, kSecPropertyTypeURL, kSecPropertyTypeSection, kSecPropertyTypeTitle, kSecPropertyTypeSuccess, kSecPropertyTypeWarning, kSecPropertyTypeError;
extern CFStringRef kSecOIDCommonName, kSecOIDCountryName, kSecOIDLocalityName, kSecOIDStateProvinceName, kSecOIDOrganizationName, kSecOIDOrganizationalUnitName, kSecOIDSerialNumber, kSecOIDEmailAddress;

typedef const struct __SecRandom *SecRandomRef;
extern const SecRandomRef kSecRandomDefault;

typedef struct __SecCode *SecCodeRef;
typedef struct __SecStaticCode *SecStaticCodeRef;
typedef struct __SecRequirement *SecRequirementRef;
typedef uint32_t SecCSFlags;
enum {
    kSecCSInternalInformation = 1 << 0,
    kSecCSSigningInformation = 1 << 1,
    kSecCSRequirementInformation = 1 << 2,
    kSecCSDynamicInformation = 1 << 3,
    kSecCSContentInformation = 1 << 4,
    kSecCSSkipResourceDirectory = 1 << 5,
    kSecCSCalculateCMSDigest = 1 << 6
};
CFTypeID SecCodeGetTypeID(void);
CFTypeID SecStaticCodeGetTypeID(void);
CFTypeID SecRequirementGetTypeID(void);
OSStatus SecCodeCopySelf(SecCSFlags flags, SecCodeRef *self);
OSStatus SecCodeCopyStaticCode(SecCodeRef code, SecCSFlags flags, SecStaticCodeRef *staticCode);
OSStatus SecCodeCopyPath(SecStaticCodeRef staticCode, SecCSFlags flags, CFURLRef *path);
OSStatus SecCodeCheckValidity(SecCodeRef code, SecCSFlags flags, SecRequirementRef requirement);
OSStatus SecCodeCheckValidityWithErrors(SecCodeRef code, SecCSFlags flags, SecRequirementRef requirement, CFErrorRef *errors);
OSStatus SecCodeCopySigningInformation(SecStaticCodeRef code, SecCSFlags flags, CFDictionaryRef *information);
OSStatus SecCodeCopyDesignatedRequirement(SecStaticCodeRef code, SecCSFlags flags, SecRequirementRef *requirement);
OSStatus SecCodeCopyGuestWithAttributes(SecCodeRef host, CFDictionaryRef attributes, SecCSFlags flags, SecCodeRef *guest);
OSStatus SecStaticCodeCreateWithPath(CFURLRef path, SecCSFlags flags, SecStaticCodeRef *staticCode);
OSStatus SecStaticCodeCreateWithPathAndAttributes(CFURLRef path, SecCSFlags flags, CFDictionaryRef attributes, SecStaticCodeRef *staticCode);
OSStatus SecStaticCodeCheckValidity(SecStaticCodeRef staticCode, SecCSFlags flags, SecRequirementRef requirement);
OSStatus SecStaticCodeCheckValidityWithErrors(SecStaticCodeRef staticCode, SecCSFlags flags, SecRequirementRef requirement, CFErrorRef *errors);
OSStatus SecRequirementCreateWithData(CFDataRef data, SecCSFlags flags, SecRequirementRef *requirement);
OSStatus SecRequirementCreateWithString(CFStringRef text, SecCSFlags flags, SecRequirementRef *requirement);
OSStatus SecRequirementCreateWithStringAndErrors(CFStringRef text, SecCSFlags flags, CFErrorRef *errors, SecRequirementRef *requirement);
OSStatus SecRequirementCopyString(SecRequirementRef requirement, SecCSFlags flags, CFStringRef *text);
OSStatus SecRequirementCopyData(SecRequirementRef requirement, SecCSFlags flags, CFDataRef *data);
OSStatus SecCodeCopyHost(SecCodeRef guest, SecCSFlags flags, SecCodeRef *host);
OSStatus SecCodeCreateWithPID(pid_t pid, SecCSFlags flags, SecCodeRef *code);
OSStatus SecCodeCreateWithAuditToken(audit_token_t token, SecCSFlags flags, SecCodeRef *code);
OSStatus SecCodeGetStatus(SecCodeRef code, SecCSFlags flags, uint32_t *status);
typedef void *xpc_object_t;
OSStatus SecCodeCreateWithXPCMessage(xpc_object_t message, SecCSFlags flags, SecCodeRef *target);
OSStatus SecCodeMapMemory(SecStaticCodeRef code, SecCSFlags flags);
OSStatus SecCodeValidateFileResource(SecStaticCodeRef code, CFStringRef relativePath, CFDataRef fileData, SecCSFlags flags);
extern CFStringRef kSecGuestAttributePid, kSecGuestAttributeCanonical, kSecGuestAttributeHash, kSecGuestAttributeMachPort, kSecGuestAttributeAudit, kSecGuestAttributeDynamicCode, kSecGuestAttributeDynamicCodeInfoPlist, kSecGuestAttributeArchitecture, kSecGuestAttributeSubarchitecture;
extern CFStringRef kSecCodeAttributeArchitecture, kSecCodeAttributeSubarchitecture, kSecCodeAttributeUniversalFileOffset, kSecCodeAttributeBundleVersion;
extern CFStringRef kSecCodeInfoIdentifier, kSecCodeInfoFormat, kSecCodeInfoFlags, kSecCodeInfoDigestAlgorithm, kSecCodeInfoDigestAlgorithms, kSecCodeInfoSource, kSecCodeInfoTeamIdentifier, kSecCodeInfoCdHashes, kSecCodeInfoCdHashesFull, kSecCodeInfoUnique, kSecCodeInfoEntitlements, kSecCodeInfoEntitlementsDict, kSecCodeInfoMainExecutable;
extern CFStringRef kSecCodeInfoCertificates, kSecCodeInfoChangedFiles, kSecCodeInfoCMS, kSecCodeInfoDesignatedRequirement, kSecCodeInfoImplicitDesignatedRequirement, kSecCodeInfoRequirements, kSecCodeInfoRequirementData, kSecCodeInfoPlatformIdentifier, kSecCodeInfoRuntimeVersion, kSecCodeInfoStatus, kSecCodeInfoTime, kSecCodeInfoTrust;
extern CFStringRef kSecCodeInfoCodeDirectory, kSecCodeInfoCodeOffset, kSecCodeInfoDiskRepInfo, kSecCodeInfoSignatureVersion, kSecCodeInfoValidationCategory, kSecCodeInfoEntitlementsDER, kSecCodeInfoDefaultDesignatedLightweightCodeRequirement;

/* B31: SecCertificate/SecPolicy/SecTrust residual APIs */
CFDataRef SecCertificateCopyNormalizedIssuerContent(SecCertificateRef certificate, CFErrorRef *error);
CFDataRef SecCertificateCopyNormalizedSubjectContent(SecCertificateRef certificate, CFErrorRef *error);
CFDataRef SecCertificateGetNormalizedIssuerContent(SecCertificateRef certificate);
CFDataRef SecCertificateGetNormalizedSubjectContent(SecCertificateRef certificate);
CFDataRef SecCertificateCopySerialNumber(SecCertificateRef certificate);
CFDataRef SecCertificateCopySerialNumber_ios(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyDNSNames(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyIPAddresses(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyCommonNames(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyOrganization(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyOrganizationalUnit(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyRFC822Names(SecCertificateRef certificate);
CFAbsoluteTime SecCertificateNotValidBefore(SecCertificateRef certificate);
CFAbsoluteTime SecCertificateNotValidAfter(SecCertificateRef certificate);
OSStatus SecCertificateIsSelfSigned(SecCertificateRef certificate, Boolean *isSelfSigned);
bool SecCertificateIsSelfSignedCA(SecCertificateRef certificate);
bool SecCertificateIsCA(SecCertificateRef certificate);
CFDataRef SecCertificateCopyExtensionValue(SecCertificateRef certificate, CFTypeRef extensionOID, bool *isCritical);
CFDataRef SecCertificateCopyPrecertTBS(SecCertificateRef certificate);
CFDataRef SecCertificateGetSubjectKeyID(SecCertificateRef certificate);
CFDataRef SecCertificateGetSHA1Digest(SecCertificateRef certificate);
CFDataRef SecCertificateCopySHA256Digest(SecCertificateRef certificate);
CFStringRef SecCertificateCopyLongDescription(CFAllocatorRef allocator, SecCertificateRef certificate, CFErrorRef *error);
CFStringRef SecCertificateCopyShortDescription(CFAllocatorRef allocator, SecCertificateRef certificate, CFErrorRef *error);
OSStatus SecCertificateGetData(SecCertificateRef certificate, CSSM_DATA_PTR data);
OSStatus SecCertificateGetType(SecCertificateRef certificate, CSSM_CERT_TYPE *certificateType);
OSStatus SecCertificateCreateFromData(const CSSM_DATA *data, CSSM_CERT_TYPE type, CSSM_CERT_ENCODING encoding, SecCertificateRef *certificate);
OSStatus SecCertificateGetSubject(SecCertificateRef certificate, const CSSM_X509_NAME **subject);
OSStatus SecCertificateGetIssuer(SecCertificateRef certificate, const CSSM_X509_NAME **issuer);
OSStatus SecCertificateGetAlgorithmID(SecCertificateRef certificate, const CSSM_X509_ALGORITHM_IDENTIFIER **algid);
OSStatus SecCertificateGetCLHandle(SecCertificateRef certificate, CSSM_CL_HANDLE *clHandle);
OSStatus SecPolicyGetValue(SecPolicyRef policy, CSSM_DATA *value);
OSStatus SecPolicySetValue(SecPolicyRef policy, const CSSM_DATA *value);
OSStatus SecPolicySetProperties(SecPolicyRef policy, CFDictionaryRef properties);
OSStatus SecPolicyGetTPHandle(SecPolicyRef policy, CSSM_TP_HANDLE *tpHandle);
CFTypeID SecPolicySearchGetTypeID(void);
OSStatus SecPolicySearchCreate(CSSM_CERT_TYPE certType, const CSSM_OID *policyOID, const CSSM_DATA *value, SecPolicySearchRef *searchRef);
OSStatus SecPolicySearchCopyNext(SecPolicySearchRef searchRef, SecPolicyRef *policyRef);
OSStatus SecTrustCopyInputCertificates(SecTrustRef trust, CFArrayRef *certificates);
OSStatus SecTrustGetResult(SecTrustRef trust, SecTrustResultType *result, CFArrayRef *certChain, CSSM_TP_APPLE_EVIDENCE_INFO **statusChain);
OSStatus SecTrustGetCssmResult(SecTrustRef trust, CSSM_TP_VERIFY_CONTEXT_RESULT_PTR *result);
OSStatus SecTrustGetCssmResultCode(SecTrustRef trust, OSStatus *resultCode);
OSStatus SecTrustSetParameters(SecTrustRef trust, CSSM_TP_ACTION action, CFDataRef actionData);
OSStatus SecTrustSetKeychains(SecTrustRef trust, CFTypeRef keychainOrArray);
OSStatus SecTrustGetKeychainsAllowed(SecTrustRef trust, Boolean *allowed);
OSStatus SecTrustSetKeychainsAllowed(SecTrustRef trust, Boolean allowed);
CFDictionaryRef SecTrustCopyInfo(SecTrustRef trust);
Boolean SecTrustIsExpiredOnly(SecTrustRef trust);
void SecTrustSetNeedsEvaluation(SecTrustRef trust);
OSStatus SecTrustCopyExtendedResult(SecTrustRef trust, CFDictionaryRef *result);
CFStringRef SecTrustCopyFailureDescription(SecTrustRef trust);
OSStatus SecTrustedApplicationCopyData(SecTrustedApplicationRef appRef, CFDataRef *data);
OSStatus SecTrustedApplicationSetData(SecTrustedApplicationRef appRef, CFDataRef data);
OSStatus SecTrustedApplicationCopyRequirement(SecTrustedApplicationRef appRef, SecRequirementRef *requirement);
OSStatus SecTrustedApplicationValidateWithPath(SecTrustedApplicationRef appRef, const char *path);
OSStatus SecTrustedApplicationCreateApplicationGroup(const char *groupName, SecRequirementRef requirement, SecTrustedApplicationRef *app);
OSStatus SecTrustSettingsCreateExternalRepresentation(SecTrustSettingsDomain domain, CFDataRef *trustSettings);
OSStatus SecTrustSettingsImportExternalRepresentation(SecTrustSettingsDomain domain, CFDataRef trustSettings);


/* B35: SecKey legacy accessors/operations, SecAccessControl private surface, SecRandom data. */
typedef uint32_t SecPadding;
enum {
    kSecPaddingNone = 0,
    kSecPaddingPKCS1 = 1,
    kSecPaddingOAEP = 2,
    kSecPaddingSigRaw = 0x4000,
    kSecPaddingPKCS1MD2 = 0x8000,
    kSecPaddingPKCS1MD5 = 0x8001,
    kSecPaddingPKCS1SHA1 = 0x8002,
    kSecPaddingPKCS1SHA224 = 0x8003,
    kSecPaddingPKCS1SHA256 = 0x8004,
    kSecPaddingPKCS1SHA384 = 0x8005,
    kSecPaddingPKCS1SHA512 = 0x8006
};
CFDataRef SecKeyCopyModulus(SecKeyRef key);
CFDataRef SecKeyCopyExponent(SecKeyRef key);
OSStatus SecKeyCopyPublicBytes(SecKeyRef key, CFDataRef *serializedPublic);
CFDataRef SecKeyCopySubjectPublicKeyInfo(SecKeyRef key);
CFDataRef SecKeyCopyPublicKeyHash(SecKeyRef key);
OSStatus SecKeyCopyPersistentRef(SecKeyRef key, CFDataRef *persistentRef);
CFDictionaryRef SecKeyCopyAttributeDictionary(SecKeyRef key);
OSStatus SecKeyEncrypt(SecKeyRef key, SecPadding padding, const uint8_t *plainText, size_t plainTextLen, uint8_t *cipherText, size_t *cipherTextLen);
OSStatus SecKeyDecrypt(SecKeyRef key, SecPadding padding, const uint8_t *cipherText, size_t cipherTextLen, uint8_t *plainText, size_t *plainTextLen);
OSStatus SecKeyRawSign(SecKeyRef key, SecPadding padding, const uint8_t *dataToSign, size_t dataToSignLen, uint8_t *sig, size_t *sigLen);
OSStatus SecKeyRawVerify(SecKeyRef key, SecPadding padding, const uint8_t *signedData, size_t signedDataLen, const uint8_t *sig, size_t sigLen);
OSStatus SecKeyGeneratePair(CFDictionaryRef parameters, SecKeyRef *publicKey, SecKeyRef *privateKey);
typedef void (^SecKeyGeneratePairBlock)(SecKeyRef publicKey, SecKeyRef privateKey, CFErrorRef error);
void SecKeyGeneratePairAsync(CFDictionaryRef parameters, dispatch_queue_t deliveryQueue, SecKeyGeneratePairBlock result);
SecKeyRef SecKeyGenerateSymmetric(CFDictionaryRef parameters, CFErrorRef *error);
SecKeyRef SecKeyCreateFromData(CFDictionaryRef parameters, CFDataRef keyData, CFErrorRef *error);
CFTypeRef SecAccessControlGetProtection(SecAccessControlRef access_control);
CFDictionaryRef SecAccessControlGetConstraints(SecAccessControlRef access_control);
CFTypeRef SecAccessControlGetConstraint(SecAccessControlRef access_control, CFTypeRef operation);
bool SecAccessControlAddConstraintForOperation(SecAccessControlRef access_control, CFTypeRef operation, CFTypeRef constraint, CFErrorRef *error);
CFDataRef SecAccessControlCopyConstraintData(SecAccessControlRef access_control, CFTypeRef operation);
void SecAccessControlSetConstraints(SecAccessControlRef access_control, CFDictionaryRef constraints);
bool SecAccessControlGetRequirePassword(SecAccessControlRef access_control);
void SecAccessControlSetBound(SecAccessControlRef access_control, bool bound);
bool SecAccessControlIsBound(SecAccessControlRef access_control);
SecAccessControlRef SecAccessControlCreateFromData(CFAllocatorRef allocator, CFDataRef data, CFErrorRef *error);
CFDataRef SecAccessControlCopyData(SecAccessControlRef access_control);
CFDataRef SecRandomCopyData(SecRandomRef rnd, size_t count);

OSStatus SecCertificateAddToKeychain(SecCertificateRef certificate, SecKeychainRef keychain);
OSStatus SecCertificateCopyPreference(CFStringRef name, uint32_t keyUsage, SecCertificateRef *certificate);
SecCertificateRef SecCertificateCopyPreferred(CFStringRef name, CFArrayRef keyUsage);
OSStatus SecCertificateSetPreference(SecCertificateRef certificate, CFStringRef name, uint32_t keyUsage, CFDateRef date);
OSStatus SecCertificateSetPreferred(SecCertificateRef certificate, CFStringRef name, CFArrayRef keyUsage);
OSStatus SecIdentityCopyPreference(CFStringRef name, uint32_t keyUsage, CFArrayRef validIssuers, SecIdentityRef *identity);
OSStatus SecIdentitySetPreference(SecIdentityRef identity, CFStringRef name, uint32_t keyUsage);
OSStatus SecIdentitySetPreferred(SecIdentityRef identity, CFStringRef name, CFArrayRef keyUsage);
OSStatus SecIdentityCopySystemIdentity(CFStringRef domain, SecIdentityRef *idRef, CFStringRef *actualDomain);
OSStatus SecIdentitySetSystemIdentity(CFStringRef domain, SecIdentityRef identity);
OSStatus SSLCopyDistinguishedNames(SSLContextRef context, CFArrayRef *names);
OSStatus SSLNewContext(Boolean isServer, SSLContextRef *context);

#endif

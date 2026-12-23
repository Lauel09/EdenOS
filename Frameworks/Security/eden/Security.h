#ifndef EDEN_SECURITY_H
#define EDEN_SECURITY_H
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/types.h>
#if __has_include(<mach/message.h>)
#include <mach/message.h>

/* Keychain status codes (values as in Security/SecBase.h). */
enum {
    errSecSuccess = 0,
    errSecParam = -50,
    errSecNoTrustSettings = -25263,
    errSecDuplicateItem = -25299,
    errSecItemNotFound = -25300,
    errSecDataNotModifiable = -25317,
};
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
typedef int32_t CSSM_ACL_AUTHORIZATION_TAG;
typedef uint32_t uint32;
typedef struct cssm_acl_keychain_prompt_selector { uint16_t version; uint16_t flags; } CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR;
typedef struct OpaquePolicySearchRef *SecPolicySearchRef;
enum {
    CSSM_CERT_X_509v1 = 0x01,
    CSSM_CERT_X_509v2 = 0x02,
    CSSM_CERT_X_509v3 = 0x03,
    CSSM_CERT_ENCODING_DER = 0x03,
    CSSM_TP_ACTION_FETCH_CERT_FROM_NET = 0x00000004
};
#endif

/* SecAsn1 (macOS declares these in SecAsn1Types.h / SecAsn1Coder.h). */
typedef CSSM_DATA SecAsn1Item, SecAsn1Oid;
typedef struct { SecAsn1Oid algorithm; SecAsn1Item parameters; } SecAsn1AlgId;
typedef struct { SecAsn1AlgId algorithm; SecAsn1Item subjectPublicKey; } SecAsn1PubKeyInfo;
typedef struct SecAsn1Template_struct {
    uint32_t kind;
    uint32_t offset;
    const void *sub;
    uint32_t size;
} SecAsn1Template;
#define SEC_ASN1_TAG_MASK 0xff
#define SEC_ASN1_TAGNUM_MASK 0x1f
#define SEC_ASN1_BOOLEAN 0x01
#define SEC_ASN1_INTEGER 0x02
#define SEC_ASN1_BIT_STRING 0x03
#define SEC_ASN1_OCTET_STRING 0x04
#define SEC_ASN1_NULL 0x05
#define SEC_ASN1_OBJECT_ID 0x06
#define SEC_ASN1_OBJECT_DESCRIPTOR 0x07
#define SEC_ASN1_REAL 0x09
#define SEC_ASN1_ENUMERATED 0x0a
#define SEC_ASN1_EMBEDDED_PDV 0x0b
#define SEC_ASN1_UTF8_STRING 0x0c
#define SEC_ASN1_SEQUENCE 0x10
#define SEC_ASN1_SET 0x11
#define SEC_ASN1_NUMERIC_STRING 0x12
#define SEC_ASN1_PRINTABLE_STRING 0x13
#define SEC_ASN1_T61_STRING 0x14
#define SEC_ASN1_VIDEOTEX_STRING 0x15
#define SEC_ASN1_IA5_STRING 0x16
#define SEC_ASN1_UTC_TIME 0x17
#define SEC_ASN1_GENERALIZED_TIME 0x18
#define SEC_ASN1_GRAPHIC_STRING 0x19
#define SEC_ASN1_VISIBLE_STRING 0x1a
#define SEC_ASN1_GENERAL_STRING 0x1b
#define SEC_ASN1_UNIVERSAL_STRING 0x1c
#define SEC_ASN1_BMP_STRING 0x1e
#define SEC_ASN1_HIGH_TAG_NUMBER 0x1f
#define SEC_ASN1_TELETEX_STRING SEC_ASN1_T61_STRING
#define SEC_ASN1_METHOD_MASK 0x20
#define SEC_ASN1_PRIMITIVE 0x00
#define SEC_ASN1_CONSTRUCTED 0x20
#define SEC_ASN1_CLASS_MASK 0xc0
#define SEC_ASN1_UNIVERSAL 0x00
#define SEC_ASN1_APPLICATION 0x40
#define SEC_ASN1_CONTEXT_SPECIFIC 0x80
#define SEC_ASN1_PRIVATE 0xc0
#define SEC_ASN1_OPTIONAL 0x00100
#define SEC_ASN1_EXPLICIT 0x00200
#define SEC_ASN1_ANY 0x00400
#define SEC_ASN1_INLINE 0x00800
#define SEC_ASN1_POINTER 0x01000
#define SEC_ASN1_GROUP 0x02000
#define SEC_ASN1_DYNAMIC 0x04000
#define SEC_ASN1_SKIP 0x08000
#define SEC_ASN1_INNER 0x10000
#define SEC_ASN1_SAVE 0x20000
#define SEC_ASN1_SKIP_REST 0x80000
#define SEC_ASN1_CHOICE 0x100000
#define SEC_ASN1_SIGNED_INT 0x800000
#define SEC_ASN1_SEQUENCE_OF (SEC_ASN1_GROUP | SEC_ASN1_SEQUENCE)
#define SEC_ASN1_SET_OF (SEC_ASN1_GROUP | SEC_ASN1_SET)
#define SEC_ASN1_ANY_CONTENTS (SEC_ASN1_ANY | SEC_ASN1_INNER)
typedef const SecAsn1Template *SecAsn1TemplateChooser(void *arg, Boolean enc, const char *buf, size_t len, void *dest);
typedef SecAsn1TemplateChooser *SecAsn1TemplateChooserPtr;
typedef struct SecAsn1Coder *SecAsn1CoderRef;
OSStatus SecAsn1CoderCreate(SecAsn1CoderRef *coder);
OSStatus SecAsn1CoderRelease(SecAsn1CoderRef coder);
OSStatus SecAsn1Decode(SecAsn1CoderRef coder, const void *src, size_t len, const SecAsn1Template *templates, void *dest);
OSStatus SecAsn1DecodeData(SecAsn1CoderRef coder, const SecAsn1Item *src, const SecAsn1Template *templ, void *dest);
OSStatus SecAsn1EncodeItem(SecAsn1CoderRef coder, const void *src, const SecAsn1Template *templates, SecAsn1Item *dest);
void *SecAsn1Malloc(SecAsn1CoderRef coder, size_t len);
OSStatus SecAsn1AllocItem(SecAsn1CoderRef coder, SecAsn1Item *item, size_t len);
OSStatus SecAsn1AllocCopy(SecAsn1CoderRef coder, const void *src, size_t len, SecAsn1Item *dest);
OSStatus SecAsn1AllocCopyItem(SecAsn1CoderRef coder, const SecAsn1Item *src, SecAsn1Item *dest);
bool SecAsn1OidCompare(const SecAsn1Oid *oid1, const SecAsn1Oid *oid2);
extern const SecAsn1Template kSecAsn1AnyTemplate[], kSecAsn1BitStringTemplate[], kSecAsn1BMPStringTemplate[], kSecAsn1BooleanTemplate[], kSecAsn1EnumeratedTemplate[], kSecAsn1GeneralizedTimeTemplate[], kSecAsn1IA5StringTemplate[], kSecAsn1IntegerTemplate[], kSecAsn1UnsignedIntegerTemplate[], kSecAsn1NullTemplate[], kSecAsn1ObjectIDTemplate[], kSecAsn1OctetStringTemplate[], kSecAsn1PrintableStringTemplate[], kSecAsn1T61StringTemplate[], kSecAsn1UniversalStringTemplate[], kSecAsn1UTCTimeTemplate[], kSecAsn1UTF8StringTemplate[], kSecAsn1VisibleStringTemplate[], kSecAsn1TeletexStringTemplate[];
extern const SecAsn1Template kSecAsn1PointerToAnyTemplate[], kSecAsn1PointerToBitStringTemplate[], kSecAsn1PointerToBMPStringTemplate[], kSecAsn1PointerToBooleanTemplate[], kSecAsn1PointerToEnumeratedTemplate[], kSecAsn1PointerToGeneralizedTimeTemplate[], kSecAsn1PointerToIA5StringTemplate[], kSecAsn1PointerToIntegerTemplate[], kSecAsn1PointerToNullTemplate[], kSecAsn1PointerToObjectIDTemplate[], kSecAsn1PointerToOctetStringTemplate[], kSecAsn1PointerToPrintableStringTemplate[], kSecAsn1PointerToT61StringTemplate[], kSecAsn1PointerToUniversalStringTemplate[], kSecAsn1PointerToUTCTimeTemplate[], kSecAsn1PointerToUTF8StringTemplate[], kSecAsn1PointerToVisibleStringTemplate[], kSecAsn1PointerToTeletexStringTemplate[];
extern const SecAsn1Template kSecAsn1SequenceOfAnyTemplate[], kSecAsn1SequenceOfBitStringTemplate[], kSecAsn1SequenceOfBMPStringTemplate[], kSecAsn1SequenceOfBooleanTemplate[], kSecAsn1SequenceOfEnumeratedTemplate[], kSecAsn1SequenceOfGeneralizedTimeTemplate[], kSecAsn1SequenceOfIA5StringTemplate[], kSecAsn1SequenceOfIntegerTemplate[], kSecAsn1SequenceOfNullTemplate[], kSecAsn1SequenceOfObjectIDTemplate[], kSecAsn1SequenceOfOctetStringTemplate[], kSecAsn1SequenceOfPrintableStringTemplate[], kSecAsn1SequenceOfT61StringTemplate[], kSecAsn1SequenceOfUniversalStringTemplate[], kSecAsn1SequenceOfUTCTimeTemplate[], kSecAsn1SequenceOfUTF8StringTemplate[], kSecAsn1SequenceOfVisibleStringTemplate[], kSecAsn1SequenceOfTeletexStringTemplate[];
extern const SecAsn1Template kSecAsn1SetOfAnyTemplate[], kSecAsn1SetOfBitStringTemplate[], kSecAsn1SetOfBMPStringTemplate[], kSecAsn1SetOfBooleanTemplate[], kSecAsn1SetOfEnumeratedTemplate[], kSecAsn1SetOfGeneralizedTimeTemplate[], kSecAsn1SetOfIA5StringTemplate[], kSecAsn1SetOfIntegerTemplate[], kSecAsn1SetOfNullTemplate[], kSecAsn1SetOfObjectIDTemplate[], kSecAsn1SetOfOctetStringTemplate[], kSecAsn1SetOfPrintableStringTemplate[], kSecAsn1SetOfT61StringTemplate[], kSecAsn1SetOfUniversalStringTemplate[], kSecAsn1SetOfUTCTimeTemplate[], kSecAsn1SetOfUTF8StringTemplate[], kSecAsn1SetOfVisibleStringTemplate[], kSecAsn1SetOfTeletexStringTemplate[];
extern const SecAsn1Template kSecAsn1SkipTemplate[];

typedef struct __SecCertificate *SecCertificateRef;
typedef struct __SecPolicy *SecPolicyRef;
typedef struct __SecTrust *SecTrustRef;
typedef struct __SecKey *SecKeyRef;
typedef const struct AuthorizationOpaqueRef *AuthorizationRef;
typedef const char *AuthorizationString;
typedef struct AuthorizationItem { AuthorizationString name; size_t valueLength; void *value; uint32_t flags; } AuthorizationItem;
typedef struct AuthorizationItemSet { uint32_t count; AuthorizationItem *items; } AuthorizationItemSet;
typedef AuthorizationItemSet AuthorizationRights;
typedef AuthorizationItemSet AuthorizationEnvironment;
typedef uint32_t AuthorizationFlags;
enum { kAuthorizationFlagDefaults = 0, kAuthorizationFlagInteractionAllowed = 1, kAuthorizationFlagExtendRights = 2, kAuthorizationFlagPartialRights = 4, kAuthorizationFlagDestroyRights = 8, kAuthorizationFlagPreAuthorize = 16, kAuthorizationFlagCanNotPreAuthorize = 1 };
enum { kAuthorizationExternalFormLength = 32 };
typedef struct AuthorizationExternalForm { char bytes[32]; } AuthorizationExternalForm;
OSStatus AuthorizationCreate(const AuthorizationRights *rights, const AuthorizationEnvironment *environment, AuthorizationFlags flags, AuthorizationRef *authorization);
OSStatus AuthorizationFree(AuthorizationRef authorization, AuthorizationFlags flags);
OSStatus AuthorizationCopyRights(AuthorizationRef authorization, const AuthorizationRights *rights, const AuthorizationEnvironment *environment, AuthorizationFlags flags, AuthorizationRights **authorizedRights);
OSStatus AuthorizationCopyInfo(AuthorizationRef authorization, AuthorizationString tag, AuthorizationItemSet **info);
OSStatus AuthorizationRightGet(const char *rightName, CFDictionaryRef *rightDefinition);
OSStatus AuthorizationRightSet(AuthorizationRef authorization, const char *rightName, CFTypeRef rightDefinition, CFStringRef description, CFBundleRef bundle, CFStringRef tableName);
OSStatus AuthorizationRightRemove(AuthorizationRef authorization, const char *rightName);
OSStatus AuthorizationMakeExternalForm(AuthorizationRef authorization, AuthorizationExternalForm *extForm);
OSStatus AuthorizationCreateFromExternalForm(const AuthorizationExternalForm *extForm, AuthorizationRef *authorization);
OSStatus AuthorizationFreeItemSet(AuthorizationItemSet *set);
OSStatus AuthorizationCopyPrivilegedReference(AuthorizationRef *authorization, AuthorizationFlags flags);
OSStatus AuthorizationExecuteWithPrivileges(AuthorizationRef authorization, const char *pathToTool, AuthorizationFlags options, char *const *arguments, FILE **communicationsPipe);
#ifdef __BLOCKS__
typedef void (^AuthorizationAsyncCallback)(OSStatus err, AuthorizationRights *blockAuthorizedRights);
void AuthorizationCopyRightsAsync(AuthorizationRef authorization, const AuthorizationRights *rights, const AuthorizationEnvironment *environment, AuthorizationFlags flags, AuthorizationAsyncCallback callbackBlock);
#endif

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

#ifndef EDEN_DER_TYPES
#define EDEN_DER_TYPES
typedef struct { uint8_t *data; size_t length; } DERItem;
typedef struct { DERItem oid; DERItem params; } DERAlgorithmId;
#endif

typedef CF_OPTIONS(uint32_t, SecKeyUsage) {
    kSecKeyUsageUnspecified      = 0u,
    kSecKeyUsageDigitalSignature = 1u << 0,
    kSecKeyUsageNonRepudiation   = 1u << 1,
    kSecKeyUsageContentCommitment= 1u << 1,
    kSecKeyUsageKeyEncipherment  = 1u << 2,
    kSecKeyUsageDataEncipherment = 1u << 3,
    kSecKeyUsageKeyAgreement     = 1u << 4,
    kSecKeyUsageKeyCertSign      = 1u << 5,
    kSecKeyUsageCRLSign          = 1u << 6,
    kSecKeyUsageEncipherOnly     = 1u << 7,
    kSecKeyUsageDecipherOnly    = 1u << 8,
    kSecKeyUsageCritical        = 1u << 31,
    kSecKeyUsageAll             = 0x7FFFFFFFu
};

typedef uint32_t SecSignatureHashAlgorithm;
enum {
    kSecSignatureHashAlgorithmUnknown = 0,
    kSecSignatureHashAlgorithmMD2 = 1,
    kSecSignatureHashAlgorithmMD4 = 2,
    kSecSignatureHashAlgorithmMD5 = 3,
    kSecSignatureHashAlgorithmSHA1 = 4,
    kSecSignatureHashAlgorithmSHA224 = 5,
    kSecSignatureHashAlgorithmSHA256 = 6,
    kSecSignatureHashAlgorithmSHA384 = 7,
    kSecSignatureHashAlgorithmSHA512 = 8
};

CFIndex SecCertificateGetLength(SecCertificateRef certificate);
const uint8_t *SecCertificateGetBytePtr(SecCertificateRef certificate);
CFIndex SecCertificateVersion(SecCertificateRef certificate);
SecCertificateRef SecCertificateCreateWithBytes(CFAllocatorRef allocator, const uint8_t *der_bytes, CFIndex der_length);
CFStringRef SecCertificateCopySubjectString(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyCountry(SecCertificateRef certificate);
CFStringRef SecCertificateCopyCompanyName(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyDNSNamesFromSAN(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyRFC822NamesFromSAN(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyRFC822NamesFromSubject(SecCertificateRef certificate);
CFArrayRef SecCertificateCopyExtendedKeyUsage(SecCertificateRef certificate);
SecKeyUsage SecCertificateGetKeyUsage(SecCertificateRef certificate);
CFDataRef SecCertificateGetAuthorityKeyID(SecCertificateRef certificate);
CFDataRef SecCertificateCopyPublicKeySHA1Digest(SecCertificateRef certificate);
CFDataRef SecCertificateCopySubjectPublicKeyInfoSHA1Digest(SecCertificateRef certificate);
CFDataRef SecCertificateCopySubjectPublicKeyInfoSHA256Digest(SecCertificateRef certificate);
CFDataRef SecCertificateCopyIssuerSHA1Digest(SecCertificateRef certificate);
bool SecCertificateIsOidString(CFStringRef oid);
CFDataRef SecCertificateCreateOidDataFromString(CFAllocatorRef allocator, CFStringRef string);
bool SecCertificateHasSubject(SecCertificateRef certificate);
bool SecCertificateIsValid(SecCertificateRef certificate, CFAbsoluteTime verifyTime);
SecSignatureHashAlgorithm SecCertificateGetSignatureHashAlgorithm(SecCertificateRef certificate);
bool SecCertificateIsWeakHash(SecCertificateRef certificate);
bool SecCertificateIsWeakKey(SecCertificateRef certificate);
bool SecCertificateIsStrongKey(SecCertificateRef certificate);
bool SecCertificateHasCriticalSubjectAltName(SecCertificateRef certificate);
const DERItem *SecCertificateGetSubjectAltName(SecCertificateRef certificate);
DERItem *SecCertificateGetExtensionValue(SecCertificateRef certificate, CFTypeRef oid);
CFArrayRef SecCertificateCopyOrganizationFromX501NameContent(const DERItem *nameContent);
SecCertificateRef SecCertificateCreateWithPEM(CFAllocatorRef allocator, CFDataRef pem_certificate);

CFTypeID SecPolicyGetTypeID(void);
SecPolicyRef SecPolicyCreateBasicX509(void);
SecPolicyRef SecPolicyCreateSSL(Boolean server, CFStringRef hostname);
SecPolicyRef SecPolicyCreateRevocation(uint64_t revocationFlags);
SecPolicyRef SecPolicyCreateWithOID(CFTypeRef policyOID);
SecPolicyRef SecPolicyCreateWithProperties(CFTypeRef policyIdentifier, CFDictionaryRef properties);
SecPolicyRef SecPolicyCreate(CFStringRef oid, CFStringRef name, CFDictionaryRef options);
CFStringRef SecPolicyGetStringForOID(CSSM_OID *oid);
void SecPolicySetSSLHostname(SecPolicyRef policy, CFStringRef hostname);
CFStringRef SecPolicyGetCompatibilityOidString(SecPolicyRef policy);
OSStatus SecPolicyGetOID(SecPolicyRef policy, CSSM_OID *oid);
CFStringRef SecPolicyGetOidString(SecPolicyRef policy);
CFStringRef SecPolicyGetName(SecPolicyRef policy);
void SecPolicySetName(SecPolicyRef policy, CFStringRef policyName);
CFDictionaryRef SecPolicyGetOptions(SecPolicyRef policy);
void SecPolicySetOptionsValue(SecPolicyRef policy, CFStringRef key, CFTypeRef value);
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
SecKeyRef SecTrustCopyPublicKey_ios(SecTrustRef trust);
OSStatus SecTrustAddToInputCertificates(SecTrustRef trust, CFTypeRef certificates);
OSStatus SecTrustSetPinningPolicyName(SecTrustRef trust, CFStringRef policyName);
OSStatus SecTrustSetPinningException(SecTrustRef trust);
OSStatus SecTrustSetTrustedLogs(SecTrustRef trust, CFArrayRef trustedLogs);
CFArrayRef SecTrustGetTrustExceptionsArray(SecTrustRef trust);
Boolean SecTrustFlushResponseCache(CFErrorRef *error);
OSStatus SecTrustEvaluateFastAsync(SecTrustRef trust, dispatch_queue_t queue, SecTrustCallback result);
CFArrayRef SecTrustCopyProperties_ios(SecTrustRef trust);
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
CFArrayRef SecAccessCopyMatchingACLList(SecAccessRef accessRef, CFTypeRef authorizationTag);
OSStatus SecAccessCopySelectedACLList(SecAccessRef accessRef, CSSM_ACL_AUTHORIZATION_TAG action, CFArrayRef *aclList);
SecAccessRef SecAccessCreateWithOwnerAndACL(uid_t userId, gid_t groupId, SecAccessOwnerType ownerType, CFArrayRef acls, CFErrorRef *error);
OSStatus SecAccessCreateWithTrustedApplications(CFStringRef trustedApplicationsPListPath, CFStringRef accessLabel, Boolean allowAny, SecAccessRef *returnedAccess);
CFTypeID SecACLGetTypeID(void);
OSStatus SecACLCreateWithSimpleContents(SecAccessRef access, CFArrayRef applicationList, CFStringRef description, SecKeychainPromptSelector promptSelector, SecACLRef *newAcl);
OSStatus SecACLCreateFromSimpleContents(SecAccessRef access, CFArrayRef applicationList, CFStringRef description, const CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR *promptSelector, SecACLRef *newAcl);
OSStatus SecACLCopyContents(SecACLRef acl, CFArrayRef *applicationList, CFStringRef *description, SecKeychainPromptSelector *promptSelector);
OSStatus SecACLCopySimpleContents(SecACLRef acl, CFArrayRef *applicationList, CFStringRef *description, CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR *promptSelector);
OSStatus SecACLRemove(SecACLRef aclRef);
OSStatus SecACLSetContents(SecACLRef acl, CFArrayRef applicationList, CFStringRef description, SecKeychainPromptSelector promptSelector);
OSStatus SecACLSetSimpleContents(SecACLRef acl, CFArrayRef applicationList, CFStringRef description, const CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR *promptSelector);
OSStatus SecACLGetAuthorizations(SecACLRef acl, CSSM_ACL_AUTHORIZATION_TAG *tags, uint32_t *tagCount);
OSStatus SecACLSetAuthorizations(SecACLRef acl, CSSM_ACL_AUTHORIZATION_TAG *tags, uint32_t tagCount);
CFArrayRef SecACLCopyAuthorizations(SecACLRef acl);
OSStatus SecACLUpdateAuthorizations(SecACLRef acl, CFArrayRef authorizations);
extern CFStringRef kSecACLAuthorizationAny, kSecACLAuthorizationLogin, kSecACLAuthorizationGenKey, kSecACLAuthorizationDelete, kSecACLAuthorizationExportWrapped, kSecACLAuthorizationExportClear, kSecACLAuthorizationImportWrapped, kSecACLAuthorizationImportClear, kSecACLAuthorizationSign, kSecACLAuthorizationEncrypt, kSecACLAuthorizationDecrypt, kSecACLAuthorizationMAC, kSecACLAuthorizationDerive, kSecACLAuthorizationKeychainCreate, kSecACLAuthorizationKeychainDelete, kSecACLAuthorizationKeychainItemRead, kSecACLAuthorizationKeychainItemInsert, kSecACLAuthorizationKeychainItemModify, kSecACLAuthorizationKeychainItemDelete, kSecACLAuthorizationChangeACL, kSecACLAuthorizationChangeOwner, kSecACLAuthorizationPartitionID, kSecACLAuthorizationIntegrity;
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
extern CFStringRef kSecImportItemLabel, kSecImportItemKeyID, kSecImportItemTrust, kSecImportItemCertChain;
extern CFStringRef kSecImportExportPassphrase, kSecImportExportKeychain, kSecImportExportAccess;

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
typedef struct __SecIdentitySearch *SecIdentitySearchRef;
OSStatus SecIdentitySearchCreate(CFTypeRef keychainOrArray, uint32_t keyUsage, SecIdentitySearchRef *searchRef);
OSStatus SecIdentitySearchCreateWithPolicy(SecPolicyRef policy, CFStringRef idString, uint32_t keyUsage, CFTypeRef keychainOrArray, Boolean returnOnlyValidIdentities, SecIdentitySearchRef *searchRef);
OSStatus SecIdentitySearchCopyNext(SecIdentitySearchRef searchRef, SecIdentityRef *identity);

/* SecProtocol object wrappers and option defaults (SecProtocolTypes.h/SecProtocolOptions.h subset). */
typedef struct sec_protocol_options *sec_protocol_options_t;
typedef struct sec_protocol_metadata *sec_protocol_metadata_t;
typedef struct sec_certificate *sec_certificate_t;
typedef struct sec_trust *sec_trust_t;
typedef struct sec_identity *sec_identity_t;
typedef uint16_t tls_protocol_version_t;
typedef uint16_t tls_ciphersuite_t;
typedef void (^sec_protocol_verify_complete_t)(bool result);
typedef void (^sec_protocol_verify_t)(sec_protocol_metadata_t metadata, sec_trust_t trust_ref, sec_protocol_verify_complete_t complete);
enum {
    tls_protocol_version_TLSv10 = 0x0301,
    tls_protocol_version_TLSv11 = 0x0302,
    tls_protocol_version_TLSv12 = 0x0303,
    tls_protocol_version_TLSv13 = 0x0304,
    tls_protocol_version_DTLSv10 = 0xFEFF,
    tls_protocol_version_DTLSv12 = 0xFEFD
};
void *sec_retain(void *obj);
void sec_release(void *obj);
sec_certificate_t sec_certificate_create(SecCertificateRef certificate);
SecCertificateRef sec_certificate_copy_ref(sec_certificate_t certificate);
sec_trust_t sec_trust_create(SecTrustRef trust);
SecTrustRef sec_trust_copy_ref(sec_trust_t trust);
sec_identity_t sec_identity_create(SecIdentityRef identity);
sec_identity_t sec_identity_create_with_certificates(SecIdentityRef identity, CFArrayRef certificates);
SecIdentityRef sec_identity_copy_ref(sec_identity_t identity);
CFArrayRef sec_identity_copy_certificates_ref(sec_identity_t identity);
tls_protocol_version_t sec_protocol_options_get_default_min_tls_protocol_version(void);
tls_protocol_version_t sec_protocol_options_get_default_max_tls_protocol_version(void);
tls_protocol_version_t sec_protocol_options_get_default_min_dtls_protocol_version(void);
tls_protocol_version_t sec_protocol_options_get_default_max_dtls_protocol_version(void);
bool sec_protocol_options_are_equal(sec_protocol_options_t optionsA, sec_protocol_options_t optionsB);
sec_protocol_options_t _eden_sec_protocol_options_create(void);
void sec_protocol_options_set_min_tls_protocol_version(sec_protocol_options_t options, tls_protocol_version_t version);
void sec_protocol_options_set_max_tls_protocol_version(sec_protocol_options_t options, tls_protocol_version_t version);
void sec_protocol_options_set_tls_server_name(sec_protocol_options_t options, const char *server_name);
void sec_protocol_options_set_local_identity(sec_protocol_options_t options, sec_identity_t identity);
void sec_protocol_options_add_tls_application_protocol(sec_protocol_options_t options, const char *application_protocol);
void sec_protocol_options_set_peer_authentication_required(sec_protocol_options_t options, bool peer_authentication_required);
void sec_protocol_options_set_verify_block(sec_protocol_options_t options, sec_protocol_verify_t verify_block, dispatch_queue_t verify_block_queue);
void _eden_sec_protocol_options_set_pem_files(sec_protocol_options_t options, const char *cert_pem_path, const char *key_pem_path);
void _eden_sec_protocol_options_get_info(sec_protocol_options_t options, uint16_t *min_ver, uint16_t *max_ver, const char **server_name, const char **cert_pem, const char **key_pem, sec_identity_t *identity, sec_protocol_verify_t *verify_block, dispatch_queue_t *verify_queue);
sec_protocol_metadata_t _eden_sec_protocol_metadata_create(uint16_t tls_ver, uint16_t ciphersuite, const char *server_name, const char *alpn, CFArrayRef peer_certs);
tls_protocol_version_t sec_protocol_metadata_get_negotiated_tls_protocol_version(sec_protocol_metadata_t metadata);
tls_ciphersuite_t sec_protocol_metadata_get_negotiated_tls_ciphersuite(sec_protocol_metadata_t metadata);
const char *sec_protocol_metadata_get_negotiated_protocol(sec_protocol_metadata_t metadata);
const char *sec_protocol_metadata_get_server_name(sec_protocol_metadata_t metadata);
bool sec_protocol_metadata_access_peer_certificate_chain(sec_protocol_metadata_t metadata, void (^handler)(sec_certificate_t certificate));
CFStringRef SecCertificateCopyLongDescription(CFAllocatorRef alloc, SecCertificateRef certificate, CFErrorRef *error);
CFStringRef SecCertificateCopyShortDescription(CFAllocatorRef alloc, SecCertificateRef certificate, CFErrorRef *error);
CFDataRef SecCertificateCopyNormalizedIssuerSequence(SecCertificateRef certificate);
CFDataRef SecCertificateCopyNormalizedSubjectSequence(SecCertificateRef certificate);
typedef uint32_t SecExternalFormat;
enum {
    kSecFormatUnknown = 0,
    kSecFormatOpenSSL,
    kSecFormatSSH,
    kSecFormatBSAFE,
    kSecFormatRawKey,
    kSecFormatWrappedPKCS8,
    kSecFormatWrappedOpenSSL,
    kSecFormatWrappedSSH,
    kSecFormatWrappedLSH,
    kSecFormatX509Cert,
    kSecFormatPEMSequence,
    kSecFormatPKCS7,
    kSecFormatPKCS12,
    kSecFormatNetscapeCertSequence,
    kSecFormatSSHv2
};
typedef uint32_t SecItemImportExportFlags;
enum { kSecItemPemArmour = 0x00000001 };
typedef uint32_t SecExternalItemType;
enum { kSecItemTypeUnknown, kSecItemTypePrivateKey, kSecItemTypePublicKey, kSecItemTypeSessionKey, kSecItemTypeCertificate, kSecItemTypeAggregate };
typedef uint32_t SecKeyImportExportFlags;
enum { kSecKeyImportOnlyOne = 0x00000001, kSecKeySecurePassphrase = 0x00000002, kSecKeyNoAccessControl = 0x00000004 };
typedef struct SecItemImportExportKeyParameters {
    uint32_t version;
    SecKeyImportExportFlags flags;
    CFTypeRef passphrase;
    CFStringRef alertTitle;
    CFStringRef alertPrompt;
    SecAccessRef accessRef;
    CFArrayRef keyUsage;
    CFArrayRef keyAttributes;
} SecItemImportExportKeyParameters;
OSStatus SecItemCopyMatching(CFDictionaryRef query, CFTypeRef *result);
OSStatus SecItemAdd(CFDictionaryRef attributes, CFTypeRef *result);
OSStatus SecItemDelete(CFDictionaryRef query);
OSStatus SecItemUpdate(CFDictionaryRef query, CFDictionaryRef attributesToUpdate);
OSStatus SecItemAdd_ios(CFDictionaryRef attributes, CFTypeRef *result);
OSStatus SecItemCopyMatching_ios(CFDictionaryRef query, CFTypeRef *result);
OSStatus SecItemUpdate_ios(CFDictionaryRef query, CFDictionaryRef attributesToUpdate);
OSStatus SecItemDelete_ios(CFDictionaryRef query);
typedef uint32_t SecExternalItemType;
typedef struct __SecKeychain *SecKeychainRef;
OSStatus SecItemImport(CFDataRef importedData, CFStringRef fileNameOrExtension, SecExternalFormat *inputFormat, SecExternalItemType *itemType, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, SecKeychainRef importKeychain, CFArrayRef *outItems);
OSStatus SecPKCS12Import(CFDataRef pkcs12_data, CFDictionaryRef options, CFArrayRef *items);
OSStatus SecItemExport(CFTypeRef secItemOrArray, SecExternalFormat outputFormat, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, CFDataRef *exportedData);
OSStatus SecKeychainItemExport(CFTypeRef keychainItemOrArray, SecExternalFormat outputFormat, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, CFDataRef *exportedData);
OSStatus SecKeychainItemImport(CFDataRef importedData, CFStringRef originalFileName, SecExternalFormat *inputFormat, SecExternalItemType *itemType, SecItemImportExportFlags flags, const SecItemImportExportKeyParameters *keyParams, SecKeychainRef importKeychain, CFArrayRef *outItems);

typedef struct SSLContext *SSLContextRef;
typedef const void *SSLConnectionRef;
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
    kSSLProtocol3Only = 3,
    kTLSProtocol1 = 4,
    kTLSProtocol1Only = 5,
    kSSLProtocolAll = 6,
    kTLSProtocol11 = 7,
    kTLSProtocol12 = 8,
    kDTLSProtocol1 = 9,
    kTLSProtocol13 = 10
};
typedef int SSLSessionState;
enum { kSSLIdle = 0, kSSLHandshake = 1, kSSLConnected = 2, kSSLClosed = 3, kSSLAborted = 4 };
typedef int SSLClientCertificateState;
enum { kSSLClientCertNone = 0, kSSLClientCertRequested = 1, kSSLClientCertSent = 2, kSSLClientCertRejected = 3 };
typedef int SSLAuthenticate;
enum { kNeverAuthenticate = 0, kAlwaysAuthenticate = 1, kTryAuthenticate = 2 };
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
#define errSSLIllegalParam (-9830)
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
OSStatus SSLCopyRequestedPeerNameLength(SSLContextRef ctx, size_t *peerNameLen);
OSStatus SSLCopyRequestedPeerName(SSLContextRef context, char *peerName, size_t *peerNameLen);
OSStatus SSLSetCertificate(SSLContextRef context, CFArrayRef certRefs);
OSStatus SSLSetEncryptionCertificate(SSLContextRef context, SecCertificateRef certRef);
OSStatus SSLSetDatagramHelloCookie(SSLContextRef dtlsContext, const void *cookie, size_t cookieLen);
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
extern const CFStringRef kSSLSessionConfig_standard;
extern const CFStringRef kSSLSessionConfig_default;
OSStatus SSLGetSessionState(SSLContextRef context, SSLSessionState *state);
OSStatus SSLGetProtocolVersion(SSLContextRef context, SSLProtocol *protocol);
OSStatus SSLSetProtocolVersionEnabled(SSLContextRef context, SSLProtocol protocol, Boolean enable);
OSStatus SSLGetProtocolVersionEnabled(SSLContextRef context, SSLProtocol protocol, Boolean *enable);
OSStatus SSLGetAllowsExpiredCerts(SSLContextRef context, Boolean *allowsExpired);
OSStatus SSLSetAllowsExpiredCerts(SSLContextRef context, Boolean allowsExpired);
OSStatus SSLGetAllowsExpiredRoots(SSLContextRef context, Boolean *allowsExpired);
OSStatus SSLSetAllowsExpiredRoots(SSLContextRef context, Boolean allowsExpired);
OSStatus SSLGetAllowsAnyRoot(SSLContextRef context, Boolean *anyRoot);
OSStatus SSLSetAllowsAnyRoot(SSLContextRef context, Boolean anyRoot);
OSStatus SSLGetPeerID(SSLContextRef context, const void **peerID, size_t *peerIDLen);
OSStatus SSLGetClientCertificateState(SSLContextRef context, SSLClientCertificateState *clientState);
OSStatus SSLSetClientSideAuthenticate(SSLContextRef context, SSLAuthenticate auth);
OSStatus SSLAddDistinguishedName(SSLContextRef context, const void *derDN, size_t derDNLen);
OSStatus SSLSetCertificateAuthorities(SSLContextRef context, CFTypeRef certificateOrArray, Boolean replaceExisting);
OSStatus SSLCopyCertificateAuthorities(SSLContextRef context, CFArrayRef *certificates);
OSStatus SSLGetDiffieHellmanParams(SSLContextRef context, const void **dhParams, size_t *dhParamsLen);
OSStatus SSLSetDiffieHellmanParams(SSLContextRef context, const void *dhParams, size_t dhParamsLen);
OSStatus SSLGetRsaBlinding(SSLContextRef context, Boolean *blinding);
OSStatus SSLSetRsaBlinding(SSLContextRef context, Boolean blinding);
OSStatus SSLReHandshake(SSLContextRef context);
OSStatus SSLSetError(SSLContextRef context, OSStatus status);
OSStatus SSLSetOCSPResponse(SSLContextRef context, CFDataRef response);
OSStatus SSLSetSessionTicketsEnabled(SSLContextRef context, Boolean enabled);
OSStatus SSLSetSessionConfig(SSLContextRef context, CFStringRef config);
OSStatus SSLSetMaxDatagramRecordSize(SSLContextRef context, size_t maxSize);
OSStatus SSLGetMaxDatagramRecordSize(SSLContextRef context, size_t *maxSize);
OSStatus SSLGetDatagramWriteSize(SSLContextRef context, size_t *bufSize);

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
CFStringRef SecTrustSettingsCertHashStrFromData(const void *cert, size_t certLen);
CFStringRef SecTrustSettingsCertHashStrFromCert(SecCertificateRef certRef);
OSStatus SecTrustSettingsCopyModificationDate(SecCertificateRef cert, SecTrustSettingsDomain domain, CFDateRef *date);
typedef struct __SecTrustStore *SecTrustStoreRef;
typedef uint32_t SecTrustStoreDomain;
enum { kSecTrustStoreDomainSystem = 1, kSecTrustStoreDomainUser = 2 };
SecTrustStoreRef SecTrustStoreForDomain(SecTrustStoreDomain domain);
Boolean SecTrustStoreContains(SecTrustStoreRef source, SecCertificateRef certificate);
OSStatus SecTrustStoreCopyAll(SecTrustStoreRef ts, CFArrayRef *trustStoreContents);
typedef CFStringRef SecKeyAlgorithm;
extern CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA224, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA384, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA512;
extern CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA1, kSecKeyAlgorithmRSASignatureMessagePSSSHA224, kSecKeyAlgorithmRSASignatureMessagePSSSHA256, kSecKeyAlgorithmRSASignatureMessagePSSSHA384, kSecKeyAlgorithmRSASignatureMessagePSSSHA512;
extern CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA224, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA384, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA512;
extern CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA1, kSecKeyAlgorithmECDSASignatureMessageX962SHA224, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, kSecKeyAlgorithmECDSASignatureMessageX962SHA384, kSecKeyAlgorithmECDSASignatureMessageX962SHA512;
extern CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA1, kSecKeyAlgorithmECDSASignatureDigestX962SHA224, kSecKeyAlgorithmECDSASignatureDigestX962SHA256, kSecKeyAlgorithmECDSASignatureDigestX962SHA384, kSecKeyAlgorithmECDSASignatureDigestX962SHA512;
SecKeyRef SecKeyCreateWithData(CFDataRef keyData, CFDictionaryRef attributes, CFErrorRef *error);
SecKeyRef SecKeyCreateRandomKey(CFDictionaryRef parameters, CFErrorRef *error);
SecKeyRef SecKeyCopyPublicKey(SecKeyRef key);
CFIndex SecKeyGetAlgorithmId(SecKeyRef key);
size_t SecKeyGetSize(SecKeyRef key, uint32_t whichSize);
SecKeyRef SecKeyCreatePublicFromPrivate(SecKeyRef privateKey);
SecKeyRef SecKeyCreateDuplicate(SecKeyRef key);
SecKeyRef SecKeyCreateFromPublicBytes(CFAllocatorRef allocator, CFIndex algorithmID, const uint8_t *keyData, CFIndex keyDataLength);
SecKeyRef SecKeyCreateFromPublicData(CFAllocatorRef allocator, CFIndex algorithmID, CFDataRef serialized);
SecKeyRef SecKeyCreateFromSubjectPublicKeyInfoData(CFAllocatorRef allocator, CFDataRef subjectPublicKeyInfoData);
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
extern CFStringRef kSecKeyAlgorithmEd25519SignatureMessage, kSecKeyAlgorithmEdDSASignatureMessage, kSecKeyAlgorithmX25519KeyExchangeStandard;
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
uint32_t SecTaskGetCodeSignStatus(SecTaskRef task);
typedef struct __SecKeychainItem *SecKeychainItemRef;
typedef uint32_t SecKeychainStatus;
enum {
    kSecUnlockStateStatus = 1,
    kSecReadPermStatus = 2,
    kSecWritePermStatus = 4
};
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
/* SecProtocolType / SecAuthenticationType (SDK: SecKeychain.h). Auth values are byte-swapped fourccs on little-endian. */
typedef CF_ENUM(uint32_t, SecProtocolType) {
    kSecProtocolTypeFTP = 'ftp ', kSecProtocolTypeFTPAccount = 'ftpa', kSecProtocolTypeHTTP = 'http',
    kSecProtocolTypeIRC = 'irc ', kSecProtocolTypeNNTP = 'nntp', kSecProtocolTypePOP3 = 'pop3',
    kSecProtocolTypeSMTP = 'smtp', kSecProtocolTypeSOCKS = 'sox ', kSecProtocolTypeIMAP = 'imap',
    kSecProtocolTypeLDAP = 'ldap', kSecProtocolTypeAppleTalk = 'atlk', kSecProtocolTypeAFP = 'afp ',
    kSecProtocolTypeTelnet = 'teln', kSecProtocolTypeSSH = 'ssh ', kSecProtocolTypeFTPS = 'ftps',
    kSecProtocolTypeHTTPS = 'htps', kSecProtocolTypeHTTPProxy = 'htpx', kSecProtocolTypeHTTPSProxy = 'htsx',
    kSecProtocolTypeFTPProxy = 'ftpx', kSecProtocolTypeCIFS = 'cifs', kSecProtocolTypeSMB = 'smb ',
    kSecProtocolTypeRTSP = 'rtsp', kSecProtocolTypeRTSPProxy = 'rtsx', kSecProtocolTypeDAAP = 'daap',
    kSecProtocolTypeEPPC = 'eppc', kSecProtocolTypeIPP = 'ipp ', kSecProtocolTypeNNTPS = 'ntps',
    kSecProtocolTypeLDAPS = 'ldps', kSecProtocolTypeTelnetS = 'tels', kSecProtocolTypeIMAPS = 'imps',
    kSecProtocolTypeIRCS = 'ircs', kSecProtocolTypePOP3S = 'pops', kSecProtocolTypeCVSpserver = 'cvsp',
    kSecProtocolTypeSVN = 'svn ', kSecProtocolTypeAny = 0
};
typedef CF_ENUM(uint32_t, SecAuthenticationType) {
    kSecAuthenticationTypeNTLM = 0x6d6c746e, kSecAuthenticationTypeMSN = 0x616e736d,
    kSecAuthenticationTypeDPA = 0x61617064, kSecAuthenticationTypeRPA = 0x61617072,
    kSecAuthenticationTypeHTTPBasic = 0x70747468, kSecAuthenticationTypeHTTPDigest = 0x64647468,
    kSecAuthenticationTypeHTMLForm = 0x6d726f66, kSecAuthenticationTypeDefault = 0x746c6664,
    kSecAuthenticationTypeAny = 0
};
OSStatus SecKeychainFindInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t *passwordLength, void **passwordData, SecKeychainItemRef *itemRef);
OSStatus SecKeychainAddInternetPassword(SecKeychainRef keychain, uint32_t serverNameLength, const char *serverName, uint32_t securityDomainLength, const char *securityDomain, uint32_t accountNameLength, const char *accountName, uint32_t pathLength, const char *path, uint16_t port, uint32_t protocol, uint32_t authenticationType, uint32_t passwordLength, const void *passwordData, SecKeychainItemRef *itemRef);
typedef struct __SecKeychainSearch *SecKeychainSearchRef;
typedef struct SecKeychainAttribute { uint32_t tag; uint32_t length; void *data; } SecKeychainAttribute;
typedef struct SecKeychainAttributeList { uint32_t count; SecKeychainAttribute *attr; } SecKeychainAttributeList;
typedef struct SecKeychainAttributeInfo { uint32_t count; uint32_t *tag; uint32_t *format; } SecKeychainAttributeInfo;
#define SEC_KEYCHAIN_SETTINGS_VERS1 1
typedef struct SecKeychainSettings { uint32_t version; Boolean lockOnSleep; Boolean useLockInterval; uint32_t lockInterval; } SecKeychainSettings;
typedef int SecPreferencesDomain;
enum { kSecPreferencesDomainUser = 0, kSecPreferencesDomainSystem = 1, kSecPreferencesDomainCommon = 2, kSecPreferencesDomainDynamic = 3 };
typedef uint32_t SecKeychainEvent;
typedef uint32_t SecKeychainEventMask;
typedef struct SecKeychainCallbackInfo { uint32_t version; SecKeychainItemRef item; SecKeychainRef keychain; pid_t pid; } SecKeychainCallbackInfo;
typedef OSStatus (*SecKeychainCallback)(SecKeychainEvent keychainEvent, SecKeychainCallbackInfo *info, void *context);
enum { kSecLockEvent = 1, kSecUnlockEvent = 2, kSecAddEvent = 3, kSecDeleteEvent = 4, kSecUpdateEvent = 5, kSecPasswordChangedEvent = 6, kSecDefaultChangedEvent = 9, kSecKeychainListChangedEvent = 11, kSecTrustSettingsChangedEvent = 12 };
enum { kSecLockEventMask = 1u << 1, kSecUnlockEventMask = 1u << 2, kSecAddEventMask = 1u << 3, kSecDeleteEventMask = 1u << 4, kSecUpdateEventMask = 1u << 5, kSecPasswordChangedEventMask = 1u << 6, kSecDefaultChangedEventMask = 1u << 9, kSecKeychainListChangedMask = 1u << 11, kSecTrustSettingsChangedEventMask = 1u << 12, kSecEveryEventMask = 0xffffffffu };
typedef uint32_t SecItemClass;
enum { kSecInternetPasswordItemClass = 'inet', kSecGenericPasswordItemClass = 'genp', kSecCertificateItemClass = 0x80001000 };
enum {
    kSecDescriptionItemAttr = 'desc',
    kSecCommentItemAttr = 'icmt',
    kSecLabelItemAttr = 'labl',
    kSecAccountItemAttr = 'acct',
    kSecServiceItemAttr = 'svce',
    kSecGenericItemAttr = 'gena',
    kSecSecurityDomainItemAttr = 'sdmn',
    kSecServerItemAttr = 'srvr',
    kSecAuthenticationTypeItemAttr = 'atyp',
    kSecPortItemAttr = 'port',
    kSecPathItemAttr = 'path',
    kSecProtocolItemAttr = 'ptcl'
};
typedef uint32_t CSSM_CSP_HANDLE;
typedef struct cssm_dl_db_handle { uint32_t DLHandle; uint32_t DBHandle; } CSSM_DL_DB_HANDLE;
struct cssm_db_unique_record;
typedef struct cssm_db_unique_record CSSM_DB_UNIQUE_RECORD;
OSStatus SecKeychainCopyDefault(SecKeychainRef *keychain);
OSStatus SecKeychainSetDefault(SecKeychainRef keychain);
OSStatus SecKeychainCopySearchList(CFArrayRef *searchList);
OSStatus SecKeychainSetSearchList(CFArrayRef searchList);
OSStatus SecKeychainCopyDomainDefault(SecPreferencesDomain domain, SecKeychainRef *keychain);
OSStatus SecKeychainSetDomainDefault(SecPreferencesDomain domain, SecKeychainRef keychain);
OSStatus SecKeychainCopyDomainSearchList(SecPreferencesDomain domain, CFArrayRef *searchList);
OSStatus SecKeychainSetDomainSearchList(SecPreferencesDomain domain, CFArrayRef searchList);
OSStatus SecKeychainSetPreferenceDomain(SecPreferencesDomain domain);
OSStatus SecKeychainGetPreferenceDomain(SecPreferencesDomain *domain);
OSStatus SecKeychainGetPath(SecKeychainRef keychain, uint32_t *ioPathLength, char *pathName);
OSStatus SecKeychainDelete(SecKeychainRef keychainOrArray);
OSStatus SecKeychainCopySettings(SecKeychainRef keychain, SecKeychainSettings *outSettings);
OSStatus SecKeychainSetSettings(SecKeychainRef keychain, const SecKeychainSettings *newSettings);
OSStatus SecKeychainLockAll(void);
OSStatus SecKeychainGetUserInteractionAllowed(Boolean *state);
OSStatus SecKeychainGetVersion(uint32_t *returnVers);
OSStatus SecKeychainGetCSPHandle(SecKeychainRef keychain, CSSM_CSP_HANDLE *cspHandle);
OSStatus SecKeychainGetDLDBHandle(SecKeychainRef keychain, CSSM_DL_DB_HANDLE *dldbHandle);
OSStatus SecKeychainCopyAccess(SecKeychainRef keychain, SecAccessRef *access);
OSStatus SecKeychainSetAccess(SecKeychainRef keychain, SecAccessRef access);
OSStatus SecKeychainAddCallback(SecKeychainCallback callbackFunction, SecKeychainEventMask eventMask, void *userContext);
OSStatus SecKeychainRemoveCallback(SecKeychainCallback callbackFunction);
OSStatus SecKeychainAttributeInfoForItemID(SecKeychainRef keychain, uint32_t itemID, SecKeychainAttributeInfo **info);
OSStatus SecKeychainFreeAttributeInfo(SecKeychainAttributeInfo *info);
OSStatus SecKeychainItemCopyAttributesAndData(SecKeychainItemRef itemRef, SecKeychainAttributeInfo *info, SecItemClass *itemClass, SecKeychainAttributeList **attrList, uint32_t *length, void **outData);
OSStatus SecKeychainItemCopyContent(SecKeychainItemRef itemRef, SecItemClass *itemClass, SecKeychainAttributeList *attrList, uint32_t *length, void **outData);
OSStatus SecKeychainItemFreeContent(SecKeychainAttributeList *attrList, void *data);
OSStatus SecKeychainItemFreeAttributesAndData(SecKeychainAttributeList *attrList, void *data);
OSStatus SecKeychainItemCreateFromContent(SecItemClass itemClass, SecKeychainAttributeList *attrList, uint32_t length, const void *data, SecKeychainRef keychainRef, SecAccessRef initialAccess, SecKeychainItemRef *itemRef);
OSStatus SecKeychainItemModifyContent(SecKeychainItemRef itemRef, const SecKeychainAttributeList *attrList, uint32_t length, const void *data);
OSStatus SecKeychainItemModifyAttributesAndData(SecKeychainItemRef itemRef, const SecKeychainAttributeList *attrList, uint32_t length, const void *data);
OSStatus SecKeychainItemDelete(SecKeychainItemRef itemRef);
OSStatus SecKeychainItemCopyKeychain(SecKeychainItemRef itemRef, SecKeychainRef *keychainRef);
OSStatus SecKeychainItemCreateCopy(SecKeychainItemRef itemRef, SecKeychainRef destKeychainRef, SecAccessRef initialAccess, SecKeychainItemRef *itemCopy);
OSStatus SecKeychainItemCreatePersistentReference(SecKeychainItemRef itemRef, CFDataRef *persistentItemRef);
OSStatus SecKeychainItemCopyFromPersistentReference(CFDataRef persistentItemRef, SecKeychainItemRef *itemRef);
OSStatus SecKeychainItemCopyAccess(SecKeychainItemRef itemRef, SecAccessRef *access);
OSStatus SecKeychainItemSetAccess(SecKeychainItemRef itemRef, SecAccessRef access);
OSStatus SecKeychainItemGetUniqueRecordID(SecKeychainItemRef itemRef, const CSSM_DB_UNIQUE_RECORD **uniqueRecordID);
OSStatus SecKeychainItemGetDLDBHandle(SecKeychainItemRef itemRef, CSSM_DL_DB_HANDLE *dldbHandle);
CFTypeID SecKeychainSearchGetTypeID(void);
OSStatus SecKeychainSearchCreateFromAttributes(CFTypeRef keychainOrArray, SecItemClass itemClass, const SecKeychainAttributeList *attrList, SecKeychainSearchRef *searchRef);
OSStatus SecKeychainSearchCopyNext(SecKeychainSearchRef searchRef, SecKeychainItemRef *itemRef);
OSStatus SecKeyGetCSSMKey(SecKeyRef key, const void **cssmKey);
OSStatus SecKeyGetCSPHandle(SecKeyRef key, CSSM_CSP_HANDLE *cspHandle);
typedef uint32_t CSSM_ALGORITHMS;
typedef uint32_t CSSM_CC_HANDLE;
typedef uint32_t CSSM_KEYUSE;

/* CSSM module bootstrap (macOS declares these in cssmtype.h / cssmapi.h). */
typedef int32_t CSSM_RETURN;
typedef intptr_t CSSM_INTPTR;
typedef CSSM_INTPTR CSSM_HANDLE, *CSSM_HANDLE_PTR;
typedef CSSM_HANDLE CSSM_MODULE_HANDLE, *CSSM_MODULE_HANDLE_PTR;
typedef size_t CSSM_SIZE;
typedef struct cssm_guid { uint32_t Data1; uint16_t Data2; uint16_t Data3; uint8_t Data4[8]; } CSSM_GUID, *CSSM_GUID_PTR;
typedef struct cssm_version { uint32_t Major; uint32_t Minor; } CSSM_VERSION, *CSSM_VERSION_PTR;
typedef uint32_t CSSM_SERVICE_MASK;
typedef CSSM_SERVICE_MASK CSSM_SERVICE_TYPE;
typedef uint32_t CSSM_ATTACH_FLAGS;
typedef uint32_t CSSM_KEY_HIERARCHY;
typedef uint32_t CSSM_PVC_MODE;
typedef uint32_t CSSM_PRIVILEGE_SCOPE;
typedef uint64_t CSSM_PRIVILEGE;
typedef struct cssm_subservice_uid { CSSM_GUID Guid; CSSM_VERSION Version; uint32_t SubserviceId; CSSM_SERVICE_TYPE SubserviceType; } CSSM_SUBSERVICE_UID, *CSSM_SUBSERVICE_UID_PTR;
typedef struct cssm_memory_funcs {
    void *(*malloc_func)(CSSM_SIZE size, void *allocref);
    void (*free_func)(void *memblock, void *allocref);
    void *(*realloc_func)(void *memblock, CSSM_SIZE size, void *allocref);
    void *(*calloc_func)(uint32_t num, CSSM_SIZE size, void *allocref);
    void *AllocRef;
} CSSM_MEMORY_FUNCS, *CSSM_MEMORY_FUNCS_PTR;
typedef CSSM_MEMORY_FUNCS CSSM_API_MEMORY_FUNCS;
typedef CSSM_API_MEMORY_FUNCS *CSSM_API_MEMORY_FUNCS_PTR;
typedef void (*CSSM_PROC_ADDR)(void);
typedef char CSSM_STRING[68];
typedef struct cssm_func_name_addr { CSSM_STRING Name; CSSM_PROC_ADDR Address; } CSSM_FUNC_NAME_ADDR, *CSSM_FUNC_NAME_ADDR_PTR;
typedef CSSM_RETURN (*CSSM_API_ModuleEventHandler)(const CSSM_GUID *ModuleGuid, void *AppNotifyCallbackCtx, uint32_t SubserviceId, CSSM_SERVICE_TYPE ServiceType, uint32_t EventType);
enum {
    CSSM_KEY_HIERARCHY_NONE = 0,
    CSSM_PVC_NONE = 0,
    CSSM_PRIVILEGE_SCOPE_NONE = 0,
    CSSM_SERVICE_CSSM = 0x1,
    CSSM_SERVICE_CSP = 0x2,
    CSSM_SERVICE_DL = 0x4,
    CSSM_SERVICE_CL = 0x8,
    CSSM_SERVICE_TP = 0x10
};
extern const CSSM_GUID gGuidCssm, gGuidAppleFileDL, gGuidAppleCSP, gGuidAppleCSPDL, gGuidAppleX509CL, gGuidAppleX509TP;
CSSM_RETURN CSSM_Init(const CSSM_VERSION *Version, CSSM_PRIVILEGE_SCOPE Scope, const CSSM_GUID *CallerGuid, CSSM_KEY_HIERARCHY KeyHierarchy, CSSM_PVC_MODE *PvcPolicy, const void *Reserved);
CSSM_RETURN CSSM_Terminate(void);
CSSM_RETURN CSSM_ModuleLoad(const CSSM_GUID *ModuleGuid, CSSM_KEY_HIERARCHY KeyHierarchy, CSSM_API_ModuleEventHandler AppNotifyCallback, void *AppNotifyCallbackCtx);
CSSM_RETURN CSSM_ModuleUnload(const CSSM_GUID *ModuleGuid, CSSM_API_ModuleEventHandler AppNotifyCallback, void *AppNotifyCallbackCtx);
CSSM_RETURN CSSM_ModuleAttach(const CSSM_GUID *ModuleGuid, const CSSM_VERSION *Version, const CSSM_API_MEMORY_FUNCS *MemoryFuncs, uint32_t SubserviceID, CSSM_SERVICE_TYPE SubServiceType, CSSM_ATTACH_FLAGS AttachFlags, CSSM_KEY_HIERARCHY KeyHierarchy, CSSM_FUNC_NAME_ADDR *FunctionTable, uint32_t NumFunctionTable, const void *Reserved, CSSM_MODULE_HANDLE_PTR NewModuleHandle);
CSSM_RETURN CSSM_ModuleDetach(CSSM_MODULE_HANDLE ModuleHandle);
CSSM_RETURN CSSM_GetAPIMemoryFunctions(CSSM_MODULE_HANDLE AddInHandle, CSSM_API_MEMORY_FUNCS_PTR AppMemoryFuncs);
CSSM_RETURN CSSM_GetModuleGUIDFromHandle(CSSM_MODULE_HANDLE ModuleHandle, CSSM_GUID_PTR ModuleGUID);
CSSM_RETURN CSSM_GetSubserviceUIDFromHandle(CSSM_MODULE_HANDLE ModuleHandle, CSSM_SUBSERVICE_UID_PTR SubserviceUID);
CSSM_RETURN CSSM_SetPrivilege(CSSM_PRIVILEGE Privilege);
CSSM_RETURN CSSM_GetPrivilege(CSSM_PRIVILEGE *Privilege);
CSSM_RETURN CSSM_ListAttachedModuleManagers(uint32_t *NumberOfModuleManagers, CSSM_GUID_PTR ModuleManagerGuids);
const char *cssmErrorString(CSSM_RETURN error);
void cssmPerror(const char *how, CSSM_RETURN error);

/* Host name and IP address classification (macOS declares these in
 * SecFramework.h). */
bool SecFrameworkIsDNSName(CFStringRef string);
bool SecFrameworkIsIPAddress(CFStringRef string);
CFDataRef SecFrameworkCopyIPAddressData(CFStringRef string);

/* AuthSession and MDS (macOS declares these in AuthSession.h / mds.h). */
typedef uint32_t SecuritySessionId;
typedef uint32_t SessionAttributeBits;
typedef uint32_t MDS_HANDLE;
typedef struct mds_funcs MDS_FUNCS, *MDS_FUNCS_PTR;
enum {
    sessionIsRoot = 0x0001,
    sessionHasGraphicAccess = 0x0010,
    sessionHasTTY = 0x0020,
    sessionIsRemote = 0x1000,
    noSecuritySession = 0,
    callerSecuritySession = (SecuritySessionId)-1
};
OSStatus SessionGetInfo(SecuritySessionId session, SecuritySessionId *sessionId, SessionAttributeBits *attributes);
CSSM_RETURN MDS_Initialize(const CSSM_GUID *pCallerGuid, const CSSM_MEMORY_FUNCS *pMemoryFunctions, MDS_FUNCS_PTR pDlFunctions, MDS_HANDLE *hMds);
CSSM_RETURN MDS_Terminate(MDS_HANDLE MdsHandle);
CSSM_RETURN MDS_Install(MDS_HANDLE MdsHandle);
CSSM_RETURN MDS_Uninstall(MDS_HANDLE MdsHandle);
SecKeyRef SecKeyDeriveFromPassword(CFStringRef password, CFDictionaryRef parameters, CFErrorRef *error);
CFDataRef SecKeyWrapSymmetric(SecKeyRef keyToWrap, SecKeyRef wrappingKey, CFDictionaryRef parameters, CFErrorRef *error);
SecKeyRef SecKeyUnwrapSymmetric(CFDataRef *keyToUnwrap, SecKeyRef unwrappingKey, CFDictionaryRef parameters, CFErrorRef *error);
OSStatus SecKeyCreatePair(SecKeychainRef keychainRef, CSSM_ALGORITHMS algorithm, uint32_t keySizeInBits, CSSM_CC_HANDLE contextHandle, CSSM_KEYUSE publicKeyUsage, uint32_t publicKeyAttr, CSSM_KEYUSE privateKeyUsage, uint32_t privateKeyAttr, SecAccessRef initialAccess, SecKeyRef *publicKey, SecKeyRef *privateKey);
extern CFStringRef kSecMatchItemList, kSecMatchSearchList;
extern CFStringRef kSecAttrServer, kSecAttrProtocol, kSecAttrPort, kSecAttrPath, kSecAttrSecurityDomain, kSecAttrAuthenticationType, kSecAttrAuthenticationTypeDefault, kSecAttrAuthenticationTypeHTTPBasic, kSecAttrAuthenticationTypeHTTPDigest, kSecAttrAuthenticationTypeNTLM, kSecAttrAuthenticationTypeRPA, kSecAttrAuthenticationTypeHTMLForm, kSecAttrAuthenticationTypeMSN, kSecAttrAuthenticationTypeDPA;
extern CFStringRef kSecAttrAccessible, kSecAttrAccessibleWhenUnlocked, kSecAttrAccessibleAfterFirstUnlock, kSecAttrAccessibleAlways, kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly, kSecAttrAccessibleWhenUnlockedThisDeviceOnly, kSecAttrAccessibleAlwaysThisDeviceOnly;
extern CFStringRef kSecAttrSynchronizable, kSecAttrSynchronizableAny, kSecAttrCreationDate, kSecAttrModificationDate, kSecAttrDescription, kSecAttrComment, kSecAttrCreator, kSecAttrType, kSecAttrIsInvisible, kSecAttrIsNegative, kSecAttrGeneric, kSecAttrAccess, kSecAttrAccessControl, kSecAttrAccessGroup;
extern CFStringRef kSecAttrKeyType, kSecAttrKeyClass;
extern CFStringRef kSecAttrKeyTypeRSA, kSecAttrKeyTypeEC, kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyTypeECDSA, kSecAttrKeyTypeEd25519, kSecAttrKeyTypeX25519, kSecAttrKeyTypeAES, kSecAttrKeyTypeDES, kSecAttrKeyType3DES, kSecAttrKeyTypeRC4, kSecAttrKeyTypeRC2, kSecAttrKeyTypeCAST, kSecAttrKeyTypeDSA;
extern CFStringRef kSecAttrKeyClassPublic, kSecAttrKeyClassPrivate, kSecAttrKeyClassSymmetric, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrApplicationTag, kSecAttrIsSensitive, kSecAttrIsExtractable;
extern CFStringRef kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap;
extern CFStringRef kSecAttrSubject, kSecAttrIssuer, kSecAttrSerialNumber, kSecAttrSubjectKeyID, kSecAttrCertificateType, kSecAttrCertificateEncoding;
extern CFStringRef kSecAttrTokenID, kSecAttrTokenIDSecureEnclave, kSecAttrPRF, kSecAttrPRFHmacAlgSHA1, kSecAttrPRFHmacAlgSHA224, kSecAttrPRFHmacAlgSHA256, kSecAttrPRFHmacAlgSHA384, kSecAttrPRFHmacAlgSHA512, kSecAttrSalt, kSecAttrRounds, kSecAttrSyncViewHint;
extern CFStringRef kSecAttrProtocolAFP, kSecAttrProtocolAppleTalk, kSecAttrProtocolDAAP, kSecAttrProtocolEPPC, kSecAttrProtocolFTP, kSecAttrProtocolFTPAccount, kSecAttrProtocolFTPProxy, kSecAttrProtocolFTPS, kSecAttrProtocolHTTP, kSecAttrProtocolHTTPProxy, kSecAttrProtocolHTTPS, kSecAttrProtocolHTTPSProxy, kSecAttrProtocolIMAP, kSecAttrProtocolIMAPS, kSecAttrProtocolIPP, kSecAttrProtocolIRC, kSecAttrProtocolIRCS, kSecAttrProtocolLDAP, kSecAttrProtocolLDAPS, kSecAttrProtocolNNTP, kSecAttrProtocolNNTPS, kSecAttrProtocolPOP3, kSecAttrProtocolPOP3S, kSecAttrProtocolRTSP, kSecAttrProtocolRTSPProxy, kSecAttrProtocolSMB, kSecAttrProtocolSMTP, kSecAttrProtocolSOCKS, kSecAttrProtocolSSH, kSecAttrProtocolTelnet, kSecAttrProtocolTelnetS;
extern CFStringRef kSecValuePersistentRef, kSecUseKeychain, kSecUseDataProtectionKeychain, kSecUseItemList, kSecUseAuthenticationUI, kSecUseAuthenticationUIAllow, kSecUseAuthenticationUIFail, kSecUseAuthenticationUISkip, kSecUseNoAuthenticationUI, kSecUseAuthenticationContext, kSecUseOperationPrompt;
extern CFStringRef kSecMatchCaseInsensitive, kSecMatchDiacriticInsensitive, kSecMatchWidthInsensitive, kSecMatchSubjectContains, kSecMatchSubjectStartsWith, kSecMatchSubjectEndsWith, kSecMatchSubjectWholeString, kSecMatchIssuers, kSecMatchValidOnDate, kSecMatchTrustedOnly, kSecMatchEmailAddressIfPresent, kSecMatchHostOrSubdomainOfHost;
extern CFStringRef kSecPolicyOid, kSecPolicyName, kSecPolicyAppleSSL, kSecPolicyAppleX509Basic, kSecPolicyAppleRevocation, kSecPolicyClient, kSecPolicyRevocationFlags, kSecPolicyTeamIdentifier;
extern CFStringRef kSecPolicyAppleSMIME, kSecPolicyAppleEAP, kSecPolicyAppleCodeSigning, kSecPolicyAppleTimeStamping, kSecPolicyApplePassbookSigning;
extern CFStringRef kSecTrustEvaluationDate, kSecTrustExtendedValidation, kSecTrustOrganizationName, kSecTrustResultValue, kSecTrustResultDetails, kSecTrustRevocationChecked, kSecTrustRevocationValidUntilDate, kSecTrustCertificateTransparency, kSecTrustCertificateTransparencyWhiteList, kSecTrustQCStatements, kSecTrustQWACValidation;
extern CFStringRef kSecPropertyKeyType, kSecPropertyKeyLabel, kSecPropertyKeyLocalizedLabel, kSecPropertyKeyValue;
extern CFStringRef kSecPropertyTypeString, kSecPropertyTypeData, kSecPropertyTypeNumber, kSecPropertyTypeArray, kSecPropertyTypeDate, kSecPropertyTypeURL, kSecPropertyTypeSection, kSecPropertyTypeTitle, kSecPropertyTypeSuccess, kSecPropertyTypeWarning, kSecPropertyTypeError;
extern CFStringRef kSecOIDCommonName, kSecOIDCountryName, kSecOIDLocalityName, kSecOIDStateProvinceName, kSecOIDOrganizationName, kSecOIDOrganizationalUnitName, kSecOIDSerialNumber, kSecOIDEmailAddress;
/* B65: certificate OID and code-signing info/error keys (values in B65Consts.h). */
extern CFStringRef kSecOIDADC_CERT_POLICY;
extern CFStringRef kSecOIDAPPLE_CERT_POLICY;
extern CFStringRef kSecOIDAPPLE_EKU_CODE_SIGNING;
extern CFStringRef kSecOIDAPPLE_EKU_CODE_SIGNING_DEV;
extern CFStringRef kSecOIDAPPLE_EKU_ICHAT_ENCRYPTION;
extern CFStringRef kSecOIDAPPLE_EKU_ICHAT_SIGNING;
extern CFStringRef kSecOIDAPPLE_EKU_RESOURCE_SIGNING;
extern CFStringRef kSecOIDAPPLE_EKU_SYSTEM_IDENTITY;
extern CFStringRef kSecOIDAPPLE_EXTENSION;
extern CFStringRef kSecOIDAPPLE_EXTENSION_AAI_INTERMEDIATE;
extern CFStringRef kSecOIDAPPLE_EXTENSION_ADC_APPLE_SIGNING;
extern CFStringRef kSecOIDAPPLE_EXTENSION_ADC_DEV_SIGNING;
extern CFStringRef kSecOIDAPPLE_EXTENSION_APPLEID_INTERMEDIATE;
extern CFStringRef kSecOIDAPPLE_EXTENSION_APPLE_SIGNING;
extern CFStringRef kSecOIDAPPLE_EXTENSION_CODE_SIGNING;
extern CFStringRef kSecOIDAPPLE_EXTENSION_INTERMEDIATE_MARKER;
extern CFStringRef kSecOIDAPPLE_EXTENSION_ITMS_INTERMEDIATE;
extern CFStringRef kSecOIDAPPLE_EXTENSION_WWDR_INTERMEDIATE;
extern CFStringRef kSecOIDAuthorityInfoAccess;
extern CFStringRef kSecOIDAuthorityKeyIdentifier;
extern CFStringRef kSecOIDBasicConstraints;
extern CFStringRef kSecOIDBiometricInfo;
extern CFStringRef kSecOIDCSSMKeyStruct;
extern CFStringRef kSecOIDCertIssuer;
extern CFStringRef kSecOIDCertificatePolicies;
extern CFStringRef kSecOIDClientAuth;
extern CFStringRef kSecOIDCollectiveStateProvinceName;
extern CFStringRef kSecOIDCollectiveStreetAddress;
extern CFStringRef kSecOIDCrlDistributionPoints;
extern CFStringRef kSecOIDCrlNumber;
extern CFStringRef kSecOIDCrlReason;
extern CFStringRef kSecOIDDOTMAC_CERT_EMAIL_ENCRYPT;
extern CFStringRef kSecOIDDOTMAC_CERT_EMAIL_SIGN;
extern CFStringRef kSecOIDDOTMAC_CERT_EXTENSION;
extern CFStringRef kSecOIDDOTMAC_CERT_IDENTITY;
extern CFStringRef kSecOIDDOTMAC_CERT_POLICY;
extern CFStringRef kSecOIDDeltaCrlIndicator;
extern CFStringRef kSecOIDDescription;
extern CFStringRef kSecOIDEKU_IPSec;
extern CFStringRef kSecOIDEmailProtection;
extern CFStringRef kSecOIDExtendedKeyUsage;
extern CFStringRef kSecOIDExtendedKeyUsageAny;
extern CFStringRef kSecOIDExtendedUseCodeSigning;
extern CFStringRef kSecOIDGivenName;
extern CFStringRef kSecOIDHoldInstructionCode;
extern CFStringRef kSecOIDInvalidityDate;
extern CFStringRef kSecOIDIssuerAltName;
extern CFStringRef kSecOIDIssuingDistributionPoint;
extern CFStringRef kSecOIDIssuingDistributionPoints;
extern CFStringRef kSecOIDKERBv5_PKINIT_KP_CLIENT_AUTH;
extern CFStringRef kSecOIDKERBv5_PKINIT_KP_KDC;
extern CFStringRef kSecOIDKeyUsage;
extern CFStringRef kSecOIDMS_NTPrincipalName;
extern CFStringRef kSecOIDMicrosoftSGC;
extern CFStringRef kSecOIDNameConstraints;
extern CFStringRef kSecOIDNetscapeCertSequence;
extern CFStringRef kSecOIDNetscapeCertType;
extern CFStringRef kSecOIDNetscapeSGC;
extern CFStringRef kSecOIDOCSPSigning;
extern CFStringRef kSecOIDPolicyConstraints;
extern CFStringRef kSecOIDPolicyMappings;
extern CFStringRef kSecOIDPrivateKeyUsagePeriod;
extern CFStringRef kSecOIDQC_Statements;
extern CFStringRef kSecOIDSRVName;
extern CFStringRef kSecOIDServerAuth;
extern CFStringRef kSecOIDStreetAddress;
extern CFStringRef kSecOIDSubjectAltName;
extern CFStringRef kSecOIDSubjectDirectoryAttributes;
extern CFStringRef kSecOIDSubjectEmailAddress;
extern CFStringRef kSecOIDSubjectInfoAccess;
extern CFStringRef kSecOIDSubjectKeyIdentifier;
extern CFStringRef kSecOIDSubjectPicture;
extern CFStringRef kSecOIDSubjectSignatureBitmap;
extern CFStringRef kSecOIDSurname;
extern CFStringRef kSecOIDTimeStamping;
extern CFStringRef kSecOIDTitle;
extern CFStringRef kSecOIDUseExemptions;
extern CFStringRef kSecOIDX509V1CertificateIssuerUniqueId;
extern CFStringRef kSecOIDX509V1CertificateSubjectUniqueId;
extern CFStringRef kSecOIDX509V1IssuerName;
extern CFStringRef kSecOIDX509V1IssuerNameCStruct;
extern CFStringRef kSecOIDX509V1IssuerNameLDAP;
extern CFStringRef kSecOIDX509V1IssuerNameStd;
extern CFStringRef kSecOIDX509V1SerialNumber;
extern CFStringRef kSecOIDX509V1Signature;
extern CFStringRef kSecOIDX509V1SignatureAlgorithm;
extern CFStringRef kSecOIDX509V1SignatureAlgorithmParameters;
extern CFStringRef kSecOIDX509V1SignatureAlgorithmTBS;
extern CFStringRef kSecOIDX509V1SignatureCStruct;
extern CFStringRef kSecOIDX509V1SignatureStruct;
extern CFStringRef kSecOIDX509V1SubjectName;
extern CFStringRef kSecOIDX509V1SubjectNameCStruct;
extern CFStringRef kSecOIDX509V1SubjectNameLDAP;
extern CFStringRef kSecOIDX509V1SubjectNameStd;
extern CFStringRef kSecOIDX509V1SubjectPublicKey;
extern CFStringRef kSecOIDX509V1SubjectPublicKeyAlgorithm;
extern CFStringRef kSecOIDX509V1SubjectPublicKeyAlgorithmParameters;
extern CFStringRef kSecOIDX509V1SubjectPublicKeyCStruct;
extern CFStringRef kSecOIDX509V1ValidityNotAfter;
extern CFStringRef kSecOIDX509V1ValidityNotBefore;
extern CFStringRef kSecOIDX509V1Version;
extern CFStringRef kSecOIDX509V3Certificate;
extern CFStringRef kSecOIDX509V3CertificateCStruct;
extern CFStringRef kSecOIDX509V3CertificateExtensionCStruct;
extern CFStringRef kSecOIDX509V3CertificateExtensionCritical;
extern CFStringRef kSecOIDX509V3CertificateExtensionId;
extern CFStringRef kSecOIDX509V3CertificateExtensionStruct;
extern CFStringRef kSecOIDX509V3CertificateExtensionType;
extern CFStringRef kSecOIDX509V3CertificateExtensionValue;
extern CFStringRef kSecOIDX509V3CertificateExtensionsCStruct;
extern CFStringRef kSecOIDX509V3CertificateExtensionsStruct;
extern CFStringRef kSecOIDX509V3CertificateNumberOfExtensions;
extern CFStringRef kSecOIDX509V3SignedCertificate;
extern CFStringRef kSecOIDX509V3SignedCertificateCStruct;
extern CFStringRef kSecCFErrorArchitecture;
extern CFStringRef kSecCFErrorGuestAttributes;
extern CFStringRef kSecCFErrorInfoPlist;
extern CFStringRef kSecCFErrorPath;
extern CFStringRef kSecCFErrorPattern;
extern CFStringRef kSecCFErrorRequirementSyntax;
extern CFStringRef kSecCFErrorResourceAdded;
extern CFStringRef kSecCFErrorResourceAltered;
extern CFStringRef kSecCFErrorResourceMissing;
extern CFStringRef kSecCFErrorResourceRecursive;
extern CFStringRef kSecCFErrorResourceSeal;
extern CFStringRef kSecCFErrorResourceSideband;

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
enum {
    kSecCSCheckAllArchitectures = 1 << 0,
    kSecCSDoNotValidateExecutable = 1 << 1,
    kSecCSDoNotValidateResources = 1 << 2,
    kSecCSCheckNestedCode = 1 << 3,
    kSecCSStrictValidate = 1 << 4,
    kSecCSFullReport = 1 << 5,
    kSecCSBasicValidateOnly = kSecCSDoNotValidateExecutable | kSecCSDoNotValidateResources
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
OSStatus SecTrustGetTPHandle(SecTrustRef trust, CSSM_TP_HANDLE *handle);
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
SecAccessControlRef SecAccessControlCreate(CFAllocatorRef allocator, CFErrorRef *error);
bool SecAccessControlSetProtection(SecAccessControlRef access_control, CFTypeRef protection, CFErrorRef *error);
void SecAccessControlSetRequirePassword(SecAccessControlRef access_control, bool require);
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

/* SecTransform */
typedef struct __SecTransform *SecTransformRef;
typedef struct __SecGroup *SecGroupTransformRef;
typedef CFTypeRef SecTransformAttributeRef;
typedef CFTypeRef SecTransformStringOrAttributeRef;
typedef const struct OpaqueSecTransformImplementation *SecTransformImplementationRef;
typedef CFIndex SecTransformMetaAttributeType;
enum {
    kSecTransformMetaAttributeValue = 0,
    kSecTransformMetaAttributeName = 1,
    kSecTransformMetaAttributeRef = 2,
    kSecTransformMetaAttributeRequired = 3,
    kSecTransformMetaAttributeRequiresOutboundConnection = 4,
    kSecTransformMetaAttributeDeferred = 5,
    kSecTransformMetaAttributeStream = 6,
    kSecTransformMetaAttributeCanCycle = 7,
    kSecTransformMetaAttributeExternalize = 8,
    kSecTransformMetaAttributeHasOutboundConnections = 9,
    kSecTransformMetaAttributeHasInboundConnection = 10
};
enum {
    kSecTransformErrorAttributeNotFound = 1,
    kSecTransformErrorInvalidOperation = 2,
    kSecTransformErrorNotInitializedCorrectly = 3,
    kSecTransformErrorMoreThanOneOutput = 4,
    kSecTransformErrorInvalidInputDictionary = 5,
    kSecTransformErrorInvalidAlgorithm = 6,
    kSecTransformErrorInvalidLength = 7,
    kSecTransformErrorInvalidType = 8,
    kSecTransformErrorInvalidInput = 10,
    kSecTransformErrorNameAlreadyRegistered = 11,
    kSecTransformErrorUnsupportedAttribute = 12,
    kSecTransformOperationNotSupportedOnGroup = 13,
    kSecTransformErrorMissingParameter = 14,
    kSecTransformErrorInvalidConnection = 15,
    kSecTransformTransformIsExecuting = 16,
    kSecTransformInvalidOverride = 17,
    kSecTransformTransformIsNotRegistered = 18,
    kSecTransformErrorAbortInProgress = 19,
    kSecTransformErrorAborted = 20,
    kSecTransformInvalidArgument = 21
};
extern const CFStringRef kSecTransformErrorDomain, kSecTransformPreviousErrorKey, kSecTransformAbortOriginatorKey;
extern const CFStringRef kSecTransformInputAttributeName, kSecTransformOutputAttributeName, kSecTransformDebugAttributeName, kSecTransformTransformName, kSecTransformAbortAttributeName;
extern const CFStringRef kSecTransformActionCanExecute, kSecTransformActionStartingExecution, kSecTransformActionFinalize, kSecTransformActionExternalizeExtraData, kSecTransformActionProcessData, kSecTransformActionInternalizeExtraData, kSecTransformActionAttributeNotification, kSecTransformActionAttributeValidation;
CFTypeID SecTransformGetTypeID(void);
CFTypeID SecGroupTransformGetTypeID(void);
SecTransformRef SecTransformCreate(CFStringRef name, CFErrorRef *error);
SecGroupTransformRef SecTransformCreateGroupTransform(void);
SecGroupTransformRef SecTransformConnectTransforms(SecTransformRef sourceTransformRef, CFStringRef sourceAttribute, SecTransformRef destinationTransformRef, CFStringRef destinationAttribute, SecGroupTransformRef group, CFErrorRef *error);
Boolean SecTransformSetAttribute(SecTransformRef transformRef, CFStringRef attributeName, CFTypeRef value, CFErrorRef *error);
CFTypeRef SecTransformGetAttribute(SecTransformRef transformRef, CFStringRef attributeName);
SecTransformRef SecTransformFindByName(SecGroupTransformRef transform, CFStringRef name);
CFTypeRef SecTransformExecute(SecTransformRef transformRef, CFErrorRef *error);
CFDictionaryRef SecTransformCopyExternalRepresentation(SecTransformRef transformRef);
SecTransformRef SecTransformCreateFromExternalRepresentation(CFDictionaryRef externalRepresentation, CFErrorRef *error);
CFTypeRef SecTransformNoData(void);
SecTransformRef SecTransformCreateReadTransformWithReadStream(CFReadStreamRef inputStream);
SecTransformRef SecTransformCreateValidatorForCFtype(CFTypeRef typeToValidate, CFErrorRef *error);
CFErrorRef SecTransformDisconnectTransforms(SecTransformRef sourceTransformRef, CFStringRef sourceAttributeName, SecTransformRef destinationTransformRef, CFStringRef destinationAttributeName);
CFErrorRef SecTransformConnectTransformsInternal(SecGroupTransformRef groupRef, SecTransformRef sourceTransformRef, CFStringRef sourceAttributeName, SecTransformRef destinationTransformRef, CFStringRef destinationAttributeName);
SecTransformRef SecGroupTransformFindLastTransform(SecGroupTransformRef groupTransform);
SecTransformRef SecGroupTransformFindMonitor(SecGroupTransformRef groupTransform);
bool SecGroupTransformHasMember(SecGroupTransformRef groupTransform, SecTransformRef transform);
CFStringRef SecTransformDotForDebugging(SecTransformRef transformRef);
extern const CFStringRef kSecDigestMD2, kSecDigestMD4, kSecDigestMD5, kSecDigestSHA1, kSecDigestSHA2, kSecDigestHMACMD5, kSecDigestHMACSHA1, kSecDigestHMACSHA2;
extern const CFStringRef kSecDigestTypeAttribute, kSecDigestLengthAttribute, kSecDigestHMACKeyAttribute;
extern const CFStringRef kSecBase64Encoding, kSecBase32Encoding, kSecZLibEncoding;
extern const CFStringRef kSecEncodeTypeAttribute, kSecEncodeLineLengthAttribute, kSecLineLength64, kSecLineLength76, kSecCompressionRatio;
extern const CFStringRef kSecDecodeTypeAttribute;
SecTransformRef SecDigestTransformCreate(CFTypeRef digestType, CFIndex digestLength, CFErrorRef *error);
CFTypeID SecDigestTransformGetTypeID(void);
SecTransformRef SecEncodeTransformCreate(CFTypeRef encodeType, CFErrorRef *error);
SecTransformRef SecDecodeTransformCreate(CFTypeRef decodeType, CFErrorRef *error);
extern const CFStringRef kSecPaddingNoneKey, kSecPaddingPKCS1Key, kSecPaddingPKCS5Key, kSecPaddingPKCS7Key, kSecPaddingOAEPKey;
extern const CFStringRef kSecModeNoneKey, kSecModeECBKey, kSecModeCBCKey, kSecModeCFBKey, kSecModeOFBKey;
extern const CFStringRef kSecEncryptKey, kSecPaddingKey, kSecIVKey, kSecEncryptionMode;
extern const CFStringRef kSecOAEPMessageLengthAttributeName, kSecOAEPEncodingParametersAttributeName, kSecOAEPMGF1DigestAlgorithmAttributeName;
extern const CFStringRef kSecKeyAttributeName, kSecSignatureAttributeName, kSecInputIsAttributeName, kSecInputIsPlainText, kSecInputIsDigest, kSecInputIsRaw;
SecTransformRef SecEncryptTransformCreate(SecKeyRef keyRef, CFErrorRef *error);
SecTransformRef SecDecryptTransformCreate(SecKeyRef keyRef, CFErrorRef *error);
CFTypeID SecEncryptTransformGetTypeID(void);
CFTypeID SecDecryptTransformGetTypeID(void);
SecTransformRef SecSignTransformCreate(SecKeyRef key, CFErrorRef *error);
SecTransformRef SecVerifyTransformCreate(SecKeyRef key, CFDataRef signature, CFErrorRef *error);
CFTypeRef SecTransformCustomSetAttribute(SecTransformImplementationRef ref, SecTransformMetaAttributeType type, CFStringRef attribute, CFTypeRef value);
CFTypeRef SecTransformCustomGetAttribute(SecTransformImplementationRef ref, SecTransformMetaAttributeType type, CFStringRef attribute);
CFTypeRef SecTranformCustomGetAttribute(SecTransformImplementationRef ref, SecTransformMetaAttributeType type, CFStringRef attribute);
CFTypeRef SecTransformPushbackAttribute(SecTransformImplementationRef ref, CFStringRef attribute, CFTypeRef value);
#ifdef __BLOCKS__
typedef CFTypeRef (^SecTransformAttributeActionBlock)(SecTransformAttributeRef attribute, CFTypeRef data);
typedef CFTypeRef (^SecTransformDataBlock)(CFTypeRef data);
typedef CFTypeRef (^SecTransformActionBlock)(void);
typedef CFErrorRef (^SecTransformInstanceBlock)(void);
typedef SecTransformInstanceBlock (*SecTransformCreateFP)(CFStringRef name, SecTransformRef newTransform, SecTransformImplementationRef ref);
typedef void (^SecMessageBlock)(CFTypeRef message, CFErrorRef error, Boolean isFinal);
Boolean SecTransformRegister(CFStringRef uniqueName, SecTransformCreateFP createFP, CFErrorRef *error);
CFErrorRef SecTransformSetAttributeAction(SecTransformImplementationRef ref, CFStringRef action, CFStringRef attribute, SecTransformAttributeActionBlock newAction);
CFErrorRef SecTransformSetDataAction(SecTransformImplementationRef ref, CFStringRef action, SecTransformDataBlock newAction);
CFErrorRef SecTransformSetTransformAction(SecTransformImplementationRef ref, CFStringRef action, SecTransformActionBlock newAction);
void SecTransformExecuteAsync(SecTransformRef transformRef, dispatch_queue_t deliveryQueue, SecMessageBlock messageBlock);
#endif

/* CMS encoder/decoder (RFC 5652) */
typedef struct __CMSEncoder *CMSEncoderRef;
typedef struct __CMSDecoder *CMSDecoderRef;
typedef CF_OPTIONS(uint32_t, CMSSignedAttributes) {
    kCMSAttrNone = 0x0000,
    kCMSAttrSmimeCapabilities = 0x0001,
    kCMSAttrSmimeEncryptionKeyPrefs = 0x0002,
    kCMSAttrSmimeMSEncryptionKeyPrefs = 0x0004,
    kCMSAttrSigningTime = 0x0008,
    kCMSAttrAppleCodesigningHashAgility = 0x0010,
    kCMSAttrAppleCodesigningHashAgilityV2 = 0x0020,
    kCMSAttrAppleExpirationTime = 0x0040
};
typedef CF_ENUM(uint32_t, CMSCertificateChainMode) {
    kCMSCertificateNone = 0,
    kCMSCertificateSignerOnly,
    kCMSCertificateChain,
    kCMSCertificateChainWithRoot,
    kCMSCertificateChainWithRootOrFail
};
typedef CF_ENUM(uint32_t, CMSSignerStatus) {
    kCMSSignerUnsigned = 0,
    kCMSSignerValid,
    kCMSSignerNeedsDetachedContent,
    kCMSSignerInvalidSignature,
    kCMSSignerInvalidCert,
    kCMSSignerInvalidIndex
};
extern const CFStringRef kCMSEncoderDigestAlgorithmSHA1, kCMSEncoderDigestAlgorithmSHA256;
CFTypeID CMSEncoderGetTypeID(void);
CFTypeID CMSDecoderGetTypeID(void);
OSStatus CMSEncoderCreate(CMSEncoderRef *cmsEncoderOut);
OSStatus CMSEncoderSetSignerAlgorithm(CMSEncoderRef cmsEncoder, CFStringRef digestAlgorithm);
OSStatus CMSEncoderAddSigners(CMSEncoderRef cmsEncoder, CFTypeRef signerOrArray);
OSStatus CMSEncoderCopySigners(CMSEncoderRef cmsEncoder, CFArrayRef *signersOut);
OSStatus CMSEncoderAddRecipients(CMSEncoderRef cmsEncoder, CFTypeRef recipientOrArray);
OSStatus CMSEncoderCopyRecipients(CMSEncoderRef cmsEncoder, CFArrayRef *recipientsOut);
OSStatus CMSEncoderSetHasDetachedContent(CMSEncoderRef cmsEncoder, Boolean detachedContent);
OSStatus CMSEncoderGetHasDetachedContent(CMSEncoderRef cmsEncoder, Boolean *detachedContentOut);
OSStatus CMSEncoderSetEncapsulatedContentType(CMSEncoderRef cmsEncoder, const CSSM_OID *eContentType);
OSStatus CMSEncoderSetEncapsulatedContentTypeOID(CMSEncoderRef cmsEncoder, CFTypeRef eContentTypeOID);
OSStatus CMSEncoderCopyEncapsulatedContentType(CMSEncoderRef cmsEncoder, CFDataRef *eContentTypeOut);
OSStatus CMSEncoderAddSupportingCerts(CMSEncoderRef cmsEncoder, CFTypeRef certOrArray);
OSStatus CMSEncoderCopySupportingCerts(CMSEncoderRef cmsEncoder, CFArrayRef *certsOut);
OSStatus CMSEncoderAddSignedAttributes(CMSEncoderRef cmsEncoder, CMSSignedAttributes signedAttributes);
OSStatus CMSEncoderSetCertificateChainMode(CMSEncoderRef cmsEncoder, CMSCertificateChainMode chainMode);
OSStatus CMSEncoderGetCertificateChainMode(CMSEncoderRef cmsEncoder, CMSCertificateChainMode *chainModeOut);
OSStatus CMSEncoderUpdateContent(CMSEncoderRef cmsEncoder, const void *content, size_t contentLen);
OSStatus CMSEncoderCopyEncodedContent(CMSEncoderRef cmsEncoder, CFDataRef *encodedContentOut);
OSStatus CMSEncode(CFTypeRef signers, CFTypeRef recipients, const CSSM_OID *eContentType, Boolean detachedContent, CMSSignedAttributes signedAttributes, const void *content, size_t contentLen, CFDataRef *encodedContentOut);
OSStatus CMSEncodeContent(CFTypeRef signers, CFTypeRef recipients, CFTypeRef eContentTypeOID, Boolean detachedContent, CMSSignedAttributes signedAttributes, const void *content, size_t contentLen, CFDataRef *encodedContentOut);
OSStatus CMSEncoderCopySignerTimestamp(CMSEncoderRef cmsEncoder, size_t signerIndex, CFAbsoluteTime *timestamp);
OSStatus CMSEncoderCopySignerTimestampWithPolicy(CMSEncoderRef cmsEncoder, CFTypeRef timeStampPolicy, size_t signerIndex, CFAbsoluteTime *timestamp);
OSStatus CMSEncoderSetSigningTime(CMSEncoderRef cmsEncoder, CFAbsoluteTime time);
OSStatus CMSEncoderSetAppleCodesigningHashAgility(CMSEncoderRef cmsEncoder, CFDataRef agility);
OSStatus CMSEncoderSetAppleCodesigningHashAgilityV2(CMSEncoderRef cmsEncoder, CFDictionaryRef agility);
OSStatus CMSEncoderSetAppleExpirationTime(CMSEncoderRef cmsEncoder, CFAbsoluteTime time);
OSStatus CMSEncoderGetCmsMessage(CMSEncoderRef cmsEncoder, void **cmsMessage);
OSStatus CMSEncoderGetEncoder(CMSEncoderRef cmsEncoder, void **encoder);
OSStatus CMSEncoderSetEncoder(CMSEncoderRef cmsEncoder, void *encoder);

OSStatus CMSDecoderCreate(CMSDecoderRef *cmsDecoderOut);
OSStatus CMSDecoderUpdateMessage(CMSDecoderRef cmsDecoder, const void *msgBytes, size_t msgBytesLen);
OSStatus CMSDecoderFinalizeMessage(CMSDecoderRef cmsDecoder);
OSStatus CMSDecoderSetDetachedContent(CMSDecoderRef cmsDecoder, CFDataRef detachedContent);
OSStatus CMSDecoderCopyDetachedContent(CMSDecoderRef cmsDecoder, CFDataRef *detachedContentOut);
OSStatus CMSDecoderSetSearchKeychain(CMSDecoderRef cmsDecoder, CFTypeRef keychainOrArray);
OSStatus CMSDecoderGetNumSigners(CMSDecoderRef cmsDecoder, size_t *numSignersOut);
OSStatus CMSDecoderCopySignerStatus(CMSDecoderRef cmsDecoder, size_t signerIndex, CFTypeRef policyOrArray, Boolean evaluateSecTrust, CMSSignerStatus *signerStatusOut, SecTrustRef *secTrustOut, OSStatus *certVerifyResultCodeOut);
OSStatus CMSDecoderCopySignerEmailAddress(CMSDecoderRef cmsDecoder, size_t signerIndex, CFStringRef *signerEmailAddressOut);
OSStatus CMSDecoderCopySignerCert(CMSDecoderRef cmsDecoder, size_t signerIndex, SecCertificateRef *signerCertOut);
OSStatus CMSDecoderIsContentEncrypted(CMSDecoderRef cmsDecoder, Boolean *isEncryptedOut);
OSStatus CMSDecoderCopyEncapsulatedContentType(CMSDecoderRef cmsDecoder, CFDataRef *eContentTypeOut);
OSStatus CMSDecoderCopyAllCerts(CMSDecoderRef cmsDecoder, CFArrayRef *certsOut);
OSStatus CMSDecoderCopyContent(CMSDecoderRef cmsDecoder, CFDataRef *contentOut);
OSStatus CMSDecoderCopySignerSigningTime(CMSDecoderRef cmsDecoder, size_t signerIndex, CFAbsoluteTime *signingTime);
OSStatus CMSDecoderCopySignerTimestamp(CMSDecoderRef cmsDecoder, size_t signerIndex, CFAbsoluteTime *timestamp);
OSStatus CMSDecoderCopySignerTimestampWithPolicy(CMSDecoderRef cmsDecoder, CFTypeRef timeStampPolicy, size_t signerIndex, CFAbsoluteTime *timestamp);
OSStatus CMSDecoderCopySignerTimestampCertificates(CMSDecoderRef cmsDecoder, size_t signerIndex, CFArrayRef *certificateRefs);
OSStatus CMSDecoderCopySignerAppleCodesigningHashAgility(CMSDecoderRef cmsDecoder, size_t signerIndex, CFDataRef *agility);
OSStatus CMSDecoderCopySignerAppleCodesigningHashAgilityV2(CMSDecoderRef cmsDecoder, size_t signerIndex, CFDictionaryRef *agility);
OSStatus CMSDecoderCopySignerAppleExpirationTime(CMSDecoderRef cmsDecoder, size_t signerIndex, CFAbsoluteTime *expiration);
OSStatus CMSDecoderGetCmsMessage(CMSDecoderRef cmsDecoder, void **cmsMessage);
OSStatus CMSDecoderGetDecoder(CMSDecoderRef cmsDecoder, void **decoder);
OSStatus CMSDecoderSetDecoder(CMSDecoderRef cmsDecoder, void *decoder);

/* CSSMOID_* OID constants (values in SecEdenOIDs.c) */
extern const CSSM_OID CSSMOID_ADC_CERT_POLICY;
extern const CSSM_OID CSSMOID_AD_CA_ISSUERS;
extern const CSSM_OID CSSMOID_AD_CA_REPOSITORY;
extern const CSSM_OID CSSMOID_AD_OCSP;
extern const CSSM_OID CSSMOID_AD_TIME_STAMPING;
extern const CSSM_OID CSSMOID_ANSI_DH_EPHEM;
extern const CSSM_OID CSSMOID_ANSI_DH_EPHEM_SHA1;
extern const CSSM_OID CSSMOID_ANSI_DH_HYBRID1;
extern const CSSM_OID CSSMOID_ANSI_DH_HYBRID1_SHA1;
extern const CSSM_OID CSSMOID_ANSI_DH_HYBRID2;
extern const CSSM_OID CSSMOID_ANSI_DH_HYBRID2_SHA1;
extern const CSSM_OID CSSMOID_ANSI_DH_HYBRID_ONEFLOW;
extern const CSSM_OID CSSMOID_ANSI_DH_ONE_FLOW;
extern const CSSM_OID CSSMOID_ANSI_DH_ONE_FLOW_SHA1;
extern const CSSM_OID CSSMOID_ANSI_DH_PUB_NUMBER;
extern const CSSM_OID CSSMOID_ANSI_DH_STATIC;
extern const CSSM_OID CSSMOID_ANSI_DH_STATIC_SHA1;
extern const CSSM_OID CSSMOID_ANSI_MQV1;
extern const CSSM_OID CSSMOID_ANSI_MQV1_SHA1;
extern const CSSM_OID CSSMOID_ANSI_MQV2;
extern const CSSM_OID CSSMOID_ANSI_MQV2_SHA1;
extern const CSSM_OID CSSMOID_APPLEID_CERT_POLICY;
extern const CSSM_OID CSSMOID_APPLEID_SHARING_CERT_POLICY;
extern const CSSM_OID CSSMOID_APPLE_ASC;
extern const CSSM_OID CSSMOID_APPLE_CERT_POLICY;
extern const CSSM_OID CSSMOID_APPLE_ECDSA;
extern const CSSM_OID CSSMOID_APPLE_EKU_CODE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EKU_CODE_SIGNING_DEV;
extern const CSSM_OID CSSMOID_APPLE_EKU_ICHAT_ENCRYPTION;
extern const CSSM_OID CSSMOID_APPLE_EKU_ICHAT_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EKU_PASSBOOK_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EKU_PROFILE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EKU_QA_PROFILE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EKU_RESOURCE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EKU_SYSTEM_IDENTITY;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_AAI_INTERMEDIATE;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_ADC_APPLE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_ADC_DEV_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_APPLEID_INTERMEDIATE;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_APPLEID_SHARING;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_APPLE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_CODE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_DEVELOPER_AUTHENTICATION;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_ESCROW_SERVICE;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_INTERMEDIATE_MARKER;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_ITMS_INTERMEDIATE;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_MACAPPSTORE_RECEIPT;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_PASSBOOK_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_PROVISIONING_PROFILE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_SERVER_AUTHENTICATION;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_SYSINT2_INTERMEDIATE;
extern const CSSM_OID CSSMOID_APPLE_EXTENSION_WWDR_INTERMEDIATE;
extern const CSSM_OID CSSMOID_APPLE_FEE;
extern const CSSM_OID CSSMOID_APPLE_FEED;
extern const CSSM_OID CSSMOID_APPLE_FEEDEXP;
extern const CSSM_OID CSSMOID_APPLE_FEE_MD5;
extern const CSSM_OID CSSMOID_APPLE_FEE_SHA1;
extern const CSSM_OID CSSMOID_APPLE_ISIGN;
extern const CSSM_OID CSSMOID_APPLE_TP_APPLEID_SHARING;
extern const CSSM_OID CSSMOID_APPLE_TP_CODE_SIGN;
extern const CSSM_OID CSSMOID_APPLE_TP_CODE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_TP_CSR_GEN;
extern const CSSM_OID CSSMOID_APPLE_TP_EAP;
extern const CSSM_OID CSSMOID_APPLE_TP_ESCROW_SERVICE;
extern const CSSM_OID CSSMOID_APPLE_TP_ICHAT;
extern const CSSM_OID CSSMOID_APPLE_TP_IP_SEC;
extern const CSSM_OID CSSMOID_APPLE_TP_LOCAL_CERT_GEN;
extern const CSSM_OID CSSMOID_APPLE_TP_MACAPPSTORE_RECEIPT;
extern const CSSM_OID CSSMOID_APPLE_TP_MOBILE_STORE;
extern const CSSM_OID CSSMOID_APPLE_TP_PACKAGE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_TP_PASSBOOK_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_TP_PCS_ESCROW_SERVICE;
extern const CSSM_OID CSSMOID_APPLE_TP_PKINIT_CLIENT;
extern const CSSM_OID CSSMOID_APPLE_TP_PKINIT_SERVER;
extern const CSSM_OID CSSMOID_APPLE_TP_PROFILE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_TP_PROVISIONING_PROFILE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_TP_QA_PROFILE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_TP_RESOURCE_SIGN;
extern const CSSM_OID CSSMOID_APPLE_TP_REVOCATION;
extern const CSSM_OID CSSMOID_APPLE_TP_REVOCATION_CRL;
extern const CSSM_OID CSSMOID_APPLE_TP_REVOCATION_OCSP;
extern const CSSM_OID CSSMOID_APPLE_TP_SMIME;
extern const CSSM_OID CSSMOID_APPLE_TP_SSL;
extern const CSSM_OID CSSMOID_APPLE_TP_SW_UPDATE_SIGNING;
extern const CSSM_OID CSSMOID_APPLE_TP_TEST_MOBILE_STORE;
extern const CSSM_OID CSSMOID_APPLE_TP_TIMESTAMPING;
extern const CSSM_OID CSSMOID_APPLE_X509_BASIC;
extern const CSSM_OID CSSMOID_AliasedEntryName;
extern const CSSM_OID CSSMOID_AuthorityInfoAccess;
extern const CSSM_OID CSSMOID_AuthorityKeyIdentifier;
extern const CSSM_OID CSSMOID_AuthorityRevocationList;
extern const CSSM_OID CSSMOID_BasicConstraints;
extern const CSSM_OID CSSMOID_BiometricInfo;
extern const CSSM_OID CSSMOID_BusinessCategory;
extern const CSSM_OID CSSMOID_CACertificate;
extern const CSSM_OID CSSMOID_CSSMKeyStruct;
extern const CSSM_OID CSSMOID_CertIssuer;
extern const CSSM_OID CSSMOID_Certicom;
extern const CSSM_OID CSSMOID_CerticomEllCurve;
extern const CSSM_OID CSSMOID_CertificatePolicies;
extern const CSSM_OID CSSMOID_CertificateRevocationList;
extern const CSSM_OID CSSMOID_ChallengePassword;
extern const CSSM_OID CSSMOID_ClientAuth;
extern const CSSM_OID CSSMOID_CollectiveFacsimileTelephoneNumber;
extern const CSSM_OID CSSMOID_CollectiveInternationalISDNNumber;
extern const CSSM_OID CSSMOID_CollectiveOrganizationName;
extern const CSSM_OID CSSMOID_CollectiveOrganizationalUnitName;
extern const CSSM_OID CSSMOID_CollectivePhysicalDeliveryOfficeName;
extern const CSSM_OID CSSMOID_CollectivePostOfficeBox;
extern const CSSM_OID CSSMOID_CollectivePostalAddress;
extern const CSSM_OID CSSMOID_CollectivePostalCode;
extern const CSSM_OID CSSMOID_CollectiveStateProvinceName;
extern const CSSM_OID CSSMOID_CollectiveStreetAddress;
extern const CSSM_OID CSSMOID_CollectiveTelephoneNumber;
extern const CSSM_OID CSSMOID_CollectiveTelexNumber;
extern const CSSM_OID CSSMOID_CollectiveTelexTerminalIdentifier;
extern const CSSM_OID CSSMOID_CommonName;
extern const CSSM_OID CSSMOID_ContentType;
extern const CSSM_OID CSSMOID_CounterSignature;
extern const CSSM_OID CSSMOID_CountryName;
extern const CSSM_OID CSSMOID_CrlDistributionPoints;
extern const CSSM_OID CSSMOID_CrlNumber;
extern const CSSM_OID CSSMOID_CrlReason;
extern const CSSM_OID CSSMOID_CrossCertificatePair;
extern const CSSM_OID CSSMOID_DES_CBC;
extern const CSSM_OID CSSMOID_DH;
extern const CSSM_OID CSSMOID_DNQualifier;
extern const CSSM_OID CSSMOID_DOTMAC_CERT;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_EMAIL_ENCRYPT;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_EMAIL_SIGN;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_EXTENSION;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_IDENTITY;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_POLICY;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_FETCH;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_LIST;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_REMOVE;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_ARCHIVE_STORE;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_EMAIL_ENCRYPT;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_EMAIL_SIGN;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_IDENTITY;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_SHARED_SERVICES;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_VALUE_ASYNC;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_VALUE_HOSTNAME;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_VALUE_IS_PENDING;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_VALUE_PASSWORD;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_VALUE_RENEW;
extern const CSSM_OID CSSMOID_DOTMAC_CERT_REQ_VALUE_USERNAME;
extern const CSSM_OID CSSMOID_DSA;
extern const CSSM_OID CSSMOID_DSA_CMS;
extern const CSSM_OID CSSMOID_DSA_JDK;
extern const CSSM_OID CSSMOID_DeltaCrlIndicator;
extern const CSSM_OID CSSMOID_Description;
extern const CSSM_OID CSSMOID_DestinationIndicator;
extern const CSSM_OID CSSMOID_DistinguishedName;
extern const CSSM_OID CSSMOID_DomainComponent;
extern const CSSM_OID CSSMOID_ECDSA_WithSHA1;
extern const CSSM_OID CSSMOID_ECDSA_WithSHA224;
extern const CSSM_OID CSSMOID_ECDSA_WithSHA256;
extern const CSSM_OID CSSMOID_ECDSA_WithSHA384;
extern const CSSM_OID CSSMOID_ECDSA_WithSHA512;
extern const CSSM_OID CSSMOID_ECDSA_WithSpecified;
extern const CSSM_OID CSSMOID_EKU_IPSec;
extern const CSSM_OID CSSMOID_ETSI_QCS_QC_COMPLIANCE;
extern const CSSM_OID CSSMOID_ETSI_QCS_QC_LIMIT_VALUE;
extern const CSSM_OID CSSMOID_ETSI_QCS_QC_RETENTION;
extern const CSSM_OID CSSMOID_ETSI_QCS_QC_SSCD;
extern const CSSM_OID CSSMOID_EmailAddress;
extern const CSSM_OID CSSMOID_EmailProtection;
extern const CSSM_OID CSSMOID_EnhancedSearchGuide;
extern const CSSM_OID CSSMOID_ExtendedCertificateAttributes;
extern const CSSM_OID CSSMOID_ExtendedKeyUsage;
extern const CSSM_OID CSSMOID_ExtendedKeyUsageAny;
extern const CSSM_OID CSSMOID_ExtendedUseCodeSigning;
extern const CSSM_OID CSSMOID_FacsimileTelephoneNumber;
extern const CSSM_OID CSSMOID_GenerationQualifier;
extern const CSSM_OID CSSMOID_GivenName;
extern const CSSM_OID CSSMOID_HoldInstructionCode;
extern const CSSM_OID CSSMOID_HouseIdentifier;
extern const CSSM_OID CSSMOID_InhibitAnyPolicy;
extern const CSSM_OID CSSMOID_Initials;
extern const CSSM_OID CSSMOID_InternationalISDNNumber;
extern const CSSM_OID CSSMOID_InvalidityDate;
extern const CSSM_OID CSSMOID_IssuerAltName;
extern const CSSM_OID CSSMOID_IssuingDistributionPoint;
extern const CSSM_OID CSSMOID_IssuingDistributionPoints;
extern const CSSM_OID CSSMOID_KERBv5_PKINIT_AUTH_DATA;
extern const CSSM_OID CSSMOID_KERBv5_PKINIT_DH_KEY_DATA;
extern const CSSM_OID CSSMOID_KERBv5_PKINIT_KP_CLIENT_AUTH;
extern const CSSM_OID CSSMOID_KERBv5_PKINIT_KP_KDC;
extern const CSSM_OID CSSMOID_KERBv5_PKINIT_RKEY_DATA;
extern const CSSM_OID CSSMOID_KeyUsage;
extern const CSSM_OID CSSMOID_KnowledgeInformation;
extern const CSSM_OID CSSMOID_LocalityName;
extern const CSSM_OID CSSMOID_MACAPPSTORE_CERT_POLICY;
extern const CSSM_OID CSSMOID_MACAPPSTORE_RECEIPT_CERT_POLICY;
extern const CSSM_OID CSSMOID_MD2;
extern const CSSM_OID CSSMOID_MD2WithRSA;
extern const CSSM_OID CSSMOID_MD4;
extern const CSSM_OID CSSMOID_MD4WithRSA;
extern const CSSM_OID CSSMOID_MD5;
extern const CSSM_OID CSSMOID_MD5WithRSA;
extern const CSSM_OID CSSMOID_MOBILE_STORE_SIGNING_POLICY;
extern const CSSM_OID CSSMOID_Member;
extern const CSSM_OID CSSMOID_MessageDigest;
extern const CSSM_OID CSSMOID_MicrosoftSGC;
extern const CSSM_OID CSSMOID_Name;
extern const CSSM_OID CSSMOID_NameConstraints;
extern const CSSM_OID CSSMOID_NetscapeCertSequence;
extern const CSSM_OID CSSMOID_NetscapeCertType;
extern const CSSM_OID CSSMOID_NetscapeSGC;
extern const CSSM_OID CSSMOID_OAEP_ID_PSPECIFIED;
extern const CSSM_OID CSSMOID_OAEP_MGF1;
extern const CSSM_OID CSSMOID_OCSPSigning;
extern const CSSM_OID CSSMOID_OID_QCS_SYNTAX_V1;
extern const CSSM_OID CSSMOID_OID_QCS_SYNTAX_V2;
extern const CSSM_OID CSSMOID_ObjectClass;
extern const CSSM_OID CSSMOID_OrganizationName;
extern const CSSM_OID CSSMOID_OrganizationalUnitName;
extern const CSSM_OID CSSMOID_Owner;
extern const CSSM_OID CSSMOID_PDA_COUNTRY_CITIZEN;
extern const CSSM_OID CSSMOID_PDA_COUNTRY_RESIDENCE;
extern const CSSM_OID CSSMOID_PDA_DATE_OF_BIRTH;
extern const CSSM_OID CSSMOID_PDA_GENDER;
extern const CSSM_OID CSSMOID_PDA_PLACE_OF_BIRTH;
extern const CSSM_OID CSSMOID_PKCS12_certBag;
extern const CSSM_OID CSSMOID_PKCS12_crlBag;
extern const CSSM_OID CSSMOID_PKCS12_keyBag;
extern const CSSM_OID CSSMOID_PKCS12_pbeWithSHAAnd128BitRC2CBC;
extern const CSSM_OID CSSMOID_PKCS12_pbeWithSHAAnd128BitRC4;
extern const CSSM_OID CSSMOID_PKCS12_pbeWithSHAAnd2Key3DESCBC;
extern const CSSM_OID CSSMOID_PKCS12_pbeWithSHAAnd3Key3DESCBC;
extern const CSSM_OID CSSMOID_PKCS12_pbeWithSHAAnd40BitRC4;
extern const CSSM_OID CSSMOID_PKCS12_pbewithSHAAnd40BitRC2CBC;
extern const CSSM_OID CSSMOID_PKCS12_safeContentsBag;
extern const CSSM_OID CSSMOID_PKCS12_secretBag;
extern const CSSM_OID CSSMOID_PKCS12_shroudedKeyBag;
extern const CSSM_OID CSSMOID_PKCS3;
extern const CSSM_OID CSSMOID_PKCS5_DES_EDE3_CBC;
extern const CSSM_OID CSSMOID_PKCS5_DIGEST_ALG;
extern const CSSM_OID CSSMOID_PKCS5_ENCRYPT_ALG;
extern const CSSM_OID CSSMOID_PKCS5_HMAC_SHA1;
extern const CSSM_OID CSSMOID_PKCS5_PBES2;
extern const CSSM_OID CSSMOID_PKCS5_PBKDF2;
extern const CSSM_OID CSSMOID_PKCS5_PBMAC1;
extern const CSSM_OID CSSMOID_PKCS5_RC2_CBC;
extern const CSSM_OID CSSMOID_PKCS5_RC5_CBC;
extern const CSSM_OID CSSMOID_PKCS5_pbeWithMD2AndDES;
extern const CSSM_OID CSSMOID_PKCS5_pbeWithMD2AndRC2;
extern const CSSM_OID CSSMOID_PKCS5_pbeWithMD5AndDES;
extern const CSSM_OID CSSMOID_PKCS5_pbeWithMD5AndRC2;
extern const CSSM_OID CSSMOID_PKCS5_pbeWithSHA1AndDES;
extern const CSSM_OID CSSMOID_PKCS5_pbeWithSHA1AndRC2;
extern const CSSM_OID CSSMOID_PKCS7_Data;
extern const CSSM_OID CSSMOID_PKCS7_DataWithAttributes;
extern const CSSM_OID CSSMOID_PKCS7_DigestedData;
extern const CSSM_OID CSSMOID_PKCS7_EncryptedData;
extern const CSSM_OID CSSMOID_PKCS7_EncryptedPrivateKeyInfo;
extern const CSSM_OID CSSMOID_PKCS7_EnvelopedData;
extern const CSSM_OID CSSMOID_PKCS7_SignedAndEnvelopedData;
extern const CSSM_OID CSSMOID_PKCS7_SignedData;
extern const CSSM_OID CSSMOID_PKCS9_CertTypes;
extern const CSSM_OID CSSMOID_PKCS9_CrlTypes;
extern const CSSM_OID CSSMOID_PKCS9_FriendlyName;
extern const CSSM_OID CSSMOID_PKCS9_Id_Ct_TSTInfo;
extern const CSSM_OID CSSMOID_PKCS9_LocalKeyId;
extern const CSSM_OID CSSMOID_PKCS9_SdsiCertificate;
extern const CSSM_OID CSSMOID_PKCS9_TimeStampToken;
extern const CSSM_OID CSSMOID_PKCS9_X509Certificate;
extern const CSSM_OID CSSMOID_PKCS9_X509Crl;
extern const CSSM_OID CSSMOID_PKIX_OCSP;
extern const CSSM_OID CSSMOID_PKIX_OCSP_ARCHIVE_CUTOFF;
extern const CSSM_OID CSSMOID_PKIX_OCSP_BASIC;
extern const CSSM_OID CSSMOID_PKIX_OCSP_CRL;
extern const CSSM_OID CSSMOID_PKIX_OCSP_NOCHECK;
extern const CSSM_OID CSSMOID_PKIX_OCSP_NONCE;
extern const CSSM_OID CSSMOID_PKIX_OCSP_RESPONSE;
extern const CSSM_OID CSSMOID_PKIX_OCSP_SERVICE_LOCATOR;
extern const CSSM_OID CSSMOID_PhysicalDeliveryOfficeName;
extern const CSSM_OID CSSMOID_PolicyConstraints;
extern const CSSM_OID CSSMOID_PolicyMappings;
extern const CSSM_OID CSSMOID_PostOfficeBox;
extern const CSSM_OID CSSMOID_PostalAddress;
extern const CSSM_OID CSSMOID_PostalCode;
extern const CSSM_OID CSSMOID_PreferredDeliveryMethod;
extern const CSSM_OID CSSMOID_PresentationAddress;
extern const CSSM_OID CSSMOID_PrivateKeyUsagePeriod;
extern const CSSM_OID CSSMOID_ProtocolInformation;
extern const CSSM_OID CSSMOID_QC_Statements;
extern const CSSM_OID CSSMOID_QT_CPS;
extern const CSSM_OID CSSMOID_QT_UNOTICE;
extern const CSSM_OID CSSMOID_RSA;
extern const CSSM_OID CSSMOID_RSAWithOAEP;
extern const CSSM_OID CSSMOID_RegisteredAddress;
extern const CSSM_OID CSSMOID_RoleOccupant;
extern const CSSM_OID CSSMOID_SHA1;
extern const CSSM_OID CSSMOID_SHA1WithDSA;
extern const CSSM_OID CSSMOID_SHA1WithDSA_CMS;
extern const CSSM_OID CSSMOID_SHA1WithDSA_JDK;
extern const CSSM_OID CSSMOID_SHA1WithRSA;
extern const CSSM_OID CSSMOID_SHA1WithRSA_OIW;
extern const CSSM_OID CSSMOID_SHA224;
extern const CSSM_OID CSSMOID_SHA224WithRSA;
extern const CSSM_OID CSSMOID_SHA256;
extern const CSSM_OID CSSMOID_SHA256WithRSA;
extern const CSSM_OID CSSMOID_SHA384;
extern const CSSM_OID CSSMOID_SHA384WithRSA;
extern const CSSM_OID CSSMOID_SHA512;
extern const CSSM_OID CSSMOID_SHA512WithRSA;
extern const CSSM_OID CSSMOID_SearchGuide;
extern const CSSM_OID CSSMOID_SeeAlso;
extern const CSSM_OID CSSMOID_SerialNumber;
extern const CSSM_OID CSSMOID_ServerAuth;
extern const CSSM_OID CSSMOID_SigningTime;
extern const CSSM_OID CSSMOID_StateProvinceName;
extern const CSSM_OID CSSMOID_StreetAddress;
extern const CSSM_OID CSSMOID_SubjectAltName;
extern const CSSM_OID CSSMOID_SubjectDirectoryAttributes;
extern const CSSM_OID CSSMOID_SubjectEmailAddress;
extern const CSSM_OID CSSMOID_SubjectInfoAccess;
extern const CSSM_OID CSSMOID_SubjectKeyIdentifier;
extern const CSSM_OID CSSMOID_SubjectPicture;
extern const CSSM_OID CSSMOID_SubjectSignatureBitmap;
extern const CSSM_OID CSSMOID_SupportedApplicationContext;
extern const CSSM_OID CSSMOID_Surname;
extern const CSSM_OID CSSMOID_TEST_MOBILE_STORE_SIGNING_POLICY;
extern const CSSM_OID CSSMOID_TelephoneNumber;
extern const CSSM_OID CSSMOID_TelexNumber;
extern const CSSM_OID CSSMOID_TelexTerminalIdentifier;
extern const CSSM_OID CSSMOID_TimeStamping;
extern const CSSM_OID CSSMOID_Title;
extern const CSSM_OID CSSMOID_UniqueIdentifier;
extern const CSSM_OID CSSMOID_UniqueMember;
extern const CSSM_OID CSSMOID_UnstructuredAddress;
extern const CSSM_OID CSSMOID_UnstructuredName;
extern const CSSM_OID CSSMOID_UseExemptions;
extern const CSSM_OID CSSMOID_UserCertificate;
extern const CSSM_OID CSSMOID_UserID;
extern const CSSM_OID CSSMOID_UserPassword;
extern const CSSM_OID CSSMOID_X509V1CRLIssuerNameCStruct;
extern const CSSM_OID CSSMOID_X509V1CRLIssuerNameLDAP;
extern const CSSM_OID CSSMOID_X509V1CRLIssuerStruct;
extern const CSSM_OID CSSMOID_X509V1CRLNextUpdate;
extern const CSSM_OID CSSMOID_X509V1CRLNumberOfRevokedCertEntries;
extern const CSSM_OID CSSMOID_X509V1CRLRevokedCertificatesCStruct;
extern const CSSM_OID CSSMOID_X509V1CRLRevokedCertificatesStruct;
extern const CSSM_OID CSSMOID_X509V1CRLRevokedEntryCStruct;
extern const CSSM_OID CSSMOID_X509V1CRLRevokedEntryRevocationDate;
extern const CSSM_OID CSSMOID_X509V1CRLRevokedEntrySerialNumber;
extern const CSSM_OID CSSMOID_X509V1CRLRevokedEntryStruct;
extern const CSSM_OID CSSMOID_X509V1CRLThisUpdate;
extern const CSSM_OID CSSMOID_X509V1CertificateIssuerUniqueId;
extern const CSSM_OID CSSMOID_X509V1CertificateSubjectUniqueId;
extern const CSSM_OID CSSMOID_X509V1IssuerName;
extern const CSSM_OID CSSMOID_X509V1IssuerNameCStruct;
extern const CSSM_OID CSSMOID_X509V1IssuerNameLDAP;
extern const CSSM_OID CSSMOID_X509V1IssuerNameStd;
extern const CSSM_OID CSSMOID_X509V1SerialNumber;
extern const CSSM_OID CSSMOID_X509V1Signature;
extern const CSSM_OID CSSMOID_X509V1SignatureAlgorithm;
extern const CSSM_OID CSSMOID_X509V1SignatureAlgorithmParameters;
extern const CSSM_OID CSSMOID_X509V1SignatureAlgorithmTBS;
extern const CSSM_OID CSSMOID_X509V1SignatureCStruct;
extern const CSSM_OID CSSMOID_X509V1SignatureStruct;
extern const CSSM_OID CSSMOID_X509V1SubjectName;
extern const CSSM_OID CSSMOID_X509V1SubjectNameCStruct;
extern const CSSM_OID CSSMOID_X509V1SubjectNameLDAP;
extern const CSSM_OID CSSMOID_X509V1SubjectNameStd;
extern const CSSM_OID CSSMOID_X509V1SubjectPublicKey;
extern const CSSM_OID CSSMOID_X509V1SubjectPublicKeyAlgorithm;
extern const CSSM_OID CSSMOID_X509V1SubjectPublicKeyAlgorithmParameters;
extern const CSSM_OID CSSMOID_X509V1SubjectPublicKeyCStruct;
extern const CSSM_OID CSSMOID_X509V1ValidityNotAfter;
extern const CSSM_OID CSSMOID_X509V1ValidityNotBefore;
extern const CSSM_OID CSSMOID_X509V1Version;
extern const CSSM_OID CSSMOID_X509V2CRLAllExtensionsCStruct;
extern const CSSM_OID CSSMOID_X509V2CRLAllExtensionsStruct;
extern const CSSM_OID CSSMOID_X509V2CRLExtensionCritical;
extern const CSSM_OID CSSMOID_X509V2CRLExtensionId;
extern const CSSM_OID CSSMOID_X509V2CRLExtensionType;
extern const CSSM_OID CSSMOID_X509V2CRLNumberOfExtensions;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntryAllExtensionsCStruct;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntryAllExtensionsStruct;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntryExtensionCritical;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntryExtensionId;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntryExtensionType;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntryExtensionValue;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntryNumberOfExtensions;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntrySingleExtensionCStruct;
extern const CSSM_OID CSSMOID_X509V2CRLRevokedEntrySingleExtensionStruct;
extern const CSSM_OID CSSMOID_X509V2CRLSignedCrlCStruct;
extern const CSSM_OID CSSMOID_X509V2CRLSignedCrlStruct;
extern const CSSM_OID CSSMOID_X509V2CRLSingleExtensionCStruct;
extern const CSSM_OID CSSMOID_X509V2CRLSingleExtensionStruct;
extern const CSSM_OID CSSMOID_X509V2CRLTbsCertListCStruct;
extern const CSSM_OID CSSMOID_X509V2CRLTbsCertListStruct;
extern const CSSM_OID CSSMOID_X509V2CRLVersion;
extern const CSSM_OID CSSMOID_X509V3Certificate;
extern const CSSM_OID CSSMOID_X509V3CertificateCStruct;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionCStruct;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionCritical;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionId;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionStruct;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionType;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionValue;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionsCStruct;
extern const CSSM_OID CSSMOID_X509V3CertificateExtensionsStruct;
extern const CSSM_OID CSSMOID_X509V3CertificateNumberOfExtensions;
extern const CSSM_OID CSSMOID_X509V3SignedCertificate;
extern const CSSM_OID CSSMOID_X509V3SignedCertificateCStruct;
extern const CSSM_OID CSSMOID_X9_62;
extern const CSSM_OID CSSMOID_X9_62_C_TwoCurve;
extern const CSSM_OID CSSMOID_X9_62_EllCurve;
extern const CSSM_OID CSSMOID_X9_62_FieldType;
extern const CSSM_OID CSSMOID_X9_62_PrimeCurve;
extern const CSSM_OID CSSMOID_X9_62_PubKeyType;
extern const CSSM_OID CSSMOID_X9_62_SigType;
extern const CSSM_OID CSSMOID_X_121Address;
extern const CSSM_OID CSSMOID_ecPublicKey;
extern const CSSM_OID CSSMOID_secp112r1;
extern const CSSM_OID CSSMOID_secp112r2;
extern const CSSM_OID CSSMOID_secp128r1;
extern const CSSM_OID CSSMOID_secp128r2;
extern const CSSM_OID CSSMOID_secp160k1;
extern const CSSM_OID CSSMOID_secp160r1;
extern const CSSM_OID CSSMOID_secp160r2;
extern const CSSM_OID CSSMOID_secp192k1;
extern const CSSM_OID CSSMOID_secp192r1;
extern const CSSM_OID CSSMOID_secp224k1;
extern const CSSM_OID CSSMOID_secp224r1;
extern const CSSM_OID CSSMOID_secp256k1;
extern const CSSM_OID CSSMOID_secp256r1;
extern const CSSM_OID CSSMOID_secp384r1;
extern const CSSM_OID CSSMOID_secp521r1;
extern const CSSM_OID CSSMOID_sect113r1;
extern const CSSM_OID CSSMOID_sect113r2;
extern const CSSM_OID CSSMOID_sect131r1;
extern const CSSM_OID CSSMOID_sect131r2;
extern const CSSM_OID CSSMOID_sect163k1;
extern const CSSM_OID CSSMOID_sect163r1;
extern const CSSM_OID CSSMOID_sect163r2;
extern const CSSM_OID CSSMOID_sect193r1;
extern const CSSM_OID CSSMOID_sect193r2;
extern const CSSM_OID CSSMOID_sect233k1;
extern const CSSM_OID CSSMOID_sect233r1;
extern const CSSM_OID CSSMOID_sect239k1;
extern const CSSM_OID CSSMOID_sect283k1;
extern const CSSM_OID CSSMOID_sect283r1;
extern const CSSM_OID CSSMOID_sect409k1;
extern const CSSM_OID CSSMOID_sect409r1;
extern const CSSM_OID CSSMOID_sect571k1;
extern const CSSM_OID CSSMOID_sect571r1;

/* Internal SecCms API (Apple libsecurity_smime; macOS declares these in
   <Security/SecCms*.h>). */
typedef struct SecArenaPoolStr *SecArenaPoolRef;
typedef struct SecCmsMessageStr *SecCmsMessageRef;
typedef struct SecCmsContentInfoStr *SecCmsContentInfoRef;
typedef struct SecCmsSignedDataStr *SecCmsSignedDataRef;
typedef struct SecCmsSignerInfoStr *SecCmsSignerInfoRef;
typedef struct SecCmsEnvelopedDataStr *SecCmsEnvelopedDataRef;
typedef struct SecCmsEncryptedDataStr *SecCmsEncryptedDataRef;
typedef struct SecCmsDigestedDataStr *SecCmsDigestedDataRef;
typedef struct SecCmsRecipientInfoStr *SecCmsRecipientInfoRef;
typedef struct SecCmsDecoderStr *SecCmsDecoderRef;
typedef struct SecCmsEncoderStr *SecCmsEncoderRef;
typedef struct SecCmsDigestContextStr *SecCmsDigestContextRef;
typedef int32_t SECOidTag;
typedef SecAsn1AlgId SECAlgorithmID;
typedef void (*SecCmsContentCallback)(void *arg, const char *buf, size_t len);
typedef SecKeyRef (*SecCmsGetDecryptKeyCallback)(void *arg, SECAlgorithmID *algid);
typedef void (*PK11PasswordFunc)(void);
typedef int SecCmsVerificationStatus;

OSStatus SecArenaPoolCreate(size_t chunksize, SecArenaPoolRef *outArena);
void SecArenaPoolFree(SecArenaPoolRef arena, Boolean zero);
SecCmsMessageRef SecCmsMessageCreate(SecArenaPoolRef poolp);
void SecCmsMessageDestroy(SecCmsMessageRef cmsg);
SecArenaPoolRef SecCmsMessageGetArena(SecCmsMessageRef cmsg);
SecCmsContentInfoRef SecCmsMessageGetContentInfo(SecCmsMessageRef cmsg);
CSSM_DATA_PTR SecCmsMessageGetContent(SecCmsMessageRef cmsg);
int SecCmsMessageContentLevelCount(SecCmsMessageRef cmsg);
SecCmsContentInfoRef SecCmsMessageContentLevel(SecCmsMessageRef cmsg, int n);
Boolean SecCmsMessageContainsCertsOrCrls(SecCmsMessageRef cmsg);
Boolean SecCmsMessageIsEncrypted(SecCmsMessageRef cmsg);
Boolean SecCmsMessageIsSigned(SecCmsMessageRef cmsg);
Boolean SecCmsMessageIsContentEmpty(SecCmsMessageRef cmsg, unsigned int minLen);
Boolean SecCmsMessageContainsTSTInfo(SecCmsMessageRef cmsg);
SECOidTag SecCmsContentInfoGetContentTypeTag(SecCmsContentInfoRef cinfo);
void *SecCmsContentInfoGetContent(SecCmsContentInfoRef cinfo);
OSStatus SecCmsContentInfoSetContentData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, CSSM_DATA_PTR data, Boolean detached);
OSStatus SecCmsContentInfoSetContentSignedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsSignedDataRef sigd);
SecCmsSignedDataRef SecCmsSignedDataCreate(SecCmsMessageRef cmsg);
SecCmsSignedDataRef SecCmsSignedDataCreateCertsOnly(SecCmsMessageRef cmsg, SecCertificateRef cert, Boolean include_chain);
SecCmsContentInfoRef SecCmsSignedDataGetContentInfo(SecCmsSignedDataRef sigd);
int SecCmsSignedDataSignerInfoCount(SecCmsSignedDataRef sigd);
Boolean SecCmsSignedDataHasDigests(SecCmsSignedDataRef sigd);
Boolean SecCmsSignedDataContainsCertsOrCrls(SecCmsSignedDataRef sigd);
OSStatus SecCmsSignedDataAddCertificate(SecCmsSignedDataRef sigd, SecCertificateRef cert);
OSStatus SecCmsEncoderCreate(SecCmsMessageRef cmsg, SecCmsContentCallback outputfn, void *outputarg,
                             CSSM_DATA_PTR dest, SecArenaPoolRef destpoolp,
                             PK11PasswordFunc pwfn, void *pwfn_arg,
                             SecCmsGetDecryptKeyCallback encrypt_key_cb, void *encrypt_key_cb_arg,
                             SECAlgorithmID **detached_digestalgs, CSSM_DATA_PTR *detached_digests,
                             SecCmsEncoderRef *outEncoder);
OSStatus SecCmsEncoderUpdate(SecCmsEncoderRef encoder, const void *data, CFIndex len);
OSStatus SecCmsEncoderFinish(SecCmsEncoderRef encoder);
void SecCmsEncoderDestroy(SecCmsEncoderRef encoder);
OSStatus SecCmsMessageEncode(SecCmsMessageRef cmsg, const CSSM_DATA *input, SecArenaPoolRef arena, CSSM_DATA_PTR outBer);
OSStatus SecCmsDecoderCreate(SecArenaPoolRef arena, SecCmsContentCallback cb, void *cb_arg,
                             PK11PasswordFunc pwfn, void *pwfn_arg,
                             SecCmsGetDecryptKeyCallback decrypt_key_cb, void *decrypt_key_cb_arg,
                             SecCmsDecoderRef *outDecoder);
OSStatus SecCmsDecoderUpdate(SecCmsDecoderRef decoder, const void *buf, CFIndex len);
OSStatus SecCmsDecoderFinish(SecCmsDecoderRef decoder, SecCmsMessageRef *outMessage);
void SecCmsDecoderDestroy(SecCmsDecoderRef decoder);
SecCmsDigestContextRef SecCmsDigestContextStartMultiple(SECAlgorithmID **digestalgs);
void SecCmsDigestContextUpdate(SecCmsDigestContextRef cmsdigcx, const unsigned char *data, size_t len);
void SecCmsDigestContextCancel(SecCmsDigestContextRef cmsdigcx);
void SecCmsDigestContextDestroy(SecCmsDigestContextRef cmsdigcx);
OSStatus SecCmsDigestContextFinishMultiple(SecCmsDigestContextRef cmsdigcx, SecArenaPoolRef arena, CSSM_DATA_PTR **digestsp);
SecCmsMessageRef SecCmsMessageCopy(SecCmsMessageRef cmsg);
OSStatus SecCmsMessageDecode(const CSSM_DATA *encodedMessage, SecCmsContentCallback cb, void *cb_arg,
                             PK11PasswordFunc pwfn, void *pwfn_arg,
                             SecCmsGetDecryptKeyCallback decrypt_key_cb, void *decrypt_key_cb_arg,
                             SecCmsMessageRef *outMessage);
SecCmsContentInfoRef SecCmsContentInfoGetChildContentInfo(SecCmsContentInfoRef cinfo);
CSSM_DATA_PTR SecCmsContentInfoGetInnerContent(SecCmsContentInfoRef cinfo);
CSSM_OID *SecCmsContentInfoGetContentTypeOID(SecCmsContentInfoRef cinfo);
SECOidTag SecCmsContentInfoGetContentEncAlgTag(SecCmsContentInfoRef cinfo);
SECAlgorithmID *SecCmsContentInfoGetContentEncAlg(SecCmsContentInfoRef cinfo);
OSStatus SecCmsContentInfoSetContentEncAlg(SecArenaPoolRef pool, SecCmsContentInfoRef cinfo,
                                          SECOidTag bulkalgtag, CSSM_DATA_PTR parameters, int keysize);
OSStatus SecCmsContentInfoSetContentEncAlgID(SecArenaPoolRef pool, SecCmsContentInfoRef cinfo,
                                            SECAlgorithmID *algid, int keysize);
SecKeyRef SecCmsContentInfoGetBulkKey(SecCmsContentInfoRef cinfo);
int SecCmsContentInfoGetBulkKeySize(SecCmsContentInfoRef cinfo);
OSStatus SecCmsContentInfoSetContentOther(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo,
                                         CSSM_DATA_PTR data, Boolean detached, const CSSM_OID *eContentType);
OSStatus SecCmsContentInfoSetContentEnvelopedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsEnvelopedDataRef envd);
OSStatus SecCmsContentInfoSetContentEncryptedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsEncryptedDataRef encd);
OSStatus SecCmsContentInfoSetContentDigestedData(SecCmsMessageRef cmsg, SecCmsContentInfoRef cinfo, SecCmsDigestedDataRef digd);
SecCmsSignerInfoRef *SecCmsSignedDataGetSignerInfos(SecCmsSignedDataRef sigd);
SecCmsSignerInfoRef SecCmsSignedDataGetSignerInfo(SecCmsSignedDataRef sigd, int i);
SECAlgorithmID **SecCmsSignedDataGetDigestAlgs(SecCmsSignedDataRef sigd);
OSStatus SecCmsSignedDataSetDigests(SecCmsSignedDataRef sigd, SECAlgorithmID **digestalgs, CSSM_DATA_PTR *digests);
CSSM_DATA_PTR *SecCmsSignedDataGetCertificateList(SecCmsSignedDataRef sigd);
OSStatus SecCmsSignedDataVerifyCertsOnly(SecCmsSignedDataRef sigd, SecKeychainRef keychainOrArray, CFTypeRef policies);
SecCmsEnvelopedDataRef SecCmsEnvelopedDataCreate(SecCmsMessageRef cmsg, SECOidTag algorithm, int keysize);
void SecCmsEnvelopedDataDestroy(SecCmsEnvelopedDataRef envd);
SecCmsContentInfoRef SecCmsEnvelopedDataGetContentInfo(SecCmsEnvelopedDataRef envd);
OSStatus SecCmsEnvelopedDataAddRecipient(SecCmsEnvelopedDataRef edp, SecCmsRecipientInfoRef rip);
SecCmsEncryptedDataRef SecCmsEncryptedDataCreate(SecCmsMessageRef cmsg, SECOidTag algorithm, int keysize);
void SecCmsEncryptedDataDestroy(SecCmsEncryptedDataRef encd);
SecCmsContentInfoRef SecCmsEncryptedDataGetContentInfo(SecCmsEncryptedDataRef encd);
SecCmsDigestedDataRef SecCmsDigestedDataCreate(SecCmsMessageRef cmsg, SECAlgorithmID *digestalg);
void SecCmsDigestedDataDestroy(SecCmsDigestedDataRef digd);
SecCmsContentInfoRef SecCmsDigestedDataGetContentInfo(SecCmsDigestedDataRef digd);
void SecCmsRecipientInfoDestroy(SecCmsRecipientInfoRef ri);
const char *SecCmsUtilVerificationStatusToString(SecCmsVerificationStatus vs);
OSStatus SecCertificateFindByEmail(CFTypeRef keychainOrArray, const char *emailAddress, SecCertificateRef *certificate);
OSStatus SecCertificateFindBySubjectKeyID(CFTypeRef keychainOrArray, const CSSM_DATA *subjectKeyID, SecCertificateRef *certificate);
size_t SecBase64Encode2(void const *src, size_t srcSize, char *dest, size_t destLen, unsigned flags, int lineLen, uint32_t *rc);
size_t SecBase64Decode2(char const *src, size_t srcLen, void *dest, size_t destSize, unsigned flags, char const **badChar, uint32_t *rc);

/* B66: public data constants and algorithm<->OID mapping (host-pinned). */
extern const DERItem oidAdCAIssuer;
extern const DERItem oidAdOCSP;
extern const DERItem oidAnsip384r1;
extern const DERItem oidAnsip521r1;
extern const DERItem oidAnyExtendedKeyUsage;
extern const DERItem oidAnyPolicy;
extern const DERItem oidAuthorityInfoAccess;
extern const DERItem oidAuthorityKeyIdentifier;
extern const DERItem oidBasicConstraints;
extern const DERItem oidCertificatePolicies;
extern const DERItem oidCommonName;
extern const DERItem oidCountryName;
extern const DERItem oidCrlDistributionPoints;
extern const DERItem oidDescription;
extern const DERItem oidEcPrime192v1;
extern const DERItem oidEcPrime256v1;
extern const DERItem oidEcPubKey;
extern const DERItem oidEmailAddress;
extern const DERItem oidEntrustVersInfo;
extern const DERItem oidExtendedKeyUsage;
extern const DERItem oidExtendedKeyUsageClientAuth;
extern const DERItem oidExtendedKeyUsageCodeSigning;
extern const DERItem oidExtendedKeyUsageEmailProtection;
extern const DERItem oidExtendedKeyUsageIPSec;
extern const DERItem oidExtendedKeyUsageMicrosoftSGC;
extern const DERItem oidExtendedKeyUsageNetscapeSGC;
extern const DERItem oidExtendedKeyUsageOCSPSigning;
extern const DERItem oidExtendedKeyUsageServerAuth;
extern const DERItem oidExtendedKeyUsageTimeStamping;
extern const DERItem oidFee;
extern const DERItem oidFriendlyName;
extern const DERItem oidGoogleEmbeddedSignedCertificateTimestamp;
extern const DERItem oidGoogleOCSPSignedCertificateTimestamp;
extern const DERItem oidInhibitAnyPolicy;
extern const DERItem oidIssuerAltName;
extern const DERItem oidKeyUsage;
extern const DERItem oidLocalKeyId;
extern const DERItem oidLocalityName;
extern const DERItem oidMSNTPrincipalName;
extern const DERItem oidMd2;
extern const DERItem oidMd2Rsa;
extern const DERItem oidMd4;
extern const DERItem oidMd4Rsa;
extern const DERItem oidMd5;
extern const DERItem oidMd5Fee;
extern const DERItem oidMd5Rsa;
extern const DERItem oidNameConstraints;
extern const DERItem oidNetscapeCertType;
extern const DERItem oidOrganizationName;
extern const DERItem oidOrganizationalUnitName;
extern const DERItem oidPolicyConstraints;
extern const DERItem oidPolicyMappings;
extern const DERItem oidPrivateKeyUsagePeriod;
extern const DERItem oidQtCps;
extern const DERItem oidQtUNotice;
extern const DERItem oidRsa;
extern const DERItem oidSha1;
extern const DERItem oidSha1Dsa;
extern const DERItem oidSha1DsaCommonOIW;
extern const DERItem oidSha1DsaOIW;
extern const DERItem oidSha1Ecdsa;
extern const DERItem oidSha1Fee;
extern const DERItem oidSha1Rsa;
extern const DERItem oidSha1RsaOIW;
extern const DERItem oidSha224;
extern const DERItem oidSha224Ecdsa;
extern const DERItem oidSha224Rsa;
extern const DERItem oidSha256;
extern const DERItem oidSha256Ecdsa;
extern const DERItem oidSha256Rsa;
extern const DERItem oidSha384;
extern const DERItem oidSha384Ecdsa;
extern const DERItem oidSha384Rsa;
extern const DERItem oidSha512;
extern const DERItem oidSha512Ecdsa;
extern const DERItem oidSha512Rsa;
extern const DERItem oidStateOrProvinceName;
extern const DERItem oidSubjectAltName;
extern const DERItem oidSubjectInfoAccess;
extern const DERItem oidSubjectKeyIdentifier;
extern CFStringRef kSSLSessionConfig_3DES_fallback;
extern CFStringRef kSSLSessionConfig_ATSv1;
extern CFStringRef kSSLSessionConfig_ATSv1_noPFS;
extern CFStringRef kSSLSessionConfig_RC4_fallback;
extern CFStringRef kSSLSessionConfig_TLSv1_3DES_fallback;
extern CFStringRef kSSLSessionConfig_TLSv1_RC4_fallback;
extern CFStringRef kSSLSessionConfig_TLSv1_fallback;
extern CFStringRef kSSLSessionConfig_anonymous;
extern CFStringRef kSSLSessionConfig_legacy;
extern CFStringRef kSSLSessionConfig_legacy_DHE;
extern CFStringRef kSecAttrAccessGroupToken;
extern CFStringRef kSecAttrPersistantReference;
extern CFStringRef kSecAttrPersistentReference;
extern CFStringRef kSecCodeInfoPList;
extern CFStringRef kSecCodeInfoStapledNotarizationTicket;
extern CFStringRef kSecCodeInfoTimestamp;
extern CFStringRef kSecIdentityDomainDefault;
extern CFStringRef kSecIdentityDomainKerberosKDC;
extern CFStringRef kSecImportToMemoryOnly;
extern CFStringRef kSecPolicyAppleEAPClient;
extern CFStringRef kSecPolicyAppleEAPServer;
extern CFStringRef kSecPolicyAppleIPSecClient;
extern CFStringRef kSecPolicyAppleIPSecServer;
extern CFStringRef kSecPolicyAppleSSLClient;
extern CFStringRef kSecPolicyAppleSSLServer;
extern CFStringRef kSecPolicyAppleiChat;
extern CFStringRef kSecPolicyKU_CRLSign;
extern CFStringRef kSecPolicyKU_DataEncipherment;
extern CFStringRef kSecPolicyKU_DecipherOnly;
extern CFStringRef kSecPolicyKU_DigitalSignature;
extern CFStringRef kSecPolicyKU_EncipherOnly;
extern CFStringRef kSecPolicyKU_KeyAgreement;
extern CFStringRef kSecPolicyKU_KeyCertSign;
extern CFStringRef kSecPolicyKU_KeyEncipherment;
extern CFStringRef kSecPolicyKU_NonRepudiation;
extern CFStringRef kSecPolicyMacAppStoreReceipt;
extern CFStringRef kSecPrivateKeyAttrs;
extern CFStringRef kSecPublicKeyAttrs;
extern CFStringRef kSecSharedPassword;
extern const CSSM_GUID gGuidAppleDotMacDL;
extern const CSSM_GUID gGuidAppleDotMacTP;
extern const CSSM_GUID gGuidAppleLDAPDL;
extern const CSSM_GUID gGuidAppleSdCSPDL;
const CSSM_OID *cssmAlgToOid(CSSM_ALGORITHMS algId);
bool cssmOidToAlg(const CSSM_OID *oid, CSSM_ALGORITHMS *alg);

/* B68: policy check option keys */
extern CFStringRef kSecPolicyCheckAnchorApple;
extern CFStringRef kSecPolicyCheckAnchorSHA256;
extern CFStringRef kSecPolicyCheckAnchorTrusted;
extern CFStringRef kSecPolicyCheckBasicCertificateProcessing;
extern CFStringRef kSecPolicyCheckBasicConstraints;
extern CFStringRef kSecPolicyCheckBasicConstraintsCA;
extern CFStringRef kSecPolicyCheckBasicConstraintsPathLen;
extern CFStringRef kSecPolicyCheckBlackListedKey;
extern CFStringRef kSecPolicyCheckBlackListedLeaf;
extern CFStringRef kSecPolicyCheckCAspkiSHA256;
extern CFStringRef kSecPolicyCheckCertificatePolicy;
extern CFStringRef kSecPolicyCheckChainLength;
extern CFStringRef kSecPolicyCheckCriticalExtensions;
extern CFStringRef kSecPolicyCheckCTRequired;
extern CFStringRef kSecPolicyCheckDuplicateExtension;
extern CFStringRef kSecPolicyCheckEAPTrustedServerNames;
extern CFStringRef kSecPolicyCheckEmail;
extern CFStringRef kSecPolicyCheckEmailProtectionEKU;
extern CFStringRef kSecPolicyCheckExtendedKeyUsage;
extern CFStringRef kSecPolicyCheckExtendedValidation;
extern CFStringRef kSecPolicyCheckGrayListedKey;
extern CFStringRef kSecPolicyCheckGrayListedLeaf;
extern CFStringRef kSecPolicyCheckIdLinkage;
extern CFStringRef kSecPolicyCheckIntermediateCountry;
extern CFStringRef kSecPolicyCheckIntermediateEKU;
extern CFStringRef kSecPolicyCheckIntermediateMarkerOid;
extern CFStringRef kSecPolicyCheckIntermediateMarkerOidWithoutValueCheck;
extern CFStringRef kSecPolicyCheckIntermediateOrganization;
extern CFStringRef kSecPolicyCheckIntermediateSPKISHA256;
extern CFStringRef kSecPolicyCheckIssuerCommonName;
extern CFStringRef kSecPolicyCheckIssuerCommonNamePrefix;
extern CFStringRef kSecPolicyCheckIssuerNameConstraints;
extern CFStringRef kSecPolicyCheckIssuerPolicyConstraints;
extern CFStringRef kSecPolicyCheckKeySize;
extern CFStringRef kSecPolicyCheckKeyUsage;
extern CFStringRef kSecPolicyCheckLeafMarkerOid;
extern CFStringRef kSecPolicyCheckLeafMarkerOidWithoutValueCheck;
extern CFStringRef kSecPolicyCheckLeafMarkersProdAndQA;
extern CFStringRef kSecPolicyCheckLeafSPKISHA256;
extern CFStringRef kSecPolicyCheckMarkRepresentation;
extern CFStringRef kSecPolicyCheckMissingIntermediate;
extern CFStringRef kSecPolicyCheckNameConstraints;
extern CFStringRef kSecPolicyCheckNonEmptySubject;
extern CFStringRef kSecPolicyCheckNoNetworkAccess;
extern CFStringRef kSecPolicyCheckNonTlsCTRequired;
extern CFStringRef kSecPolicyCheckNotCA;
extern CFStringRef kSecPolicyCheckNotValidBefore;
extern CFStringRef kSecPolicyCheckOtherTrustValidityPeriod;
extern CFStringRef kSecPolicyCheckPinningRequired;
extern CFStringRef kSecPolicyCheckPolicyConstraints;
extern CFStringRef kSecPolicyCheckQWAC;
extern CFStringRef kSecPolicyCheckRevocation;
extern CFStringRef kSecPolicyCheckRevocationAny;
extern CFStringRef kSecPolicyCheckRevocationCRL;
extern CFStringRef kSecPolicyCheckRevocationDbIgnored;
extern CFStringRef kSecPolicyCheckRevocationIfTrusted;
extern CFStringRef kSecPolicyCheckRevocationOCSP;
extern CFStringRef kSecPolicyCheckRevocationOnline;
extern CFStringRef kSecPolicyCheckRevocationResponseRequired;
extern CFStringRef kSecPolicyCheckRootMarkerOid;
extern CFStringRef kSecPolicyCheckServerAuthEKU;
extern CFStringRef kSecPolicyCheckSignatureHashAlgorithms;
extern CFStringRef kSecPolicyCheckSinglePurposeChainEKU;
extern CFStringRef kSecPolicyCheckSSLHostname;
extern CFStringRef kSecPolicyCheckSubjectCommonName;
extern CFStringRef kSecPolicyCheckSubjectCommonNamePrefix;
extern CFStringRef kSecPolicyCheckSubjectCommonNameTEST;
extern CFStringRef kSecPolicyCheckSubjectOrganization;
extern CFStringRef kSecPolicyCheckSubjectOrganizationalUnit;
extern CFStringRef kSecPolicyCheckSystemTrustedCTRequired;
extern CFStringRef kSecPolicyCheckSystemTrustedWeakHash;
extern CFStringRef kSecPolicyCheckSystemTrustedWeakKey;
extern CFStringRef kSecPolicyCheckSystemTrustValidityPeriod;
extern CFStringRef kSecPolicyCheckTemporalValidity;
extern CFStringRef kSecPolicyCheckUnparseableExtension;
extern CFStringRef kSecPolicyCheckURI;
extern CFStringRef kSecPolicyCheckUsageConstraints;
extern CFStringRef kSecPolicyCheckValidityPeriodMaximums;
extern CFStringRef kSecPolicyCheckValidLeaf;
extern CFStringRef kSecPolicyCheckValidRoot;
extern CFStringRef kSecPolicyCheckWeakKeySize;
extern CFStringRef kSecPolicyCheckWeakSignature;
#endif

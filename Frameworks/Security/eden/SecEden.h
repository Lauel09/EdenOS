#ifndef SECEDEN_H
#define SECEDEN_H
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdbool.h>

#ifndef EDEN_DER_TYPES
#define EDEN_DER_TYPES
typedef struct { uint8_t *data; size_t length; } DERItem;
typedef struct { DERItem oid; DERItem params; } DERAlgorithmId;
#endif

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
typedef int32_t CSSM_ACL_AUTHORIZATION_TAG;
typedef uint32_t uint32;
typedef struct cssm_acl_keychain_prompt_selector { uint16_t version; uint16_t flags; } CSSM_ACL_KEYCHAIN_PROMPT_SELECTOR;
enum {
    CSSM_CERT_X_509v3 = 0x03,
    CSSM_CERT_ENCODING_DER = 0x03,
    CSSM_TP_ACTION_FETCH_CERT_FROM_NET = 0x00000004
};
#endif

typedef struct {
    uintptr_t _cfisa;
    uint8_t _cfinfo[4];
} SecRuntimeBase;

typedef struct SecRuntimeClass {
    CFIndex version;
    const char *className;
    void (*init)(CFTypeRef);
    CFTypeRef (*copy)(CFAllocatorRef, CFTypeRef);
    void (*finalize)(CFTypeRef);
    Boolean (*equal)(CFTypeRef, CFTypeRef);
    CFHashCode (*hash)(CFTypeRef);
    CFStringRef (*copyFormattingDesc)(CFTypeRef, CFDictionaryRef);
    CFStringRef (*copyDebugDesc)(CFTypeRef);
    void (*reclaim)(CFTypeRef);
    uint32_t (*refcount)(intptr_t, CFTypeRef);
    uintptr_t requiredAlignment;
} SecRuntimeClass;

CFTypeID _CFRuntimeRegisterClass(const SecRuntimeClass *cls);
const void *_CFRuntimeCreateInstance(CFAllocatorRef alloc, CFTypeID typeID, CFIndex extraSize, const void *unused);

typedef uint32_t SecTrustResultType;
typedef struct __SecCertificate *SecCertificateRef;
typedef struct __SecPolicy *SecPolicyRef;
typedef struct __SecTrust *SecTrustRef;
typedef struct __SecKey *SecKeyRef;
typedef struct __SecIdentity *SecIdentityRef;
typedef struct __SecKeychain *SecKeychainRef;
typedef struct __SecKeychainItem *SecKeychainItemRef;
typedef CFStringRef SecKeyAlgorithm;
#ifndef SEC_KEY_OPERATION_TYPE_DEFINED
#define SEC_KEY_OPERATION_TYPE_DEFINED
typedef CFIndex SecKeyOperationType;
enum { kSecKeyOperationTypeSign = 0, kSecKeyOperationTypeVerify = 1, kSecKeyOperationTypeEncrypt = 2, kSecKeyOperationTypeDecrypt = 3, kSecKeyOperationTypeKeyExchange = 4 };
#endif
typedef uint32_t SecExternalFormat;

struct __SecCertificate {
    SecRuntimeBase base;
    uint32_t magic;
    CFDataRef der;
    const uint8_t *tbs;
    CFIndex tbsLen;
    int sigHash;
    uint8_t *issuer;
    CFIndex issuerLen;
    uint8_t *subject;
    CFIndex subjectLen;
    int64_t notBefore;
    int64_t notAfter;
    int spkiType;
    uint8_t *rsaN;
    CFIndex rsaNLen;
    uint8_t *rsaE;
    CFIndex rsaELen;
    const uint8_t *sig;
    CFIndex sigLen;
    bool hasBC;
    bool isCA;
    long bcPathLen;
    bool hasKU;
    uint8_t kuByte0;
    bool hasEKU;
    uint32_t ekuMask; /* 1 serverAuth 2 clientAuth 4 codeSigning 8 emailProtection 16 timeStamping 32 OCSPSigning 64 anyEKU 128 SGC-MS 256 SGC-NS */
    char **sanDns;
    int sanCount;
    char **sanIps;
    int sanIpCount;
    char **sanEmails;
    int sanEmailCount;
    uint8_t *serial;
    CFIndex serialLen;
    char *cn;
    int ecCurve;
    uint8_t *ecX;
    uint8_t *ecY;
    CFIndex ecCoordLen;
    uint8_t *spkiDer;
    CFIndex spkiDerLen;
    uint8_t *psi; /* raw subjectPublicKey BIT STRING bytes (incl unused-bits byte) */
    CFIndex psiLen;
    CFDataRef sha1Digest;
    CFDataRef normIssuer;
    CFDataRef normSubject;
    DERItem extValue;
    DERItem sanValue;
    void *cssmSubject;
    void *cssmIssuer;
    void *cssmAlg;
};

struct __SecPolicy {
    SecRuntimeBase base;
    uint32_t magic;
    int kind;
    bool server;
    char *hostname;
    uint32_t revFlags;
    char *oidStr;
    uint8_t oidDer[16];
    uint32_t oidDerLen;
    bool client;
    CFStringRef oid;
    CFStringRef name;
    CFDictionaryRef options;
};

struct __SecTrust {
    SecRuntimeBase base;
    uint32_t magic;
    CFArrayRef certs;
    CFArrayRef policies;
    CFArrayRef anchors;
    bool anchorsOnly;
    bool anchorsSet;
    CFDateRef verifyDate;
    SecCertificateRef *chain;
    CFIndex chainCount;
    bool chainComplete;
    bool chainBuilt;
    bool evaluated;
    OSStatus evalStatus;
    CFIndex evalResult;
    bool temporalFail;
    struct {
        const char *name;
        int cssmCode;
        OSStatus status;
        int subtype;
    } fails[16][8];
    int failCount[16];
    double evalAbsTime;
    uint32_t options;
    bool fetchSet;
    bool fetchAllowed;
    CFDataRef exceptions;
    bool actionSet;
    uint32_t action;
    CFDataRef actionData;
    CFTypeRef keychains;
    bool keychainsAllowed;
    bool keychainsAllowedSet;
    CFStringRef pinningPolicyName;
    CFArrayRef trustedLogs;
    CFArrayRef ocspResponses;
    CFArrayRef tsRetained;
    void *statusEvidence;
    int32_t *statusCodes[16];
};

typedef uint32_t SecTrustOptionFlags;
typedef uint64_t SecAccessControlCreateFlags;
typedef struct __SecAccessControl *SecAccessControlRef;
typedef struct __SecAccess *SecAccessRef;
typedef struct __SecACL *SecACLRef;
typedef struct __SecTrustedApplication *SecTrustedApplicationRef;
typedef uint16_t SecKeychainPromptSelector;
typedef uint32_t SecAccessOwnerType;

struct __SecAccessControl {
    SecRuntimeBase base;
    uint32_t magic;
    CFStringRef protection;
    uint64_t flags;
    CFMutableDictionaryRef constraints;
    bool bound;
};

struct __SecACL {
    SecRuntimeBase base;
    uint32_t magic;
    CFStringRef desc;
    CFArrayRef apps;
    SecKeychainPromptSelector sel;
    uint16_t selVersion;
    SecAccessRef access;
    CFArrayRef auths;
    CFArrayRef authTags;
    Boolean notSimple;
};

struct __SecAccess {
    SecRuntimeBase base;
    uint32_t magic;
    CFStringRef descriptor;
    CFMutableArrayRef acls;
    uint32_t ownerUid;
    uint32_t ownerGid;
    uint32_t ownerType;
    Boolean ownerSet;
};

struct __SecTrustedApplication {
    SecRuntimeBase base;
    uint32_t magic;
    CFStringRef pathStr;
};

SecCertificateRef sec_cert_create_from_bytes(const uint8_t *bytes, CFIndex len);
bool sec_parse_cert_into(SecCertificateRef cert, const uint8_t *bytes, CFIndex len);
CFIndex sec_cert_der_length(const uint8_t *bytes, CFIndex len);
CFDataRef sec_name_normalized_content(const uint8_t *name, CFIndex len);
CFDataRef sec_name_normalized_sequence(const uint8_t *name, CFIndex len);
CFArrayRef sec_dn_copy_values(const uint8_t *name, CFIndex len, const uint8_t *oid, CFIndex oidlen);
CFDataRef sec_cert_copy_extension(SecCertificateRef cert, CFTypeRef oid, bool *isCritical);
CFDataRef sec_cert_copy_skid(SecCertificateRef cert);
CFDataRef sec_cert_copy_precert_tbs(SecCertificateRef cert);
int sec_verify_signature(SecCertificateRef child, SecCertificateRef issuer);
SecCertificateRef *sec_default_roots(CFIndex *count_out);
void sec_unimpl_once(const char *sym);
CFTypeID SecCertificateGetTypeID(void);
CFTypeID SecPolicyGetTypeID(void);
CFTypeID SecTrustGetTypeID(void);
CFTypeID SecKeyGetTypeID(void);
CFTypeID SecIdentityGetTypeID(void);
size_t SecKeyGetSymmetricKeyData(SecKeyRef key, const uint8_t **bytes);

#define SEC_EC_P256 1
#define SEC_EC_P384 2
#define SEC_EC_P521 3
int sec_ec_curve_from_oid(const uint8_t *oid, CFIndex len);
CFIndex sec_ec_coord_len(int curve);
int sec_ecdsa_verify(int curve, const uint8_t *qx, const uint8_t *qy, const uint8_t *hash, CFIndex hlen, const uint8_t *r, const uint8_t *s);
int sec_ec_pubkey(int curve, const uint8_t *priv, uint8_t *qx, uint8_t *qy);
int sec_ecdh(int curve, const uint8_t *priv, const uint8_t *px, const uint8_t *py, uint8_t *secret);
int sec_ec_on_curve(int curve, const uint8_t *qx, const uint8_t *qy);
int sec_ec_random_scalar(int curve, uint8_t *out);
OSStatus SecRandomCopyBytes(void *rnd, size_t count, uint8_t *bytes);
int sec_rsa_public_op(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen, const uint8_t *in, CFIndex inlen, uint8_t *out, CFIndex outlen);
int sec_rsa_pkcs1_verify(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen, int hashAlg, const uint8_t *hash, CFIndex hlen, const uint8_t *sig, CFIndex siglen);
SecKeyRef sec_key_create_from_cert(SecCertificateRef cert);
SecCertificateRef sec_identity_cert(SecIdentityRef identity);
SecIdentityRef sec_identity_preferred_lookup(CFStringRef name);
bool sec_key_registry_find_matching(SecCertificateRef cert, SecKeyRef *outKey);
SecCertificateRef SecTrustGetCertificateAtIndex(SecTrustRef trust, CFIndex ix);
CFStringRef SecCertificateCopySubjectSummary(SecCertificateRef certificate);
extern CFStringRef kSecClass, kSecReturnRef, kSecReturnData, kSecReturnAttributes, kSecReturnPersistentRef;
extern CFStringRef kSecMatchLimit, kSecMatchLimitOne, kSecMatchLimitAll;
extern CFStringRef kSecClassCertificate, kSecClassKey, kSecClassIdentity, kSecClassGenericPassword, kSecClassInternetPassword;
extern CFStringRef kSecAttrAccount, kSecAttrService, kSecAttrLabel, kSecAttrApplicationLabel, kSecAttrPublicKeyHash;
extern CFStringRef kSecValueRef, kSecValueData;
extern CFStringRef kSecImportItemIdentity, kSecMatchPolicy;
#define SEC_HASH_SHA1 1
#define SEC_HASH_SHA256 2
#define SEC_HASH_SHA384 3
#define SEC_HASH_SHA512 4
#define SEC_HASH_ECDSA_SHA1 5
#define SEC_HASH_ECDSA_SHA256 6
#define SEC_HASH_ECDSA_SHA384 7
#define SEC_HASH_ECDSA_SHA512 8

int sec_rsa_private_op(const uint8_t *n, CFIndex nlen, const uint8_t *d, CFIndex dlen, const uint8_t *in, CFIndex inlen, uint8_t *out, CFIndex outlen);
int sec_rsa_pkcs1_sign(const uint8_t *n, CFIndex nlen, const uint8_t *d, CFIndex dlen, int hashAlg, const uint8_t *hash, CFIndex hlen, uint8_t *sig, CFIndex *siglenOut);
int sec_rsa_pss_sign(const uint8_t *n, CFIndex nlen, const uint8_t *d, CFIndex dlen, int hashAlg, const uint8_t *hash, CFIndex hlen, uint8_t *sig, CFIndex *siglenOut);
int sec_rsa_pss_verify(const uint8_t *n, CFIndex nlen, const uint8_t *e, CFIndex elen, int hashAlg, const uint8_t *hash, CFIndex hlen, const uint8_t *sig, CFIndex siglen);
int sec_rsa_gen_key(int bits, uint8_t *nOut, CFIndex *nLenOut, uint8_t *eOut, CFIndex *eLenOut, uint8_t *dOut, CFIndex *dLenOut, uint8_t *pOut, CFIndex *pLenOut, uint8_t *qOut, CFIndex *qLenOut, CFIndex bufMax);
void sec_rsa_crt(const uint8_t *p, CFIndex plen, const uint8_t *q, CFIndex qlen, const uint8_t *d, CFIndex dlen, uint8_t *dpOut, uint8_t *dqOut, uint8_t *qinvOut);
int sec_ecdsa_sign(int curve, const uint8_t *priv, const uint8_t *hash, CFIndex hlen, uint8_t *sigOut, CFIndex *sigLenOut, CFIndex sigMax);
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
extern CFStringRef kSecPropertyKeyType, kSecPropertyKeyLabel, kSecPropertyKeyLocalizedLabel, kSecPropertyKeyValue;
extern CFStringRef kSecPropertyTypeString, kSecPropertyTypeData, kSecPropertyTypeNumber, kSecPropertyTypeArray, kSecPropertyTypeDate, kSecPropertyTypeURL, kSecPropertyTypeSection, kSecPropertyTypeTitle, kSecPropertyTypeSuccess, kSecPropertyTypeWarning, kSecPropertyTypeError;
extern CFStringRef kSecOIDCommonName, kSecOIDCountryName, kSecOIDLocalityName, kSecOIDStateProvinceName, kSecOIDOrganizationName, kSecOIDOrganizationalUnitName, kSecOIDSerialNumber, kSecOIDEmailAddress;
extern CFStringRef kSecKeyKeyExchangeParameterRequestedSize, kSecKeyKeyExchangeParameterSharedInfo;
extern CFStringRef kSecTrustEvaluationDate, kSecTrustExtendedValidation, kSecTrustOrganizationName, kSecTrustResultValue, kSecTrustResultDetails, kSecTrustRevocationChecked, kSecTrustRevocationValidUntilDate, kSecTrustCertificateTransparency, kSecTrustCertificateTransparencyWhiteList, kSecTrustQCStatements, kSecTrustQWACValidation;

#endif

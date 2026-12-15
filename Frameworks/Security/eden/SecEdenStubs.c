#include "SecEden.h"
#include "Security.h"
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

OSStatus SecRandomCopyBytes(void *rnd, size_t count, uint8_t *bytes) {
    (void)rnd;
    if (count == 0) return 0;
    if (!bytes) return -4300;
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) fd = open("/dev/random", O_RDONLY);
    if (fd < 0) return -4;
    size_t done = 0;
    while (done < count) {
        ssize_t r = read(fd, bytes + done, count - done);
        if (r <= 0) { close(fd); return -4; }
        done += (size_t)r;
    }
    close(fd);
    return 0;
}

static const struct { int code; const char *msg; } secErrorStrings[] = {
    {-67904, "A qualified certificate statement was expected but missing."},
    {-67903, "The certificate contains multiple extensions with the same extension ID."},
    {-67902, "The verified certificate is a CA rather than an end-entity"},
    {-67901, "The validity period in the certificate exceeds the maximum allowed."},
    {-67900, "The requested name is not allowed for this certificate."},
    {-67899, "The requested policy is not allowed for this certificate."},
    {-67898, "A timestamp authority revocation notification was issued."},
    {-67897, "A timestamp authority revocation warning was issued."},
    {-67896, "A timestamp transaction is waiting."},
    {-67895, "A timestamp transaction was rejected."},
    {-67894, "A signing time was expected but was not found."},
    {-67893, "The timestamp request cannot be handled due to system failure."},
    {-67892, "The additional information requested is not available."},
    {-67891, "The requested extension is not supported by the Timestamp Authority."},
    {-67890, "The requested policy is not supported by the Timestamp Authority."},
    {-67889, "The time source for the Timestamp Authority is not available."},
    {-67888, "The timestamp data submitted has the wrong format."},
    {-67887, "The timestamp transaction is not permitted or supported."},
    {-67886, "An unrecognized or unsupported Algorithm Identifier in timestamp."},
    {-67885, "The timestamp service is not available."},
    {-67884, "The timestamp was not trusted."},
    {-67883, "The timestamp was not valid."},
    {-67882, "A timestamp was expected but was not found."},
    {-67881, "The extended key usage extension was not marked critical."},
    {-67880, "A required certificate extension is missing."},
    {-67879, "The modify mode is not valid."},
    {-67878, "The new owner is not valid."},
    {-67877, "The index information is not valid."},
    {-67876, "The access request is not valid."},
    {-67875, "The database location is not valid."},
    {-67874, "The operator is not supported."},
    {-67873, "The number of selection predicates is not supported."},
    {-67872, "The query limits are not supported."},
    {-67871, "A missing value was detected."},
    {-67870, "The data store is open."},
    {-67869, "The database is locked."},
    {-67868, "The parsing module was not valid."},
    {-67867, "The field format was incompatible."},
    {-67866, "Too many fields were specified."},
    {-67865, "The number of record types is not supported."},
    {-67864, "The number of indexes is not supported."},
    {-67863, "The number of attributes is not supported."},
    {-67862, "The locality is not supported."},
    {-67861, "The index information is not supported."},
    {-67860, "The field format is not supported."},
    {-67859, "No field values were detected."},
    {-67858, "The CRL index was not valid."},
    {-67857, "The bundle information was not valid."},
    {-67856, "The request descriptor was not valid."},
    {-67855, "The requestor was not valid."},
    {-67854, "The validity period was not valid."},
    {-67853, "The encoding was not valid."},
    {-67852, "The tuple credentials are not valid."},
    {-67851, "The base ACLs are not valid."},
    {-67850, "The tuple group was not valid."},
    {-67849, "The service is not supported."},
    {-67848, "The address type is not supported."},
    {-67847, "The request was rejected."},
    {-67846, "The request was lost."},
    {-67845, "The trust policy had a rejected form."},
    {-67844, "No default authority was detected."},
    {-67843, "The certificate was not trusted."},
    {-67842, "Multiple values are not supported."},
    {-67841, "The tuple was not valid."},
    {-67840, "The stop-on policy was not valid."},
    {-67839, "The response vector was not valid."},
    {-67838, "The request inputs are not valid."},
    {-67837, "The trust policy reason was not valid."},
    {-67836, "The time specified was not valid."},
    {-67835, "The policy identifiers are not valid."},
    {-67834, "The index was not valid."},
    {-67833, "The identifier was not valid."},
    {-67832, "The ID was not valid."},
    {-67831, "The form type was not valid."},
    {-67830, "The CRL was not valid."},
    {-67829, "The CRL type was not valid."},
    {-67828, "The CRL encoding was not valid."},
    {-67827, "The CRL authority was not valid."},
    {-67826, "The certificate authority was not valid."},
    {-67825, "A verify action has failed."},
    {-67824, "The authority was not valid."},
    {-67823, "The action was not valid."},
    {-67822, "Insufficient credentials were detected."},
    {-67821, "The certificate was suspended."},
    {-67820, "The certificate was revoked."},
    {-67819, "The certificate is not yet valid."},
    {-67818, "An expired certificate was detected."},
    {-67817, "The certificate cannot operate."},
    {-67816, "An invalid CRL group was detected."},
    {-67815, "An invalid digest algorithm was detected."},
    {-67814, "The user is already logged in."},
    {-67813, "An invalid login name was detected."},
    {-67812, "A device verification failure has occurred."},
    {-67811, "The public key was inconsistent."},
    {-67810, "A block size mismatch occurred."},
    {-67809, "The query size is unknown."},
    {-67808, "A cryptographic verification failure has occurred."},
    {-67807, "A staged operation was not started."},
    {-67806, "A staged operation is in progress."},
    {-67805, "A wrapped key format attribute was missing."},
    {-67804, "A wrapped key format attribute was not valid."},
    {-67803, "A symmetric key format attribute was missing."},
    {-67802, "A symmetric key format attribute was not valid."},
    {-67801, "A private key format attribute was missing."},
    {-67800, "A private key format attribute was not valid."},
    {-26275, "Unable to decode the provided data."},
    {-26267, "A certificate was not signed by its proposed parent."},
    {-25320, "In dark wake, no UI possible"},
    {-25319, "The specified preferences domain is not valid."},
    {-25318, "One or more certificates required to validate this certificate cannot be found."},
    {-25317, "The contents of this item cannot be modified."},
    {-25316, "The contents of this item cannot be retrieved."},
    {-25315, "User interaction is required, but is currently not allowed."},
    {-25314, "A required component (policy module) could not be loaded. You may need to restart your computer."},
    {-25313, "A required component (certificate module) could not be loaded. You may need to restart your computer."},
    {-25312, "A required component (data storage module) could not be loaded. You may need to restart your computer."},
    {-25311, "This item specifies a key size which is too large or too small."},
    {-25310, "This keychain was created by a different version of the system software and cannot be opened."},
    {-25309, "The specified attribute could not be modified."},
    {-25308, "User interaction is not allowed."},
    {-25307, "A default keychain could not be found."},
    {-25306, "The specified item does not appear to be a valid keychain item."},
    {-25305, "Unable to search the current keychain."},
    {-25304, "The specified item is no longer valid. It may have been deleted from the keychain."},
    {-25303, "The specified attribute does not exist."},
    {-25302, "This item contains information which is too large or in a format that cannot be displayed."},
    {-25301, "There is not enough memory available to use the specified item."},
    {-25300, "The specified item could not be found in the keychain."},
    {-25299, "The specified item already exists in the keychain."},
    {-25298, "The specified callback function is not valid."},
    {-25297, "The specified callback function is already installed."},
    {-25296, "A keychain with the same name already exists."},
    {-25295, "The specified keychain is not a valid keychain file."},
    {-25294, "The specified keychain could not be found."},
    {-25293, "The user name or passphrase you entered is not correct."},
    {-25292, "This keychain cannot be modified."},
    {-25291, "No keychain is available. You may need to restart your computer."},
    {-25264, "MAC verification failed during PKCS12 import (wrong password?)"},
    {-25263, "No Trust Settings were found."},
    {-25262, "The Trust Settings Record was corrupted."},
    {-25261, "The password reference was invalid."},
    {-25260, "Passphrase is required for import/export."},
    {-25259, "An attempt was made to import multiple private keys."},
    {-25258, "Key material must be wrapped for export."},
    {-25257, "Unknown format in import."},
    {-25256, "Import/Export format unsupported."},
    {-25245, "No trust results are available."},
    {-25244, "Invalid attempt to change the owner of this item."},
    {-25243, "The specified item has no access control."},
    {-25242, "The specified trust setting is invalid."},
    {-25241, "The specified policy cannot be found."},
    {-25240, "The specified access control list is not in standard (simple) form."},
    {-20053, "OSStatus -20053"},
    {-20052, "OSStatus -20052"},
    {-9890, "Early application data rejected by peer"},
    {-9886, "ATS violation: peer certificate is not issued by trusted peer"},
    {-9885, "ATS violation: peer certificate hash algorithm is not ATS compliant"},
    {-9884, "ATS violation: peer leaf certificate hash algorithm is not ATS compliant"},
    {-9883, "ATS violation: peer key size is not ATS compliant"},
    {-9882, "ATS violation: selected ciphersuite is not ATS compliant"},
    {-9881, "ATS violation: minimum protocol version is not ATS compliant"},
    {-9880, "ATS violation"},
    {-9865, "unknown or unrecognized name"},
    {-9864, "unknown PSK identity"},
    {-9863, "certificate required"},
    {-9862, "bad OCSP response"},
    {-9861, "missing extension"},
    {-9860, "inappropriate fallback"},
    {-9859, "decode failed"},
    {-9858, "handshake failed"},
    {-9857, "decompression failed"},
    {-9856, "peer rejected unexpected message"},
    {-9855, "unsupported TLS extension"},
    {-9854, "TLS configuration failed"},
    {-9853, "network timeout triggered"},
    {-9852, "transport (socket) shutdown, e.g., TCP RST or FIN."},
    {-9851, "SNI"},
    {-9850, "weak ephemeral dh key"},
    {-9849, "unexpected (skipped) record in DTLS"},
    {-9848, "configuration error"},
    {-9847, "record overflow"},
    {-9846, "bad MAC"},
    {-9845, "decryption failure"},
    {-9844, "peer dropped connection before responding"},
    {-9843, "peer host name mismatch"},
    {-9842, "server has requested a client cert"},
    {-9841, "peer cert is valid, or was ignored if verification disabled"},
    {-9840, "no renegotiation allowed"},
    {-9839, "user canceled"},
    {-9838, "internal error"},
    {-9837, "insufficient security"},
    {-9836, "bad protocol version"},
    {-9835, "export restriction"},
    {-9834, "decryption error"},
    {-9833, "decoding error"},
    {-9832, "access denied"},
    {-9831, "unknown Cert Authority"},
    {-9830, "illegal parameter"},
    {-9829, "unknown certificate"},
    {-9828, "certificate expired"},
    {-9827, "certificate revoked"},
    {-9826, "bad unsupported cert format"},
    {-9825, "misc. bad certificate"},
    {-9824, "handshake failure"},
    {-9823, "decompression failure"},
    {-9822, "record overflow"},
    {-9821, "decryption failed"},
    {-9820, "bad MAC"},
    {-9819, "unexpected message received"},
    {-9818, "bad SSLCipherSuite"},
    {-9817, "insufficient buffer provided"},
    {-9816, "server closed session with no notification"},
    {-9815, "chain had a cert not yet valid"},
    {-9814, "chain had an expired cert"},
    {-9813, "cert chain not verified by root"},
    {-9812, "valid cert chain, untrusted root"},
    {-9811, "module attach failure"},
    {-9810, "Internal error"},
    {-9809, "underlying cryptographic error"},
    {-9808, "bad certificate format"},
    {-9807, "invalid certificate chain"},
    {-9806, "connection closed via error"},
    {-9805, "connection closed gracefully"},
    {-9804, "attempt to restore an unknown session"},
    {-9803, "I/O would block (not fatal)"},
    {-9802, "Fatal alert"},
    {-9801, "Cipher Suite negotiation failure"},
    {-9800, "SSL protocol error"},
    {-4960, "errSecCoreFoundationUnknown"},
    {-2070, "errSecInternalComponent"},
    {-909, "Bad parameter or invalid state for operation."},
    {-128, "User canceled the operation."},
    {-108, "Failed to allocate memory."},
    {-61, "Write permissions error."},
    {-50, "One or more parameters passed to a function were not valid."},
    {-49, "File already open with write permission."},
    {-36, "I/O error."},
    {-34, "The disk is full."},
    {-4, "Function or operation not implemented."},
    {0, "No error."},
    {-2147409654, "CSSMERR_TP_CERT_EXPIRED"},
    {-2147409622, "CSSMERR_TP_NOT_TRUSTED"},
    {-2147408896, "Host name mismatch"},
    {-2147408889, "Invalid Extended Key Usage for policy"},
    {-2147409651, "CSSMERR_TP_CERT_SUSPENDED"},
    {-2147408890, "Invalid Key Usage for policy"},
    {-2147408893, "Invalid BasicConstraints.CA"},
    {-2147408887, "PathLengthConstraint exceeded"},
    {-2147409652, "CSSMERR_TP_CERT_REVOKED"},
    {-2147408842, "Trust Setting: deny"},
    {-2147408894, "Basic Constraints extension required per policy, but not present"},
    {-2147408840, "Unknown critical Qualified Cert Statement ID"},
    {-2147408841, "Invalid empty SubjectName"},
    {-2147408892, "Invalid Authority Key ID"},
    {-2147409643, "CSSMERR_TP_INVALID_CERTIFICATE"},
    {-2147408895, "Non-understood extension with Critical flag true"},
    {-2147408849, "Illegal cert chain length for Code Signing"},
    {-2147408891, "Invalid Subject Key ID"},
    {-2147408888, "Invalid Subject/Authority Key ID Linkage"},
    {-2147408886, "Cert group terminated at a root cert which did not self-verify"},
};

CFStringRef SecCopyErrorMessageString(OSStatus err, void *reserved) {
    (void)reserved;
    for (size_t i = 0; i < sizeof(secErrorStrings) / sizeof(secErrorStrings[0]); i++) {
        if (secErrorStrings[i].code == (int)err) return CFStringCreateWithCString(kCFAllocatorDefault, secErrorStrings[i].msg, kCFStringEncodingUTF8);
    }
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("OSStatus %d"), (int)err);
}

CFStringRef kSecClass, kSecReturnRef, kSecReturnData, kSecReturnAttributes, kSecReturnPersistentRef;
CFStringRef kSecMatchLimit, kSecMatchLimitOne, kSecMatchLimitAll;
CFStringRef kSecClassCertificate, kSecClassKey, kSecClassIdentity, kSecClassGenericPassword, kSecClassInternetPassword;
CFStringRef kSecAttrAccount, kSecAttrService, kSecAttrLabel;
CFStringRef kSecValueRef, kSecValueData;
CFStringRef kSecAttrApplicationLabel, kSecAttrPublicKeyHash, kSecImportItemIdentity, kSecMatchPolicy;
CFStringRef kSecImportItemLabel, kSecImportItemKeyID, kSecImportItemTrust, kSecImportItemCertChain;
CFStringRef kSecImportExportPassphrase, kSecImportExportKeychain, kSecImportExportAccess;
CFStringRef kSecMatchItemList, kSecMatchSearchList;
CFStringRef kSecAttrServer, kSecAttrProtocol, kSecAttrPort, kSecAttrPath, kSecAttrSecurityDomain, kSecAttrAuthenticationType, kSecAttrAuthenticationTypeDefault, kSecAttrAuthenticationTypeHTTPBasic, kSecAttrAuthenticationTypeHTTPDigest, kSecAttrAuthenticationTypeNTLM, kSecAttrAuthenticationTypeRPA, kSecAttrAuthenticationTypeHTMLForm, kSecAttrAuthenticationTypeMSN, kSecAttrAuthenticationTypeDPA;
CFStringRef kSecAttrAccessible, kSecAttrAccessibleWhenUnlocked, kSecAttrAccessibleAfterFirstUnlock, kSecAttrAccessibleAlways, kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly, kSecAttrAccessibleWhenUnlockedThisDeviceOnly, kSecAttrAccessibleAlwaysThisDeviceOnly;
CFStringRef kSecAttrSynchronizable, kSecAttrSynchronizableAny, kSecAttrCreationDate, kSecAttrModificationDate, kSecAttrDescription, kSecAttrComment, kSecAttrCreator, kSecAttrType, kSecAttrIsInvisible, kSecAttrIsNegative, kSecAttrGeneric, kSecAttrAccess, kSecAttrAccessControl, kSecAttrAccessGroup;
CFStringRef kSecAttrKeyType, kSecAttrKeyClass, kSecAttrKeyTypeRSA, kSecAttrKeyTypeEC, kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyTypeECDSA, kSecAttrKeyTypeAES, kSecAttrKeyTypeDES, kSecAttrKeyType3DES, kSecAttrKeyTypeRC4, kSecAttrKeyTypeRC2, kSecAttrKeyTypeCAST, kSecAttrKeyTypeDSA;
CFStringRef kSecAttrKeyClassPublic, kSecAttrKeyClassPrivate, kSecAttrKeyClassSymmetric, kSecAttrKeySizeInBits, kSecAttrEffectiveKeySize, kSecAttrIsPermanent, kSecAttrApplicationTag, kSecAttrIsSensitive, kSecAttrIsExtractable;
CFStringRef kSecAttrCanEncrypt, kSecAttrCanDecrypt, kSecAttrCanDerive, kSecAttrCanSign, kSecAttrCanVerify, kSecAttrCanWrap, kSecAttrCanUnwrap;
CFStringRef kSecAttrSubject, kSecAttrIssuer, kSecAttrSerialNumber, kSecAttrSubjectKeyID, kSecAttrCertificateType, kSecAttrCertificateEncoding;
CFStringRef kSecAttrTokenID, kSecAttrTokenIDSecureEnclave, kSecAttrPRF, kSecAttrPRFHmacAlgSHA1, kSecAttrPRFHmacAlgSHA224, kSecAttrPRFHmacAlgSHA256, kSecAttrPRFHmacAlgSHA384, kSecAttrPRFHmacAlgSHA512, kSecAttrSalt, kSecAttrRounds, kSecAttrSyncViewHint;
CFStringRef kSecAttrProtocolAFP, kSecAttrProtocolAppleTalk, kSecAttrProtocolDAAP, kSecAttrProtocolEPPC, kSecAttrProtocolFTP, kSecAttrProtocolFTPAccount, kSecAttrProtocolFTPProxy, kSecAttrProtocolFTPS, kSecAttrProtocolHTTP, kSecAttrProtocolHTTPProxy, kSecAttrProtocolHTTPS, kSecAttrProtocolHTTPSProxy, kSecAttrProtocolIMAP, kSecAttrProtocolIMAPS, kSecAttrProtocolIPP, kSecAttrProtocolIRC, kSecAttrProtocolIRCS, kSecAttrProtocolLDAP, kSecAttrProtocolLDAPS, kSecAttrProtocolNNTP, kSecAttrProtocolNNTPS, kSecAttrProtocolPOP3, kSecAttrProtocolPOP3S, kSecAttrProtocolRTSP, kSecAttrProtocolRTSPProxy, kSecAttrProtocolSMB, kSecAttrProtocolSMTP, kSecAttrProtocolSOCKS, kSecAttrProtocolSSH, kSecAttrProtocolTelnet, kSecAttrProtocolTelnetS;
CFStringRef kSecValuePersistentRef, kSecUseKeychain, kSecUseDataProtectionKeychain, kSecUseItemList, kSecUseAuthenticationUI, kSecUseAuthenticationUIAllow, kSecUseAuthenticationUIFail, kSecUseAuthenticationUISkip, kSecUseNoAuthenticationUI, kSecUseAuthenticationContext, kSecUseOperationPrompt;
CFStringRef kSecMatchCaseInsensitive, kSecMatchDiacriticInsensitive, kSecMatchWidthInsensitive, kSecMatchSubjectContains, kSecMatchSubjectStartsWith, kSecMatchSubjectEndsWith, kSecMatchSubjectWholeString, kSecMatchIssuers, kSecMatchValidOnDate, kSecMatchTrustedOnly, kSecMatchEmailAddressIfPresent, kSecMatchHostOrSubdomainOfHost;
CFStringRef kSecPolicyOid, kSecPolicyName, kSecPolicyAppleSSL, kSecPolicyAppleX509Basic, kSecPolicyAppleRevocation, kSecPolicyClient, kSecPolicyRevocationFlags, kSecPolicyTeamIdentifier;
CFStringRef kSecPropertyKeyType, kSecPropertyKeyLabel, kSecPropertyKeyLocalizedLabel, kSecPropertyKeyValue;
CFStringRef kSecPropertyTypeString, kSecPropertyTypeData, kSecPropertyTypeNumber, kSecPropertyTypeArray, kSecPropertyTypeDate, kSecPropertyTypeURL, kSecPropertyTypeSection, kSecPropertyTypeTitle, kSecPropertyTypeSuccess, kSecPropertyTypeWarning, kSecPropertyTypeError;
CFStringRef kSecOIDCommonName, kSecOIDCountryName, kSecOIDLocalityName, kSecOIDStateProvinceName, kSecOIDOrganizationName, kSecOIDOrganizationalUnitName, kSecOIDSerialNumber, kSecOIDEmailAddress;
CFStringRef kSecTrustEvaluationDate, kSecTrustExtendedValidation, kSecTrustOrganizationName, kSecTrustResultValue, kSecTrustResultDetails, kSecTrustRevocationChecked, kSecTrustRevocationValidUntilDate, kSecTrustCertificateTransparency, kSecTrustCertificateTransparencyWhiteList, kSecTrustQCStatements, kSecTrustQWACValidation;
CFStringRef kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA224, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA384, kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA512;
CFStringRef kSecKeyAlgorithmRSASignatureMessagePSSSHA1, kSecKeyAlgorithmRSASignatureMessagePSSSHA224, kSecKeyAlgorithmRSASignatureMessagePSSSHA256, kSecKeyAlgorithmRSASignatureMessagePSSSHA384, kSecKeyAlgorithmRSASignatureMessagePSSSHA512;
CFStringRef kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA224, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA384, kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA512;
CFStringRef kSecKeyAlgorithmECDSASignatureMessageX962SHA1, kSecKeyAlgorithmECDSASignatureMessageX962SHA224, kSecKeyAlgorithmECDSASignatureMessageX962SHA256, kSecKeyAlgorithmECDSASignatureMessageX962SHA384, kSecKeyAlgorithmECDSASignatureMessageX962SHA512;
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962SHA1, kSecKeyAlgorithmECDSASignatureDigestX962SHA224, kSecKeyAlgorithmECDSASignatureDigestX962SHA256, kSecKeyAlgorithmECDSASignatureDigestX962SHA384, kSecKeyAlgorithmECDSASignatureDigestX962SHA512;
CFStringRef kSecKeyAlgorithmRSAEncryptionPKCS1, kSecKeyAlgorithmRSAEncryptionOAEPSHA1, kSecKeyAlgorithmRSAEncryptionOAEPSHA224, kSecKeyAlgorithmRSAEncryptionOAEPSHA256, kSecKeyAlgorithmRSAEncryptionOAEPSHA384, kSecKeyAlgorithmRSAEncryptionOAEPSHA512;
CFStringRef kSecKeyAlgorithmRSASignatureRaw, kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw;
CFStringRef kSecKeyAlgorithmRSASignatureDigestPSSSHA1, kSecKeyAlgorithmRSASignatureDigestPSSSHA224, kSecKeyAlgorithmRSASignatureDigestPSSSHA256, kSecKeyAlgorithmRSASignatureDigestPSSSHA384, kSecKeyAlgorithmRSASignatureDigestPSSSHA512;
CFStringRef kSecKeyAlgorithmECDSASignatureDigestX962, kSecKeyAlgorithmECDSASignatureDigestRFC4754, kSecKeyAlgorithmECDSASignatureRFC4754;
CFStringRef kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA1, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA224, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA256, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA384, kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA512;
CFStringRef kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA1, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA224, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA384, kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA512;
CFStringRef kSecKeyAlgorithmRSAEncryptionRaw;
CFStringRef kSecKeyAlgorithmRSAEncryptionOAEPSHA1AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA224AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA384AESGCM, kSecKeyAlgorithmRSAEncryptionOAEPSHA512AESGCM;
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardX963SHA1AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionStandardX963SHA512AESGCM;
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorX963SHA1AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorX963SHA512AESGCM;
CFStringRef kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA512AESGCM;
CFStringRef kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA224AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA256AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA384AESGCM, kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA512AESGCM;
CFStringRef kSecKeyAlgorithmECDHKeyExchangeStandard, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA1, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA224, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA384, kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA512;
CFStringRef kSecKeyAlgorithmECDHKeyExchangeCofactor, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA1, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA224, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA256, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA384, kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA512;
CFStringRef kSecKeyKeyExchangeParameterRequestedSize, kSecKeyKeyExchangeParameterSharedInfo;

static CFStringRef CS(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

CFStringRef kSecACLAuthorizationAny, kSecACLAuthorizationLogin, kSecACLAuthorizationGenKey, kSecACLAuthorizationDelete, kSecACLAuthorizationExportWrapped, kSecACLAuthorizationExportClear, kSecACLAuthorizationImportWrapped, kSecACLAuthorizationImportClear, kSecACLAuthorizationSign, kSecACLAuthorizationEncrypt, kSecACLAuthorizationDecrypt, kSecACLAuthorizationMAC, kSecACLAuthorizationDerive, kSecACLAuthorizationKeychainCreate, kSecACLAuthorizationKeychainDelete, kSecACLAuthorizationKeychainItemRead, kSecACLAuthorizationKeychainItemInsert, kSecACLAuthorizationKeychainItemModify, kSecACLAuthorizationKeychainItemDelete, kSecACLAuthorizationChangeACL, kSecACLAuthorizationChangeOwner, kSecACLAuthorizationPartitionID, kSecACLAuthorizationIntegrity;

__attribute__((constructor)) static void sec_init_constants(void) {
    kSecACLAuthorizationAny = CS("ACLAuthorizationAny");
    kSecACLAuthorizationLogin = CS("ACLAuthorizationLogin");
    kSecACLAuthorizationGenKey = CS("ACLAuthorizationGenKey");
    kSecACLAuthorizationDelete = CS("ACLAuthorizationDelete");
    kSecACLAuthorizationExportWrapped = CS("ACLAuthorizationExportWrapped");
    kSecACLAuthorizationExportClear = CS("ACLAuthorizationExportClear");
    kSecACLAuthorizationImportWrapped = CS("ACLAuthorizationImportWrapped");
    kSecACLAuthorizationImportClear = CS("ACLAuthorizationImportClear");
    kSecACLAuthorizationSign = CS("ACLAuthorizationSign");
    kSecACLAuthorizationEncrypt = CS("ACLAuthorizationEncrypt");
    kSecACLAuthorizationDecrypt = CS("ACLAuthorizationDecrypt");
    kSecACLAuthorizationMAC = CS("ACLAuthorizationMAC");
    kSecACLAuthorizationDerive = CS("ACLAuthorizationDerive");
    kSecACLAuthorizationKeychainCreate = CS("ACLAuthorizationKeychainCreate");
    kSecACLAuthorizationKeychainDelete = CS("ACLAuthorizationKeychainDelete");
    kSecACLAuthorizationKeychainItemRead = CS("ACLAuthorizationKeychainItemRead");
    kSecACLAuthorizationKeychainItemInsert = CS("ACLAuthorizationKeychainItemInsert");
    kSecACLAuthorizationKeychainItemModify = CS("ACLAuthorizationKeychainItemModify");
    kSecACLAuthorizationKeychainItemDelete = CS("ACLAuthorizationKeychainItemDelete");
    kSecACLAuthorizationChangeACL = CS("ACLAuthorizationChangeACL");
    kSecACLAuthorizationChangeOwner = CS("ACLAuthorizationChangeOwner");
    kSecACLAuthorizationPartitionID = CS("ACLAuthorizationPartitionID");
    kSecACLAuthorizationIntegrity = CS("ACLAuthorizationIntegrity");
    kSecClass = CS("class");
    kSecReturnRef = CS("r_Ref");
    kSecReturnData = CS("r_Data");
    kSecReturnAttributes = CS("r_Attributes");
    kSecReturnPersistentRef = CS("r_PersistentRef");
    kSecMatchLimit = CS("m_Limit");
    kSecMatchLimitOne = CS("m_LimitOne");
    kSecMatchLimitAll = CS("m_LimitAll");
    kSecMatchItemList = CS("m_ItemList");
    kSecMatchSearchList = CS("m_SearchList");
    kSecClassCertificate = CS("cert");
    kSecClassKey = CS("keys");
    kSecClassIdentity = CS("idnt");
    kSecClassGenericPassword = CS("genp");
    kSecClassInternetPassword = CS("inet");
    kSecAttrAccount = CS("acct");
    kSecAttrService = CS("svce");
    kSecAttrLabel = CS("labl");
    kSecAttrServer = CS("srvr");
    kSecAttrProtocol = CS("ptcl");
    kSecAttrPort = CS("port");
    kSecAttrPath = CS("path");
    kSecAttrSecurityDomain = CS("sdmn");
    kSecAttrAuthenticationType = CS("atyp");
    kSecAttrAuthenticationTypeDefault = CS("dflt");
    kSecAttrAuthenticationTypeHTTPBasic = CS("http");
    kSecAttrAuthenticationTypeHTTPDigest = CS("httd");
    kSecAttrAuthenticationTypeNTLM = CS("ntlm");
    kSecAttrAuthenticationTypeRPA = CS("rpaa");
    kSecAttrAuthenticationTypeHTMLForm = CS("form");
    kSecAttrAuthenticationTypeMSN = CS("msna");
    kSecAttrAuthenticationTypeDPA = CS("dpaa");
    kSecAttrAccessible = CS("pdmn");
    kSecAttrAccessibleWhenUnlocked = CS("ak");
    kSecAttrAccessibleAfterFirstUnlock = CS("ck");
    kSecAttrAccessibleAlways = CS("dk");
    kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly = CS("akpu");
    kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly = CS("cku");
    kSecAttrAccessibleWhenUnlockedThisDeviceOnly = CS("aku");
    kSecAttrAccessibleAlwaysThisDeviceOnly = CS("dku");
    kSecAttrSynchronizable = CS("sync");
    kSecAttrSynchronizableAny = CS("syna");
    kSecAttrCreationDate = CS("cdat");
    kSecAttrModificationDate = CS("mdat");
    kSecAttrDescription = CS("desc");
    kSecAttrComment = CS("icmt");
    kSecAttrCreator = CS("crtr");
    kSecAttrType = CS("type");
    kSecAttrIsInvisible = CS("invi");
    kSecAttrIsNegative = CS("nega");
    kSecAttrGeneric = CS("gena");
    kSecAttrAccess = CS("acls");
    kSecAttrAccessControl = CS("accc");
    kSecAttrAccessGroup = CS("agrp");
    kSecValueRef = CS("v_Ref");
    kSecValueData = CS("v_Data");
    kSecValuePersistentRef = CS("v_PersistentRef");
    kSecAttrApplicationLabel = CS("klbl");
    kSecAttrPublicKeyHash = CS("pkhh");
    kSecImportItemIdentity = CS("identity");
    kSecImportItemLabel = CS("label");
    kSecImportItemKeyID = CS("keyid");
    kSecImportItemTrust = CS("trust");
    kSecImportItemCertChain = CS("chain");
    kSecImportExportPassphrase = CS("passphrase");
    kSecImportExportKeychain = CS("keychain");
    kSecImportExportAccess = CS("access");
    kSecMatchPolicy = CS("m_Policy");
    kSecAttrKeyType = CS("type");
    kSecAttrKeyClass = CS("kcls");
    kSecAttrKeyTypeRSA = CS("42");
    kSecAttrKeyTypeEC = CS("73");
    kSecAttrKeyTypeECSECPrimeRandom = CS("73");
    kSecAttrKeyTypeECDSA = CS("73");
    kSecAttrKeyTypeAES = CS("2147483649");
    kSecAttrKeyTypeDES = CS("14");
    kSecAttrKeyType3DES = CS("17");
    kSecAttrKeyTypeRC4 = CS("25");
    kSecAttrKeyTypeRC2 = CS("23");
    kSecAttrKeyTypeCAST = CS("56");
    kSecAttrKeyTypeDSA = CS("43");
    kSecAttrKeyClassPublic = CS("0");
    kSecAttrKeyClassPrivate = CS("1");
    kSecAttrKeyClassSymmetric = CS("2");
    kSecAttrKeySizeInBits = CS("bsiz");
    kSecAttrEffectiveKeySize = CS("esiz");
    kSecAttrIsPermanent = CS("perm");
    kSecAttrApplicationTag = CS("atag");
    kSecAttrIsSensitive = CS("sens");
    kSecAttrIsExtractable = CS("extr");
    kSecAttrCanEncrypt = CS("encr");
    kSecAttrCanDecrypt = CS("decr");
    kSecAttrCanDerive = CS("drve");
    kSecAttrCanSign = CS("sign");
    kSecAttrCanVerify = CS("vrfy");
    kSecAttrCanWrap = CS("wrap");
    kSecAttrCanUnwrap = CS("unwp");
    kSecAttrSubject = CS("subj");
    kSecAttrIssuer = CS("issr");
    kSecAttrSerialNumber = CS("slnr");
    kSecAttrSubjectKeyID = CS("skid");
    kSecAttrCertificateType = CS("ctyp");
    kSecAttrCertificateEncoding = CS("cenc");
    kSecAttrTokenID = CS("tkid");
    kSecAttrTokenIDSecureEnclave = CS("com.apple.setoken");
    kSecAttrPRF = CS("prf");
    kSecAttrPRFHmacAlgSHA1 = CS("hsha1");
    kSecAttrPRFHmacAlgSHA224 = CS("hsha224");
    kSecAttrPRFHmacAlgSHA256 = CS("hsha256");
    kSecAttrPRFHmacAlgSHA384 = CS("hsha384");
    kSecAttrPRFHmacAlgSHA512 = CS("hsha512");
    kSecAttrSalt = CS("salt");
    kSecAttrRounds = CS("rounds");
    kSecAttrSyncViewHint = CS("vwht");
    kSecAttrProtocolAFP = CS("afp ");
    kSecAttrProtocolAppleTalk = CS("atlk");
    kSecAttrProtocolDAAP = CS("daap");
    kSecAttrProtocolEPPC = CS("eppc");
    kSecAttrProtocolFTP = CS("ftp ");
    kSecAttrProtocolFTPAccount = CS("ftpa");
    kSecAttrProtocolFTPProxy = CS("ftpx");
    kSecAttrProtocolFTPS = CS("ftps");
    kSecAttrProtocolHTTP = CS("http");
    kSecAttrProtocolHTTPProxy = CS("htpx");
    kSecAttrProtocolHTTPS = CS("htps");
    kSecAttrProtocolHTTPSProxy = CS("htsx");
    kSecAttrProtocolIMAP = CS("imap");
    kSecAttrProtocolIMAPS = CS("imps");
    kSecAttrProtocolIPP = CS("ipp ");
    kSecAttrProtocolIRC = CS("irc ");
    kSecAttrProtocolIRCS = CS("ircs");
    kSecAttrProtocolLDAP = CS("ldap");
    kSecAttrProtocolLDAPS = CS("ldps");
    kSecAttrProtocolNNTP = CS("nntp");
    kSecAttrProtocolNNTPS = CS("ntps");
    kSecAttrProtocolPOP3 = CS("pop3");
    kSecAttrProtocolPOP3S = CS("pops");
    kSecAttrProtocolRTSP = CS("rtsp");
    kSecAttrProtocolRTSPProxy = CS("rtsx");
    kSecAttrProtocolSMB = CS("smb ");
    kSecAttrProtocolSMTP = CS("smtp");
    kSecAttrProtocolSOCKS = CS("sox ");
    kSecAttrProtocolSSH = CS("ssh ");
    kSecAttrProtocolTelnet = CS("teln");
    kSecAttrProtocolTelnetS = CS("tels");
    kSecUseKeychain = CS("u_Keychain");
    kSecUseDataProtectionKeychain = CS("nleg");
    kSecUseItemList = CS("u_ItemList");
    kSecUseAuthenticationUI = CS("u_AuthUI");
    kSecUseAuthenticationUIAllow = CS("u_AuthUIA");
    kSecUseAuthenticationUIFail = CS("u_AuthUIF");
    kSecUseAuthenticationUISkip = CS("u_AuthUIS");
    kSecUseNoAuthenticationUI = CS("u_NoAuthUI");
    kSecUseAuthenticationContext = CS("u_AuthCtx");
    kSecUseOperationPrompt = CS("u_OpPrompt");
    kSecMatchCaseInsensitive = CS("m_CaseInsensitive");
    kSecMatchDiacriticInsensitive = CS("m_DiacriticInsensitive");
    kSecMatchWidthInsensitive = CS("m_WidthInsensitive");
    kSecMatchSubjectContains = CS("m_SubjectContains");
    kSecMatchSubjectStartsWith = CS("m_SubjectStartsWith");
    kSecMatchSubjectEndsWith = CS("m_SubjectEndsWith");
    kSecMatchSubjectWholeString = CS("m_SubjectWholeString");
    kSecMatchIssuers = CS("m_Issuers");
    kSecMatchValidOnDate = CS("m_ValidOnDate");
    kSecMatchTrustedOnly = CS("m_TrustedOnly");
    kSecMatchEmailAddressIfPresent = CS("m_EmailAddressIfPresent");
    kSecMatchHostOrSubdomainOfHost = CS("m_HostOrSubdomainOfHost");
    kSecPolicyOid = CS("SecPolicyOid");
    kSecPolicyName = CS("SecPolicyName");
    kSecPolicyAppleSSL = CS("1.2.840.113635.100.1.3");
    kSecPolicyAppleX509Basic = CS("1.2.840.113635.100.1.2");
    kSecPolicyAppleRevocation = CS("1.2.840.113635.100.1.21");
    kSecPolicyClient = CS("SecPolicyClient");
    kSecPolicyRevocationFlags = CS("SecPolicyRevocationFlags");
    kSecPolicyTeamIdentifier = CS("SecPolicyTeamIdentifier");
    kSecPropertyKeyType = CS("type");
    kSecPropertyKeyLabel = CS("label");
    kSecPropertyKeyLocalizedLabel = CS("localized label");
    kSecPropertyKeyValue = CS("value");
    kSecPropertyTypeString = CS("string");
    kSecPropertyTypeData = CS("data");
    kSecPropertyTypeNumber = CS("number");
    kSecPropertyTypeArray = CS("array");
    kSecPropertyTypeDate = CS("date");
    kSecPropertyTypeURL = CS("url");
    kSecPropertyTypeSection = CS("section");
    kSecPropertyTypeTitle = CS("title");
    kSecPropertyTypeSuccess = CS("success");
    kSecPropertyTypeWarning = CS("warning");
    kSecPropertyTypeError = CS("error");
    kSecTrustEvaluationDate = CS("TrustEvaluationDate");
    kSecTrustExtendedValidation = CS("TrustExtendedValidation");
    kSecTrustOrganizationName = CS("Organization");
    kSecTrustResultValue = CS("TrustResultValue");
    kSecTrustResultDetails = CS("TrustResultDetails");
    kSecTrustRevocationChecked = CS("TrustRevocationChecked");
    kSecTrustRevocationValidUntilDate = CS("TrustExpirationDate");
    kSecTrustCertificateTransparency = CS("TrustCertificateTransparency");
    kSecTrustCertificateTransparencyWhiteList = CS("TrustCertificateTransparencyWhiteList");
    kSecTrustQCStatements = CS("TrustQCStatements");
    kSecTrustQWACValidation = CS("TrustQWACValidation");
    kSecOIDCommonName = CS("2.5.4.3");
    kSecOIDCountryName = CS("2.5.4.6");
    kSecOIDLocalityName = CS("2.5.4.7");
    kSecOIDStateProvinceName = CS("2.5.4.8");
    kSecOIDOrganizationName = CS("2.5.4.10");
    kSecOIDOrganizationalUnitName = CS("2.5.4.11");
    kSecOIDSerialNumber = CS("2.5.4.5");
    kSecOIDEmailAddress = CS("1.2.840.113549.1.9.1");
    kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA1 = CS("algid:sign:RSA:message-PKCS1v15:SHA1");
    kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA224 = CS("algid:sign:RSA:message-PKCS1v15:SHA224");
    kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA256 = CS("algid:sign:RSA:message-PKCS1v15:SHA256");
    kSecKeyAlgorithmRSASignatureMessagePSSSHA1 = CS("algid:sign:RSA:message-PSS:SHA1:SHA1:20");
    kSecKeyAlgorithmRSASignatureMessagePSSSHA224 = CS("algid:sign:RSA:message-PSS:SHA224:SHA224:24");
    kSecKeyAlgorithmRSASignatureMessagePSSSHA256 = CS("algid:sign:RSA:message-PSS:SHA256:SHA256:32");
    kSecKeyAlgorithmRSASignatureMessagePSSSHA384 = CS("algid:sign:RSA:message-PSS:SHA384:SHA384:48");
    kSecKeyAlgorithmRSASignatureMessagePSSSHA512 = CS("algid:sign:RSA:message-PSS:SHA512:SHA512:64");
    kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA384 = CS("algid:sign:RSA:message-PKCS1v15:SHA384");
    kSecKeyAlgorithmRSASignatureMessagePKCS1v15SHA512 = CS("algid:sign:RSA:message-PKCS1v15:SHA512");
    kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA1 = CS("algid:sign:RSA:digest-PKCS1v15:SHA1");
    kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA224 = CS("algid:sign:RSA:digest-PKCS1v15:SHA224");
    kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA256 = CS("algid:sign:RSA:digest-PKCS1v15:SHA256");
    kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA384 = CS("algid:sign:RSA:digest-PKCS1v15:SHA384");
    kSecKeyAlgorithmRSASignatureDigestPKCS1v15SHA512 = CS("algid:sign:RSA:digest-PKCS1v15:SHA512");
    kSecKeyAlgorithmECDSASignatureMessageX962SHA1 = CS("algid:sign:ECDSA:message-X962:SHA1");
    kSecKeyAlgorithmECDSASignatureMessageX962SHA224 = CS("algid:sign:ECDSA:message-X962:SHA224");
    kSecKeyAlgorithmECDSASignatureMessageX962SHA256 = CS("algid:sign:ECDSA:message-X962:SHA256");
    kSecKeyAlgorithmECDSASignatureMessageX962SHA384 = CS("algid:sign:ECDSA:message-X962:SHA384");
    kSecKeyAlgorithmECDSASignatureMessageX962SHA512 = CS("algid:sign:ECDSA:message-X962:SHA512");
    kSecKeyAlgorithmECDSASignatureDigestX962SHA1 = CS("algid:sign:ECDSA:digest-X962:SHA1");
    kSecKeyAlgorithmECDSASignatureDigestX962SHA224 = CS("algid:sign:ECDSA:digest-X962:SHA224");
    kSecKeyAlgorithmECDSASignatureDigestX962SHA256 = CS("algid:sign:ECDSA:digest-X962:SHA256");
    kSecKeyAlgorithmECDSASignatureDigestX962SHA384 = CS("algid:sign:ECDSA:digest-X962:SHA384");
    kSecKeyAlgorithmECDSASignatureDigestX962SHA512 = CS("algid:sign:ECDSA:digest-X962:SHA512");
    kSecKeyAlgorithmRSAEncryptionPKCS1 = CS("algid:encrypt:RSA:PKCS1");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA1 = CS("algid:encrypt:RSA:OAEP:SHA1");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA224 = CS("algid:encrypt:RSA:OAEP:SHA224");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA256 = CS("algid:encrypt:RSA:OAEP:SHA256");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA384 = CS("algid:encrypt:RSA:OAEP:SHA384");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA512 = CS("algid:encrypt:RSA:OAEP:SHA512");
    kSecKeyAlgorithmRSASignatureRaw = CS("algid:sign:RSA:raw");
    kSecKeyAlgorithmRSASignatureDigestPKCS1v15Raw = CS("algid:sign:RSA:digest-PKCS1v15");
    kSecKeyAlgorithmRSASignatureDigestPSSSHA1 = CS("algid:sign:RSA:digest-PSS:SHA1:SHA1:20");
    kSecKeyAlgorithmRSASignatureDigestPSSSHA224 = CS("algid:sign:RSA:digest-PSS:SHA224:SHA224:28");
    kSecKeyAlgorithmRSASignatureDigestPSSSHA256 = CS("algid:sign:RSA:digest-PSS:SHA256:SHA256:32");
    kSecKeyAlgorithmRSASignatureDigestPSSSHA384 = CS("algid:sign:RSA:digest-PSS:SHA384:SHA384:48");
    kSecKeyAlgorithmRSASignatureDigestPSSSHA512 = CS("algid:sign:RSA:digest-PSS:SHA512:SHA512:64");
    kSecKeyAlgorithmECDSASignatureDigestX962 = CS("algid:sign:ECDSA:digest-X962");
    kSecKeyAlgorithmECDSASignatureDigestRFC4754 = CS("algid:sign:ECDSA:digest-RFC4754");
    kSecKeyAlgorithmECDSASignatureRFC4754 = CS("algid:sign:ECDSA:RFC4754");
    kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA1 = CS("algid:sign:ECDSA:digest-RFC4754:SHA1");
    kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA224 = CS("algid:sign:ECDSA:digest-RFC4754:SHA224");
    kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA256 = CS("algid:sign:ECDSA:digest-RFC4754:SHA256");
    kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA384 = CS("algid:sign:ECDSA:digest-RFC4754:SHA384");
    kSecKeyAlgorithmECDSASignatureDigestRFC4754SHA512 = CS("algid:sign:ECDSA:digest-RFC4754:SHA512");
    kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA1 = CS("algid:sign:ECDSA:message-RFC4754:SHA1");
    kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA224 = CS("algid:sign:ECDSA:message-RFC4754:SHA224");
    kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA256 = CS("algid:sign:ECDSA:message-RFC4754:SHA256");
    kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA384 = CS("algid:sign:ECDSA:message-RFC4754:SHA384");
    kSecKeyAlgorithmECDSASignatureMessageRFC4754SHA512 = CS("algid:sign:ECDSA:message-RFC4754:SHA512");
    kSecKeyAlgorithmRSAEncryptionRaw = CS("algid:encrypt:RSA:raw");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA1AESGCM = CS("algid:encrypt:RSA:OAEP:SHA1:AESGCM");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA224AESGCM = CS("algid:encrypt:RSA:OAEP:SHA224:AESGCM");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA256AESGCM = CS("algid:encrypt:RSA:OAEP:SHA256:AESGCM");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA384AESGCM = CS("algid:encrypt:RSA:OAEP:SHA384:AESGCM");
    kSecKeyAlgorithmRSAEncryptionOAEPSHA512AESGCM = CS("algid:encrypt:RSA:OAEP:SHA512:AESGCM");
    kSecKeyAlgorithmECIESEncryptionStandardX963SHA1AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA1:AESGCM");
    kSecKeyAlgorithmECIESEncryptionStandardX963SHA224AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA224:AESGCM");
    kSecKeyAlgorithmECIESEncryptionStandardX963SHA256AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA256:AESGCM");
    kSecKeyAlgorithmECIESEncryptionStandardX963SHA384AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA384:AESGCM");
    kSecKeyAlgorithmECIESEncryptionStandardX963SHA512AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA512:AESGCM");
    kSecKeyAlgorithmECIESEncryptionCofactorX963SHA1AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA1:AESGCM");
    kSecKeyAlgorithmECIESEncryptionCofactorX963SHA224AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA224:AESGCM");
    kSecKeyAlgorithmECIESEncryptionCofactorX963SHA256AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA256:AESGCM");
    kSecKeyAlgorithmECIESEncryptionCofactorX963SHA384AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA384:AESGCM");
    kSecKeyAlgorithmECIESEncryptionCofactorX963SHA512AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA512:AESGCM");
    kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA224AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA224:AESGCM-KDFIV");
    kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA256AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA256:AESGCM-KDFIV");
    kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA384AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA384:AESGCM-KDFIV");
    kSecKeyAlgorithmECIESEncryptionStandardVariableIVX963SHA512AESGCM = CS("algid:encrypt:ECIES:ECDH:KDFX963:SHA512:AESGCM-KDFIV");
    kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA224AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA224:AESGCM-KDFIV");
    kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA256AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA256:AESGCM-KDFIV");
    kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA384AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA384:AESGCM-KDFIV");
    kSecKeyAlgorithmECIESEncryptionCofactorVariableIVX963SHA512AESGCM = CS("algid:encrypt:ECIES:ECDHC:KDFX963:SHA512:AESGCM-KDFIV");
    kSecKeyAlgorithmECDHKeyExchangeStandard = CS("algid:keyexchange:ECDH");
    kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA1 = CS("algid:keyexchange:ECDH:KDFX963:SHA1");
    kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA224 = CS("algid:keyexchange:ECDH:KDFX963:SHA224");
    kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA256 = CS("algid:keyexchange:ECDH:KDFX963:SHA256");
    kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA384 = CS("algid:keyexchange:ECDH:KDFX963:SHA384");
    kSecKeyAlgorithmECDHKeyExchangeStandardX963SHA512 = CS("algid:keyexchange:ECDH:KDFX963:SHA512");
    kSecKeyAlgorithmECDHKeyExchangeCofactor = CS("algid:keyexchange:ECDHC");
    kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA1 = CS("algid:keyexchange:ECDHC:KDFX963:SHA1");
    kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA224 = CS("algid:keyexchange:ECDHC:KDFX963:SHA224");
    kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA256 = CS("algid:keyexchange:ECDHC:KDFX963:SHA256");
    kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA384 = CS("algid:keyexchange:ECDHC:KDFX963:SHA384");
    kSecKeyAlgorithmECDHKeyExchangeCofactorX963SHA512 = CS("algid:keyexchange:ECDHC:KDFX963:SHA512");
    kSecKeyKeyExchangeParameterRequestedSize = CS("requestedSize");
    kSecKeyKeyExchangeParameterSharedInfo = CS("sharedInfo");
}


CFDataRef SecRandomCopyData(SecRandomRef rnd, size_t count) {
    CFMutableDataRef d = CFDataCreateMutable(kCFAllocatorDefault, (CFIndex)count);
    if (!d) return NULL;
    if (count) {
        CFDataSetLength(d, (CFIndex)count);
        uint8_t *p = CFDataGetMutableBytePtr(d);
        if (!p || SecRandomCopyBytes(rnd, count, p) != 0) { CFRelease(d); return NULL; }
    }
    return d;
}

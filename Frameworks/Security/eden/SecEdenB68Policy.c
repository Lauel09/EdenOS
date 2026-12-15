// SPDX-License-Identifier: MPL-2.0
/* B68: kSecPolicyCheck* option keys missing from eden. Values are host-pinned
 * by tools/tests/B68-probe.host.txt (two identical host runs). */
#include "SecEden.h"
#include "Security.h"
#include "B68PolicyChecks.h"

#define X(n) CFStringRef kSecPolicyCheck##n;
B68_CHECKS(X)
#undef X

static CFStringRef PCS(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }
__attribute__((constructor)) static void sec_policy_checks_init(void) {
    kSecPolicyCheckAnchorApple = PCS("AnchorApple");
    kSecPolicyCheckAnchorSHA256 = PCS("AnchorSHA256");
    kSecPolicyCheckAnchorTrusted = PCS("AnchorTrusted");
    kSecPolicyCheckBasicCertificateProcessing = PCS("BasicCertificateProcessing");
    kSecPolicyCheckBasicConstraints = PCS("BasicConstraints");
    kSecPolicyCheckBasicConstraintsCA = PCS("BasicConstraintsCA");
    kSecPolicyCheckBasicConstraintsPathLen = PCS("BasicConstraintsPathLen");
    kSecPolicyCheckBlackListedKey = PCS("BlackListedKey");
    kSecPolicyCheckBlackListedLeaf = PCS("BlackListedLeaf");
    kSecPolicyCheckCAspkiSHA256 = PCS("CAspkiSHA256");
    kSecPolicyCheckCertificatePolicy = PCS("CertificatePolicy");
    kSecPolicyCheckChainLength = PCS("ChainLength");
    kSecPolicyCheckCriticalExtensions = PCS("CriticalExtensions");
    kSecPolicyCheckCTRequired = PCS("CTRequired");
    kSecPolicyCheckDuplicateExtension = PCS("DuplicateExtension");
    kSecPolicyCheckEAPTrustedServerNames = PCS("EAPTrustedServerNames");
    kSecPolicyCheckEmail = PCS("Email");
    kSecPolicyCheckEmailProtectionEKU = PCS("EmailProtectionEKU");
    kSecPolicyCheckExtendedKeyUsage = PCS("ExtendedKeyUsage");
    kSecPolicyCheckExtendedValidation = PCS("ExtendedValidation");
    kSecPolicyCheckGrayListedKey = PCS("GrayListedKey");
    kSecPolicyCheckGrayListedLeaf = PCS("GrayListedLeaf");
    kSecPolicyCheckIdLinkage = PCS("IdLinkage");
    kSecPolicyCheckIntermediateCountry = PCS("IntermediateCountry");
    kSecPolicyCheckIntermediateEKU = PCS("IntermediateEKU");
    kSecPolicyCheckIntermediateMarkerOid = PCS("IntermediateMarkerOid");
    kSecPolicyCheckIntermediateMarkerOidWithoutValueCheck = PCS("IntermediateMarkerOidWithoutValueCheck");
    kSecPolicyCheckIntermediateOrganization = PCS("IntermediateOrganization");
    kSecPolicyCheckIntermediateSPKISHA256 = PCS("IntermediateSPKISHA256");
    kSecPolicyCheckIssuerCommonName = PCS("IssuerCommonName");
    kSecPolicyCheckIssuerCommonNamePrefix = PCS("IssuerCommonNamePrefix");
    kSecPolicyCheckIssuerNameConstraints = PCS("IssuerNameConstraints");
    kSecPolicyCheckIssuerPolicyConstraints = PCS("IssuerPolicyConstraints");
    kSecPolicyCheckKeySize = PCS("KeySize");
    kSecPolicyCheckKeyUsage = PCS("KeyUsage");
    kSecPolicyCheckLeafMarkerOid = PCS("LeafMarkerOid");
    kSecPolicyCheckLeafMarkerOidWithoutValueCheck = PCS("LeafMarkerOidWithoutValueCheck");
    kSecPolicyCheckLeafMarkersProdAndQA = PCS("LeafMarkersProdAndQA");
    kSecPolicyCheckLeafSPKISHA256 = PCS("LeafSPKISHA256");
    kSecPolicyCheckMarkRepresentation = PCS("MarkRepresentation");
    kSecPolicyCheckMissingIntermediate = PCS("MissingIntermediate");
    kSecPolicyCheckNameConstraints = PCS("NameConstraints");
    kSecPolicyCheckNonEmptySubject = PCS("NonEmptySubject");
    kSecPolicyCheckNoNetworkAccess = PCS("NoNetworkAccess");
    kSecPolicyCheckNonTlsCTRequired = PCS("NonTlsCTRequired");
    kSecPolicyCheckNotCA = PCS("NotCA");
    kSecPolicyCheckNotValidBefore = PCS("NotValidBefore");
    kSecPolicyCheckOtherTrustValidityPeriod = PCS("OtherTrustValidityPeriod");
    kSecPolicyCheckPinningRequired = PCS("PinningRequired");
    kSecPolicyCheckPolicyConstraints = PCS("PolicyConstraints");
    kSecPolicyCheckQWAC = PCS("QWAC");
    kSecPolicyCheckRevocation = PCS("Revocation");
    kSecPolicyCheckRevocationAny = PCS("AnyRevocationMethod");
    kSecPolicyCheckRevocationCRL = PCS("CRL");
    kSecPolicyCheckRevocationDbIgnored = PCS("RevocationDbIgnored");
    kSecPolicyCheckRevocationIfTrusted = PCS("RevocationIfTrusted");
    kSecPolicyCheckRevocationOCSP = PCS("OCSP");
    kSecPolicyCheckRevocationOnline = PCS("RevocationOnline");
    kSecPolicyCheckRevocationResponseRequired = PCS("RevocationResponseRequired");
    kSecPolicyCheckRootMarkerOid = PCS("RootMarkerOid");
    kSecPolicyCheckServerAuthEKU = PCS("ServerAuthEKU");
    kSecPolicyCheckSignatureHashAlgorithms = PCS("SignatureHashAlgorithms");
    kSecPolicyCheckSinglePurposeChainEKU = PCS("SinglePurposeChainEKU");
    kSecPolicyCheckSSLHostname = PCS("SSLHostname");
    kSecPolicyCheckSubjectCommonName = PCS("SubjectCommonName");
    kSecPolicyCheckSubjectCommonNamePrefix = PCS("SubjectCommonNamePrefix");
    kSecPolicyCheckSubjectCommonNameTEST = PCS("SubjectCommonNameTEST");
    kSecPolicyCheckSubjectOrganization = PCS("SubjectOrganization");
    kSecPolicyCheckSubjectOrganizationalUnit = PCS("SubjectOrganizationalUnit");
    kSecPolicyCheckSystemTrustedCTRequired = PCS("SystemTrustedCTRequired");
    kSecPolicyCheckSystemTrustedWeakHash = PCS("SystemTrustedWeakHash");
    kSecPolicyCheckSystemTrustedWeakKey = PCS("SystemTrustedWeakKey");
    kSecPolicyCheckSystemTrustValidityPeriod = PCS("SystemTrustValidityPeriod");
    kSecPolicyCheckTemporalValidity = PCS("TemporalValidity");
    kSecPolicyCheckUnparseableExtension = PCS("UnparseableExtension");
    kSecPolicyCheckURI = PCS("URI");
    kSecPolicyCheckUsageConstraints = PCS("UsageConstraints");
    kSecPolicyCheckValidityPeriodMaximums = PCS("ValidityPeriodMaximums");
    kSecPolicyCheckValidLeaf = PCS("ValidLeaf");
    kSecPolicyCheckValidRoot = PCS("ValidRoot");
    kSecPolicyCheckWeakKeySize = PCS("WeakKeySize");
    kSecPolicyCheckWeakSignature = PCS("WeakSignature");
}

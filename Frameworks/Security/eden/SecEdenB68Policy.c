// SPDX-License-Identifier: MPL-2.0
/* B68: kSecPolicyCheck* option keys missing from eden. Values are host-pinned
 * by tools/tests/B68-probe.host.txt (two identical host runs). */
#include "SecEden.h"
#include "Security.h"
#include "B68PolicyChecks.h"

/* Compile-time CFSTR constants: Security may be initialized by dyld before
 * CoreFoundation's constructor in a dependency cycle. */
CFStringRef kSecPolicyCheckAnchorApple = CFSTR("AnchorApple");
CFStringRef kSecPolicyCheckAnchorSHA256 = CFSTR("AnchorSHA256");
CFStringRef kSecPolicyCheckAnchorTrusted = CFSTR("AnchorTrusted");
CFStringRef kSecPolicyCheckBasicCertificateProcessing = CFSTR("BasicCertificateProcessing");
CFStringRef kSecPolicyCheckBasicConstraints = CFSTR("BasicConstraints");
CFStringRef kSecPolicyCheckBasicConstraintsCA = CFSTR("BasicConstraintsCA");
CFStringRef kSecPolicyCheckBasicConstraintsPathLen = CFSTR("BasicConstraintsPathLen");
CFStringRef kSecPolicyCheckBlackListedKey = CFSTR("BlackListedKey");
CFStringRef kSecPolicyCheckBlackListedLeaf = CFSTR("BlackListedLeaf");
CFStringRef kSecPolicyCheckCAspkiSHA256 = CFSTR("CAspkiSHA256");
CFStringRef kSecPolicyCheckCertificatePolicy = CFSTR("CertificatePolicy");
CFStringRef kSecPolicyCheckChainLength = CFSTR("ChainLength");
CFStringRef kSecPolicyCheckCriticalExtensions = CFSTR("CriticalExtensions");
CFStringRef kSecPolicyCheckCTRequired = CFSTR("CTRequired");
CFStringRef kSecPolicyCheckDuplicateExtension = CFSTR("DuplicateExtension");
CFStringRef kSecPolicyCheckEAPTrustedServerNames = CFSTR("EAPTrustedServerNames");
CFStringRef kSecPolicyCheckEmail = CFSTR("Email");
CFStringRef kSecPolicyCheckEmailProtectionEKU = CFSTR("EmailProtectionEKU");
CFStringRef kSecPolicyCheckExtendedKeyUsage = CFSTR("ExtendedKeyUsage");
CFStringRef kSecPolicyCheckExtendedValidation = CFSTR("ExtendedValidation");
CFStringRef kSecPolicyCheckGrayListedKey = CFSTR("GrayListedKey");
CFStringRef kSecPolicyCheckGrayListedLeaf = CFSTR("GrayListedLeaf");
CFStringRef kSecPolicyCheckIdLinkage = CFSTR("IdLinkage");
CFStringRef kSecPolicyCheckIntermediateCountry = CFSTR("IntermediateCountry");
CFStringRef kSecPolicyCheckIntermediateEKU = CFSTR("IntermediateEKU");
CFStringRef kSecPolicyCheckIntermediateMarkerOid = CFSTR("IntermediateMarkerOid");
CFStringRef kSecPolicyCheckIntermediateMarkerOidWithoutValueCheck = CFSTR("IntermediateMarkerOidWithoutValueCheck");
CFStringRef kSecPolicyCheckIntermediateOrganization = CFSTR("IntermediateOrganization");
CFStringRef kSecPolicyCheckIntermediateSPKISHA256 = CFSTR("IntermediateSPKISHA256");
CFStringRef kSecPolicyCheckIssuerCommonName = CFSTR("IssuerCommonName");
CFStringRef kSecPolicyCheckIssuerCommonNamePrefix = CFSTR("IssuerCommonNamePrefix");
CFStringRef kSecPolicyCheckIssuerNameConstraints = CFSTR("IssuerNameConstraints");
CFStringRef kSecPolicyCheckIssuerPolicyConstraints = CFSTR("IssuerPolicyConstraints");
CFStringRef kSecPolicyCheckKeySize = CFSTR("KeySize");
CFStringRef kSecPolicyCheckKeyUsage = CFSTR("KeyUsage");
CFStringRef kSecPolicyCheckLeafMarkerOid = CFSTR("LeafMarkerOid");
CFStringRef kSecPolicyCheckLeafMarkerOidWithoutValueCheck = CFSTR("LeafMarkerOidWithoutValueCheck");
CFStringRef kSecPolicyCheckLeafMarkersProdAndQA = CFSTR("LeafMarkersProdAndQA");
CFStringRef kSecPolicyCheckLeafSPKISHA256 = CFSTR("LeafSPKISHA256");
CFStringRef kSecPolicyCheckMarkRepresentation = CFSTR("MarkRepresentation");
CFStringRef kSecPolicyCheckMissingIntermediate = CFSTR("MissingIntermediate");
CFStringRef kSecPolicyCheckNameConstraints = CFSTR("NameConstraints");
CFStringRef kSecPolicyCheckNonEmptySubject = CFSTR("NonEmptySubject");
CFStringRef kSecPolicyCheckNoNetworkAccess = CFSTR("NoNetworkAccess");
CFStringRef kSecPolicyCheckNonTlsCTRequired = CFSTR("NonTlsCTRequired");
CFStringRef kSecPolicyCheckNotCA = CFSTR("NotCA");
CFStringRef kSecPolicyCheckNotValidBefore = CFSTR("NotValidBefore");
CFStringRef kSecPolicyCheckOtherTrustValidityPeriod = CFSTR("OtherTrustValidityPeriod");
CFStringRef kSecPolicyCheckPinningRequired = CFSTR("PinningRequired");
CFStringRef kSecPolicyCheckPolicyConstraints = CFSTR("PolicyConstraints");
CFStringRef kSecPolicyCheckQWAC = CFSTR("QWAC");
CFStringRef kSecPolicyCheckRevocation = CFSTR("Revocation");
CFStringRef kSecPolicyCheckRevocationAny = CFSTR("AnyRevocationMethod");
CFStringRef kSecPolicyCheckRevocationCRL = CFSTR("CRL");
CFStringRef kSecPolicyCheckRevocationDbIgnored = CFSTR("RevocationDbIgnored");
CFStringRef kSecPolicyCheckRevocationIfTrusted = CFSTR("RevocationIfTrusted");
CFStringRef kSecPolicyCheckRevocationOCSP = CFSTR("OCSP");
CFStringRef kSecPolicyCheckRevocationOnline = CFSTR("RevocationOnline");
CFStringRef kSecPolicyCheckRevocationResponseRequired = CFSTR("RevocationResponseRequired");
CFStringRef kSecPolicyCheckRootMarkerOid = CFSTR("RootMarkerOid");
CFStringRef kSecPolicyCheckServerAuthEKU = CFSTR("ServerAuthEKU");
CFStringRef kSecPolicyCheckSignatureHashAlgorithms = CFSTR("SignatureHashAlgorithms");
CFStringRef kSecPolicyCheckSinglePurposeChainEKU = CFSTR("SinglePurposeChainEKU");
CFStringRef kSecPolicyCheckSSLHostname = CFSTR("SSLHostname");
CFStringRef kSecPolicyCheckSubjectCommonName = CFSTR("SubjectCommonName");
CFStringRef kSecPolicyCheckSubjectCommonNamePrefix = CFSTR("SubjectCommonNamePrefix");
CFStringRef kSecPolicyCheckSubjectCommonNameTEST = CFSTR("SubjectCommonNameTEST");
CFStringRef kSecPolicyCheckSubjectOrganization = CFSTR("SubjectOrganization");
CFStringRef kSecPolicyCheckSubjectOrganizationalUnit = CFSTR("SubjectOrganizationalUnit");
CFStringRef kSecPolicyCheckSystemTrustedCTRequired = CFSTR("SystemTrustedCTRequired");
CFStringRef kSecPolicyCheckSystemTrustedWeakHash = CFSTR("SystemTrustedWeakHash");
CFStringRef kSecPolicyCheckSystemTrustedWeakKey = CFSTR("SystemTrustedWeakKey");
CFStringRef kSecPolicyCheckSystemTrustValidityPeriod = CFSTR("SystemTrustValidityPeriod");
CFStringRef kSecPolicyCheckTemporalValidity = CFSTR("TemporalValidity");
CFStringRef kSecPolicyCheckUnparseableExtension = CFSTR("UnparseableExtension");
CFStringRef kSecPolicyCheckURI = CFSTR("URI");
CFStringRef kSecPolicyCheckUsageConstraints = CFSTR("UsageConstraints");
CFStringRef kSecPolicyCheckValidityPeriodMaximums = CFSTR("ValidityPeriodMaximums");
CFStringRef kSecPolicyCheckValidLeaf = CFSTR("ValidLeaf");
CFStringRef kSecPolicyCheckValidRoot = CFSTR("ValidRoot");
CFStringRef kSecPolicyCheckWeakKeySize = CFSTR("WeakKeySize");
CFStringRef kSecPolicyCheckWeakSignature = CFSTR("WeakSignature");

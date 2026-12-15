// SPDX-License-Identifier: MPL-2.0
// B70: ASN.1 structural templates exported by Security as data. Values are
// host-pinned facts dumped by tools/tests/B70-probe (two identical host runs);
// the graph mirrors the APSL libsecurity_asn1 sources in this tree.
#include "SecEden.h"
#include "Security.h"

#define B70_T(n) const SecAsn1Template n[]
#define B70_A(n) static const SecAsn1Template n[]

extern const SecAsn1Template kSecAsn1AccessDescriptionTemplate[];
extern const SecAsn1Template kSecAsn1AlgorithmIDTemplate[];
extern const SecAsn1Template kSecAsn1AttributeTemplate[];
extern const SecAsn1Template kSecAsn1AuthorityInfoAccessTemplate[];
extern const SecAsn1Template kSecAsn1AuthorityKeyIdTemplate[];
extern const SecAsn1Template kSecAsn1BasicConstraintsTemplate[];
extern const SecAsn1Template kSecAsn1CRLDistributionPointsTemplate[];
extern const SecAsn1Template kSecAsn1CertExtensionTemplate[];
extern const SecAsn1Template kSecAsn1CertPoliciesTemplate[];
extern const SecAsn1Template kSecAsn1DHAlgorithmIdentifierX942Template[];
extern const SecAsn1Template kSecAsn1DHDomainParamsX942Template[];
extern const SecAsn1Template kSecAsn1DHParameterBlockTemplate[];
extern const SecAsn1Template kSecAsn1DHParameterTemplate[];
extern const SecAsn1Template kSecAsn1DHPrivateKeyPKCS8Template[];
extern const SecAsn1Template kSecAsn1DHPrivateKeyTemplate[];
extern const SecAsn1Template kSecAsn1DHPublicKeyX509Template[];
extern const SecAsn1Template kSecAsn1DHValidationParamsTemplate[];
extern const SecAsn1Template kSecAsn1DSAAlgParamsBSAFETemplate[];
extern const SecAsn1Template kSecAsn1DSAAlgParamsTemplate[];
extern const SecAsn1Template kSecAsn1DSAAlgorithmIdBSAFETemplate[];
extern const SecAsn1Template kSecAsn1DSAAlgorithmIdX509Template[];
extern const SecAsn1Template kSecAsn1DSAPrivateKeyBSAFETemplate[];
extern const SecAsn1Template kSecAsn1DSAPrivateKeyOctsTemplate[];
extern const SecAsn1Template kSecAsn1DSAPrivateKeyOpensslTemplate[];
extern const SecAsn1Template kSecAsn1DSAPrivateKeyPKCS8Template[];
extern const SecAsn1Template kSecAsn1DSAPublicKeyBSAFETemplate[];
extern const SecAsn1Template kSecAsn1DSAPublicKeyX509Template[];
extern const SecAsn1Template kSecAsn1DSASignatureTemplate[];
extern const SecAsn1Template kSecAsn1DigestInfoTemplate[];
extern const SecAsn1Template kSecAsn1DistPointFullNameTemplate[];
extern const SecAsn1Template kSecAsn1DistributionPointTemplate[];
extern const SecAsn1Template kSecAsn1ECDSAPrivateKeyInfoTemplate[];
extern const SecAsn1Template kSecAsn1EncryptedPrivateKeyInfoTemplate[];
extern const SecAsn1Template kSecAsn1GenNameOtherNameTemplate[];
extern const SecAsn1Template kSecAsn1IssuingDistributionPointTemplate[];
extern const SecAsn1Template kSecAsn1NameConstraintsTemplate[];
extern const SecAsn1Template kSecAsn1OCSPBasicResponseTemplate[];
extern const SecAsn1Template kSecAsn1OCSPCertIDTemplate[];
extern const SecAsn1Template kSecAsn1OCSPCertStatusGoodTemplate[];
extern const SecAsn1Template kSecAsn1OCSPCertStatusRevokedTemplate[];
extern const SecAsn1Template kSecAsn1OCSPCertStatusUnknownTemplate[];
extern const SecAsn1Template kSecAsn1OCSPDRepliesTemplate[];
extern const SecAsn1Template kSecAsn1OCSPDReplyTemplate[];
extern const SecAsn1Template kSecAsn1OCSPDRequestTemplate[];
extern const SecAsn1Template kSecAsn1OCSPDRequestsTemplate[];
extern const SecAsn1Template kSecAsn1OCSPRequestTemplate[];
extern const SecAsn1Template kSecAsn1OCSPResponderIDAsKeyTemplate[];
extern const SecAsn1Template kSecAsn1OCSPResponderIDAsNameTemplate[];
extern const SecAsn1Template kSecAsn1OCSPResponseBytesTemplate[];
extern const SecAsn1Template kSecAsn1OCSPResponseDataTemplate[];
extern const SecAsn1Template kSecAsn1OCSPResponseTemplate[];
extern const SecAsn1Template kSecAsn1OCSPRevokedInfoTemplate[];
extern const SecAsn1Template kSecAsn1OCSPSignatureTemplate[];
extern const SecAsn1Template kSecAsn1OCSPSingleResponseTemplate[];
extern const SecAsn1Template kSecAsn1OtherNameTemplate[];
extern const SecAsn1Template kSecAsn1PolicyConstraintsTemplate[];
extern const SecAsn1Template kSecAsn1PolicyInformationTemplate[];
extern const SecAsn1Template kSecAsn1PolicyMappingsTemplate[];
extern const SecAsn1Template kSecAsn1PolicyQualifierTemplate[];
extern const SecAsn1Template kSecAsn1PrivateKeyInfoTemplate[];
extern const SecAsn1Template kSecAsn1QC_StatementTemplate[];
extern const SecAsn1Template kSecAsn1QC_StatementsTemplate[];
extern const SecAsn1Template kSecAsn1RSAPrivateKeyPKCS1Template[];
extern const SecAsn1Template kSecAsn1RSAPublicKeyPKCS1Template[];
extern const SecAsn1Template kSecAsn1SemanticsInformationTemplate[];
extern const SecAsn1Template kSecAsn1SequenceOfCertExtensionTemplate[];
extern const SecAsn1Template kSecAsn1SetOfAttributeTemplate[];
extern const SecAsn1Template kSecAsn1SignedCertOrCRLTemplate[];
extern const SecAsn1Template kSecAsn1SubjectPublicKeyInfoTemplate[];

B70_A(b70_anon_0);
B70_A(b70_anon_1);
B70_A(b70_anon_2);
B70_A(b70_anon_3);
B70_A(b70_anon_4);
B70_A(b70_anon_5);
B70_A(b70_anon_6);
B70_A(b70_anon_7);
B70_A(b70_anon_8);
B70_A(b70_anon_9);
B70_A(b70_anon_10);
B70_A(b70_anon_11);
B70_A(b70_anon_12);
B70_A(b70_anon_13);
B70_A(b70_anon_14);
B70_A(b70_anon_15);
B70_A(b70_anon_16);

B70_A(b70_anon_0) = {
    { 0x800002, 0, NULL, 16 },
};

B70_A(b70_anon_1) = {
    { 0x10, 0, NULL, 32 },
    { 0x6, 0, NULL, 0 },
    { 0x400, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_A(b70_anon_2) = {
    { 0x101, 0, NULL, 16 },
};

B70_A(b70_anon_3) = {
    { 0x103, 0, NULL, 16 },
};

B70_A(b70_anon_4) = {
    { 0x2010, 0, b70_anon_14, 0 },
};

B70_A(b70_anon_5) = {
    { 0x1000, 0, &kSecAsn1BooleanTemplate, 0 },
};

B70_A(b70_anon_6) = {
    { 0x41000, 0, &kSecAsn1OctetStringTemplate, 0 },
};

B70_A(b70_anon_7) = {
    { 0x1000, 0, b70_anon_15, 0 },
};

B70_A(b70_anon_8) = {
    { 0x2010, 0, b70_anon_15, 0 },
};

B70_A(b70_anon_9) = {
    { 0x1000, 0, &kSecAsn1IntegerTemplate, 0 },
};

B70_A(b70_anon_10) = {
    { 0x1000, 0, &kSecAsn1OCSPResponseBytesTemplate, 0 },
};

B70_A(b70_anon_11) = {
    { 0x1000, 0, b70_anon_16, 0 },
};

B70_A(b70_anon_12) = {
    { 0x1000, 0, &kSecAsn1GeneralizedTimeTemplate, 0 },
};

B70_A(b70_anon_13) = {
    { 0x10, 0, NULL, 32 },
    { 0x6, 0, NULL, 0 },
    { 0x6, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_A(b70_anon_14) = {
    { 0x10, 0, NULL, 40 },
    { 0x10, 0, &kSecAsn1SequenceOfAnyTemplate, 0 },
    { 0x2, 8, NULL, 0 },
    { 0x102, 24, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_A(b70_anon_15) = {
    { 0x40016, 0, NULL, 16 },
};

B70_A(b70_anon_16) = {
    { 0xa, 0, NULL, 16 },
};

B70_T(kSecAsn1AccessDescriptionTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x6, 0, NULL, 0 },
    { 0x400, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1AlgorithmIDTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x6, 0, NULL, 0 },
    { 0x500, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1AttributeTemplate) = {
    { 0x10, 0, NULL, 24 },
    { 0x6, 0, NULL, 0 },
    { 0x2011, 16, &kSecAsn1AnyTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1AuthorityInfoAccessTemplate) = {
    { 0x2010, 0, &kSecAsn1AccessDescriptionTemplate, 8 },
};

B70_T(kSecAsn1AuthorityKeyIdTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x1180, 0, &kSecAsn1OctetStringTemplate, 0 },
    { 0x1a1, 8, &kSecAsn1SequenceOfAnyTemplate, 0 },
    { 0x182, 16, b70_anon_0, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1BasicConstraintsTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x101, 0, NULL, 0 },
    { 0x102, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1CRLDistributionPointsTemplate) = {
    { 0x2010, 0, &kSecAsn1DistributionPointTemplate, 0 },
};

B70_T(kSecAsn1CertExtensionTemplate) = {
    { 0x10, 0, NULL, 48 },
    { 0x6, 0, NULL, 0 },
    { 0x101, 16, NULL, 0 },
    { 0x4, 32, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1CertPoliciesTemplate) = {
    { 0x2010, 0, &kSecAsn1PolicyInformationTemplate, 0 },
};

B70_T(kSecAsn1DHAlgorithmIdentifierX942Template) = {
    { 0x10, 0, NULL, 88 },
    { 0x6, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1DHDomainParamsX942Template, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DHDomainParamsX942Template) = {
    { 0x10, 0, NULL, 72 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0x2, 32, NULL, 0 },
    { 0x102, 48, NULL, 0 },
    { 0x1100, 64, &kSecAsn1DHValidationParamsTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DHParameterBlockTemplate) = {
    { 0x10, 0, NULL, 64 },
    { 0x6, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1DHParameterTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DHParameterTemplate) = {
    { 0x10, 0, NULL, 48 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0x102, 32, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DHPrivateKeyPKCS8Template) = {
    { 0x10, 0, NULL, 128 },
    { 0x2, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1DHAlgorithmIdentifierX942Template, 0 },
    { 0x4, 104, NULL, 0 },
    { 0x1a0, 120, &kSecAsn1SetOfAttributeTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DHPrivateKeyTemplate) = {
    { 0x10, 0, NULL, 80 },
    { 0x6, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1DHParameterTemplate, 0 },
    { 0x2, 64, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DHPublicKeyX509Template) = {
    { 0x10, 0, NULL, 104 },
    { 0x800, 0, &kSecAsn1DHAlgorithmIdentifierX942Template, 0 },
    { 0x3, 88, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DHValidationParamsTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x3, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAAlgParamsBSAFETemplate) = {
    { 0x10, 0, NULL, 64 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0x2, 32, NULL, 0 },
    { 0x2, 48, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAAlgParamsTemplate) = {
    { 0x10, 0, NULL, 48 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0x2, 32, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAAlgorithmIdBSAFETemplate) = {
    { 0x10, 0, NULL, 80 },
    { 0x6, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1DSAAlgParamsBSAFETemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAAlgorithmIdX509Template) = {
    { 0x10, 0, NULL, 24 },
    { 0x6, 0, NULL, 0 },
    { 0x1100, 16, &kSecAsn1DSAAlgParamsTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAPrivateKeyBSAFETemplate) = {
    { 0x10, 0, NULL, 112 },
    { 0x2, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1DSAAlgorithmIdBSAFETemplate, 0 },
    { 0x4, 96, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAPrivateKeyOctsTemplate) = {
    { 0x10, 0, NULL, 16 },
    { 0x2, 0, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAPrivateKeyOpensslTemplate) = {
    { 0x10, 0, NULL, 96 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0x2, 32, NULL, 0 },
    { 0x2, 48, NULL, 0 },
    { 0x2, 64, NULL, 0 },
    { 0x2, 80, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAPrivateKeyPKCS8Template) = {
    { 0x10, 0, NULL, 64 },
    { 0x2, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1DSAAlgorithmIdX509Template, 0 },
    { 0x4, 40, NULL, 0 },
    { 0x1a0, 56, &kSecAsn1SetOfAttributeTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAPublicKeyBSAFETemplate) = {
    { 0x10, 0, NULL, 96 },
    { 0x800, 0, &kSecAsn1DSAAlgorithmIdBSAFETemplate, 0 },
    { 0x3, 80, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSAPublicKeyX509Template) = {
    { 0x10, 0, NULL, 40 },
    { 0x800, 0, &kSecAsn1DSAAlgorithmIdX509Template, 0 },
    { 0x3, 24, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DSASignatureTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DigestInfoTemplate) = {
    { 0x10, 0, NULL, 48 },
    { 0x800, 0, &kSecAsn1AlgorithmIDTemplate, 0 },
    { 0x4, 32, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1DistPointFullNameTemplate) = {
    { 0xa0, 0, &kSecAsn1SequenceOfAnyTemplate, 0 },
};

B70_T(kSecAsn1DistributionPointTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x3a0, 0, &kSecAsn1PointerToAnyTemplate, 0 },
    { 0x181, 8, &kSecAsn1BitStringTemplate, 0 },
    { 0x1a2, 24, &kSecAsn1SequenceOfAnyTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1ECDSAPrivateKeyInfoTemplate) = {
    { 0x10, 0, NULL, 64 },
    { 0x2, 0, NULL, 0 },
    { 0x4, 16, NULL, 0 },
    { 0x3a0, 32, &kSecAsn1ObjectIDTemplate, 0 },
    { 0x3a1, 48, &kSecAsn1BitStringTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1EncryptedPrivateKeyInfoTemplate) = {
    { 0x10, 0, NULL, 48 },
    { 0x800, 0, &kSecAsn1AlgorithmIDTemplate, 0 },
    { 0x4, 32, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1GenNameOtherNameTemplate) = {
    { 0xa0, 0, b70_anon_1, 32 },
};

B70_T(kSecAsn1IssuingDistributionPointTemplate) = {
    { 0x10, 0, NULL, 40 },
    { 0x3a0, 0, &kSecAsn1PointerToAnyTemplate, 0 },
    { 0x1181, 8, b70_anon_2, 0 },
    { 0x1182, 16, b70_anon_2, 0 },
    { 0x1183, 24, b70_anon_3, 0 },
    { 0x1184, 32, b70_anon_2, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1NameConstraintsTemplate) = {
    { 0x10, 0, NULL, 16 },
    { 0x3a0, 0, b70_anon_4, 0 },
    { 0x3a1, 8, b70_anon_4, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPBasicResponseTemplate) = {
    { 0x10, 0, NULL, 72 },
    { 0x400, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1AlgorithmIDTemplate, 0 },
    { 0x3, 48, NULL, 0 },
    { 0x3a0, 64, &kSecAsn1SequenceOfAnyTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPCertIDTemplate) = {
    { 0x10, 0, NULL, 80 },
    { 0x800, 0, &kSecAsn1AlgorithmIDTemplate, 0 },
    { 0x4, 32, NULL, 0 },
    { 0x4, 48, NULL, 0 },
    { 0x800002, 64, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPCertStatusGoodTemplate) = {
    { 0x1080, 0, &kSecAsn1NullTemplate, 0 },
};

B70_T(kSecAsn1OCSPCertStatusRevokedTemplate) = {
    { 0x10a1, 0, &kSecAsn1OCSPRevokedInfoTemplate, 0 },
};

B70_T(kSecAsn1OCSPCertStatusUnknownTemplate) = {
    { 0x82, 0, &kSecAsn1NullTemplate, 0 },
};

B70_T(kSecAsn1OCSPDRepliesTemplate) = {
    { 0x10, 0, NULL, 24 },
    { 0x2, 0, NULL, 0 },
    { 0x2010, 16, &kSecAsn1OCSPDReplyTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPDReplyTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x400, 0, NULL, 0 },
    { 0x400, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPDRequestTemplate) = {
    { 0x10, 0, NULL, 56 },
    { 0x3a0, 0, b70_anon_5, 0 },
    { 0x3a1, 8, b70_anon_5, 0 },
    { 0x4, 16, NULL, 0 },
    { 0x3a2, 32, b70_anon_6, 0 },
    { 0x3a3, 40, b70_anon_7, 0 },
    { 0x3a4, 48, b70_anon_8, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPDRequestsTemplate) = {
    { 0x10, 0, NULL, 24 },
    { 0x2, 0, NULL, 0 },
    { 0x2010, 16, &kSecAsn1OCSPDRequestTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPRequestTemplate) = {
    { 0x10, 0, NULL, 88 },
    { 0x800, 0, &kSecAsn1OCSPCertIDTemplate, 0 },
    { 0x3a0, 80, &kSecAsn1SequenceOfCertExtensionTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPResponderIDAsKeyTemplate) = {
    { 0x2a2, 0, &kSecAsn1OctetStringTemplate, 0 },
};

B70_T(kSecAsn1OCSPResponderIDAsNameTemplate) = {
    { 0x2a1, 0, &kSecAsn1AnyTemplate, 0 },
};

B70_T(kSecAsn1OCSPResponseBytesTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x6, 0, NULL, 0 },
    { 0x4, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPResponseDataTemplate) = {
    { 0x10, 0, NULL, 56 },
    { 0x3a0, 0, b70_anon_9, 0 },
    { 0x400, 8, &kSecAsn1AnyTemplate, 0 },
    { 0x18, 24, NULL, 0 },
    { 0x2010, 40, &kSecAsn1OCSPSingleResponseTemplate, 0 },
    { 0x3a1, 48, &kSecAsn1SequenceOfCertExtensionTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPResponseTemplate) = {
    { 0x10, 0, NULL, 24 },
    { 0xa, 0, NULL, 0 },
    { 0x3a0, 16, b70_anon_10, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPRevokedInfoTemplate) = {
    { 0x10, 0, NULL, 24 },
    { 0x18, 0, NULL, 0 },
    { 0x3a0, 16, b70_anon_11, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPSignatureTemplate) = {
    { 0x10, 0, NULL, 56 },
    { 0x800, 0, &kSecAsn1AlgorithmIDTemplate, 0 },
    { 0x3, 32, NULL, 0 },
    { 0x3a0, 48, &kSecAsn1SequenceOfAnyTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OCSPSingleResponseTemplate) = {
    { 0x10, 0, NULL, 128 },
    { 0x800, 0, &kSecAsn1OCSPCertIDTemplate, 0 },
    { 0x400, 80, &kSecAsn1AnyTemplate, 0 },
    { 0x18, 96, NULL, 0 },
    { 0x3a0, 112, b70_anon_12, 0 },
    { 0x3a1, 120, &kSecAsn1SequenceOfCertExtensionTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1OtherNameTemplate) = {
    { 0xa0, 0, &kSecAsn1AnyTemplate, 24 },
};

B70_T(kSecAsn1PolicyConstraintsTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x180, 0, &kSecAsn1IntegerTemplate, 0 },
    { 0x181, 16, &kSecAsn1IntegerTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1PolicyInformationTemplate) = {
    { 0x10, 0, NULL, 24 },
    { 0x6, 0, NULL, 0 },
    { 0x2110, 16, &kSecAsn1PolicyQualifierTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1PolicyMappingsTemplate) = {
    { 0x2010, 0, b70_anon_13, 0 },
};

B70_T(kSecAsn1PolicyQualifierTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x6, 0, NULL, 0 },
    { 0x400, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1PrivateKeyInfoTemplate) = {
    { 0x10, 0, NULL, 72 },
    { 0x2, 0, NULL, 0 },
    { 0x800, 16, &kSecAsn1AlgorithmIDTemplate, 0 },
    { 0x4, 48, NULL, 0 },
    { 0x1a0, 64, &kSecAsn1SetOfAttributeTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1QC_StatementTemplate) = {
    { 0x10, 0, NULL, 32 },
    { 0x6, 0, NULL, 0 },
    { 0x500, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1QC_StatementsTemplate) = {
    { 0x2010, 0, &kSecAsn1QC_StatementTemplate, 8 },
};

B70_T(kSecAsn1RSAPrivateKeyPKCS1Template) = {
    { 0x10, 0, NULL, 144 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0x2, 32, NULL, 0 },
    { 0x2, 48, NULL, 0 },
    { 0x2, 64, NULL, 0 },
    { 0x2, 80, NULL, 0 },
    { 0x2, 96, NULL, 0 },
    { 0x2, 112, NULL, 0 },
    { 0x2, 128, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1RSAPublicKeyPKCS1Template) = {
    { 0x10, 0, NULL, 32 },
    { 0x2, 0, NULL, 0 },
    { 0x2, 16, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1SemanticsInformationTemplate) = {
    { 0x10, 0, NULL, 16 },
    { 0x1100, 0, &kSecAsn1ObjectIDTemplate, 0 },
    { 0x1100, 8, &kSecAsn1SequenceOfAnyTemplate, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1SequenceOfCertExtensionTemplate) = {
    { 0x2010, 0, &kSecAsn1CertExtensionTemplate, 0 },
};

B70_T(kSecAsn1SetOfAttributeTemplate) = {
    { 0x2011, 0, &kSecAsn1AttributeTemplate, 0 },
};

B70_T(kSecAsn1SignedCertOrCRLTemplate) = {
    { 0x10, 0, NULL, 48 },
    { 0x400, 0, NULL, 0 },
    { 0x400, 16, NULL, 0 },
    { 0x3, 32, NULL, 0 },
    { 0, 0, NULL, 0 },
};

B70_T(kSecAsn1SubjectPublicKeyInfoTemplate) = {
    { 0x10, 0, NULL, 48 },
    { 0x800, 0, &kSecAsn1AlgorithmIDTemplate, 0 },
    { 0x3, 32, NULL, 0 },
    { 0, 0, NULL, 0 },
};


/* SPDX-License-Identifier: MPL-2.0 */
/* B70: ASN.1 structural templates exported by Security but not declared in
 * the SDK header; host-pinned by tools/tests/B70-probe. Templates whose graph
 * reaches a DYNAMIC chooser are excluded (see Docs/compat/B70.md). */
#ifndef B70_ASN1_TEMPLATES_H
#define B70_ASN1_TEMPLATES_H
#include <Security/Security.h>

#define B70_TEMPLATE_LIST(X) \
    X(kSecAsn1AccessDescriptionTemplate) \
    X(kSecAsn1AlgorithmIDTemplate) \
    X(kSecAsn1AttributeTemplate) \
    X(kSecAsn1AuthorityInfoAccessTemplate) \
    X(kSecAsn1AuthorityKeyIdTemplate) \
    X(kSecAsn1BasicConstraintsTemplate) \
    X(kSecAsn1CRLDistributionPointsTemplate) \
    X(kSecAsn1CertExtensionTemplate) \
    X(kSecAsn1CertPoliciesTemplate) \
    X(kSecAsn1DHAlgorithmIdentifierX942Template) \
    X(kSecAsn1DHDomainParamsX942Template) \
    X(kSecAsn1DHParameterBlockTemplate) \
    X(kSecAsn1DHParameterTemplate) \
    X(kSecAsn1DHPrivateKeyPKCS8Template) \
    X(kSecAsn1DHPrivateKeyTemplate) \
    X(kSecAsn1DHPublicKeyX509Template) \
    X(kSecAsn1DHValidationParamsTemplate) \
    X(kSecAsn1DSAAlgParamsBSAFETemplate) \
    X(kSecAsn1DSAAlgParamsTemplate) \
    X(kSecAsn1DSAAlgorithmIdBSAFETemplate) \
    X(kSecAsn1DSAAlgorithmIdX509Template) \
    X(kSecAsn1DSAPrivateKeyBSAFETemplate) \
    X(kSecAsn1DSAPrivateKeyOctsTemplate) \
    X(kSecAsn1DSAPrivateKeyOpensslTemplate) \
    X(kSecAsn1DSAPrivateKeyPKCS8Template) \
    X(kSecAsn1DSAPublicKeyBSAFETemplate) \
    X(kSecAsn1DSAPublicKeyX509Template) \
    X(kSecAsn1DSASignatureTemplate) \
    X(kSecAsn1DigestInfoTemplate) \
    X(kSecAsn1DistPointFullNameTemplate) \
    X(kSecAsn1DistributionPointTemplate) \
    X(kSecAsn1ECDSAPrivateKeyInfoTemplate) \
    X(kSecAsn1EncryptedPrivateKeyInfoTemplate) \
    X(kSecAsn1GenNameOtherNameTemplate) \
    X(kSecAsn1IssuingDistributionPointTemplate) \
    X(kSecAsn1NameConstraintsTemplate) \
    X(kSecAsn1OCSPBasicResponseTemplate) \
    X(kSecAsn1OCSPCertIDTemplate) \
    X(kSecAsn1OCSPCertStatusGoodTemplate) \
    X(kSecAsn1OCSPCertStatusRevokedTemplate) \
    X(kSecAsn1OCSPCertStatusUnknownTemplate) \
    X(kSecAsn1OCSPDRepliesTemplate) \
    X(kSecAsn1OCSPDReplyTemplate) \
    X(kSecAsn1OCSPDRequestTemplate) \
    X(kSecAsn1OCSPDRequestsTemplate) \
    X(kSecAsn1OCSPRequestTemplate) \
    X(kSecAsn1OCSPResponderIDAsKeyTemplate) \
    X(kSecAsn1OCSPResponderIDAsNameTemplate) \
    X(kSecAsn1OCSPResponseBytesTemplate) \
    X(kSecAsn1OCSPResponseDataTemplate) \
    X(kSecAsn1OCSPResponseTemplate) \
    X(kSecAsn1OCSPRevokedInfoTemplate) \
    X(kSecAsn1OCSPSignatureTemplate) \
    X(kSecAsn1OCSPSingleResponseTemplate) \
    X(kSecAsn1OtherNameTemplate) \
    X(kSecAsn1PolicyConstraintsTemplate) \
    X(kSecAsn1PolicyInformationTemplate) \
    X(kSecAsn1PolicyMappingsTemplate) \
    X(kSecAsn1PolicyQualifierTemplate) \
    X(kSecAsn1PrivateKeyInfoTemplate) \
    X(kSecAsn1QC_StatementTemplate) \
    X(kSecAsn1QC_StatementsTemplate) \
    X(kSecAsn1RSAPrivateKeyPKCS1Template) \
    X(kSecAsn1RSAPublicKeyPKCS1Template) \
    X(kSecAsn1SemanticsInformationTemplate) \
    X(kSecAsn1SequenceOfCertExtensionTemplate) \
    X(kSecAsn1SetOfAttributeTemplate) \
    X(kSecAsn1SignedCertOrCRLTemplate) \
    X(kSecAsn1SubjectPublicKeyInfoTemplate)

#define B70_TEMPLATE_DECL(n) extern const SecAsn1Template n[];
B70_TEMPLATE_LIST(B70_TEMPLATE_DECL)
#undef B70_TEMPLATE_DECL

#endif

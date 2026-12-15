// SPDX-License-Identifier: MPL-2.0
/* B66: public Security data constants missing from eden, host-pinned by
 * tools/tests/B66-probe.host.txt (two identical host runs). */
#ifndef B66_DATA_H
#define B66_DATA_H

#define B66_DERS(X) \
    X(oidAdCAIssuer, "\x2b\x06\x01\x05\x05\x07\x30\x02") \
    X(oidAdOCSP, "\x2b\x06\x01\x05\x05\x07\x30\x01") \
    X(oidAnsip384r1, "\x2b\x81\x04\x00\x22") \
    X(oidAnsip521r1, "\x2b\x81\x04\x00\x23") \
    X(oidAnyExtendedKeyUsage, "\x55\x1d\x25\x00") \
    X(oidAnyPolicy, "\x55\x1d\x20\x00") \
    X(oidAuthorityInfoAccess, "\x2b\x06\x01\x05\x05\x07\x01\x01") \
    X(oidAuthorityKeyIdentifier, "\x55\x1d\x23") \
    X(oidBasicConstraints, "\x55\x1d\x13") \
    X(oidCertificatePolicies, "\x55\x1d\x20") \
    X(oidCommonName, "\x55\x04\x03") \
    X(oidCountryName, "\x55\x04\x06") \
    X(oidCrlDistributionPoints, "\x55\x1d\x1f") \
    X(oidDescription, "\x55\x04\x0d") \
    X(oidEcPrime192v1, "\x2a\x86\x48\xce\x3d\x03\x01\x01") \
    X(oidEcPrime256v1, "\x2a\x86\x48\xce\x3d\x03\x01\x07") \
    X(oidEcPubKey, "\x2a\x86\x48\xce\x3d\x02\x01") \
    X(oidEmailAddress, "\x2a\x86\x48\x86\xf7\x0d\x01\x09\x01") \
    X(oidEntrustVersInfo, "\x2a\x86\x48\x86\xf6\x7d\x07\x41\x00") \
    X(oidExtendedKeyUsage, "\x55\x1d\x25") \
    X(oidExtendedKeyUsageClientAuth, "\x2b\x06\x01\x05\x05\x07\x03\x02") \
    X(oidExtendedKeyUsageCodeSigning, "\x2b\x06\x01\x05\x05\x07\x03\x03") \
    X(oidExtendedKeyUsageEmailProtection, "\x2b\x06\x01\x05\x05\x07\x03\x04") \
    X(oidExtendedKeyUsageIPSec, "\x2b\x06\x01\x05\x05\x08\x02\x02") \
    X(oidExtendedKeyUsageMicrosoftSGC, "\x2b\x06\x01\x04\x01\x82\x37\x0a\x03\x03") \
    X(oidExtendedKeyUsageNetscapeSGC, "\x60\x86\x48\x01\x86\xf8\x42\x04\x01") \
    X(oidExtendedKeyUsageOCSPSigning, "\x2b\x06\x01\x05\x05\x07\x03\x09") \
    X(oidExtendedKeyUsageServerAuth, "\x2b\x06\x01\x05\x05\x07\x03\x01") \
    X(oidExtendedKeyUsageTimeStamping, "\x2b\x06\x01\x05\x05\x07\x03\x08") \
    X(oidFee, "\x2a\x86\x48\x86\xf7\x63\x64\x02\x01") \
    X(oidFriendlyName, "\x2a\x86\x48\x86\xf7\x0d\x01\x09\x14") \
    X(oidGoogleEmbeddedSignedCertificateTimestamp, "\x2b\x06\x01\x04\x01\xd6\x79\x02\x04\x02") \
    X(oidGoogleOCSPSignedCertificateTimestamp, "\x2b\x06\x01\x04\x01\xd6\x79\x02\x04\x05") \
    X(oidInhibitAnyPolicy, "\x55\x1d\x36") \
    X(oidIssuerAltName, "\x55\x1d\x12") \
    X(oidKeyUsage, "\x55\x1d\x0f") \
    X(oidLocalKeyId, "\x2a\x86\x48\x86\xf7\x0d\x01\x09\x15") \
    X(oidLocalityName, "\x55\x04\x07") \
    X(oidMSNTPrincipalName, "\x2b\x06\x01\x04\x01\x82\x37\x14\x02\x03") \
    X(oidMd2, "\x2a\x86\x48\x86\xf7\x0d\x02\x02") \
    X(oidMd2Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x02") \
    X(oidMd4, "\x2a\x86\x48\x86\xf7\x0d\x02\x04") \
    X(oidMd4Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x03") \
    X(oidMd5, "\x2a\x86\x48\x86\xf7\x0d\x02\x05") \
    X(oidMd5Fee, "\x2a\x86\x48\x86\xf7\x63\x64\x02\x03") \
    X(oidMd5Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x04") \
    X(oidNameConstraints, "\x55\x1d\x1e") \
    X(oidNetscapeCertType, "\x60\x86\x48\x01\x86\xf8\x42\x01\x01") \
    X(oidOrganizationName, "\x55\x04\x0a") \
    X(oidOrganizationalUnitName, "\x55\x04\x0b") \
    X(oidPolicyConstraints, "\x55\x1d\x24") \
    X(oidPolicyMappings, "\x55\x1d\x21") \
    X(oidPrivateKeyUsagePeriod, "\x55\x1d\x10") \
    X(oidQtCps, "\x2b\x06\x01\x05\x05\x07\x02\x01") \
    X(oidQtUNotice, "\x2b\x06\x01\x05\x05\x07\x02\x02") \
    X(oidRsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x01") \
    X(oidSha1, "\x2b\x0e\x03\x02\x1a") \
    X(oidSha1Dsa, "\x2a\x86\x48\xce\x38\x04\x03") \
    X(oidSha1DsaCommonOIW, "\x2b\x0e\x03\x02\x1c") \
    X(oidSha1DsaOIW, "\x2b\x0e\x03\x02\x1b") \
    X(oidSha1Ecdsa, "\x2a\x86\x48\xce\x3d\x04\x01") \
    X(oidSha1Fee, "\x2a\x86\x48\x86\xf7\x63\x64\x02\x04") \
    X(oidSha1Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x05") \
    X(oidSha1RsaOIW, "\x2b\x0e\x03\x02\x1d") \
    X(oidSha224, "\x60\x86\x48\x01\x65\x03\x04\x02\x04") \
    X(oidSha224Ecdsa, "\x2a\x86\x48\xce\x3d\x04\x03\x01") \
    X(oidSha224Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0e") \
    X(oidSha256, "\x60\x86\x48\x01\x65\x03\x04\x02\x01") \
    X(oidSha256Ecdsa, "\x2a\x86\x48\xce\x3d\x04\x03\x02") \
    X(oidSha256Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0b") \
    X(oidSha384, "\x60\x86\x48\x01\x65\x03\x04\x02\x02") \
    X(oidSha384Ecdsa, "\x2a\x86\x48\xce\x3d\x04\x03\x03") \
    X(oidSha384Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0c") \
    X(oidSha512, "\x60\x86\x48\x01\x65\x03\x04\x02\x03") \
    X(oidSha512Ecdsa, "\x2a\x86\x48\xce\x3d\x04\x03\x04") \
    X(oidSha512Rsa, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0d") \
    X(oidStateOrProvinceName, "\x55\x04\x08") \
    X(oidSubjectAltName, "\x55\x1d\x11") \
    X(oidSubjectInfoAccess, "\x2b\x06\x01\x05\x05\x07\x01\x0b") \
    X(oidSubjectKeyIdentifier, "\x55\x1d\x0e")

#define B66_CFSTRS(X) \
    X(kSSLSessionConfig_3DES_fallback, "3DES_fallback") \
    X(kSSLSessionConfig_ATSv1, "ATSv1") \
    X(kSSLSessionConfig_ATSv1_noPFS, "ATSv1_noPFS") \
    X(kSSLSessionConfig_RC4_fallback, "RC4_fallback") \
    X(kSSLSessionConfig_TLSv1_3DES_fallback, "TLSv1_3DES_fallback") \
    X(kSSLSessionConfig_TLSv1_RC4_fallback, "TLSv1_RC4_fallback") \
    X(kSSLSessionConfig_TLSv1_fallback, "TLSv1_fallback") \
    X(kSSLSessionConfig_anonymous, "anonymous") \
    X(kSSLSessionConfig_legacy, "legacy") \
    X(kSSLSessionConfig_legacy_DHE, "legacy_DHE") \
    X(kSecAttrAccessGroupToken, "com.apple.token") \
    X(kSecAttrPersistantReference, "persistref") \
    X(kSecAttrPersistentReference, "persistref") \
    X(kSecCodeInfoPList, "info-plist") \
    X(kSecCodeInfoStapledNotarizationTicket, "stapled-ticket") \
    X(kSecCodeInfoTimestamp, "signing-timestamp") \
    X(kSecIdentityDomainDefault, "com.apple.systemdefault") \
    X(kSecIdentityDomainKerberosKDC, "com.apple.kerberos.kdc") \
    X(kSecImportToMemoryOnly, "memory") \
    X(kSecPolicyAppleEAPClient, "1.2.840.113635.100.1.9.2") \
    X(kSecPolicyAppleEAPServer, "1.2.840.113635.100.1.9.1") \
    X(kSecPolicyAppleIPSecClient, "1.2.840.113635.100.1.11.2") \
    X(kSecPolicyAppleIPSecServer, "1.2.840.113635.100.1.11.1") \
    X(kSecPolicyAppleSSLClient, "1.2.840.113635.100.1.3.2") \
    X(kSecPolicyAppleSSLServer, "1.2.840.113635.100.1.3.1") \
    X(kSecPolicyAppleiChat, "1.2.840.113635.100.1.12") \
    X(kSecPolicyKU_CRLSign, "CE_KU_CRLSign") \
    X(kSecPolicyKU_DataEncipherment, "CE_KU_DataEncipherment") \
    X(kSecPolicyKU_DecipherOnly, "CE_KU_DecipherOnly") \
    X(kSecPolicyKU_DigitalSignature, "CE_KU_DigitalSignature") \
    X(kSecPolicyKU_EncipherOnly, "CE_KU_EncipherOnly") \
    X(kSecPolicyKU_KeyAgreement, "CE_KU_KeyAgreement") \
    X(kSecPolicyKU_KeyCertSign, "CE_KU_KeyCertSign") \
    X(kSecPolicyKU_KeyEncipherment, "CE_KU_KeyEncipherment") \
    X(kSecPolicyKU_NonRepudiation, "CE_KU_NonRepudiation") \
    X(kSecPolicyMacAppStoreReceipt, "1.2.840.113635.100.1.19") \
    X(kSecPrivateKeyAttrs, "private") \
    X(kSecPublicKeyAttrs, "public") \
    X(kSecSharedPassword, "spwd")

#define B66_GUIDS(G) \
    G(gGuidAppleDotMacDL, 0xa91c1987, 0xc90f, 0xd411, 0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22) \
    G(gGuidAppleDotMacTP, 0xa71c1987, 0xc90f, 0xd411, 0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22) \
    G(gGuidAppleLDAPDL, 0xa61c1987, 0xc90f, 0xd411, 0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22) \
    G(gGuidAppleSdCSPDL, 0xa81c1987, 0xc90f, 0xd411, 0x84, 0x9a, 0x00, 0x05, 0x02, 0xb5, 0x21, 0x22)

#define B66_ALGS(X) \
    X(0x0002, "\x2a\x86\x48\x86\xf7\x0d\x01\x03\x01") \
    X(0x0007, "\x2a\x86\x48\x86\xf7\x0d\x02\x05") \
    X(0x0008, "\x2b\x0e\x03\x02\x1a") \
    X(0x0027, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x07") \
    X(0x002a, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x01") \
    X(0x002b, "\x2a\x86\x48\xce\x38\x04\x01") \
    X(0x002c, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x04") \
    X(0x002d, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x02") \
    X(0x0033, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x05") \
    X(0x0049, "\x2a\x86\x48\xce\x3d\x02\x01") \
    X(0x0051, "\x2a\x86\x48\xce\x38\x04\x03") \
    X(0x0052, "\x2a\x86\x48\xce\x3d\x04\x01")

#endif

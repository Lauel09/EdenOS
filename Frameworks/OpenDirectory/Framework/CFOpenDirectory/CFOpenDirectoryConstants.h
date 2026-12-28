/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Public CFOpenDirectory constant declarations for EdenOS. */
#ifndef _EDEN_CFOPENDIRECTORY_CONSTANTS_H
#define _EDEN_CFOPENDIRECTORY_CONSTANTS_H
#include <CoreFoundation/CoreFoundation.h>

enum {
    kODNodeTypeLocalNodes = 0x2200,
    kODNodeTypeAuthentication = 0x2201,
    kODNodeTypeConfigure = 0x2202,
    kODNodeTypeContacts = 0x2204,
    kODNodeTypeNetwork = 0x2205
};
typedef uint32_t ODNodeType;

enum {
    kODMatchAny = 0x0001,
    kODMatchEqualTo = 0x2001,
    kODMatchBeginsWith = 0x2002,
    kODMatchEndsWith = 0x2003,
    kODMatchContains = 0x2004,
    kODMatchGreaterThan = 0x2006,
    kODMatchLessThan = 0x2007,
    kODMatchInsensitiveEqualTo = 0x2101,
    kODMatchInsensitiveBeginsWith = 0x2102,
    kODMatchInsensitiveEndsWith = 0x2103,
    kODMatchInsensitiveContains = 0x2104
};
typedef uint32_t ODMatchType;

#if __OBJC__
typedef NSString *ODRecordType;
typedef NSString *ODAttributeType;
typedef NSString *ODAuthenticationType;
#else
typedef CFStringRef ODRecordType;
typedef CFStringRef ODAttributeType;
typedef CFStringRef ODAuthenticationType;
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern const CFStringRef kODErrorDomainFramework;
#if __OBJC__
extern NSString *const kODAttributeTypeAccessControlEntry;
#else
extern const CFStringRef kODAttributeTypeAccessControlEntry;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAddressLine1;
#else
extern const CFStringRef kODAttributeTypeAddressLine1;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAddressLine2;
#else
extern const CFStringRef kODAttributeTypeAddressLine2;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAddressLine3;
#else
extern const CFStringRef kODAttributeTypeAddressLine3;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAdminLimits;
#else
extern const CFStringRef kODAttributeTypeAdminLimits;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAdvertisedServices;
#else
extern const CFStringRef kODAttributeTypeAdvertisedServices;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAlias;
#else
extern const CFStringRef kODAttributeTypeAlias;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAllAttributes;
#else
extern const CFStringRef kODAttributeTypeAllAttributes;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAllTypes;
#else
extern const CFStringRef kODAttributeTypeAllTypes;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAltSecurityIdentities;
#else
extern const CFStringRef kODAttributeTypeAltSecurityIdentities;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAreaCode;
#else
extern const CFStringRef kODAttributeTypeAreaCode;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAttrListRefCount;
#else
extern const CFStringRef kODAttributeTypeAttrListRefCount;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAttrListRefs;
#else
extern const CFStringRef kODAttributeTypeAttrListRefs;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAttrListValueRefCount;
#else
extern const CFStringRef kODAttributeTypeAttrListValueRefCount;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAttrListValueRefs;
#else
extern const CFStringRef kODAttributeTypeAttrListValueRefs;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAuthCredential;
#else
extern const CFStringRef kODAttributeTypeAuthCredential;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAuthMethod;
#else
extern const CFStringRef kODAttributeTypeAuthMethod;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAuthenticationAuthority;
#else
extern const CFStringRef kODAttributeTypeAuthenticationAuthority;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAuthenticationHint;
#else
extern const CFStringRef kODAttributeTypeAuthenticationHint;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAuthorityRevocationList;
#else
extern const CFStringRef kODAttributeTypeAuthorityRevocationList;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAutomaticSearchPath;
#else
extern const CFStringRef kODAttributeTypeAutomaticSearchPath;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeAutomountInformation;
#else
extern const CFStringRef kODAttributeTypeAutomountInformation;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeBirthday;
#else
extern const CFStringRef kODAttributeTypeBirthday;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeBootParams;
#else
extern const CFStringRef kODAttributeTypeBootParams;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeBuildVersion;
#else
extern const CFStringRef kODAttributeTypeBuildVersion;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeBuilding;
#else
extern const CFStringRef kODAttributeTypeBuilding;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCACertificate;
#else
extern const CFStringRef kODAttributeTypeCACertificate;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCapacity;
#else
extern const CFStringRef kODAttributeTypeCapacity;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCategory;
#else
extern const CFStringRef kODAttributeTypeCategory;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCertificateRevocationList;
#else
extern const CFStringRef kODAttributeTypeCertificateRevocationList;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCity;
#else
extern const CFStringRef kODAttributeTypeCity;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeComment;
#else
extern const CFStringRef kODAttributeTypeComment;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCompany;
#else
extern const CFStringRef kODAttributeTypeCompany;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeComputers;
#else
extern const CFStringRef kODAttributeTypeComputers;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeConfigAvailable;
#else
extern const CFStringRef kODAttributeTypeConfigAvailable;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeConfigFile;
#else
extern const CFStringRef kODAttributeTypeConfigFile;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeContactGUID;
#else
extern const CFStringRef kODAttributeTypeContactGUID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeContactPerson;
#else
extern const CFStringRef kODAttributeTypeContactPerson;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCopyTimestamp;
#else
extern const CFStringRef kODAttributeTypeCopyTimestamp;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCoreFWVersion;
#else
extern const CFStringRef kODAttributeTypeCoreFWVersion;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCountry;
#else
extern const CFStringRef kODAttributeTypeCountry;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCreationTimestamp;
#else
extern const CFStringRef kODAttributeTypeCreationTimestamp;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCrossCertificatePair;
#else
extern const CFStringRef kODAttributeTypeCrossCertificatePair;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeCustomSearchPath;
#else
extern const CFStringRef kODAttributeTypeCustomSearchPath;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDNSDomain;
#else
extern const CFStringRef kODAttributeTypeDNSDomain;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDNSName;
#else
extern const CFStringRef kODAttributeTypeDNSName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDNSNameServer;
#else
extern const CFStringRef kODAttributeTypeDNSNameServer;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDataStamp;
#else
extern const CFStringRef kODAttributeTypeDataStamp;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDateRecordCreated;
#else
extern const CFStringRef kODAttributeTypeDateRecordCreated;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDepartment;
#else
extern const CFStringRef kODAttributeTypeDepartment;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDirRefCount;
#else
extern const CFStringRef kODAttributeTypeDirRefCount;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeDirRefs;
#else
extern const CFStringRef kODAttributeTypeDirRefs;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeEMailAddress;
#else
extern const CFStringRef kODAttributeTypeEMailAddress;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeEMailContacts;
#else
extern const CFStringRef kODAttributeTypeEMailContacts;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeENetAddress;
#else
extern const CFStringRef kODAttributeTypeENetAddress;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeExpire;
#else
extern const CFStringRef kODAttributeTypeExpire;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeFWVersion;
#else
extern const CFStringRef kODAttributeTypeFWVersion;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeFaxNumber;
#else
extern const CFStringRef kODAttributeTypeFaxNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeFirstName;
#else
extern const CFStringRef kODAttributeTypeFirstName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeFullName;
#else
extern const CFStringRef kODAttributeTypeFullName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeFunctionalState;
#else
extern const CFStringRef kODAttributeTypeFunctionalState;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeGUID;
#else
extern const CFStringRef kODAttributeTypeGUID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeGroup;
#else
extern const CFStringRef kODAttributeTypeGroup;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeGroupMembers;
#else
extern const CFStringRef kODAttributeTypeGroupMembers;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeGroupMembership;
#else
extern const CFStringRef kODAttributeTypeGroupMembership;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeGroupServices;
#else
extern const CFStringRef kODAttributeTypeGroupServices;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeHTML;
#else
extern const CFStringRef kODAttributeTypeHTML;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeHardwareUUID;
#else
extern const CFStringRef kODAttributeTypeHardwareUUID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeHomeDirectory;
#else
extern const CFStringRef kODAttributeTypeHomeDirectory;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeHomeDirectoryQuota;
#else
extern const CFStringRef kODAttributeTypeHomeDirectoryQuota;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeHomeDirectorySoftQuota;
#else
extern const CFStringRef kODAttributeTypeHomeDirectorySoftQuota;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeHomeLocOwner;
#else
extern const CFStringRef kODAttributeTypeHomeLocOwner;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeHomePhoneNumber;
#else
extern const CFStringRef kODAttributeTypeHomePhoneNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeIMHandle;
#else
extern const CFStringRef kODAttributeTypeIMHandle;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeIPAddress;
#else
extern const CFStringRef kODAttributeTypeIPAddress;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeIPAddressAndENetAddress;
#else
extern const CFStringRef kODAttributeTypeIPAddressAndENetAddress;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeIPv6Address;
#else
extern const CFStringRef kODAttributeTypeIPv6Address;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeInternetAlias;
#else
extern const CFStringRef kODAttributeTypeInternetAlias;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeJPEGPhoto;
#else
extern const CFStringRef kODAttributeTypeJPEGPhoto;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeJobTitle;
#else
extern const CFStringRef kODAttributeTypeJobTitle;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeKDCAuthKey;
#else
extern const CFStringRef kODAttributeTypeKDCAuthKey;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeKDCConfigData;
#else
extern const CFStringRef kODAttributeTypeKDCConfigData;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeKerberosRealm;
#else
extern const CFStringRef kODAttributeTypeKerberosRealm;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeKerberosServices;
#else
extern const CFStringRef kODAttributeTypeKerberosServices;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeKeywords;
#else
extern const CFStringRef kODAttributeTypeKeywords;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLDAPReadReplicas;
#else
extern const CFStringRef kODAttributeTypeLDAPReadReplicas;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLDAPSearchBaseSuffix;
#else
extern const CFStringRef kODAttributeTypeLDAPSearchBaseSuffix;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLDAPWriteReplicas;
#else
extern const CFStringRef kODAttributeTypeLDAPWriteReplicas;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLastName;
#else
extern const CFStringRef kODAttributeTypeLastName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLocalOnlySearchPath;
#else
extern const CFStringRef kODAttributeTypeLocalOnlySearchPath;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLocaleRelay;
#else
extern const CFStringRef kODAttributeTypeLocaleRelay;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLocaleSubnets;
#else
extern const CFStringRef kODAttributeTypeLocaleSubnets;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeLocation;
#else
extern const CFStringRef kODAttributeTypeLocation;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMCXFlags;
#else
extern const CFStringRef kODAttributeTypeMCXFlags;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMCXSettings;
#else
extern const CFStringRef kODAttributeTypeMCXSettings;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMIME;
#else
extern const CFStringRef kODAttributeTypeMIME;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMailAttribute;
#else
extern const CFStringRef kODAttributeTypeMailAttribute;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMapCoordinates;
#else
extern const CFStringRef kODAttributeTypeMapCoordinates;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMapGUID;
#else
extern const CFStringRef kODAttributeTypeMapGUID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMapURI;
#else
extern const CFStringRef kODAttributeTypeMapURI;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMetaAmbiguousName;
#else
extern const CFStringRef kODAttributeTypeMetaAmbiguousName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMetaAugmentedAttributes;
#else
extern const CFStringRef kODAttributeTypeMetaAugmentedAttributes;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMetaAutomountMap;
#else
extern const CFStringRef kODAttributeTypeMetaAutomountMap;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMetaNodeLocation;
#else
extern const CFStringRef kODAttributeTypeMetaNodeLocation;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMetaRecordName;
#else
extern const CFStringRef kODAttributeTypeMetaRecordName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMiddleName;
#else
extern const CFStringRef kODAttributeTypeMiddleName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeMobileNumber;
#else
extern const CFStringRef kODAttributeTypeMobileNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeModificationTimestamp;
#else
extern const CFStringRef kODAttributeTypeModificationTimestamp;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNFSHomeDirectory;
#else
extern const CFStringRef kODAttributeTypeNFSHomeDirectory;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNTDomainComputerAccount;
#else
extern const CFStringRef kODAttributeTypeNTDomainComputerAccount;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNamePrefix;
#else
extern const CFStringRef kODAttributeTypeNamePrefix;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNameSuffix;
#else
extern const CFStringRef kODAttributeTypeNameSuffix;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNativeOnly;
#else
extern const CFStringRef kODAttributeTypeNativeOnly;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNestedGroups;
#else
extern const CFStringRef kODAttributeTypeNestedGroups;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNetGroupTriplet;
#else
extern const CFStringRef kODAttributeTypeNetGroupTriplet;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNetGroups;
#else
extern const CFStringRef kODAttributeTypeNetGroups;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNetworkInterfaces;
#else
extern const CFStringRef kODAttributeTypeNetworkInterfaces;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNetworkNumber;
#else
extern const CFStringRef kODAttributeTypeNetworkNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNickName;
#else
extern const CFStringRef kODAttributeTypeNickName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNodePath;
#else
extern const CFStringRef kODAttributeTypeNodePath;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNodeRefCount;
#else
extern const CFStringRef kODAttributeTypeNodeRefCount;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNodeRefs;
#else
extern const CFStringRef kODAttributeTypeNodeRefs;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNote;
#else
extern const CFStringRef kODAttributeTypeNote;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeNumTableList;
#else
extern const CFStringRef kODAttributeTypeNumTableList;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOperatingSystem;
#else
extern const CFStringRef kODAttributeTypeOperatingSystem;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOperatingSystemVersion;
#else
extern const CFStringRef kODAttributeTypeOperatingSystemVersion;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOrganizationInfo;
#else
extern const CFStringRef kODAttributeTypeOrganizationInfo;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOrganizationName;
#else
extern const CFStringRef kODAttributeTypeOrganizationName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOriginalHomeDirectory;
#else
extern const CFStringRef kODAttributeTypeOriginalHomeDirectory;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOriginalNFSHomeDirectory;
#else
extern const CFStringRef kODAttributeTypeOriginalNFSHomeDirectory;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOriginalNodeName;
#else
extern const CFStringRef kODAttributeTypeOriginalNodeName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOwner;
#else
extern const CFStringRef kODAttributeTypeOwner;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeOwnerGUID;
#else
extern const CFStringRef kODAttributeTypeOwnerGUID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePGPPublicKey;
#else
extern const CFStringRef kODAttributeTypePGPPublicKey;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePIDValue;
#else
extern const CFStringRef kODAttributeTypePIDValue;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePagerNumber;
#else
extern const CFStringRef kODAttributeTypePagerNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeParentLocales;
#else
extern const CFStringRef kODAttributeTypeParentLocales;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePassword;
#else
extern const CFStringRef kODAttributeTypePassword;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePasswordPlus;
#else
extern const CFStringRef kODAttributeTypePasswordPlus;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePasswordPolicyOptions;
#else
extern const CFStringRef kODAttributeTypePasswordPolicyOptions;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePasswordServerList;
#else
extern const CFStringRef kODAttributeTypePasswordServerList;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePasswordServerLocation;
#else
extern const CFStringRef kODAttributeTypePasswordServerLocation;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePhoneContacts;
#else
extern const CFStringRef kODAttributeTypePhoneContacts;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePhoneNumber;
#else
extern const CFStringRef kODAttributeTypePhoneNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePicture;
#else
extern const CFStringRef kODAttributeTypePicture;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePlugInInfo;
#else
extern const CFStringRef kODAttributeTypePlugInInfo;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePluginIndex;
#else
extern const CFStringRef kODAttributeTypePluginIndex;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePort;
#else
extern const CFStringRef kODAttributeTypePort;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePostalAddress;
#else
extern const CFStringRef kODAttributeTypePostalAddress;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePostalAddressContacts;
#else
extern const CFStringRef kODAttributeTypePostalAddressContacts;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePostalCode;
#else
extern const CFStringRef kODAttributeTypePostalCode;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePresetUserIsAdmin;
#else
extern const CFStringRef kODAttributeTypePresetUserIsAdmin;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrimaryComputerGUID;
#else
extern const CFStringRef kODAttributeTypePrimaryComputerGUID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrimaryComputerList;
#else
extern const CFStringRef kODAttributeTypePrimaryComputerList;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrimaryGroupID;
#else
extern const CFStringRef kODAttributeTypePrimaryGroupID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrimaryLocale;
#else
extern const CFStringRef kODAttributeTypePrimaryLocale;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrimaryNTDomain;
#else
extern const CFStringRef kODAttributeTypePrimaryNTDomain;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrintServiceInfoText;
#else
extern const CFStringRef kODAttributeTypePrintServiceInfoText;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrintServiceInfoXML;
#else
extern const CFStringRef kODAttributeTypePrintServiceInfoXML;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrintServiceUserData;
#else
extern const CFStringRef kODAttributeTypePrintServiceUserData;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrinter1284DeviceID;
#else
extern const CFStringRef kODAttributeTypePrinter1284DeviceID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrinterLPRHost;
#else
extern const CFStringRef kODAttributeTypePrinterLPRHost;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrinterLPRQueue;
#else
extern const CFStringRef kODAttributeTypePrinterLPRQueue;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrinterMakeAndModel;
#else
extern const CFStringRef kODAttributeTypePrinterMakeAndModel;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrinterType;
#else
extern const CFStringRef kODAttributeTypePrinterType;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrinterURI;
#else
extern const CFStringRef kODAttributeTypePrinterURI;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePrinterXRISupported;
#else
extern const CFStringRef kODAttributeTypePrinterXRISupported;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeProcessName;
#else
extern const CFStringRef kODAttributeTypeProcessName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeProtocolNumber;
#else
extern const CFStringRef kODAttributeTypeProtocolNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeProtocols;
#else
extern const CFStringRef kODAttributeTypeProtocols;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypePwdAgingPolicy;
#else
extern const CFStringRef kODAttributeTypePwdAgingPolicy;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRPCNumber;
#else
extern const CFStringRef kODAttributeTypeRPCNumber;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeReadOnlyNode;
#else
extern const CFStringRef kODAttributeTypeReadOnlyNode;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRealUserID;
#else
extern const CFStringRef kODAttributeTypeRealUserID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRecRefCount;
#else
extern const CFStringRef kODAttributeTypeRecRefCount;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRecRefs;
#else
extern const CFStringRef kODAttributeTypeRecRefs;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRecordName;
#else
extern const CFStringRef kODAttributeTypeRecordName;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRecordType;
#else
extern const CFStringRef kODAttributeTypeRecordType;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRelationships;
#else
extern const CFStringRef kODAttributeTypeRelationships;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeRelativeDNPrefix;
#else
extern const CFStringRef kODAttributeTypeRelativeDNPrefix;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeResourceInfo;
#else
extern const CFStringRef kODAttributeTypeResourceInfo;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeResourceType;
#else
extern const CFStringRef kODAttributeTypeResourceType;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBAcctFlags;
#else
extern const CFStringRef kODAttributeTypeSMBAcctFlags;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBGroupRID;
#else
extern const CFStringRef kODAttributeTypeSMBGroupRID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBHome;
#else
extern const CFStringRef kODAttributeTypeSMBHome;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBHomeDrive;
#else
extern const CFStringRef kODAttributeTypeSMBHomeDrive;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBKickoffTime;
#else
extern const CFStringRef kODAttributeTypeSMBKickoffTime;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBLogoffTime;
#else
extern const CFStringRef kODAttributeTypeSMBLogoffTime;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBLogonTime;
#else
extern const CFStringRef kODAttributeTypeSMBLogonTime;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBPWDLastSet;
#else
extern const CFStringRef kODAttributeTypeSMBPWDLastSet;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBPrimaryGroupSID;
#else
extern const CFStringRef kODAttributeTypeSMBPrimaryGroupSID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBProfilePath;
#else
extern const CFStringRef kODAttributeTypeSMBProfilePath;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBRID;
#else
extern const CFStringRef kODAttributeTypeSMBRID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBSID;
#else
extern const CFStringRef kODAttributeTypeSMBSID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBScriptPath;
#else
extern const CFStringRef kODAttributeTypeSMBScriptPath;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSMBUserWorkstations;
#else
extern const CFStringRef kODAttributeTypeSMBUserWorkstations;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSchema;
#else
extern const CFStringRef kODAttributeTypeSchema;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSearchPath;
#else
extern const CFStringRef kODAttributeTypeSearchPath;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSearchPolicy;
#else
extern const CFStringRef kODAttributeTypeSearchPolicy;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeServiceType;
#else
extern const CFStringRef kODAttributeTypeServiceType;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeServicesLocator;
#else
extern const CFStringRef kODAttributeTypeServicesLocator;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSetupAdvertising;
#else
extern const CFStringRef kODAttributeTypeSetupAdvertising;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSetupAutoRegister;
#else
extern const CFStringRef kODAttributeTypeSetupAutoRegister;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSetupLocation;
#else
extern const CFStringRef kODAttributeTypeSetupLocation;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSetupOccupation;
#else
extern const CFStringRef kODAttributeTypeSetupOccupation;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeStandardOnly;
#else
extern const CFStringRef kODAttributeTypeStandardOnly;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeState;
#else
extern const CFStringRef kODAttributeTypeState;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeStreet;
#else
extern const CFStringRef kODAttributeTypeStreet;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeSubNodes;
#else
extern const CFStringRef kODAttributeTypeSubNodes;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeTimePackage;
#else
extern const CFStringRef kODAttributeTypeTimePackage;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeTimeToLive;
#else
extern const CFStringRef kODAttributeTypeTimeToLive;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeTotalRefCount;
#else
extern const CFStringRef kODAttributeTypeTotalRefCount;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeTotalSize;
#else
extern const CFStringRef kODAttributeTypeTotalSize;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeTrustInformation;
#else
extern const CFStringRef kODAttributeTypeTrustInformation;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeURL;
#else
extern const CFStringRef kODAttributeTypeURL;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeUniqueID;
#else
extern const CFStringRef kODAttributeTypeUniqueID;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeUserCertificate;
#else
extern const CFStringRef kODAttributeTypeUserCertificate;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeUserPKCS12Data;
#else
extern const CFStringRef kODAttributeTypeUserPKCS12Data;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeUserSMIMECertificate;
#else
extern const CFStringRef kODAttributeTypeUserSMIMECertificate;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeUserShell;
#else
extern const CFStringRef kODAttributeTypeUserShell;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeVFSDumpFreq;
#else
extern const CFStringRef kODAttributeTypeVFSDumpFreq;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeVFSLinkDir;
#else
extern const CFStringRef kODAttributeTypeVFSLinkDir;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeVFSOpts;
#else
extern const CFStringRef kODAttributeTypeVFSOpts;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeVFSPassNo;
#else
extern const CFStringRef kODAttributeTypeVFSPassNo;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeVFSType;
#else
extern const CFStringRef kODAttributeTypeVFSType;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeVersion;
#else
extern const CFStringRef kODAttributeTypeVersion;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeWeblogURI;
#else
extern const CFStringRef kODAttributeTypeWeblogURI;
#endif
#if __OBJC__
extern NSString *const kODAttributeTypeXMLPlist;
#else
extern const CFStringRef kODAttributeTypeXMLPlist;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationType2WayRandom;
#else
extern const CFStringRef kODAuthenticationType2WayRandom;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationType2WayRandomChangePasswd;
#else
extern const CFStringRef kODAuthenticationType2WayRandomChangePasswd;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeAPOP;
#else
extern const CFStringRef kODAuthenticationTypeAPOP;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeCRAM_MD5;
#else
extern const CFStringRef kODAuthenticationTypeCRAM_MD5;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeChangePasswd;
#else
extern const CFStringRef kODAuthenticationTypeChangePasswd;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeClearText;
#else
extern const CFStringRef kODAuthenticationTypeClearText;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeCrypt;
#else
extern const CFStringRef kODAuthenticationTypeCrypt;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeDIGEST_MD5;
#else
extern const CFStringRef kODAuthenticationTypeDIGEST_MD5;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeDeleteUser;
#else
extern const CFStringRef kODAuthenticationTypeDeleteUser;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeGetEffectivePolicy;
#else
extern const CFStringRef kODAuthenticationTypeGetEffectivePolicy;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeGetGlobalPolicy;
#else
extern const CFStringRef kODAuthenticationTypeGetGlobalPolicy;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeGetKerberosPrincipal;
#else
extern const CFStringRef kODAuthenticationTypeGetKerberosPrincipal;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeGetPolicy;
#else
extern const CFStringRef kODAuthenticationTypeGetPolicy;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeGetUserData;
#else
extern const CFStringRef kODAuthenticationTypeGetUserData;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeGetUserName;
#else
extern const CFStringRef kODAuthenticationTypeGetUserName;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeKerberosTickets;
#else
extern const CFStringRef kODAuthenticationTypeKerberosTickets;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeMPPEMasterKeys;
#else
extern const CFStringRef kODAuthenticationTypeMPPEMasterKeys;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeMSCHAP2;
#else
extern const CFStringRef kODAuthenticationTypeMSCHAP2;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNTLMv2;
#else
extern const CFStringRef kODAuthenticationTypeNTLMv2;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNTLMv2WithSessionKey;
#else
extern const CFStringRef kODAuthenticationTypeNTLMv2WithSessionKey;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNewUser;
#else
extern const CFStringRef kODAuthenticationTypeNewUser;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNewUserWithPolicy;
#else
extern const CFStringRef kODAuthenticationTypeNewUserWithPolicy;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNodeNativeClearTextOK;
#else
extern const CFStringRef kODAuthenticationTypeNodeNativeClearTextOK;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNodeNativeNoClearText;
#else
extern const CFStringRef kODAuthenticationTypeNodeNativeNoClearText;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNodeNativeRetainCredential;
#else
extern const CFStringRef kODAuthenticationTypeNodeNativeRetainCredential;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeNodePPS;
#else
extern const CFStringRef kODAuthenticationTypeNodePPS;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeReadSecureHash;
#else
extern const CFStringRef kODAuthenticationTypeReadSecureHash;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSMBNTv2UserSessionKey;
#else
extern const CFStringRef kODAuthenticationTypeSMBNTv2UserSessionKey;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSMBWorkstationCredentialSessionKey;
#else
extern const CFStringRef kODAuthenticationTypeSMBWorkstationCredentialSessionKey;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSMB_LM_Key;
#else
extern const CFStringRef kODAuthenticationTypeSMB_LM_Key;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSMB_NT_Key;
#else
extern const CFStringRef kODAuthenticationTypeSMB_NT_Key;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSMB_NT_UserSessionKey;
#else
extern const CFStringRef kODAuthenticationTypeSMB_NT_UserSessionKey;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSMB_NT_WithUserSessionKey;
#else
extern const CFStringRef kODAuthenticationTypeSMB_NT_WithUserSessionKey;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSecureHash;
#else
extern const CFStringRef kODAuthenticationTypeSecureHash;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetCertificateHashAsCurrent;
#else
extern const CFStringRef kODAuthenticationTypeSetCertificateHashAsCurrent;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetGlobalPolicy;
#else
extern const CFStringRef kODAuthenticationTypeSetGlobalPolicy;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetLMHash;
#else
extern const CFStringRef kODAuthenticationTypeSetLMHash;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetNTHash;
#else
extern const CFStringRef kODAuthenticationTypeSetNTHash;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetPassword;
#else
extern const CFStringRef kODAuthenticationTypeSetPassword;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetPasswordAsCurrent;
#else
extern const CFStringRef kODAuthenticationTypeSetPasswordAsCurrent;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetPolicy;
#else
extern const CFStringRef kODAuthenticationTypeSetPolicy;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetPolicyAsCurrent;
#else
extern const CFStringRef kODAuthenticationTypeSetPolicyAsCurrent;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetUserData;
#else
extern const CFStringRef kODAuthenticationTypeSetUserData;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetUserName;
#else
extern const CFStringRef kODAuthenticationTypeSetUserName;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeSetWorkstationPassword;
#else
extern const CFStringRef kODAuthenticationTypeSetWorkstationPassword;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeWithAuthorizationRef;
#else
extern const CFStringRef kODAuthenticationTypeWithAuthorizationRef;
#endif
#if __OBJC__
extern NSString *const kODAuthenticationTypeWriteSecureHash;
#else
extern const CFStringRef kODAuthenticationTypeWriteSecureHash;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeAFPServer;
#else
extern const CFStringRef kODRecordTypeAFPServer;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeAliases;
#else
extern const CFStringRef kODRecordTypeAliases;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeAttributeTypes;
#else
extern const CFStringRef kODRecordTypeAttributeTypes;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeAugments;
#else
extern const CFStringRef kODRecordTypeAugments;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeAutoServerSetup;
#else
extern const CFStringRef kODRecordTypeAutoServerSetup;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeAutomount;
#else
extern const CFStringRef kODRecordTypeAutomount;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeAutomountMap;
#else
extern const CFStringRef kODRecordTypeAutomountMap;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeBootp;
#else
extern const CFStringRef kODRecordTypeBootp;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeCertificateAuthorities;
#else
extern const CFStringRef kODRecordTypeCertificateAuthorities;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeComputerGroups;
#else
extern const CFStringRef kODRecordTypeComputerGroups;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeComputerLists;
#else
extern const CFStringRef kODRecordTypeComputerLists;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeComputers;
#else
extern const CFStringRef kODRecordTypeComputers;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeConfiguration;
#else
extern const CFStringRef kODRecordTypeConfiguration;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeEthernets;
#else
extern const CFStringRef kODRecordTypeEthernets;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeFTPServer;
#else
extern const CFStringRef kODRecordTypeFTPServer;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeFileMakerServers;
#else
extern const CFStringRef kODRecordTypeFileMakerServers;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeGroups;
#else
extern const CFStringRef kODRecordTypeGroups;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeHostServices;
#else
extern const CFStringRef kODRecordTypeHostServices;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeHosts;
#else
extern const CFStringRef kODRecordTypeHosts;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeLDAPServer;
#else
extern const CFStringRef kODRecordTypeLDAPServer;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeLocations;
#else
extern const CFStringRef kODRecordTypeLocations;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeMounts;
#else
extern const CFStringRef kODRecordTypeMounts;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeNFS;
#else
extern const CFStringRef kODRecordTypeNFS;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeNetDomains;
#else
extern const CFStringRef kODRecordTypeNetDomains;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeNetGroups;
#else
extern const CFStringRef kODRecordTypeNetGroups;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeNetworks;
#else
extern const CFStringRef kODRecordTypeNetworks;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePasswordServer;
#else
extern const CFStringRef kODRecordTypePasswordServer;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePeople;
#else
extern const CFStringRef kODRecordTypePeople;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePlugins;
#else
extern const CFStringRef kODRecordTypePlugins;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePresetComputerGroups;
#else
extern const CFStringRef kODRecordTypePresetComputerGroups;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePresetComputerLists;
#else
extern const CFStringRef kODRecordTypePresetComputerLists;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePresetComputers;
#else
extern const CFStringRef kODRecordTypePresetComputers;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePresetGroups;
#else
extern const CFStringRef kODRecordTypePresetGroups;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePresetUsers;
#else
extern const CFStringRef kODRecordTypePresetUsers;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePrintService;
#else
extern const CFStringRef kODRecordTypePrintService;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePrintServiceUser;
#else
extern const CFStringRef kODRecordTypePrintServiceUser;
#endif
#if __OBJC__
extern NSString *const kODRecordTypePrinters;
#else
extern const CFStringRef kODRecordTypePrinters;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeProtocols;
#else
extern const CFStringRef kODRecordTypeProtocols;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeQTSServer;
#else
extern const CFStringRef kODRecordTypeQTSServer;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeRPC;
#else
extern const CFStringRef kODRecordTypeRPC;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeRecordTypes;
#else
extern const CFStringRef kODRecordTypeRecordTypes;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeResources;
#else
extern const CFStringRef kODRecordTypeResources;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeSMBServer;
#else
extern const CFStringRef kODRecordTypeSMBServer;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeServer;
#else
extern const CFStringRef kODRecordTypeServer;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeServices;
#else
extern const CFStringRef kODRecordTypeServices;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeSharePoints;
#else
extern const CFStringRef kODRecordTypeSharePoints;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeUserAuthenticationData;
#else
extern const CFStringRef kODRecordTypeUserAuthenticationData;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeUsers;
#else
extern const CFStringRef kODRecordTypeUsers;
#endif
#if __OBJC__
extern NSString *const kODRecordTypeWebServer;
#else
extern const CFStringRef kODRecordTypeWebServer;
#endif

#ifdef __cplusplus
}
#endif
#endif

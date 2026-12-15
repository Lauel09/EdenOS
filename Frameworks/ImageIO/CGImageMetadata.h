/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IMAGEIO_CGIMAGEMETADATA_H
#define IMAGEIO_CGIMAGEMETADATA_H 1
#import <CoreFoundation/CFBase.h>
#import <CoreFoundation/CFArray.h>
#import <CoreFoundation/CFData.h>
#import <CoreFoundation/CFDictionary.h>
#import <CoreFoundation/CFString.h>
#import <CoreFoundation/CFError.h>

typedef struct CGImageMetadata *CGImageMetadataRef;
typedef struct CGImageMetadata *CGMutableImageMetadataRef;
typedef struct CGImageMetadataTag *CGImageMetadataTagRef;

typedef CF_ENUM(int32_t, CGImageMetadataType) {
    kCGImageMetadataTypeInvalid = -1,
    kCGImageMetadataTypeDefault = 0,
    kCGImageMetadataTypeString = 1,
    kCGImageMetadataTypeArrayUnordered = 2,
    kCGImageMetadataTypeArrayOrdered = 3,
    kCGImageMetadataTypeAlternateArray = 4,
    kCGImageMetadataTypeAlternateText = 5,
    kCGImageMetadataTypeStructure = 6
};

typedef bool (^CGImageMetadataTagBlock)(CFStringRef path, CGImageMetadataTagRef tag);

extern const CFStringRef kCGImageMetadataNamespaceExif;
extern const CFStringRef kCGImageMetadataNamespaceExifAux;
extern const CFStringRef kCGImageMetadataNamespaceExifEX;
extern const CFStringRef kCGImageMetadataNamespaceDublinCore;
extern const CFStringRef kCGImageMetadataNamespaceIPTCCore;
extern const CFStringRef kCGImageMetadataNamespaceIPTCExtension;
extern const CFStringRef kCGImageMetadataNamespacePhotoshop;
extern const CFStringRef kCGImageMetadataNamespaceTIFF;
extern const CFStringRef kCGImageMetadataNamespaceXMPBasic;
extern const CFStringRef kCGImageMetadataNamespaceXMPRights;
extern const CFStringRef kCGImageMetadataPrefixExif;
extern const CFStringRef kCGImageMetadataPrefixExifAux;
extern const CFStringRef kCGImageMetadataPrefixExifEX;
extern const CFStringRef kCGImageMetadataPrefixDublinCore;
extern const CFStringRef kCGImageMetadataPrefixIPTCCore;
extern const CFStringRef kCGImageMetadataPrefixIPTCExtension;
extern const CFStringRef kCGImageMetadataPrefixPhotoshop;
extern const CFStringRef kCGImageMetadataPrefixTIFF;
extern const CFStringRef kCGImageMetadataPrefixXMPBasic;
extern const CFStringRef kCGImageMetadataPrefixXMPRights;
extern const CFStringRef kCGImageMetadataEnumerateRecursively;
extern const CFStringRef kCFErrorDomainCGImageMetadata;

CFTypeID CGImageMetadataGetTypeID(void);
CGMutableImageMetadataRef CGImageMetadataCreateMutable(void);
CGMutableImageMetadataRef CGImageMetadataCreateMutableCopy(CGImageMetadataRef metadata);
CGImageMetadataRef CGImageMetadataCreateFromMetadataProperties(CFDictionaryRef properties);
CFArrayRef CGImageMetadataCopyTags(CGImageMetadataRef metadata);
CGImageMetadataTagRef CGImageMetadataCopyTagMatchingImageProperty(CGImageMetadataRef metadata, CFStringRef dictionaryName, CFStringRef propertyName);
void CGImageMetadataEnumerateTagsUsingBlock(CGImageMetadataRef metadata, CFStringRef rootPath, CFDictionaryRef options, CGImageMetadataTagBlock block);

CFTypeID CGImageMetadataTagGetTypeID(void);
CGImageMetadataTagRef CGImageMetadataTagCreate(CFStringRef xmlns, CFStringRef prefix, CFStringRef name, CGImageMetadataType type, CFTypeRef value);
CFStringRef CGImageMetadataTagCopyNamespace(CGImageMetadataTagRef tag);
CFStringRef CGImageMetadataTagCopyPrefix(CGImageMetadataTagRef tag);
CFStringRef CGImageMetadataTagCopyName(CGImageMetadataTagRef tag);
CFTypeRef CGImageMetadataTagCopyValue(CGImageMetadataTagRef tag);
CGImageMetadataType CGImageMetadataTagGetType(CGImageMetadataTagRef tag);
CFArrayRef CGImageMetadataTagCopyQualifiers(CGImageMetadataTagRef tag);

#endif

/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LaunchServices public C/ObjC header.
 * ABI-compatible with macOS CoreServices/LaunchServices.
 */

#ifndef _EDEN_LAUNCHSERVICES_H_
#define _EDEN_LAUNCHSERVICES_H_

#include <CoreFoundation/CoreFoundation.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __OBJC__
#import <Foundation/NSObject.h>

@interface LaunchServices : NSObject
+ (id)database;
@end
#endif

typedef uint32_t OptionBits;
typedef uint32_t OSType;
#ifndef _Nullable
#define _Nullable
#endif

/* OSStatus result codes (matching macOS MacErrors.h / LSConstants.h) */
enum {
    kLSAppInTrashErr = -10660,
    kLSUnknownErr = -10810,
    kLSNotAnApplicationErr = -10811,
    kLSDataUnavailableErr = -10813,
    kLSApplicationNotFoundErr = -10814,
    kLSDataErr = -10817,
    kLSLaunchInProgressErr = -10818,
    kLSServerCommunicationErr = -10822,
    kLSCannotSetInfoErr = -10823,
    kLSIncompatibleSystemVersionErr = -10825,
    kLSNoLaunchPermissionErr = -10826,
    kLSNoExecutableErr = -10827,
    kLSMultipleSessionsNotSupportedErr = -10829,

    kLSUnknownType = 0,
    kLSUnknownCreator = 0,
    kLSInvalidExtensionIndex = 0xFFFFFFFFu
};

#ifndef __MACTYPES__
#ifndef __EDEN_PSN_DEFINED
#define __EDEN_PSN_DEFINED
#pragma pack(push, 2)
typedef struct ProcessSerialNumber {
    UInt32 highLongOfPSN;
    UInt32 lowLongOfPSN;
} ProcessSerialNumber;
#pragma pack(pop)
#endif
#endif

#ifndef __EDEN_LS_APP_PARAMS_DEFINED
#define __EDEN_LS_APP_PARAMS_DEFINED
typedef enum LSLaunchFlags : OptionBits {
    kLSLaunchDefaults = 0x00000001u,
    kLSLaunchAndPrint = 0x00000002u,
    kLSLaunchAndWaitForExit = 0x00000004u,
    kLSLaunchAndDisplayErrors = 0x00000040u,
    kLSLaunchDontAddToRecents = 0x00000100u,
    kLSLaunchDontSwitch = 0x00000200u,
    kLSLaunchAsync = 0x00010000u,
    kLSLaunchNewInstance = 0x00080000u,
    kLSLaunchAndHide = 0x00100000u,
    kLSLaunchAndHideOthers = 0x00200000u
} LSLaunchFlags;

#pragma pack(push, 2)
typedef struct LSApplicationParameters {
    CFIndex             version;
    LSLaunchFlags       flags;
    const struct FSRef *application;
    void               *asyncLaunchRefCon;
    CFDictionaryRef     environment;
    CFArrayRef          argv;
    struct AEDesc      *initialEvent;
} LSApplicationParameters;
#pragma pack(pop)
#endif

typedef enum LSAcceptanceFlags : OptionBits {
    kLSAcceptDefault = 0x00000001u,
    kLSAcceptAllowLoginUI = 0x00000002u
} LSAcceptanceFlags;

#ifdef _EDEN_CORESERVICES_LS_TYPES_
enum : OptionBits {
#else
typedef enum LSRolesMask : OptionBits {
#endif
    kLSRolesNone = 0x00000001u,
    kLSRolesViewer = 0x00000002u,
    kLSRolesEditor = 0x00000004u,
    kLSRolesShell = 0x00000008u,
    kLSRolesAll = 0xFFFFFFFFu
#ifdef _EDEN_CORESERVICES_LS_TYPES_
};
#else
} LSRolesMask;
#endif

typedef enum LSRequestedInfo : OptionBits {
    kLSRequestExtension = 0x00000001u,
    kLSRequestTypeCreator = 0x00000002u,
    kLSRequestBasicFlagsOnly = 0x00000004u,
    kLSRequestAppTypeFlags = 0x00000008u,
    kLSRequestAllFlags = 0x00000010u,
    kLSRequestIconAndKind = 0x00000020u,
    kLSRequestExtensionFlagsOnly = 0x00000040u,
    kLSRequestAllInfo = 0xFFFFFFFFu
} LSRequestedInfo;

typedef enum LSItemInfoFlags : OptionBits {
    kLSItemInfoIsPlainFile = 0x00000001u,
    kLSItemInfoIsPackage = 0x00000002u,
    kLSItemInfoIsApplication = 0x00000004u,
    kLSItemInfoIsContainer = 0x00000008u,
    kLSItemInfoIsAliasFile = 0x00000010u,
    kLSItemInfoIsSymlink = 0x00000020u,
    kLSItemInfoIsInvisible = 0x00000040u,
    kLSItemInfoIsNativeApp = 0x00000080u,
    kLSItemInfoIsClassicApp = 0x00000100u,
    kLSItemInfoAppPrefersNative = 0x00000200u,
    kLSItemInfoAppPrefersClassic = 0x00000400u,
    kLSItemInfoAppIsScriptable = 0x00000800u,
    kLSItemInfoIsVolume = 0x00001000u,
    kLSItemInfoExtensionIsHidden = 0x00100000u
} LSItemInfoFlags;

#pragma pack(push, 2)
typedef struct LSItemInfoRecord {
    LSItemInfoFlags flags;
    OSType filetype;
    OSType creator;
    CFStringRef _Nullable extension; /* caller releases when non-NULL */
} LSItemInfoRecord;
#pragma pack(pop)

#pragma pack(push, 2)
typedef struct LSLaunchURLSpec {
    CFURLRef _Nullable appURL;
    CFArrayRef _Nullable itemURLs;
    const void *_Nullable passThruParams;
    LSLaunchFlags launchFlags;
    void *_Nullable asyncRefCon;
} LSLaunchURLSpec;
#pragma pack(pop)

#if defined(__cplusplus)
#define _EDEN_LS_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
#else
#define _EDEN_LS_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#endif
_EDEN_LS_STATIC_ASSERT(offsetof(LSLaunchURLSpec, appURL) == 0,
                       "LSLaunchURLSpec.appURL offset must match macOS");
_EDEN_LS_STATIC_ASSERT(offsetof(LSLaunchURLSpec, itemURLs) == 8,
                       "LSLaunchURLSpec.itemURLs offset must match macOS");
_EDEN_LS_STATIC_ASSERT(offsetof(LSLaunchURLSpec, passThruParams) == 16,
                       "LSLaunchURLSpec.passThruParams offset must match macOS");
_EDEN_LS_STATIC_ASSERT(offsetof(LSLaunchURLSpec, launchFlags) == 24,
                       "LSLaunchURLSpec.launchFlags offset must match macOS");
_EDEN_LS_STATIC_ASSERT(offsetof(LSLaunchURLSpec, asyncRefCon) == 28,
                       "LSLaunchURLSpec.asyncRefCon offset must match macOS");
_EDEN_LS_STATIC_ASSERT(sizeof(LSLaunchURLSpec) == 36,
                       "LSLaunchURLSpec size must match macOS");
#undef _EDEN_LS_STATIC_ASSERT

enum {
    kLSRankOwner = 0,
    kLSRankDefault = 1,
    kLSRankAlternate = 2
};

typedef struct OpaqueLSSharedFileListRef *LSSharedFileListRef;
typedef struct OpaqueLSSharedFileListItemRef *LSSharedFileListItemRef;
typedef UInt32 LSSharedFileListResolutionFlags;

#ifndef _EDEN_CORESERVICES_LS_TYPES_
enum {
    kLSSharedFileListNoUserInteraction = 1u << 0,
    kLSSharedFileListDoNotMountVolumes = 1u << 1
};
#endif

#ifdef __cplusplus
extern "C" {
#endif

extern const CFStringRef kUTTagClassFilenameExtension;
extern const CFStringRef kUTTagClassMIMEType;
extern const CFStringRef kUTTagClassNSPboardType;
extern const CFStringRef kUTTagClassOSType;
extern const CFStringRef kUTTypeItem;
extern const CFStringRef kUTTypeContent;
extern const CFStringRef kUTTypeCompositeContent;
extern const CFStringRef kUTTypeData;
extern const CFStringRef kUTTypeDirectory;
extern const CFStringRef kUTTypeFolder;
extern const CFStringRef kUTTypePackage;
extern const CFStringRef kUTTypeBundle;
extern const CFStringRef kUTTypeApplication;
extern const CFStringRef kUTTypeApplicationBundle;
extern const CFStringRef kUTTypeText;
extern const CFStringRef kUTTypePlainText;
extern const CFStringRef kUTTypeUTF8PlainText;
extern const CFStringRef kUTTypeUTF16PlainText;
extern const CFStringRef kUTTypeUTF16ExternalPlainText;
extern const CFStringRef kUTTypeRTF;
extern const CFStringRef kUTTypeHTML;
extern const CFStringRef kUTTypeXML;
extern const CFStringRef kUTTypeJSON;
extern const CFStringRef kUTTypeSourceCode;
extern const CFStringRef kUTTypeScript;
extern const CFStringRef kUTTypeShellScript;
extern const CFStringRef kUTTypePythonScript;
extern const CFStringRef kUTTypeCSource;
extern const CFStringRef kUTTypeCHeader;
extern const CFStringRef kUTTypeCPlusPlusSource;
extern const CFStringRef kUTTypeCPlusPlusHeader;
extern const CFStringRef kUTTypeObjectiveCSource;
extern const CFStringRef kUTTypeObjectiveCPlusPlusSource;
extern const CFStringRef kUTTypeJavaScript;
extern const CFStringRef kUTTypePropertyList;
extern const CFStringRef kUTTypePDF;
extern const CFStringRef kUTTypeImage;
extern const CFStringRef kUTTypeJPEG;
extern const CFStringRef kUTTypePNG;
extern const CFStringRef kUTTypeGIF;
extern const CFStringRef kUTTypeTIFF;
extern const CFStringRef kUTTypeBMP;
extern const CFStringRef kUTTypeICO;
extern const CFStringRef kUTTypeScalableVectorGraphics;
extern const CFStringRef kUTTypeAudiovisualContent;
extern const CFStringRef kUTTypeMovie;
extern const CFStringRef kUTTypeVideo;
extern const CFStringRef kUTTypeAudio;
extern const CFStringRef kUTTypeQuickTimeMovie;
extern const CFStringRef kUTTypeMPEG;
extern const CFStringRef kUTTypeMPEG4;
extern const CFStringRef kUTTypeMPEG4Audio;
extern const CFStringRef kUTTypeMP3;
extern const CFStringRef kUTTypeArchive;
extern const CFStringRef kUTTypeZipArchive;
extern const CFStringRef kUTTypeGNUZipArchive;
extern const CFStringRef kUTTypeBzip2Archive;
extern const CFStringRef kUTTypeURL;
extern const CFStringRef kUTTypeFileURL;
extern const CFStringRef kUTTypeSymLink;
extern const CFStringRef kUTTypeAliasFile;
extern const CFStringRef kUTTypeExecutable;

/* Quarantine dictionary keys and type values (LSQuarantine.h ABI constants) */
extern const CFStringRef kLSQuarantineAgentNameKey;
extern const CFStringRef kLSQuarantineAgentBundleIdentifierKey;
extern const CFStringRef kLSQuarantineTimeStampKey;
extern const CFStringRef kLSQuarantineTypeKey;
extern const CFStringRef kLSQuarantineTypeWebDownload;
extern const CFStringRef kLSQuarantineTypeOtherDownload;
extern const CFStringRef kLSQuarantineOriginURLKey;
extern const CFStringRef kLSQuarantineDataURLKey;

/* LSSharedFileList constants & APIs (SharedFileList / CoreServices ABI) */
extern CFStringRef kLSSharedFileListSessionLoginItems;
extern CFStringRef kLSSharedFileListLoginItemHidden;
extern LSSharedFileListItemRef kLSSharedFileListItemBeforeFirst;
extern LSSharedFileListItemRef kLSSharedFileListItemLast;

LSSharedFileListRef _Nullable LSSharedFileListCreate(
    CFAllocatorRef _Nullable inAllocator,
    CFStringRef inListType,
    CFTypeRef _Nullable listOptions);
CFArrayRef _Nullable LSSharedFileListCopySnapshot(
    LSSharedFileListRef inList,
    UInt32 *_Nullable outSnapshotSeed);
LSSharedFileListItemRef _Nullable LSSharedFileListInsertItemURL(
    LSSharedFileListRef inList,
    LSSharedFileListItemRef insertAfterThisItem,
    CFStringRef _Nullable inDisplayName,
    void *_Nullable inIconRef,
    CFURLRef inURL,
    CFDictionaryRef _Nullable inPropertiesToSet,
    CFArrayRef _Nullable inPropertiesToClear);
CFURLRef _Nullable LSSharedFileListItemCopyResolvedURL(
    LSSharedFileListItemRef inItem,
    LSSharedFileListResolutionFlags inFlags,
    CFErrorRef _Nullable *_Nullable outError);
OSStatus LSSharedFileListItemRemove(
    LSSharedFileListRef inList,
    LSSharedFileListItemRef inItem);
CFTypeRef _Nullable LSSharedFileListItemCopyProperty(
    LSSharedFileListItemRef inItem,
    CFStringRef inPropertyName);

Boolean LSIsNSBundle(CFURLRef url);
Boolean LSIsAppDir(CFURLRef url);

OSStatus LSRegisterURL(CFURLRef inURL, Boolean inUpdate);
CFArrayRef _Nullable LSCopyApplicationURLsForBundleIdentifier(
    CFStringRef inBundleIdentifier, CFErrorRef _Nullable *outError);
OSStatus LSCopyItemInfoForURL(CFURLRef inURL, LSRequestedInfo inWhichInfo,
                              LSItemInfoRecord *outItemInfo);
OSStatus LSOpenCFURLRef(CFURLRef inURL, CFURLRef _Nullable *outLaunchedURL);
OSStatus LSOpenFromURLSpec(const LSLaunchURLSpec *inLaunchSpec,
                           CFURLRef _Nullable *outLaunchedURL);
OSStatus LSCanURLAcceptURL(CFURLRef inItemURL, CFURLRef inTargetURL,
                           LSRolesMask inRoleMask, LSAcceptanceFlags inFlags,
                           Boolean *outAcceptsItem);
CFURLRef _Nullable LSCopyDefaultApplicationURLForURL(
    CFURLRef inURL, LSRolesMask inRoleMask, CFErrorRef _Nullable *outError);
CFArrayRef _Nullable LSCopyApplicationURLsForURL(CFURLRef inURL,
                                                 LSRolesMask inRoleMask);
/* EdenOS shared Recent Items store (used by AppKit and SystemUIServer). */
void LSRecentItemsAddApplication(CFStringRef path);
void LSRecentItemsAddDocument(CFStringRef path);
CFArrayRef _Nullable LSRecentItemsCopyApplications(void);
CFArrayRef _Nullable LSRecentItemsCopyDocuments(void);
void LSRecentItemsClear(void);

OSStatus LSFindApplicationForInfo(OSType inCreator,
                                  CFStringRef _Nullable inBundleID,
                                  CFStringRef _Nullable inName,
                                  void *_Nullable outAppRef,
                                  CFURLRef _Nullable *outAppURL);

OSStatus LSSetDefaultHandlerForURLScheme(CFStringRef inURLScheme,
                                         CFStringRef inHandlerBundleID);
CFStringRef _Nullable LSCopyDefaultHandlerForURLScheme(CFStringRef inURLScheme);
CFArrayRef _Nullable LSCopyAllHandlersForURLScheme(CFStringRef inURLScheme);
OSStatus LSSetDefaultRoleHandlerForContentType(CFStringRef inContentType,
                                               LSRolesMask inRole,
                                               CFStringRef inHandlerBundleID);
CFStringRef _Nullable LSCopyDefaultRoleHandlerForContentType(
    CFStringRef inContentType, LSRolesMask inRole);
CFArrayRef _Nullable LSCopyAllRoleHandlersForContentType(
    CFStringRef inContentType, LSRolesMask inRole);
OSStatus LSGetApplicationForURL(CFURLRef inURL, LSRolesMask inRoleMask,
                                struct FSRef *_Nullable outAppRef,
                                CFURLRef _Nullable *outAppURL);
OSStatus LSOpenApplication(const LSApplicationParameters *appParams,
                           ProcessSerialNumber *_Nullable outPSN);
OSStatus LSCopyKindStringForURL(CFURLRef inURL, CFStringRef _Nullable *outKindString);

CFStringRef _Nullable UTTypeCreatePreferredIdentifierForTag(
    CFStringRef inTagClass, CFStringRef inTag,
    CFStringRef _Nullable inConformingToUTI);
CFArrayRef _Nullable UTTypeCreateAllIdentifiersForTag(
    CFStringRef inTagClass, CFStringRef inTag,
    CFStringRef _Nullable inConformingToUTI);
CFStringRef _Nullable UTTypeCopyPreferredTagWithClass(
    CFStringRef inUTI, CFStringRef inTagClass);
CFArrayRef _Nullable UTTypeCopyAllTagsWithClass(
    CFStringRef inUTI, CFStringRef inTagClass);
Boolean UTTypeEqual(CFStringRef inUTI1, CFStringRef inUTI2);
Boolean UTTypeConformsTo(CFStringRef inUTI, CFStringRef inConformsToUTI);
CFStringRef _Nullable UTTypeCopyDescription(CFStringRef inUTI);
Boolean UTTypeIsDynamic(CFStringRef inUTI);
Boolean UTTypeIsDeclared(CFStringRef inUTI);
CFStringRef _Nullable UTCreateStringForOSType(OSType inOSType);
OSType UTGetOSTypeFromString(CFStringRef inString);

/* Bundle icon resolution & bounded in-memory LRU cache */
struct CGImage;

typedef enum LSIconSourceKind {
    kLSIconSourceNone = 0,
    kLSIconSourceAssetsCar = 1,
    kLSIconSourceIconFile = 2,
    kLSIconSourceFallbackICNS = 3,
    kLSIconSourceGeneric = 4
} LSIconSourceKind;

typedef struct LSIconResolveInfo {
    LSIconSourceKind sourceKind;
    Boolean cacheHit;
    uint32_t pixelWidth;
    uint32_t pixelHeight;
} LSIconResolveInfo;

struct CGImage *_Nullable LSCopyIconForBundleURL(CFURLRef inBundleURL,
                                                 double inPointSize,
                                                 double inScale);
struct CGImage *_Nullable LSCopyIconForBundleURLWithInfo(
    CFURLRef inBundleURL,
    double inPointSize,
    double inScale,
    LSIconResolveInfo *_Nullable outInfo);
void LSClearIconCache(void);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_LAUNCHSERVICES_H_ */

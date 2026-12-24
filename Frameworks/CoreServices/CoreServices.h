/* SPDX-License-Identifier: MPL-2.0 */
#import <CFNetwork/CFNetwork.h>

/*
 * Apple Event data model (AE.framework) subset.
 *
 * The AE subframework dylibs are staged placeholders for now; these are the
 * data-model types and constants Foundation's NSAppleEventDescriptor needs.
 * Layouts follow the macOS SDK AEDataModel.h exactly (AEDesc is two fields:
 * a four-character descriptor type and a data handle).
 */
#ifndef __AEDATAMODEL__
#define __AEDATAMODEL__

#ifndef __MACTYPES__
typedef char *Ptr;
typedef Ptr *Handle;
typedef long Size;
typedef void *SRefCon;
#endif

typedef UInt32 DescType;
typedef UInt32 AEKeyword;
typedef SInt16 AEReturnID;
typedef SInt32 AETransactionID;
typedef UInt32 AEEventClass;
typedef UInt32 AEEventID;

typedef Ptr AEDataStorageType;
typedef AEDataStorageType *AEDataStorage;

#pragma pack(push, 2)
struct AEDesc {
    DescType descriptorType;
    AEDataStorage dataHandle;
};
typedef struct AEDesc AEDesc;
typedef AEDesc *AEDescPtr;
struct AEKeyDesc {
    AEKeyword descKey;
    AEDesc descContent;
};
typedef struct AEKeyDesc AEKeyDesc;
#pragma pack(pop)
typedef AEDesc AEDescList;
typedef AEDescList AERecord;
typedef AEDesc AEAddressDesc;
typedef AERecord AppleEvent;
typedef AppleEvent *AppleEventPtr;

typedef SInt16 (*AEEventHandlerProcPtr)(const AppleEvent *theAppleEvent,
                                        AppleEvent *reply,
                                        SRefCon handlerRefcon);
typedef AEEventHandlerProcPtr AEEventHandlerUPP;
typedef struct OpaqueAEStreamRef *AEStreamRef;

enum {
    typeBoolean = 'bool',
    typeChar = 'TEXT',
    typeSInt16 = 'shor',
    typeUInt16 = 'ushr',
    typeSInt32 = 'long',
    typeUInt32 = 'magn',
    typeSInt64 = 'comp',
    typeUInt64 = 'ucom',
    typeIEEE32BitFloatingPoint = 'sing',
    typeIEEE64BitFloatingPoint = 'doub',
    typeUnicodeText = 'utxt',
    typeUTF8Text = 'utf8',
    typeUTF16ExternalRepresentation = 'ut16',
    typeCString = 'cstr',
    typePString = 'pstr',
    typeEnumerated = 'enum',
    typeType = 'type',
    typeNull = 'null',
    typeTrue = 'true',
    typeFalse = 'fals',
    typeLongDateTime = 'ldt ',
    typeFileURL = 'furl',
    typeAEList = 'list',
    typeAERecord = 'reco',
    typeAppleEvent = 'aevt',
    typeObjectSpecifier = 'obj ',
    typeProcessSerialNumber = 'psn ',
    typeKernelProcessID = 'kpid',
    typeApplicationBundleID = 'bund',
    typeApplicationURL = 'aprl',
    typeWildCard = '****'
};

enum {
    keyDirectObject = '----',
    keyErrorNumber = 'errn'
};

typedef SInt32 AESendMode;
typedef SInt16 AESendPriority;
enum {
    kAENormalPriority = 0x0000,
    kAEHighPriority = 0x0001
};
enum {
    kAENoReply = 0x00000001,
    kAEQueueReply = 0x00000002,
    kAEWaitReply = 0x00000003,
    kAEDontReconnect = 0x00000080,
    kAEWantReceipt = 0x00000200,
    kAENeverInteract = 0x00000010,
    kAECanInteract = 0x00000020,
    kAEAlwaysInteract = 0x00000030,
    kAECanSwitchLayer = 0x00000040,
    kAEDontRecord = 0x00001000,
    kAEDontExecute = 0x00002000,
    kAEProcessNonReplyEvents = 0x00008000,
    kAEDoNotAutomaticallyAddAnnotationsToEvent = 0x00010000
};

enum {
    kAutoGenerateReturnID = -1,
    kAnyTransactionID = 0,
    kAEDefaultTimeout = -1,
    kNoTimeOut = -2
};

enum {
    procNotFound = -600,
    errAECoercionFail = -1700,
    errAEDescNotFound = -1701,
    errAEWrongDataType = -1703,
    errAENotAEDesc = -1704,
    errAEEventNotHandled = -1708,
    errAEHandlerNotFound = -1717,
    errAEEventNotPermitted = -1743,
    errAEEventWouldRequireUserConsent = -1744
};

#endif /* __AEDATAMODEL__ */

/*
 * CarbonCore File Manager (FSRef / FSCatalogInfo) & UTCUtils & LaunchServices UTType subset.
 * Struct layouts match macOS SDK mac68k 2-byte packing exactly.
 */
#ifndef __EDEN_CORESERVICES_FS__
#define __EDEN_CORESERVICES_FS__

#ifdef __cplusplus
extern "C" {
#endif

typedef SInt16 OSErr;
typedef SInt32 OSStatus;
typedef UInt32 OptionBits;
typedef UInt32 FSCatalogInfoBitmap;
typedef SInt16 FSVolumeRefNum;

enum {
    kFSPathMakeRefDefaultOptions         = 0x00,
    kFSPathMakeRefDoNotFollowLeafSymlink = 0x01
};

enum {
    kFSFileOperationDefaultOptions = 0x00,
    kFSFileOperationOverwrite      = 0x01,
    kFSFileOperationSkipSourcePermissionErrors = 0x02,
    kFSFileOperationDoMoveAcrossVolumes = 0x04,
    kFSFileOperationSkipPreflight  = 0x08
};

enum {
    kFSCatInfoNone             = 0x00000000,
    kFSCatInfoTextEncoding     = 0x00000001,
    kFSCatInfoNodeFlags        = 0x00000002,
    kFSCatInfoVolume           = 0x00000004,
    kFSCatInfoParentDirID      = 0x00000008,
    kFSCatInfoNodeID           = 0x00000010,
    kFSCatInfoCreateDate       = 0x00000020,
    kFSCatInfoContentMod       = 0x00000040,
    kFSCatInfoAttrMod          = 0x00000080,
    kFSCatInfoAccessDate       = 0x00000100,
    kFSCatInfoBackupDate       = 0x00000200,
    kFSCatInfoPermissions      = 0x00000400,
    kFSCatInfoFinderInfo       = 0x00000800,
    kFSCatInfoFinderXInfo      = 0x00001000,
    kFSCatInfoValence          = 0x00002000,
    kFSCatInfoDataSizes        = 0x00004000,
    kFSCatInfoRsrcSizes        = 0x00008000,
    kFSCatInfoSharingFlags     = 0x00010000,
    kFSCatInfoUserPrivs        = 0x00020000,
    kFSCatInfoGettableInfo     = 0x0003FFFF
};

enum {
    kFSNodeLockedMask      = 0x0001,
    kFSNodeIsDirectoryMask = 0x0010
};

#pragma pack(push, 2)

typedef struct FSRef {
    UInt8 hidden[80];
} FSRef;

typedef struct UTCDateTime {
    UInt16 highSeconds;
    UInt32 lowSeconds;
    UInt16 fraction;
} UTCDateTime;

/* <hfs/hfs_unistr.h> defines the same type; share its guard. */
#ifndef _HFSUNISTR255_DEFINED_
#define _HFSUNISTR255_DEFINED_
typedef struct HFSUniStr255 {
    UInt16 length;
    UniChar unicode[255];
} HFSUniStr255;
#endif

typedef struct FSPermissionInfo {
    UInt32 userID;
    UInt32 groupID;
    UInt8  reserved1;
    UInt8  userAccess;
    UInt16 mode;
    void  *fileSec;
} FSPermissionInfo;

typedef struct FSCatalogInfo {
    UInt16           nodeFlags;
    FSVolumeRefNum   volume;
    UInt32           parentDirID;
    UInt32           nodeID;
    UInt8            sharingFlags;
    UInt8            userPrivileges;
    UInt8            reserved1;
    UInt8            reserved2;
    UTCDateTime      createDate;
    UTCDateTime      contentModDate;
    UTCDateTime      attributeModDate;
    UTCDateTime      accessDate;
    UTCDateTime      backupDate;
    UInt32           permissions[5];
    UInt8            finderInfo[16];
    UInt8            extFinderInfo[16];
    UInt64           dataLogicalSize;
    UInt64           dataPhysicalSize;
    UInt64           rsrcLogicalSize;
    UInt64           rsrcPhysicalSize;
    UInt32           valence;
    UInt32           textEncodingHint;
} FSCatalogInfo;

typedef unsigned long UniCharCount;

enum {
    bHasFolderLock            = 10,
    bHasFileIDs               = 6,
    bHasBlankAccessPrivileges = 4,
    bSupportsAsyncRequests    = 3
};

enum {
    bIsEjectable              = 0,
    bSupportsHFSPlusAPIs      = 1,
    bSupports2TBFiles         = 4,
    bSupportsLongNames        = 5,
    bSupportsMultiScriptNames = 6
};

struct GetVolParmsInfoBuffer {
    SInt16       vMVersion;
    SInt32       vMAttrib;
    Handle       vMLocalHand;
    SInt32       vMServerAdr;
    SInt32       vMVolumeGrade;
    SInt16       vMForeignPrivID;
    SInt32       vMExtendedAttributes;
    void        *vMDeviceID;
    UniCharCount vMMaxNameLength;
};
typedef struct GetVolParmsInfoBuffer GetVolParmsInfoBuffer;

typedef UInt32 FSAliasInfoBitmap;
enum {
    kFSAliasInfoNone             = 0x00000000,
    kFSAliasInfoVolumeCreateDate = 0x00000001,
    kFSAliasInfoTargetCreateDate = 0x00000002,
    kFSAliasInfoFinderInfo       = 0x00000004,
    kFSAliasInfoIsDirectory      = 0x00000008,
    kFSAliasInfoIDs              = 0x00000010,
    kFSAliasInfoFSInfo           = 0x00000020,
    kFSAliasInfoVolumeFlags      = 0x00000040
};

struct AliasRecord {
    OSType         userType;
    unsigned short aliasSize;
};
typedef struct AliasRecord AliasRecord;
typedef AliasRecord *AliasPtr;
typedef AliasPtr *AliasHandle;

struct FSAliasInfo {
    UTCDateTime volumeCreateDate;
    UTCDateTime targetCreateDate;
    OSType      fileType;
    OSType      fileCreator;
    UInt32      parentDirID;
    UInt32      nodeID;
    UInt16      filesystemID;
    UInt16      signature;
    Boolean     volumeIsBootVolume;
    Boolean     volumeIsAutomounted;
    Boolean     volumeIsEjectable;
    Boolean     volumeHasPersistentFileIDs;
    Boolean     isDirectory;
};
typedef struct FSAliasInfo FSAliasInfo;
typedef FSAliasInfo *FSAliasInfoPtr;

#pragma pack(pop)

extern OSStatus FSPathMakeRef(const UInt8 *path, FSRef *ref, Boolean *isDirectory);
extern OSStatus FSPathMakeRefWithOptions(const UInt8 *path, OptionBits options, FSRef *ref, Boolean *isDirectory);
extern OSErr    FSGetCatalogInfo(const FSRef *ref, FSCatalogInfoBitmap whichInfo, FSCatalogInfo *catalogInfo, HFSUniStr255 *outName, void *fsSpec, FSRef *parentRef);
extern OSStatus FSCopyObjectSync(const FSRef *source, const FSRef *destDir, CFStringRef destName, FSRef *target, OptionBits options);
extern OSStatus FSGetVolumeParms(FSVolumeRefNum volume, GetVolParmsInfoBuffer *buffer, unsigned long bufferSize);
extern OSErr    FSNewAlias(const FSRef *fromFile, const FSRef *target, AliasHandle *inAlias);
extern OSErr    FSCopyAliasInfo(AliasHandle inAlias, HFSUniStr255 *targetName, HFSUniStr255 *volumeName, CFStringRef *pathString, FSAliasInfoBitmap *whichInfo, FSAliasInfo *info);
extern OSStatus UCConvertSecondsToCFAbsoluteTime(UInt32 seconds, CFAbsoluteTime *outAbsoluteTime);
extern OSStatus CSBackupSetItemExcluded(CFURLRef item, Boolean exclude, Boolean excludeByPath);

/* CarbonCore Memory Manager (Handle APIs) */
extern OSErr PtrToHand(const void *srcPtr, Handle *dstHndl, long size);
extern void  DisposeHandle(Handle h);
extern Size  GetHandleSize(Handle h);
extern void  HLock(Handle h);
extern void  HUnlock(Handle h);

/* CarbonCore Debugging / OSStatus diagnostics */
extern const char *GetMacOSStatusCommentString(OSStatus err);

/* CarbonCore File/Folder Manager extensions (firefox) */
enum {
    kOnSystemDisk      = -32768,
    kOnAppropriateDisk = -32767,
    kSystemDomain      = -32766,
    kLocalDomain       = -32765,
    kNetworkDomain     = -32764,
    kUserDomain        = -32763
};

enum {
    kDesktopFolderType            = 'desk',
    kDocumentsFolderType          = 'docs',
    kApplicationSupportFolderType = 'asup',
    kPreferencesFolderType        = 'pref',
    kCachedDataFolderType         = 'cach',
    kTemporaryFolderType          = 'temp',
    kDomainLibraryFolderType      = 'dlib',
    kApplicationsFolderType       = 'apps',
    kTrashFolderType              = 'trsh',
    kUsersFolderType              = 'usrs',
    kCurrentUserFolderType        = 'cusr'
};

extern OSStatus FSRefMakePath(const FSRef *ref, UInt8 *path, UInt32 maxPathSize);
extern OSErr    FSCompareFSRefs(const FSRef *ref1, const FSRef *ref2);
extern OSErr    FSFindFolder(FSVolumeRefNum vRefNum, OSType folderType, Boolean createFolder, FSRef *foundRef);

/* LaunchServices / UTType / Metadata / Private SPIs (firefox & vscodium) */
typedef unsigned long ItemCount;
typedef struct __MDItem *MDItemRef;

extern const CFStringRef kLSItemDisplayName;
extern const CFStringRef kLSItemExtension;
extern const CFStringRef kLSItemContentType;
extern const CFStringRef kLSItemIsInvisible;
extern const CFStringRef kUTTagClassNSPboardType;
extern const CFStringRef kMDItemWhereFroms;

#pragma pack(push, 2)
typedef struct LSLaunchFSRefSpec {
    const FSRef  *appRef;
    ItemCount     numDocs;
    const FSRef  *itemRefs;
    const AEDesc *passThruParams;
    OptionBits    launchFlags;
    void         *asyncRefCon;
} LSLaunchFSRefSpec;
#pragma pack(pop)

extern OSStatus    LSCopyApplicationForMIMEType(CFStringRef inMIMEType, OptionBits inRoleMask, CFURLRef *outAppURL);
extern OSStatus    LSCopyItemAttribute(const FSRef *inItem, OptionBits inRoles, CFStringRef inAttributeName, CFTypeRef *outValue);
extern OSStatus    LSGetApplicationForInfo(OSType inType, OSType inCreator, CFStringRef inExtension, OptionBits inRoleMask, FSRef *outAppRef, CFURLRef *outAppURL);
extern OSStatus    LSOpenFromRefSpec(const LSLaunchFSRefSpec *inLaunchSpec, FSRef *outLaunchedRef);
extern CFStringRef UTTypeCopyDescription(CFStringRef inUTI);
extern MDItemRef   MDItemCreate(CFAllocatorRef allocator, CFStringRef path);
extern void        _CSCheckFixDisable(void);
extern OSStatus    _LSSetApplicationLaunchServicesServerConnectionStatus(uint64_t flags, void *block);

extern const CFStringRef kUTTypeApplication;
extern const CFStringRef kUTTypeBundle;
extern const CFStringRef kUTTypeText;
extern const CFStringRef kUTTypeHTML;
extern const CFStringRef kUTTypeFileURL;
extern const CFStringRef kUTTypeJPEG;
extern const CFStringRef kUTTypePNG;

extern const CFStringRef kLSQuarantineAgentNameKey;
extern const CFStringRef kLSQuarantineAgentBundleIdentifierKey;
extern const CFStringRef kLSQuarantineTimeStampKey;
extern const CFStringRef kLSQuarantineTypeKey;
extern const CFStringRef kLSQuarantineTypeWebDownload;
extern const CFStringRef kLSQuarantineTypeOtherDownload;
extern const CFStringRef kLSQuarantineOriginURLKey;
extern const CFStringRef kLSQuarantineDataURLKey;

#ifndef _EDEN_LAUNCHSERVICES_H_
/* Lets LaunchServices.h, included later, skip the types declared here. */
#define _EDEN_CORESERVICES_LS_TYPES_
typedef OptionBits LSRolesMask;
typedef struct OpaqueLSSharedFileListRef *LSSharedFileListRef;
typedef struct OpaqueLSSharedFileListItemRef *LSSharedFileListItemRef;
typedef UInt32 LSSharedFileListResolutionFlags;

enum {
    kLSSharedFileListNoUserInteraction = 1u << 0,
    kLSSharedFileListDoNotMountVolumes = 1u << 1
};

extern CFStringRef kLSSharedFileListSessionLoginItems;
extern CFStringRef kLSSharedFileListLoginItemHidden;
extern LSSharedFileListItemRef kLSSharedFileListItemBeforeFirst;
extern LSSharedFileListItemRef kLSSharedFileListItemLast;

extern OSStatus LSSetDefaultHandlerForURLScheme(CFStringRef inURLScheme,
                                                CFStringRef inHandlerBundleID);
extern CFStringRef LSCopyDefaultHandlerForURLScheme(CFStringRef inURLScheme);
extern CFArrayRef LSCopyAllHandlersForURLScheme(CFStringRef inURLScheme);
extern OSStatus LSSetDefaultRoleHandlerForContentType(CFStringRef inContentType,
                                                      LSRolesMask inRole,
                                                      CFStringRef inHandlerBundleID);
extern CFStringRef LSCopyDefaultRoleHandlerForContentType(CFStringRef inContentType,
                                                          LSRolesMask inRole);

extern LSSharedFileListRef LSSharedFileListCreate(CFAllocatorRef inAllocator,
                                                  CFStringRef inListType,
                                                  CFTypeRef listOptions);
extern CFArrayRef LSSharedFileListCopySnapshot(LSSharedFileListRef inList,
                                               UInt32 *outSnapshotSeed);
extern LSSharedFileListItemRef LSSharedFileListInsertItemURL(
    LSSharedFileListRef inList,
    LSSharedFileListItemRef insertAfterThisItem,
    CFStringRef inDisplayName,
    void *inIconRef,
    CFURLRef inURL,
    CFDictionaryRef inPropertiesToSet,
    CFArrayRef inPropertiesToClear);
extern CFURLRef LSSharedFileListItemCopyResolvedURL(
    LSSharedFileListItemRef inItem,
    LSSharedFileListResolutionFlags inFlags,
    CFErrorRef *outError);
extern OSStatus LSSharedFileListItemRemove(LSSharedFileListRef inList,
                                           LSSharedFileListItemRef inItem);
extern CFTypeRef LSSharedFileListItemCopyProperty(LSSharedFileListItemRef inItem,
                                                  CFStringRef inPropertyName);
#endif

/* Apple Events (AE.framework) */
extern OSErr AECreateDesc(DescType typeCode, const void *dataPtr, Size dataSize, AEDesc *result);
extern OSErr AEDisposeDesc(AEDesc *theAEDesc);
extern Size AEGetDescDataSize(const AEDesc *theAEDesc);
extern OSErr AEGetDescData(const AEDesc *theAEDesc, void *dataPtr, Size maximumSize);
extern OSErr AECreateAppleEvent(AEEventClass theAEEventClass,
                                AEEventID theAEEventID,
                                const AEAddressDesc *target,
                                AEReturnID returnID,
                                AETransactionID transactionID,
                                AppleEvent *result);
extern OSErr AEPutParamPtr(AppleEvent *theAppleEvent,
                           AEKeyword theAEKeyword,
                           DescType typeCode,
                           const void *dataPtr,
                           Size dataSize);
extern OSErr AEPutParamDesc(AppleEvent *theAppleEvent,
                            AEKeyword theAEKeyword,
                            const AEDesc *theAEDesc);
extern OSErr AEGetParamDesc(const AppleEvent *theAppleEvent,
                            AEKeyword theAEKeyword,
                            DescType desiredType,
                            AEDesc *result);
extern OSErr AEGetParamPtr(const AppleEvent *theAppleEvent,
                           AEKeyword theAEKeyword,
                           DescType desiredType,
                           DescType *actualType,
                           void *dataPtr,
                           Size maximumSize,
                           Size *actualSize);
extern OSErr AEInstallEventHandler(AEEventClass theAEEventClass,
                                   AEEventID theAEEventID,
                                   AEEventHandlerUPP handler,
                                   SRefCon handlerRefcon,
                                   Boolean isSysHandler);
extern OSErr AERemoveEventHandler(AEEventClass theAEEventClass,
                                  AEEventID theAEEventID,
                                  AEEventHandlerUPP handler,
                                  Boolean isSysHandler);
extern OSStatus AEDeterminePermissionToAutomateTarget(const AEAddressDesc *target,
                                                      AEEventClass theAEEventClass,
                                                      AEEventID theAEEventID,
                                                      Boolean askUserIfNeeded);
extern AEStreamRef AEStreamCreateEvent(AEEventClass clazz,
                                       AEEventID id,
                                       DescType targetType,
                                       const void *targetData,
                                       Size targetLength,
                                       SInt16 returnID,
                                       SInt32 transactionID);
extern OSStatus AEStreamWriteKeyDesc(AEStreamRef ref,
                                     AEKeyword key,
                                     DescType newType,
                                     const void *data,
                                     Size length);
extern OSStatus AEStreamClose(AEStreamRef ref, AEDesc *desc);
extern OSStatus AESendMessage(const AppleEvent *event,
                              AppleEvent *reply,
                              AESendMode sendMode,
                              long timeOutInTicks);

/* CarbonCore Gestalt */
enum {
    gestaltSystemVersion       = 'sysv',
    gestaltSystemVersionMajor  = 'sys1',
    gestaltSystemVersionMinor  = 'sys2',
    gestaltSystemVersionBugFix = 'sys3',
    gestaltSysArchitecture     = 'sysa',
    gestalt68k                 = 1,
    gestaltPowerPC             = 2,
    gestaltIntel               = 10,
    gestaltUndefSelectorErr    = -5551
};
extern OSErr Gestalt(OSType selector, SInt32 *response);

/* CarbonCore TextCommon / TextEncodingConverter (TEC) */
typedef UInt32 TextEncoding;
typedef UInt32 TextEncodingBase;
typedef UInt32 TextEncodingVariant;
typedef UInt32 TextEncodingFormat;
typedef struct OpaqueTECObjectRef *TECObjectRef;
typedef unsigned long ByteCount;
typedef UInt8 *TextPtr;
typedef const UInt8 *ConstTextPtr;

enum {
    paramErr                      = -50,
    kTextUnsupportedEncodingErr   = -8738,
    kTextMalformedInputErr        = -8739,
    kTextUndefinedElementErr      = -8740,
    kTECCorruptConverterErr       = -8748,
    kTECNoConversionPathErr       = -8749,
    kTECBufferBelowMinimumSizeErr = -8750,
    kTECPartialCharErr            = -8753,
    kTECUnmappableElementErr      = -8754,
    kTECIncompleteElementErr      = -8755,
    kTECOutputBufferFullStatus    = -8785,
    kTECUsedFallbacksStatus       = -8783
};

enum {
    kTextEncodingDefaultVariant = 0,
    kTextEncodingDefaultFormat  = 0,
    kTextEncodingMacRoman       = 0x0000,
    kTextEncodingMacJapanese    = 0x0001,
    kTextEncodingUnicodeDefault = 0x0100,
    kTextEncodingISOLatin1      = 0x0201,
    kTextEncodingDOSJapanese    = 0x0420,
    kTextEncodingWindowsLatin1  = 0x0500,
    kTextEncodingUS_ASCII       = 0x0600,
    kTextEncodingEUC_JP         = 0x0920,
    kTextEncodingShiftJIS       = 0x0A01,
    kUnicode16BitFormat         = 0,
    kUnicodeUTF8Format          = 2,
    kUnicodeUTF32Format         = 3,
    kUnicodeUTF16BEFormat       = 4,
    kUnicodeUTF16LEFormat       = 5,
    kUnicodeUTF32BEFormat       = 6,
    kUnicodeUTF32LEFormat       = 7
};

extern TextEncoding CreateTextEncoding(TextEncodingBase encodingBase, TextEncodingVariant encodingVariant, TextEncodingFormat encodingFormat);
extern OSStatus TECCreateConverter(TECObjectRef *newEncodingConverter, TextEncoding inputEncoding, TextEncoding outputEncoding);
extern OSStatus TECConvertText(TECObjectRef encodingConverter, ConstTextPtr inputBuffer, ByteCount inputBufferLength, ByteCount *actualInputLength, TextPtr outputBuffer, ByteCount outputBufferLength, ByteCount *actualOutputLength);
extern OSStatus TECFlushText(TECObjectRef encodingConverter, TextPtr outputBuffer, ByteCount outputBufferLength, ByteCount *actualOutputLength);
extern OSStatus TECDisposeConverter(TECObjectRef newEncodingConverter);

#ifdef __cplusplus
}
#endif

#if defined(__has_include)
#if __has_include(<FSEvents/FSEvents.h>)
#include <FSEvents/FSEvents.h>
#endif
#endif

#endif /* __EDEN_CORESERVICES_FS__ */

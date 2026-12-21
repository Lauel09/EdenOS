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
#endif

typedef UInt32 DescType;
typedef UInt32 AEKeyword;
typedef SInt16 AEReturnID;
typedef SInt32 AETransactionID;
typedef UInt32 AEEventClass;
typedef UInt32 AEEventID;

typedef Ptr AEDataStorageType;
typedef AEDataStorageType *AEDataStorage;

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
typedef AEDesc AEDescList;
typedef AEDescList AERecord;
typedef AEDesc AEAddressDesc;
typedef AERecord AppleEvent;
typedef AppleEvent *AppleEventPtr;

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
    typeApplicationURL = 'aprl'
};

typedef SInt32 AESendMode;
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
    kAnyTransactionID = 0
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

#pragma pack(pop)

extern OSStatus FSPathMakeRefWithOptions(const UInt8 *path, OptionBits options, FSRef *ref, Boolean *isDirectory);
extern OSErr    FSGetCatalogInfo(const FSRef *ref, FSCatalogInfoBitmap whichInfo, FSCatalogInfo *catalogInfo, HFSUniStr255 *outName, void *fsSpec, FSRef *parentRef);
extern OSStatus FSCopyObjectSync(const FSRef *source, const FSRef *destDir, CFStringRef destName, FSRef *target, OptionBits options);
extern OSStatus UCConvertSecondsToCFAbsoluteTime(UInt32 seconds, CFAbsoluteTime *outAbsoluteTime);

extern const CFStringRef kUTTypeApplication;
extern const CFStringRef kUTTypeBundle;

#ifdef __cplusplus
}
#endif

#endif /* __EDEN_CORESERVICES_FS__ */

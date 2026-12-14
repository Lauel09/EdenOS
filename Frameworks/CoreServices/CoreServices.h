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

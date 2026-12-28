/* SPDX-License-Identifier: MPL-2.0 */
#ifndef HISERVICES_H
#define HISERVICES_H

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGGeometry.h>
#include <sys/types.h>
#include <HIServices/AXError.h>
#include <HIServices/AXValue.h>
#include <HIServices/AXUIElement.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Process Manager error codes (Carbon MacErrors.h ABI) */
#ifndef noErr
#define noErr 0
#endif
#ifndef paramErr
#define paramErr (-50)
#endif
#ifndef procNotFound
#define procNotFound (-600)
#endif

/* Process Manager reserved PSN values */
enum {
    kNoProcess = 0,
    kSystemProcess = 1,
    kCurrentProcess = 2
};

enum {
    kProcessDictionaryIncludeAllInformationMask = 0xFFFFFFFFU
};

/* ProcessApplicationTransformState */
typedef UInt32 ProcessApplicationTransformState;
enum {
    kProcessTransformToForegroundApplication = 1,
    kProcessTransformToBackgroundApplication = 2,
    kProcessTransformToUIElementApplication = 4
};

/* Carbon 2-byte packed ProcessSerialNumber and ProcessInfoRec (MacOSX.sdk ABI) */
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

#pragma pack(push, 2)

typedef struct ProcessInfoRec {
    UInt32 processInfoLength;
    StringPtr processName;
    ProcessSerialNumber processNumber;
    UInt32 processType;
    OSType processSignature;
    UInt32 processMode;
    char *processLocation;
    UInt32 processSize;
    UInt32 processFreeMem;
    ProcessSerialNumber processLauncher;
    UInt32 processLaunchDate;
    UInt32 processActiveTime;
    void *processAppRef;
} ProcessInfoRec;
#pragma pack(pop)

/* Process Manager APIs */
extern OSErr GetCurrentProcess(ProcessSerialNumber *PSN);
extern OSErr GetNextProcess(ProcessSerialNumber *PSN);
extern OSErr GetProcessInformation(const ProcessSerialNumber *PSN, ProcessInfoRec *info);
extern CFDictionaryRef ProcessInformationCopyDictionary(const ProcessSerialNumber *PSN,
                                                        UInt32 infoToReturn);
extern OSStatus TransformProcessType(const ProcessSerialNumber *psn,
                                     ProcessApplicationTransformState transformState);
extern OSErr SetFrontProcess(const ProcessSerialNumber *PSN);
extern OSStatus SetApplicationIsDaemon(Boolean isDaemon);
extern OSErr GetFrontProcess(ProcessSerialNumber *PSN);
extern OSErr GetProcessPID(const ProcessSerialNumber *PSN, pid_t *pid);
extern OSErr GetProcessForPID(pid_t pid, ProcessSerialNumber *PSN);
extern OSErr SameProcess(const ProcessSerialNumber *psn1,
                         const ProcessSerialNumber *psn2, Boolean *result);
extern Boolean IsProcessVisible(const ProcessSerialNumber *PSN);
extern OSErr ShowHideProcess(const ProcessSerialNumber *PSN, Boolean visible);

/* Universal Access Zoom APIs */
typedef UInt32 UAZoomChangeFocusType;
enum {
    kUAZoomFocusTypeOther = 0,
    kUAZoomFocusTypeInsertionPoint = 1
};

extern Boolean UAZoomEnabled(void);
extern OSStatus UAZoomChangeFocus(const CGRect *inRect,
                                  const CGRect *inHighlightRect,
                                  UAZoomChangeFocusType inType);

/* Pasteboard Manager APIs (MacOSX.sdk HIServices/Pasteboard.h ABI) */
typedef struct OpaquePasteboardRef *PasteboardRef;
typedef void *PasteboardItemID;
typedef UInt32 PasteboardSyncFlags;
typedef UInt32 PasteboardFlavorFlags;
#ifndef __MACTYPES__
typedef unsigned long ItemCount;
#endif

enum {
    badPasteboardSyncErr = -25130,
    badPasteboardIndexErr = -25131,
    badPasteboardItemErr = -25132,
    badPasteboardFlavorErr = -25133,
    duplicatePasteboardFlavorErr = -25134,
    notPasteboardOwnerErr = -25135,
    noPasteboardPromiseKeeperErr = -25136
};

enum {
    kPasteboardModified = (1 << 0),
    kPasteboardClientIsOwner = (1 << 1)
};

enum {
    kPasteboardFlavorNoFlags = 0,
    kPasteboardFlavorSenderOnly = (1 << 0),
    kPasteboardFlavorSenderTranslated = (1 << 1),
    kPasteboardFlavorNotSaved = (1 << 2),
    kPasteboardFlavorRequestOnly = (1 << 3),
    kPasteboardFlavorSystemTranslated = (1 << 8),
    kPasteboardFlavorPromised = (1 << 9)
};

#define kPasteboardClipboard CFSTR("com.apple.pasteboard.clipboard")
#define kPasteboardFind CFSTR("com.apple.pasteboard.find")
#define kPasteboardUniqueName ((CFStringRef)NULL)
#define kPasteboardPromisedData ((CFDataRef)NULL)
#define kPasteboardTypeFileURLPromise CFSTR("com.apple.pasteboard.promised-file-url")
#define kPasteboardTypeFilePromiseContent CFSTR("com.apple.pasteboard.promised-file-content-type")

extern CFTypeID PasteboardGetTypeID(void);
extern OSStatus PasteboardCreate(CFStringRef inName, PasteboardRef *outPasteboard);
extern PasteboardSyncFlags PasteboardSynchronize(PasteboardRef inPasteboard);
extern OSStatus PasteboardClear(PasteboardRef inPasteboard);
extern OSStatus PasteboardCopyName(PasteboardRef inPasteboard, CFStringRef *outName);
extern OSStatus PasteboardGetItemCount(PasteboardRef inPasteboard, ItemCount *outItemCount);
extern OSStatus PasteboardGetItemIdentifier(PasteboardRef inPasteboard, CFIndex inIndex,
                                            PasteboardItemID *outItem);
extern OSStatus PasteboardCopyItemFlavors(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                          CFArrayRef *outFlavorTypes);
extern OSStatus PasteboardGetItemFlavorFlags(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                             CFStringRef inFlavorType,
                                             PasteboardFlavorFlags *outFlags);
extern OSStatus PasteboardCopyItemFlavorData(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                             CFStringRef inFlavorType, CFDataRef *outData);
extern OSStatus PasteboardPutItemFlavor(PasteboardRef inPasteboard, PasteboardItemID inItem,
                                        CFStringRef inFlavorType, CFDataRef inData,
                                        PasteboardFlavorFlags inFlags);
extern OSStatus PasteboardSetPasteLocation(PasteboardRef inPasteboard, CFURLRef inPasteLocation);
extern OSStatus PasteboardCopyPasteLocation(PasteboardRef inPasteboard, CFURLRef *outPasteLocation);

#ifdef __cplusplus
}
#endif

#endif /* HISERVICES_H */

/* SPDX-License-Identifier: MPL-2.0 */
#ifndef HISERVICES_H
#define HISERVICES_H

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGGeometry.h>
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
#pragma pack(push, 2)
typedef struct ProcessSerialNumber {
    UInt32 highLongOfPSN;
    UInt32 lowLongOfPSN;
} ProcessSerialNumber;
#pragma pack(pop)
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

#ifdef __cplusplus
}
#endif

#endif /* HISERVICES_H */

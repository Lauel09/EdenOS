/* SPDX-License-Identifier: MPL-2.0 */
#ifndef PRINTCORE_H
#define PRINTCORE_H

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGGeometry.h>
#ifdef __OBJC__
#include <CoreGraphics/CoreGraphics.h>
#else
typedef void *CGContextRef;
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque PrintCore object types (MacOSX.sdk PMDefinitions.h ABI) */
typedef const void *PMObject;
typedef struct OpaquePMPrintSettings *PMPrintSettings;
typedef struct OpaquePMPageFormat *PMPageFormat;
typedef struct OpaquePMPrintSession *PMPrintSession;
typedef struct OpaquePMPrinter *PMPrinter;
typedef struct OpaquePMServer *PMServer;
typedef struct OpaquePMPreset *PMPreset;
typedef struct OpaquePMPaper *PMPaper;

#define kPMNoReference ((PMObject)NULL)

/* Geometry & resolution structs (MacOSX.sdk PMDefinitions.h ABI) */
typedef struct PMRect {
    double top;
    double left;
    double bottom;
    double right;
} PMRect;

typedef PMRect PMPaperMargins;

typedef struct PMResolution {
    double hRes;
    double vRes;
} PMResolution;

/* Orientation */
typedef UInt16 PMOrientation;
enum {
    kPMPortrait = 1,
    kPMLandscape = 2,
    kPMReversePortrait = 3,
    kPMReverseLandscape = 4
};

/* Duplex mode */
typedef UInt32 PMDuplexMode;
enum {
    kPMDuplexNone = 0x0001,
    kPMDuplexNoTumble = 0x0002,
    kPMDuplexTumble = 0x0003,
    kPMSimplexTumble = 0x0004
};

/* Destination type */
typedef UInt16 PMDestinationType;
enum {
    kPMDestinationInvalid = 0,
    kPMDestinationPrinter = 1,
    kPMDestinationFile = 2,
    kPMDestinationFax = 3,
    kPMDestinationPreview = 4,
    kPMDestinationProcessPDF = 5
};
#define kPMDestinationTypeDefault kPMDestinationPrinter

/* Data representation format */
typedef enum PMDataFormat {
    kPMDataFormatXMLDefault = 0,
    kPMDataFormatXMLMinimal = 1,
    kPMDataFormatXMLCompressed = 2
} PMDataFormat;

/* Document format constants */
#define kPMDocumentFormatDefault CFSTR("com.apple.documentformat.default")
#define kPMDocumentFormatPDF CFSTR("application/pdf")
#define kPMDocumentFormatPostScript CFSTR("application/postscript")

/* Page range constant */
enum {
    kPMAllPages = 0xFFFFFFFFU
};

/* PrintCore error codes (MacOSX.sdk PMErrors.h ABI) */
#ifndef noErr
#define noErr 0
#endif
#ifndef paramErr
#define paramErr (-50)
#endif
#ifndef memFullErr
#define memFullErr (-108)
#endif

enum {
    kPMNoError = noErr,
    kPMGeneralError = -30870,
    kPMOutOfScope = -30871,
    kPMInvalidParameter = paramErr,
    kPMNoDefaultPrinter = -30872,
    kPMNotImplemented = -30873,
    kPMNoSuchEntry = -30874,
    kPMInvalidPrintSettings = -30875,
    kPMInvalidPageFormat = -30876,
    kPMValueOutOfRange = -30877,
    kPMInvalidPrintSession = -30879,
    kPMInvalidPrinter = -30880,
    kPMObjectInUse = -30881,
    kPMInvalidIndex = -30882,
    kPMXMLParseError = -30884,
    kPMInvalidPrinterInfo = -30886,
    kPMInvalidValue = -30889,
    kPMInvalidTicket = -30891,
    kPMInvalidPaper = -30897,
    kPMAllocationFailure = memFullErr,
    kPMInternalError = kPMGeneralError,
    kPMNoDefaultItem = -9500,
    kPMKeyNotFound = -9589,
    kPMFileOrDirOperationFailed = -9634,
    kPMInvalidPrinterAddress = -9780
};

/* Lifecycle */
extern OSStatus PMRetain(PMObject object);
extern OSStatus PMRelease(PMObject object);

/* PMPaper */
extern OSStatus PMPaperCreateCustom(PMPrinter printer,
                                    CFStringRef id,
                                    CFStringRef name,
                                    double width,
                                    double height,
                                    const PMPaperMargins *margins,
                                    PMPaper *paperP);
extern OSStatus PMPaperGetWidth(PMPaper paper, double *paperWidth);
extern OSStatus PMPaperGetHeight(PMPaper paper, double *paperHeight);
extern OSStatus PMPaperGetMargins(PMPaper paper, PMPaperMargins *paperMargins);
extern OSStatus PMPaperGetPPDPaperName(PMPaper paper, CFStringRef *paperName);

/* PMPageFormat */
extern OSStatus PMCreatePageFormat(PMPageFormat *pageFormat);
extern OSStatus PMCreatePageFormatWithPMPaper(PMPageFormat *pageFormat, PMPaper paper);
extern OSStatus PMCopyPageFormat(PMPageFormat formatSrc, PMPageFormat formatDest);
extern OSStatus PMGetPageFormatPaper(PMPageFormat format, PMPaper *paper);
extern OSStatus PMGetAdjustedPageRect(PMPageFormat pageFormat, PMRect *pageRect);
extern OSStatus PMGetAdjustedPaperRect(PMPageFormat pageFormat, PMRect *paperRect);
extern OSStatus PMGetOrientation(PMPageFormat pageFormat, PMOrientation *orientation);
extern OSStatus PMSetOrientation(PMPageFormat pageFormat, PMOrientation orientation, Boolean lock);
extern OSStatus PMPageFormatCreateDataRepresentation(PMPageFormat pageFormat,
                                                     CFDataRef *data,
                                                     PMDataFormat format);
extern OSStatus PMPageFormatCreateWithDataRepresentation(CFDataRef data,
                                                         PMPageFormat *pageFormat);

/* PMPrintSettings */
extern OSStatus PMCreatePrintSettings(PMPrintSettings *printSettings);
extern OSStatus PMCopyPrintSettings(PMPrintSettings settingSrc, PMPrintSettings settingDest);
extern OSStatus PMPrintSettingsSetJobName(PMPrintSettings printSettings, CFStringRef name);
extern OSStatus PMPrintSettingsGetJobName(PMPrintSettings printSettings, CFStringRef *name);
extern OSStatus PMPrintSettingsSetValue(PMPrintSettings printSettings,
                                        CFStringRef key,
                                        CFTypeRef value,
                                        Boolean locked);
extern OSStatus PMPrintSettingsGetValue(PMPrintSettings printSettings,
                                        CFStringRef key,
                                        CFTypeRef *value);
extern OSStatus PMSetCopies(PMPrintSettings printSettings, UInt32 copies, Boolean lock);
extern OSStatus PMGetCopies(PMPrintSettings printSettings, UInt32 *copies);
extern OSStatus PMSetCollate(PMPrintSettings printSettings, Boolean collate);
extern OSStatus PMGetCollate(PMPrintSettings printSettings, Boolean *collate);
extern OSStatus PMSetDuplex(PMPrintSettings printSettings, PMDuplexMode duplexSetting);
extern OSStatus PMGetDuplex(PMPrintSettings printSettings, PMDuplexMode *duplexSetting);
extern OSStatus PMSetFirstPage(PMPrintSettings printSettings, UInt32 first, Boolean lock);
extern OSStatus PMGetFirstPage(PMPrintSettings printSettings, UInt32 *first);
extern OSStatus PMSetLastPage(PMPrintSettings printSettings, UInt32 last, Boolean lock);
extern OSStatus PMGetLastPage(PMPrintSettings printSettings, UInt32 *last);
extern OSStatus PMPrintSettingsCreateDataRepresentation(PMPrintSettings printSettings,
                                                        CFDataRef *data,
                                                        PMDataFormat format);
extern OSStatus PMPrintSettingsCreateWithDataRepresentation(CFDataRef data,
                                                            PMPrintSettings *printSettings);

/* PMPrinter */
extern PMPrinter PMPrinterCreateFromPrinterID(CFStringRef printerID);
extern CFStringRef PMPrinterGetID(PMPrinter printer);
extern OSStatus PMPrinterGetPaperList(PMPrinter printer, CFArrayRef *paperList);
extern OSStatus PMPrinterGetPrinterResolutionCount(PMPrinter printer, UInt32 *countP);
extern OSStatus PMPrinterGetIndexedPrinterResolution(PMPrinter printer,
                                                     UInt32 index,
                                                     PMResolution *resolutionP);
extern OSStatus PMPrinterSetOutputResolution(PMPrinter printer,
                                             PMPrintSettings printSettings,
                                             const PMResolution *resolutionP);
extern OSStatus PMPrinterGetOutputResolution(PMPrinter printer,
                                             PMPrintSettings printSettings,
                                             PMResolution *resolutionP);
extern OSStatus PMPrinterPrintWithFile(PMPrinter printer,
                                       PMPrintSettings settings,
                                       PMPageFormat format,
                                       CFStringRef mimeType,
                                       CFURLRef fileURL);

/* PMPrintSession & CG PDF rendering */
extern OSStatus PMCreateSession(PMPrintSession *printSession);
extern OSStatus PMSessionDefaultPageFormat(PMPrintSession printSession, PMPageFormat pageFormat);
extern OSStatus PMSessionDefaultPrintSettings(PMPrintSession printSession,
                                              PMPrintSettings printSettings);
extern OSStatus PMSessionGetCurrentPrinter(PMPrintSession printSession, PMPrinter *currentPrinter);
extern OSStatus PMSessionSetCurrentPMPrinter(PMPrintSession session, PMPrinter printer);
extern OSStatus PMSessionSetDestination(PMPrintSession printSession,
                                        PMPrintSettings printSettings,
                                        PMDestinationType destType,
                                        CFStringRef destFormat,
                                        CFURLRef destLocation);
extern OSStatus PMSessionGetDestinationType(PMPrintSession printSession,
                                            PMPrintSettings printSettings,
                                            PMDestinationType *destTypeP);
extern OSStatus PMSessionCopyDestinationFormat(PMPrintSession printSession,
                                               PMPrintSettings printSettings,
                                               CFStringRef *destFormatP);
extern OSStatus PMSessionCopyDestinationLocation(PMPrintSession printSession,
                                                 PMPrintSettings printSettings,
                                                 CFURLRef *destLocationP);
extern OSStatus PMSessionValidatePageFormat(PMPrintSession printSession,
                                            PMPageFormat pageFormat,
                                            Boolean *changed);
extern OSStatus PMSessionValidatePrintSettings(PMPrintSession printSession,
                                               PMPrintSettings printSettings,
                                               Boolean *changed);
extern OSStatus PMSessionBeginCGDocumentNoDialog(PMPrintSession printSession,
                                                 PMPrintSettings printSettings,
                                                 PMPageFormat pageFormat);
extern OSStatus PMSessionEndDocumentNoDialog(PMPrintSession printSession);
extern OSStatus PMSessionBeginPageNoDialog(PMPrintSession printSession,
                                           PMPageFormat pageFormat,
                                           const PMRect *pageFrame);
extern OSStatus PMSessionEndPageNoDialog(PMPrintSession printSession);
extern OSStatus PMSessionGetCGGraphicsContext(PMPrintSession printSession, CGContextRef *context);
extern OSStatus PMWorkflowSubmitPDFWithSettings(CFURLRef workflowItem,
                                                PMPrintSettings settings,
                                                CFURLRef pdfFile);

#ifdef __cplusplus
}
#endif

#endif /* PRINTCORE_H */

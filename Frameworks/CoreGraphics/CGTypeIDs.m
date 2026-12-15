/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CFTypeID values for the CoreGraphics types.
 *
 * The O2 types behind them are NSObjects, not CF objects, so CFGetTypeID()
 * cannot identify them; but callers compare CG*GetTypeID() results for
 * equality and uniqueness, so each type registers a distinct class with the
 * CF runtime and returns its ID (Apple registers its types the same way).
 */
#import <CoreFoundation/CFRuntime.h>
#import <CoreGraphics/CGColorSpace.h>
#import <CoreGraphics/CGColor.h>
#import <CoreGraphics/CGPath.h>
#import <CoreGraphics/CGImage.h>
#import <CoreGraphics/CGContext.h>
#import <CoreGraphics/CGDataProvider.h>
#import <CoreGraphics/CGDataConsumer.h>
#import <CoreGraphics/CGFont.h>
#import <CoreGraphics/CGFunction.h>
#import <CoreGraphics/CGGradient.h>
#import <CoreGraphics/CGLayer.h>
#import <CoreGraphics/CGPattern.h>
#import <CoreGraphics/CGShading.h>
#import <CoreGraphics/CGPDFDocument.h>
#import <CoreGraphics/CGPDFPage.h>
#import <CoreGraphics/CGRenderingBufferProvider.h>
#import <CoreGraphics/CGColorConversionInfo.h>
#include <pthread.h>

static const CFRuntimeClass kCGColorSpaceClass = {.className = "CGColorSpace"};
static const CFRuntimeClass kCGColorClass = {.className = "CGColor"};
static const CFRuntimeClass kCGPathClass = {.className = "CGPath"};
static const CFRuntimeClass kCGImageClass = {.className = "CGImage"};
static const CFRuntimeClass kCGContextClass = {.className = "CGContext"};
static const CFRuntimeClass kCGDataProviderClass = {.className = "CGDataProvider"};
static const CFRuntimeClass kCGDataConsumerClass = {.className = "CGDataConsumer"};
static const CFRuntimeClass kCGFontClass = {.className = "CGFont"};
static const CFRuntimeClass kCGFunctionClass = {.className = "CGFunction"};
static const CFRuntimeClass kCGGradientClass = {.className = "CGGradient"};
static const CFRuntimeClass kCGLayerClass = {.className = "CGLayer"};
static const CFRuntimeClass kCGPatternClass = {.className = "CGPattern"};
static const CFRuntimeClass kCGShadingClass = {.className = "CGShading"};
static const CFRuntimeClass kCGPDFDocumentClass = {.className = "CGPDFDocument"};
static const CFRuntimeClass kCGPDFPageClass = {.className = "CGPDFPage"};
static const CFRuntimeClass kCGRenderingBufferProviderClass = {.className = "CGRenderingBufferProvider"};
static const CFRuntimeClass kCGColorConversionInfoClass = {.className = "CGColorConversionInfo"};

static CFTypeID sColorSpace, sColor, sPath, sImage, sContext, sDataProvider,
    sDataConsumer, sFont, sFunction, sGradient, sLayer, sPattern, sShading,
    sPDFDocument, sPDFPage, sRenderingBufferProvider, sColorConversionInfo;
static pthread_once_t sOnce = PTHREAD_ONCE_INIT;

static void registerTypes(void) {
    sColorSpace = _CFRuntimeRegisterClass(&kCGColorSpaceClass);
    sColor = _CFRuntimeRegisterClass(&kCGColorClass);
    sPath = _CFRuntimeRegisterClass(&kCGPathClass);
    sImage = _CFRuntimeRegisterClass(&kCGImageClass);
    sContext = _CFRuntimeRegisterClass(&kCGContextClass);
    sDataProvider = _CFRuntimeRegisterClass(&kCGDataProviderClass);
    sDataConsumer = _CFRuntimeRegisterClass(&kCGDataConsumerClass);
    sFont = _CFRuntimeRegisterClass(&kCGFontClass);
    sFunction = _CFRuntimeRegisterClass(&kCGFunctionClass);
    sGradient = _CFRuntimeRegisterClass(&kCGGradientClass);
    sLayer = _CFRuntimeRegisterClass(&kCGLayerClass);
    sPattern = _CFRuntimeRegisterClass(&kCGPatternClass);
    sShading = _CFRuntimeRegisterClass(&kCGShadingClass);
    sPDFDocument = _CFRuntimeRegisterClass(&kCGPDFDocumentClass);
    sPDFPage = _CFRuntimeRegisterClass(&kCGPDFPageClass);
    sRenderingBufferProvider = _CFRuntimeRegisterClass(&kCGRenderingBufferProviderClass);
    sColorConversionInfo = _CFRuntimeRegisterClass(&kCGColorConversionInfoClass);
}

#define CG_TYPE_ID(var) do { pthread_once(&sOnce, registerTypes); return var; } while (0)

CFTypeID CGColorSpaceGetTypeID(void) { CG_TYPE_ID(sColorSpace); }
CFTypeID CGColorGetTypeID(void) { CG_TYPE_ID(sColor); }
CFTypeID CGPathGetTypeID(void) { CG_TYPE_ID(sPath); }
CFTypeID CGImageGetTypeID(void) { CG_TYPE_ID(sImage); }
CFTypeID CGContextGetTypeID(void) { CG_TYPE_ID(sContext); }
CFTypeID CGDataProviderGetTypeID(void) { CG_TYPE_ID(sDataProvider); }
CFTypeID CGDataConsumerGetTypeID(void) { CG_TYPE_ID(sDataConsumer); }
CFTypeID CGFontGetTypeID(void) { CG_TYPE_ID(sFont); }
CFTypeID CGFunctionGetTypeID(void) { CG_TYPE_ID(sFunction); }
CFTypeID CGGradientGetTypeID(void) { CG_TYPE_ID(sGradient); }
CFTypeID CGLayerGetTypeID(void) { CG_TYPE_ID(sLayer); }
CFTypeID CGPatternGetTypeID(void) { CG_TYPE_ID(sPattern); }
CFTypeID CGShadingGetTypeID(void) { CG_TYPE_ID(sShading); }
CFTypeID CGPDFDocumentGetTypeID(void) { CG_TYPE_ID(sPDFDocument); }
CFTypeID CGPDFPageGetTypeID(void) { CG_TYPE_ID(sPDFPage); }
CFTypeID CGRenderingBufferProviderGetTypeID(void) { CG_TYPE_ID(sRenderingBufferProvider); }
CFTypeID CGColorConversionInfoGetTypeID(void) { CG_TYPE_ID(sColorConversionInfo); }

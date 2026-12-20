/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreUI.h -- Clean-room Apple-compatible CoreUI PrivateFramework.
 *
 * Public API and ABI surface for PrivateFrameworks/CoreUI.framework:
 *   - CUICatalog (BOM-backed Assets.car reader)
 *   - CUIThemeRendition, CUINamedImage, CUINamedColor, CUINamedData
 *   - Direct C APIs in <CoreUI/car.h>, <CoreUI/bom.h>, <CoreUI/deepmap2.h>
 */

#ifndef EDEN_COREUI_H
#define EDEN_COREUI_H

#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSData.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSError.h>
#include "bom.h"
#include "lzfse.h"
#include "deepmap2.h"
#include "car.h"

#import <CoreGraphics/CGImage.h>
#import <CoreGraphics/CGColor.h>

#ifndef NS_ASSUME_NONNULL_BEGIN
#define NS_ASSUME_NONNULL_BEGIN _Pragma("clang assume_nonnull begin")
#define NS_ASSUME_NONNULL_END   _Pragma("clang assume_nonnull end")
#endif

#ifndef NS_ENUM
#define NS_ENUM(_type, _name) enum _name : _type _name; enum _name : _type
#endif

#if defined(__cplusplus)
#define CUI_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define CUI_EXTERN extern __attribute__((visibility("default")))
#endif

NS_ASSUME_NONNULL_BEGIN

CUI_EXTERN const double CoreUIVersionNumber;
CUI_EXTERN const unsigned char CoreUIVersionString[];
CUI_EXTERN NSString *const CoreUIErrorDomain;

typedef NS_ENUM(NSInteger, CUIDisplayGamut) {
    CUIDisplayGamutSRGB = 0,
    CUIDisplayGamutP3   = 1
};

typedef NS_ENUM(NSInteger, CUIDeviceIdiom) {
    CUIDeviceIdiomUniversal = 0,
    CUIDeviceIdiomPhone     = 1,
    CUIDeviceIdiomPad       = 2,
    CUIDeviceIdiomTV        = 3,
    CUIDeviceIdiomCar       = 4,
    CUIDeviceIdiomWatch     = 5,
    CUIDeviceIdiomMac       = 0
};

/* ========================================================================= */
/* CUIThemeRendition                                                         */
/* ========================================================================= */

CUI_EXTERN
@interface CUIThemeRendition : NSObject

@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly) CGFloat scale;
@property (nonatomic, readonly) uint16_t layout;
@property (nonatomic, readonly) uint32_t pixelWidth;
@property (nonatomic, readonly) uint32_t pixelHeight;
@property (nonatomic, readonly) NSSize size; /* points */
@property (nonatomic, readonly) BOOL isVectorBased;
@property (nonatomic, readonly, copy, nullable) NSString *utiType;
@property (nonatomic, readonly, nullable) NSData *rawData;
@property (nonatomic, readonly, nullable) NSData *bitmapData;
@property (nonatomic, readonly) uint32_t bytesPerRow;
@property (nonatomic, readonly) uint32_t bytesPerPixel;
@property (nonatomic, readonly) cui_pixfmt_t pixelFormat;

@end

/* ========================================================================= */
/* CUINamedImage                                                             */
/* ========================================================================= */

CUI_EXTERN
@interface CUINamedImage : NSObject

@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly) CGFloat scale;
@property (nonatomic, readonly) NSSize size;      /* points */
@property (nonatomic, readonly) NSSize pixelSize; /* pixels */
@property (nonatomic, readonly) uint32_t pixelWidth;
@property (nonatomic, readonly) uint32_t pixelHeight;
@property (nonatomic, readonly) uint16_t layout;
@property (nonatomic, readonly) BOOL isVectorBased;
@property (nonatomic, readonly, nullable) NSData *bitmapData;
@property (nonatomic, readonly) uint32_t bytesPerRow;
@property (nonatomic, readonly) uint32_t bytesPerPixel;
@property (nonatomic, readonly) cui_pixfmt_t pixelFormat;
@property (nonatomic, readonly, nullable) NSData *rawData;
@property (nonatomic, readonly, copy, nullable) NSString *utiType;

/* Caller owns returned CGImageRef (CFRelease / CGImageRelease). */
- (nullable CGImageRef)createCGImage;

@end

/* ========================================================================= */
/* CUINamedColor                                                             */
/* ========================================================================= */

CUI_EXTERN
@interface CUINamedColor : NSObject

@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly) uint32_t colorSpaceID;
@property (nonatomic, readonly) uint32_t componentCount;
@property (nonatomic, readonly) CGFloat redComponent;
@property (nonatomic, readonly) CGFloat greenComponent;
@property (nonatomic, readonly) CGFloat blueComponent;
@property (nonatomic, readonly) CGFloat alphaComponent;
@property (nonatomic, readonly, copy) NSArray *components;
@property (nonatomic, readonly, nullable) CGColorRef cgColor;

@end

/* ========================================================================= */
/* CUINamedData                                                              */
/* ========================================================================= */

CUI_EXTERN
@interface CUINamedData : NSObject

@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly, copy, nullable) NSString *utiType;
@property (nonatomic, readonly, nullable) NSData *data;

@end

/* ========================================================================= */
/* CUICatalog                                                                */
/* ========================================================================= */

CUI_EXTERN
@interface CUICatalog : NSObject

@property (nonatomic, readonly) uint32_t renditionCount;
@property (nonatomic, readonly) uint32_t facetCount;
@property (nonatomic, readonly, copy) NSArray *allImageNames;
@property (nonatomic, readonly, copy) NSArray *allColorNames;

- (nullable instancetype)initWithURL:(NSURL *)url error:(NSError * _Nullable * _Nullable)error;
- (nullable instancetype)initWithData:(NSData *)data error:(NSError * _Nullable * _Nullable)error;
- (nullable instancetype)initWithName:(NSString *)name
                           fromBundle:(NSBundle *)bundle
                                error:(NSError * _Nullable * _Nullable)error;

- (BOOL)hasAppearanceNamed:(NSString *)appearanceName;

- (nullable CUIThemeRendition *)renditionWithName:(NSString *)name
                                      scaleFactor:(CGFloat)scale
                                   appearanceName:(nullable NSString *)appearanceName;

- (nullable CUIThemeRendition *)renditionWithName:(NSString *)name
                                      scaleFactor:(CGFloat)scale
                                     displayGamut:(CUIDisplayGamut)gamut
                                   appearanceName:(nullable NSString *)appearanceName;

- (nullable CUINamedImage *)imageWithName:(NSString *)name scaleFactor:(CGFloat)scale;
- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                             displayGamut:(CUIDisplayGamut)gamut;
- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                           appearanceName:(nullable NSString *)appearanceName;
- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                              deviceIdiom:(CUIDeviceIdiom)idiom
                           appearanceName:(nullable NSString *)appearanceName;
- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                              desiredSize:(CGSize)desiredSize;
- (nullable CUINamedImage *)iconImageWithName:(NSString *)name
                                  scaleFactor:(CGFloat)scale
                                    pointSize:(CGFloat)pointSize;
- (nullable CGImageRef)createIconImageWithName:(NSString *)name
                                   scaleFactor:(CGFloat)scale
                                     pointSize:(CGFloat)pointSize;

- (nullable CUINamedColor *)colorWithName:(NSString *)name
                             displayGamut:(CUIDisplayGamut)gamut;
- (nullable CUINamedColor *)colorWithName:(NSString *)name
                             displayGamut:(CUIDisplayGamut)gamut
                           appearanceName:(nullable NSString *)appearanceName;

- (nullable CUINamedData *)dataWithName:(NSString *)name;

@end

NS_ASSUME_NONNULL_END

#import "HarmonyTheme.h"
#import "CoreUISymbols.h"

#endif /* EDEN_COREUI_H */

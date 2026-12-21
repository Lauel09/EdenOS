// SPDX-License-Identifier: MPL-2.0
//
// PDFKitPlatform.h — Platform macros & type aliases for EdenOS PDFKit.framework
// Copyright (C) 2026 EdenOS Contributors

#ifndef PDFKIT_PLATFORM_H
#define PDFKIT_PLATFORM_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <AppKit/AppKit.h>

#ifdef __cplusplus
#define PDFKIT_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define PDFKIT_EXTERN extern __attribute__((visibility("default")))
#endif

#define PDFKIT_EXPORT PDFKIT_EXTERN
#define PDFKIT_CLASS_AVAILABLE(...) __attribute__((visibility("default")))

typedef NSView PDFKitPlatformView;
typedef NSColor PDFKitPlatformColor;
typedef NSImage PDFKitPlatformImage;
typedef NSFont PDFKitPlatformFont;
typedef NSBezierPath PDFKitPlatformBezierPath;
typedef NSEvent PDFKitPlatformEvent;
typedef NSEdgeInsets PDFKitPlatformEdgeInsets;
typedef NSRect PDFRect;
typedef NSPoint PDFPoint;
typedef NSSize PDFSize;

#endif /* PDFKIT_PLATFORM_H */

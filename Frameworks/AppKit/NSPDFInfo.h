/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPDFInfo — value object describing a PDF export. */
#ifndef EDEN_NS_PDF_INFO_H
#define EDEN_NS_PDF_INFO_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, NSPaperOrientation) {
    NSPaperOrientationPortrait = 0,
    NSPaperOrientationLandscape = 1,
};

@interface NSPDFInfo : NSObject <NSCopying, NSCoding>

@property (nullable, copy) NSURL *URL;
@property (getter=isFileExtensionHidden) BOOL fileExtensionHidden;
@property (copy) NSArray<NSString *> *tagNames;
@property NSPaperOrientation orientation;
@property CGSize paperSize;
@property (readonly, strong) NSMutableDictionary *attributes;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_PDF_INFO_H */

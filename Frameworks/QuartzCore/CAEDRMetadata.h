/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#import <Foundation/Foundation.h>

@interface CAEDRMetadata : NSObject <NSCopying> {
    NSInteger _kind;
    NSData *_displayInfo;
    NSData *_contentInfo;
    NSData *_ambientViewingEnvironment;
    float _minLuminance;
    float _maxLuminance;
    float _opticalOutputScale;
}

+ (CAEDRMetadata *)HDR10MetadataWithDisplayInfo:(NSData *)displayData
                                    contentInfo:(NSData *)contentData
                             opticalOutputScale:(float)scale;

+ (CAEDRMetadata *)HDR10MetadataWithMinLuminance:(float)minNits
                                    maxLuminance:(float)maxNits
                              opticalOutputScale:(float)scale;

+ (CAEDRMetadata *)HLGMetadataWithAmbientViewingEnvironment:(NSData *)data;

+ (CAEDRMetadata *)HLGMetadata;

+ (BOOL)isAvailable;

@end

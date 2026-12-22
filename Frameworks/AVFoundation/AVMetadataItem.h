/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVMETADATAITEM_H
#define EDEN_AVFOUNDATION_AVMETADATAITEM_H

#import <Foundation/Foundation.h>
#import <CoreMedia/CoreMedia.h>
#import <AVFoundation/AVMediaFormat.h>

@interface AVMetadataItem : NSObject <NSCopying, NSMutableCopying>

@property (nonatomic, readonly, copy) id<NSObject, NSCopying> key;
@property (nonatomic, readonly, copy) AVMetadataKeySpace keySpace;
@property (nonatomic, readonly, copy) AVMetadataKey commonKey;
@property (nonatomic, readonly, copy) AVMetadataIdentifier identifier;
@property (nonatomic, readonly, copy) NSLocale *locale;
@property (nonatomic, readonly, copy) NSString *extendedLanguageTag;
@property (nonatomic, readonly) CMTime time;
@property (nonatomic, readonly) CMTime duration;
@property (nonatomic, readonly, copy) NSString *dataType;
@property (nonatomic, readonly, copy) id<NSObject, NSCopying> value;
@property (nonatomic, readonly, copy) NSDictionary *extraAttributes;

@property (nonatomic, readonly) NSString *stringValue;
@property (nonatomic, readonly) NSNumber *numberValue;
@property (nonatomic, readonly) NSDate *dateValue;
@property (nonatomic, readonly) NSData *dataValue;

+ (NSArray *)metadataItemsFromArray:(NSArray *)metadataItems
                                              withKey:(id)key
                                             keySpace:(AVMetadataKeySpace)keySpace;
+ (NSArray *)metadataItemsFromArray:(NSArray *)metadataItems
                                           withLocale:(NSLocale *)locale;

@end

@interface AVMutableMetadataItem : AVMetadataItem

+ (AVMutableMetadataItem *)metadataItem;

@property (nonatomic, readwrite, copy) id<NSObject, NSCopying> key;
@property (nonatomic, readwrite, copy) AVMetadataKeySpace keySpace;
@property (nonatomic, readwrite, copy) AVMetadataIdentifier identifier;
@property (nonatomic, readwrite, copy) NSLocale *locale;
@property (nonatomic, readwrite, copy) NSString *extendedLanguageTag;
@property (nonatomic, readwrite) CMTime time;
@property (nonatomic, readwrite) CMTime duration;
@property (nonatomic, readwrite, copy) NSString *dataType;
@property (nonatomic, readwrite, copy) id<NSObject, NSCopying> value;
@property (nonatomic, readwrite, copy) NSDictionary *extraAttributes;

@end

#endif /* EDEN_AVFOUNDATION_AVMETADATAITEM_H */

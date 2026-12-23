/* SPDX-License-Identifier: MPL-2.0 */
#ifndef OSAKIT_OSALANGUAGE_H
#define OSAKIT_OSALANGUAGE_H

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class OSAScript;

typedef NS_OPTIONS(NSUInteger, OSALanguageFeatures) {
    OSASupportsCompiling = 0x0002,
    OSASupportsGetSource = 0x0004,
    OSASupportsAECoercion = 0x0008,
    OSASupportsAESending = 0x0010,
    OSASupportsRecording = 0x0020,
    OSASupportsConvenience = 0x0040,
    OSASupportsDialects = 0x0080,
    OSASupportsEventHandling = 0x0100,
};

@interface OSALanguage : NSObject

+ (NSArray *)availableLanguages;
+ (nullable OSALanguage *)languageForName:(NSString *)name;
+ (nullable OSALanguage *)defaultLanguage;
+ (void)setDefaultLanguage:(OSALanguage *)defaultLanguage;

@property (nullable, readonly, copy) NSString *name;
@property (nullable, readonly, copy) NSString *info;
@property (nullable, readonly, copy) NSString *version;
@property (readonly) OSType type;
@property (readonly) OSType subType;
@property (readonly) OSType manufacturer;
@property (readonly) OSALanguageFeatures features;
@property (getter=isThreadSafe, readonly) BOOL threadSafe;

@end

NS_ASSUME_NONNULL_END

#endif /* OSAKIT_OSALANGUAGE_H */

/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

@class NSSound, NSPasteboard, NSURL;
APPKIT_EXPORT NSString *const NSSoundPboardType;

@protocol NSSoundDelegate <NSObject>
@optional
- (void)sound:(NSSound *)sound didFinishPlaying:(BOOL)flag;
@end

@interface NSSound : NSObject <NSCopying> {
    NSString *_name;
    NSData *_data;
    NSTimeInterval _duration;
    float _volume;
    BOOL _loops;
    BOOL _playing;
    NSURL *_url;
    id _delegate;
}

+ (NSArray *)soundUnfilteredFileTypes;
+ (NSArray *)soundUnfilteredTypes;
+ (NSSound *)soundNamed:(NSString *)name;
+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard;
+ (BOOL)supportsSecureCoding;
+ (NSArray *)readableTypesForPasteboard:(NSPasteboard *)pasteboard;

- (id)initWithContentsOfFile:(NSString *)path byReference:(BOOL)byReference;
- (id)initWithContentsOfURL:(NSURL *)url byReference:(BOOL)byReference;
- (id)initWithData:(NSData *)data;
- (BOOL)setName:(NSString *)name;
- (NSURL *)url;
- (id)delegate;
- (void)setDelegate:(id)delegate;
- (id)initWithPasteboard:(NSPasteboard *)pasteboard;
- (id)initWithPasteboardPropertyList:(id)propertyList ofType:(NSString *)type;
- (id)pasteboardPropertyListForType:(NSString *)type;
- (NSArray *)writableTypesForPasteboard:(NSPasteboard *)pasteboard;
- (void)writeToPasteboard:(NSPasteboard *)pasteboard;

- (BOOL)play;
- (BOOL)pause;
- (BOOL)resume;
- (BOOL)stop;

@property float volume;
@property BOOL loops;
@property (getter=isPlaying, readonly) BOOL playing;
@property (readonly, copy) NSString *name;
@property (readonly) NSTimeInterval duration;
@property (readonly) NSTimeInterval currentTime;

@end

@interface NSBundle (NSSound)
- (NSString *)pathForSoundResource:(NSString *)sound;
@end

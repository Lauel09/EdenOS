/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSSound.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSPasteboard.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSFileManager.h>
#include <math.h>
#include <string.h>
#import <Foundation/NSTimer.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSDate.h>
#import <objc/runtime.h>
static char kSoundTimerKey;
static char kSoundStartKey;
static char kSoundOffsetKey;
static char kSoundPausedKey;

extern id objc_storeWeak(id *location, id object);
extern id objc_loadWeakRetained(id *location);
extern void objc_destroyWeak(id *location);

static NSString *const kEdenSoundModernPasteboardType = @"com.apple.cocoa.pasteboard.sound";

static NSMutableDictionary *sNamedSounds = nil;
static NSArray *sSoundFileTypes = nil;

static uint32_t ReadBE32(const unsigned char *bytes) {
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
}

static uint16_t __attribute__((unused)) ReadBE16(const unsigned char *bytes) {
    return (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
}

static double ReadExtended80(const unsigned char *bytes) {
    int sign = (bytes[0] & 0x80) ? -1 : 1;
    int exponent = ((bytes[0] & 0x7F) << 8) | bytes[1];
    uint64_t mantissa = ((uint64_t)bytes[2] << 56) | ((uint64_t)bytes[3] << 48) |
                        ((uint64_t)bytes[4] << 40) | ((uint64_t)bytes[5] << 32) |
                        ((uint64_t)bytes[6] << 24) | ((uint64_t)bytes[7] << 16) |
                        ((uint64_t)bytes[8] << 8) | (uint64_t)bytes[9];
    if (exponent == 0 && mantissa == 0)
        return 0.0;
    return sign * ldexp((double)mantissa, exponent - 16383 - 63);
}

static BOOL ParseAIFFDuration(NSData *data, NSTimeInterval *outDuration) {
    if (data == nil || [data length] < 12)
        return NO;
    const unsigned char *bytes = (const unsigned char *)[data bytes];
    NSUInteger length = [data length];
    if (memcmp(bytes, "FORM", 4) != 0)
        return NO;
    if (memcmp(bytes + 8, "AIFF", 4) != 0 && memcmp(bytes + 8, "AIFC", 4) != 0)
        return NO;

    BOOL hasCommon = NO;
    BOOL hasSound = NO;
    uint32_t frames = 0;
    double sampleRate = 0.0;
    NSUInteger offset = 12;
    while (offset + 8 <= length) {
        const unsigned char *header = bytes + offset;
        uint32_t chunkSize = ReadBE32(header + 4);
        NSUInteger payload = offset + 8;
        if (payload + chunkSize > length)
            break;
        if (memcmp(header, "COMM", 4) == 0 && chunkSize >= 18) {
            frames = ReadBE32(bytes + payload + 2);
            sampleRate = ReadExtended80(bytes + payload + 8);
            hasCommon = YES;
        } else if (memcmp(header, "SSND", 4) == 0) {
            hasSound = YES;
        }
        offset = payload + chunkSize + (chunkSize & 1u);
    }
    if (!hasCommon || !hasSound || sampleRate <= 0.0)
        return NO;
    *outDuration = (NSTimeInterval)frames / sampleRate;
    return YES;
}

@implementation NSSound

+ (NSArray *)soundUnfilteredFileTypes {
    if (sSoundFileTypes == nil) {
        sSoundFileTypes = [[NSArray alloc]
            initWithObjects:@"aiff", @"AIFF", @"aif", @"AIF", @"aifc", @"AIFC",
                            @"wav", @"WAV", @"snd", @"SND", @"au", @"AU",
                            @"mp3", @"MP3", @"m4p", @"m4a", @"caf", @"aac", nil];
    }
    return sSoundFileTypes;
}

+ (NSArray *)soundUnfilteredTypes {
    return [self soundUnfilteredFileTypes];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard {
    if (pasteboard == nil)
        return NO;
    NSString *available = [pasteboard availableTypeFromArray:[self readableTypesForPasteboard:pasteboard]];
    return available != nil;
}

+ (NSArray *)readableTypesForPasteboard:(NSPasteboard *)pasteboard {
    (void)pasteboard;
    return [NSArray arrayWithObjects:kEdenSoundModernPasteboardType, NSSoundPboardType, nil];
}

+ (NSSound *)soundNamed:(NSString *)name {
    if (name == nil)
        return nil;
    @synchronized ([NSSound class]) {
        if (sNamedSounds == nil)
            sNamedSounds = [[NSMutableDictionary alloc] init];
        NSSound *known = [sNamedSounds objectForKey:name];
        if (known != nil)
            return known;
    }

    NSArray *types = [self soundUnfilteredFileTypes];
    NSMutableArray *paths = [NSMutableArray array];
    NSString *extension = [name pathExtension];
    NSString *base = name;
    if ([extension length] > 0 && [types containsObject:extension]) {
        base = [name stringByDeletingPathExtension];
        types = [NSArray arrayWithObject:extension];
    }
    NSEnumerator *typeEnumerator = [types objectEnumerator];
    NSString *type;
    while ((type = [typeEnumerator nextObject]) != nil) {
        NSString *path = [[NSBundle mainBundle] pathForResource:base ofType:type];
        if (path != nil)
            [paths addObject:path];
    }
    NSArray *libraries = NSSearchPathForDirectoriesInDomains(NSLibraryDirectory,
                                                             NSAllDomainsMask, YES);
    NSEnumerator *libraryEnumerator = [libraries objectEnumerator];
    NSString *library;
    while ((library = [libraryEnumerator nextObject]) != nil) {
        NSEnumerator *typeEnumerator2 = [types objectEnumerator];
        while ((type = [typeEnumerator2 nextObject]) != nil) {
            NSString *filename = [base stringByAppendingPathExtension:type];
            [paths addObject:[[library stringByAppendingPathComponent:@"Sounds"]
                                 stringByAppendingPathComponent:filename]];
        }
    }
    NSEnumerator *pathEnumerator = [paths objectEnumerator];
    NSString *path;
    while ((path = [pathEnumerator nextObject]) != nil) {
        if (![[NSFileManager defaultManager] fileExistsAtPath:path])
            continue;
        NSSound *sound = [[[self alloc] initWithContentsOfFile:path
                                                   byReference:YES] autorelease];
        if (sound == nil)
            continue;
        [sound setName:name];
        return sound;
    }
    return nil;
}

- (instancetype)_initWithData:(NSData *)data {
    self = [super init];
    if (self == nil)
        return nil;
    NSTimeInterval duration = 0.0;
    if (!ParseAIFFDuration(data, &duration)) {
        [self release];
        return nil;
    }
    _data = [data copy];
    _duration = duration;
    _volume = 1.0f;
    _loops = NO;
    _playing = NO;
    return self;
}

- (instancetype)init {
    [self release];
    return nil;
}

- (id)initWithData:(NSData *)data {
    return [self _initWithData:data];
}

- (id)initWithContentsOfFile:(NSString *)path byReference:(BOOL)byReference {
    (void)byReference;
    if (path == nil)
        return nil;
    NSData *data = [NSData dataWithContentsOfFile:path];
    if (data == nil)
        return nil;
    self = [self _initWithData:data];
    if (self != nil)
        _url = [[NSURL fileURLWithPath:path] retain];
    return self;
}

- (id)initWithContentsOfURL:(NSURL *)url byReference:(BOOL)byReference {
    if (url == nil || ![url isFileURL])
        return nil;
    if ([self initWithContentsOfFile:[url path] byReference:byReference] == nil)
        return nil;
    [_url release];
    _url = [url retain];
    return self;
}

- (NSURL *)url {
    return _url;
}

- (id)delegate {
    return [objc_loadWeakRetained(&_delegate) autorelease];
}

- (void)setDelegate:(id)delegate {
    objc_storeWeak(&_delegate, delegate);
}

- (id)pasteboardPropertyListForType:(NSString *)type {
    if (![type isEqualToString:kEdenSoundModernPasteboardType] || _data == nil)
        return nil;
    return [NSDictionary dictionaryWithObject:_data forKey:@"NSData"];
}

- (id)initWithPasteboardPropertyList:(id)propertyList ofType:(NSString *)type {
    if (![type isEqualToString:kEdenSoundModernPasteboardType])
        return nil;
    if (![propertyList isKindOfClass:[NSDictionary class]])
        return nil;
    NSData *data = [(NSDictionary *)propertyList objectForKey:@"NSData"];
    if (data == nil)
        return nil;
    return [self _initWithData:data];
}

- (NSArray *)writableTypesForPasteboard:(NSPasteboard *)pasteboard {
    (void)pasteboard;
    return [NSArray arrayWithObject:kEdenSoundModernPasteboardType];
}

- (void)writeToPasteboard:(NSPasteboard *)pasteboard {
    if (pasteboard == nil)
        return;
    NSArray *types = [NSArray arrayWithObjects:kEdenSoundModernPasteboardType, NSSoundPboardType, nil];
    [pasteboard declareTypes:types owner:nil];
    id plist = [self pasteboardPropertyListForType:kEdenSoundModernPasteboardType];
    if (plist != nil) {
        [pasteboard setPropertyList:plist forType:kEdenSoundModernPasteboardType];
        [pasteboard setPropertyList:plist forType:NSSoundPboardType];
    }
}

- (id)initWithPasteboard:(NSPasteboard *)pasteboard {
    if (pasteboard == nil)
        return nil;
    NSArray *types = [NSArray arrayWithObjects:kEdenSoundModernPasteboardType, NSSoundPboardType, nil];
    NSString *type = [pasteboard availableTypeFromArray:types];
    if (type == nil)
        return nil;
    id plist = [pasteboard propertyListForType:type];
    if (plist == nil)
        return nil;
    return [self initWithPasteboardPropertyList:plist ofType:type];
}

- (void)dealloc {
    objc_destroyWeak(&_delegate);
    if (_name != nil) {
        @synchronized ([NSSound class]) {
            if (sNamedSounds != nil && [sNamedSounds objectForKey:_name] == self)
                [sNamedSounds removeObjectForKey:_name];
        }
    }
    [_name release];
    [_data release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    NSSound *copy = [[[self class] alloc] initWithData:_data];
    if (copy != nil)
        copy.volume = _volume;
    return copy;
}

- (NSString *)name {
    return _name;
}

- (BOOL)setName:(NSString *)name {
    @synchronized ([NSSound class]) {
        if (sNamedSounds == nil)
            sNamedSounds = [[NSMutableDictionary alloc] init];
        if (name != nil) {
            NSSound *existing = [sNamedSounds objectForKey:name];
            if (existing != nil && existing != self)
                return NO;
        }
        if (_name != nil)
            [sNamedSounds removeObjectForKey:_name];
        NSString *copy = [name copy];
        [_name release];
        _name = copy;
        if (_name != nil)
            [sNamedSounds setObject:self forKey:_name];
    }
    return YES;
}

- (float)volume {
    return _volume;
}

- (void)setVolume:(float)volume {
    if (volume < 0.0f)
        volume = 0.0f;
    if (volume > 1.0f)
        volume = 1.0f;
    _volume = volume;
}

- (BOOL)loops {
    return _loops;
}

- (void)setLoops:(BOOL)loops {
    _loops = loops;
}

- (BOOL)isPlaying {
    return _playing;
}

- (NSTimeInterval)duration {
    return _duration;
}

- (NSTimeInterval)_edenCurrentTime {
    NSTimeInterval offset=[objc_getAssociatedObject(self,&kSoundOffsetKey) doubleValue];
    NSDate *start=objc_getAssociatedObject(self,&kSoundStartKey);
    if(_playing && start!=nil)
        offset+= -[start timeIntervalSinceNow];
    if(_duration>0.0 && offset>_duration)
        offset=_duration;
    if(offset<0.0)
        offset=0.0;
    return offset;
}

- (void)_edenSoundTick:(NSTimer *)timer {
    (void)timer;
    if(!_playing)
        return;
    NSTimeInterval current=[self _edenCurrentTime];
    if(_duration>0.0 && current>=_duration){
        if(_loops){
            objc_setAssociatedObject(self,&kSoundOffsetKey,[NSNumber numberWithDouble:0.0],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            objc_setAssociatedObject(self,&kSoundStartKey,[NSDate date],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            return;
        }
        [self _edenFinishPlaying:YES];
    }
}

- (void)_edenFinishPlaying:(BOOL)flag {
    NSTimer *timer=objc_getAssociatedObject(self,&kSoundTimerKey);
    [timer invalidate];
    objc_setAssociatedObject(self,&kSoundTimerKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundStartKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundOffsetKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundPausedKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    _playing=NO;
    id delegate=[self delegate];
    if([delegate respondsToSelector:@selector(sound:didFinishPlaying:)])
        [delegate sound:self didFinishPlaying:flag];
}

- (NSTimeInterval)currentTime {
    return [self _edenCurrentTime];
}

- (BOOL)play {
    if(_data==nil)
        return NO;
    if(_playing)
        return YES;
    NSTimer *existing=objc_getAssociatedObject(self,&kSoundTimerKey);
    if(existing!=nil)
        [existing invalidate];
    objc_setAssociatedObject(self,&kSoundOffsetKey,[NSNumber numberWithDouble:[self _edenCurrentTime]],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundStartKey,[NSDate date],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundPausedKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    _playing=YES;
    if(_duration>0.0){
        NSTimer *timer=[[NSTimer timerWithTimeInterval:0.05 target:self selector:@selector(_edenSoundTick:) userInfo:nil repeats:YES] retain];
        [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSDefaultRunLoopMode];
        [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSModalPanelRunLoopMode];
        objc_setAssociatedObject(self,&kSoundTimerKey,timer,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [timer release];
    }
    return YES;
}

- (BOOL)pause {
    if(!_playing)
        return NO;
    NSTimeInterval current=[self _edenCurrentTime];
    NSTimer *timer=objc_getAssociatedObject(self,&kSoundTimerKey);
    [timer invalidate];
    objc_setAssociatedObject(self,&kSoundTimerKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundStartKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundOffsetKey,[NSNumber numberWithDouble:current],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundPausedKey,[NSNumber numberWithBool:YES],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    _playing=NO;
    return YES;
}

- (BOOL)resume {
    if(_playing || ![objc_getAssociatedObject(self,&kSoundPausedKey) boolValue])
        return NO;
    return [self play];
}

- (BOOL)stop {
    if(!_playing && ![objc_getAssociatedObject(self,&kSoundPausedKey) boolValue] && objc_getAssociatedObject(self,&kSoundOffsetKey)==nil)
        return NO;
    NSTimer *timer=objc_getAssociatedObject(self,&kSoundTimerKey);
    [timer invalidate];
    objc_setAssociatedObject(self,&kSoundTimerKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundStartKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundOffsetKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self,&kSoundPausedKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    _playing=NO;
    return YES;
}

@end

@implementation NSBundle (NSSound)

- (NSString *)pathForSoundResource:(NSString *)name {
    NSArray *types = [NSSound soundUnfilteredFileTypes];
    NSEnumerator *enumerator = [types objectEnumerator];
    NSString *type;
    while ((type = [enumerator nextObject]) != nil) {
        NSString *path = [self pathForResource:name ofType:type];
        if (path != nil)
            return path;
    }
    return nil;
}

@end

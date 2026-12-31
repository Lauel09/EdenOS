/* SPDX-License-Identifier: MPL-2.0 */

#import <AppKit/NSSpeechSynthesizer.h>
#import <AppKit/NSApplication.h>
#import <Foundation/NSTimer.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSDate.h>
#import <objc/runtime.h>

static char kSpeechTimerKey;
static char kSpeechStartDateKey;
static char kSpeechOffsetKey;
static char kSpeechPausedKey;
static char kSpeechStringKey;
static char kSpeechDurationKey;
static NSUInteger sSpeakingCount=0;

NSString *const NSVoiceName = @"VoiceName";
NSString *const NSVoiceIdentifier = @"VoiceIdentifier";
NSString *const NSVoiceAge = @"VoiceAge";
NSString *const NSVoiceGender = @"VoiceGender";
NSString *const NSVoiceDemoText = @"VoiceDemoText";
NSString *const NSVoiceLocaleIdentifier = @"VoiceLocaleIdentifier";
NSString *const NSVoiceLanguage = @"VoiceLanguage";

static NSString *const kEdenDefaultVoiceIdentifier = @"com.edenos.voice.default";

@implementation NSSpeechSynthesizer

+ (NSArray *)availableVoices {
    return [NSArray arrayWithObject:[self defaultVoice]];
}

+ (NSString *)defaultVoice {
    return kEdenDefaultVoiceIdentifier;
}

+ (NSDictionary *)attributesForVoice:(NSString *)voice {
    NSString *voiceID = (voice != nil && [voice length] > 0) ? voice : [self defaultVoice];
    return [NSDictionary dictionaryWithObjectsAndKeys:voiceID, NSVoiceIdentifier, @"Eden Default",
                                                      NSVoiceName, @"en_US",
                                                      NSVoiceLocaleIdentifier, @"en-US",
                                                      NSVoiceLanguage, nil];
}

+ (BOOL)isAnyApplicationSpeaking {
    return sSpeakingCount>0;
}

- (id)init {
    return [self initWithVoice:nil];
}

- (id)initWithVoice:(NSString *)voice {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    NSString *resolved = (voice != nil && [voice length] > 0) ? voice : [[self class] defaultVoice];
    _voice = [resolved copy];
    _delegate = nil;
    _volume = 1.0f;
    _rate = 175.0f;
    _speaking = NO;
    _usesFeedbackWindow = NO;
    return self;
}

- (NSTimeInterval)_edenDurationForString:(NSString *)string {
    NSUInteger length = [string length];
    if (length == 0)
        return 0.0;
    NSUInteger words = 1;
    BOOL inWhitespace = NO;
    for (NSUInteger i = 0; i < length; i++) {
        unichar c = [string characterAtIndex:i];
        BOOL whitespace = (c == ' ' || c == '\t' || c == '\n' || c == '\r');
        if (!whitespace && inWhitespace)
            words++;
        inWhitespace = whitespace;
    }
    float rate = _rate > 1.0f ? _rate : 1.0f;
    NSTimeInterval duration = ((NSTimeInterval)words / (NSTimeInterval)rate) * 60.0;
    return duration < 0.1 ? 0.1 : duration;
}

- (void)_edenInvalidateSpeechTimer {
    NSTimer *timer = objc_getAssociatedObject(self, &kSpeechTimerKey);
    [timer invalidate];
    objc_setAssociatedObject(self, &kSpeechTimerKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (NSTimeInterval)_edenElapsed {
    NSTimeInterval elapsed = [objc_getAssociatedObject(self, &kSpeechOffsetKey) doubleValue];
    if (![objc_getAssociatedObject(self, &kSpeechPausedKey) boolValue]) {
        NSDate *start = objc_getAssociatedObject(self, &kSpeechStartDateKey);
        if (start != nil)
            elapsed += -[start timeIntervalSinceNow];
    }
    return elapsed;
}

- (void)_edenStartSpeechTimer {
    NSTimer *timer = [[NSTimer timerWithTimeInterval:0.05
                                               target:self
                                             selector:@selector(_edenSpeechTick:)
                                             userInfo:nil
                                              repeats:YES] retain];
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSDefaultRunLoopMode];
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSModalPanelRunLoopMode];
    objc_setAssociatedObject(self, &kSpeechTimerKey, timer, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [timer release];
}

- (void)_edenSpeechTick:(NSTimer *)timer {
    (void)timer;
    if (!_speaking || [objc_getAssociatedObject(self, &kSpeechPausedKey) boolValue])
        return;
    NSTimeInterval duration = [objc_getAssociatedObject(self, &kSpeechDurationKey) doubleValue];
    if ([self _edenElapsed] >= duration)
        [self _edenFinishSpeaking:YES];
}

- (void)_edenFinishSpeaking:(BOOL)finished {
    BOOL wasSpeaking = _speaking;
    [self _edenInvalidateSpeechTimer];
    objc_setAssociatedObject(self, &kSpeechStartDateKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechOffsetKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechPausedKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechStringKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechDurationKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    _speaking = NO;
    if (wasSpeaking && sSpeakingCount > 0)
        sSpeakingCount--;
    if (_delegate != nil &&
        [_delegate respondsToSelector:@selector(speechSynthesizer:didFinishSpeaking:)])
        [_delegate speechSynthesizer:self didFinishSpeaking:finished];
}

- (void)dealloc {
    [self _edenInvalidateSpeechTimer];
    if (_speaking && sSpeakingCount > 0)
        sSpeakingCount--;
    [_voice release];
    [super dealloc];
}

- (BOOL)startSpeakingString:(NSString *)string {
    if (string == nil || [string length] == 0 || _speaking)
        return NO;
    [self _edenInvalidateSpeechTimer];
    objc_setAssociatedObject(self, &kSpeechStringKey, [[string copy] autorelease], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    NSTimeInterval duration = [self _edenDurationForString:string];
    objc_setAssociatedObject(self, &kSpeechDurationKey, [NSNumber numberWithDouble:duration], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechOffsetKey, [NSNumber numberWithDouble:0.0], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechPausedKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechStartDateKey, [NSDate date], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    _speaking = YES;
    sSpeakingCount++;
    if (_delegate != nil &&
        [_delegate respondsToSelector:@selector(speechSynthesizer:willSpeakWord:ofString:)])
        [_delegate speechSynthesizer:self willSpeakWord:NSMakeRange(0, [string length]) ofString:string];
    [self _edenStartSpeechTimer];
    return YES;
}

- (BOOL)startSpeakingString:(NSString *)string toURL:(NSURL *)url {
    (void)url;
    return [self startSpeakingString:string];
}

- (void)stopSpeaking {
    if (!_speaking)
        return;
    [self _edenFinishSpeaking:NO];
}

- (void)stopSpeakingAtBoundary:(NSSpeechBoundary)boundary {
    (void)boundary;
    [self stopSpeaking];
}

- (void)pauseSpeakingAtBoundary:(NSSpeechBoundary)boundary {
    (void)boundary;
    if (!_speaking || [objc_getAssociatedObject(self, &kSpeechPausedKey) boolValue])
        return;
    NSTimeInterval elapsed = [self _edenElapsed];
    [self _edenInvalidateSpeechTimer];
    objc_setAssociatedObject(self, &kSpeechOffsetKey, [NSNumber numberWithDouble:elapsed], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechStartDateKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechPausedKey, [NSNumber numberWithBool:YES], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (void)continueSpeaking {
    if (!_speaking || ![objc_getAssociatedObject(self, &kSpeechPausedKey) boolValue])
        return;
    objc_setAssociatedObject(self, &kSpeechPausedKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kSpeechStartDateKey, [NSDate date], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self _edenStartSpeechTimer];
}

- (BOOL)isSpeaking {
    return _speaking;
}

- (NSString *)voice {
    return [[_voice retain] autorelease];
}

- (BOOL)setVoice:(NSString *)voice {
    NSString *resolved = (voice != nil && [voice length] > 0) ? voice : [[self class] defaultVoice];
    if (_voice != resolved) {
        [_voice release];
        _voice = [resolved copy];
    }
    return YES;
}

- (float)volume {
    return _volume;
}

- (void)setVolume:(float)volume {
    if (volume < 0.0f) {
        volume = 0.0f;
    } else if (volume > 1.0f) {
        volume = 1.0f;
    }
    _volume = volume;
}

- (float)rate {
    return _rate;
}

- (void)setRate:(float)rate {
    if (rate > 0.0f) {
        _rate = rate;
    }
}

- (BOOL)usesFeedbackWindow {
    return _usesFeedbackWindow;
}

- (void)setUsesFeedbackWindow:(BOOL)flag {
    _usesFeedbackWindow = flag;
}

- (id)delegate {
    return _delegate;
}

- (void)setDelegate:(id)delegate {
    _delegate = delegate;
}

@end

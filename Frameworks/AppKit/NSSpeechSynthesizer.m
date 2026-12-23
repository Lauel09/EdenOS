/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSpeechSynthesizer.m -- Clean-room AppKit speech synthesizer implementation.
 */

#import <AppKit/NSSpeechSynthesizer.h>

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
    return NO;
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

- (void)dealloc {
    [_voice release];
    [super dealloc];
}

- (BOOL)startSpeakingString:(NSString *)string {
    if (string == nil) {
        return NO;
    }
    _speaking = NO;
    if (_delegate != nil &&
        [_delegate respondsToSelector:@selector(speechSynthesizer:didFinishSpeaking:)]) {
        [_delegate speechSynthesizer:self didFinishSpeaking:YES];
    }
    return YES;
}

- (BOOL)startSpeakingString:(NSString *)string toURL:(NSURL *)url {
    (void)url;
    return [self startSpeakingString:string];
}

- (void)stopSpeaking {
    _speaking = NO;
}

- (void)stopSpeakingAtBoundary:(NSSpeechBoundary)boundary {
    (void)boundary;
    _speaking = NO;
}

- (void)pauseSpeakingAtBoundary:(NSSpeechBoundary)boundary {
    (void)boundary;
}

- (void)continueSpeaking {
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

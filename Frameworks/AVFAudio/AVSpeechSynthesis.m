/* SPDX-License-Identifier: MPL-2.0 */
/* AVSpeechSynthesisVoice, AVSpeechUtterance, and AVSpeechSynthesizer
 * matching macOS AVFAudio speech synthesis semantics. */

#import <AVFAudio/AVSpeechSynthesis.h>
#include <pthread.h>

const float AVSpeechUtteranceMinimumSpeechRate = 0.0f;
const float AVSpeechUtteranceMaximumSpeechRate = 1.0f;
const float AVSpeechUtteranceDefaultSpeechRate = 0.5f;
NSString *const AVSpeechSynthesisVoiceIdentifierAlex = @"com.apple.speech.synthesis.voice.Alex";

/* ========================================================================
 * AVSpeechSynthesisVoice
 * ======================================================================== */

@interface AVSpeechSynthesisVoice ()
- (instancetype)initWithLanguage:(NSString *)language
                      identifier:(NSString *)identifier
                            name:(NSString *)name
                         quality:(AVSpeechSynthesisVoiceQuality)quality
                          gender:(AVSpeechSynthesisVoiceGender)gender;
@end

@implementation AVSpeechSynthesisVoice {
    NSString *_language;
    NSString *_identifier;
    NSString *_name;
    AVSpeechSynthesisVoiceQuality _quality;
    AVSpeechSynthesisVoiceGender _gender;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithLanguage:(NSString *)language
                      identifier:(NSString *)identifier
                            name:(NSString *)name
                         quality:(AVSpeechSynthesisVoiceQuality)quality
                          gender:(AVSpeechSynthesisVoiceGender)gender {
    self = [super init];
    if (self) {
        _language = [language copy];
        _identifier = [identifier copy];
        _name = [name copy];
        _quality = quality;
        _gender = gender;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_language forKey:@"language"];
    [coder encodeObject:_identifier forKey:@"identifier"];
    [coder encodeObject:_name forKey:@"name"];
    [coder encodeInteger:_quality forKey:@"quality"];
    [coder encodeInteger:_gender forKey:@"gender"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSString *lang = [coder decodeObjectOfClass:[NSString class] forKey:@"language"];
    NSString *ident = [coder decodeObjectOfClass:[NSString class] forKey:@"identifier"];
    NSString *name = [coder decodeObjectOfClass:[NSString class] forKey:@"name"];
    AVSpeechSynthesisVoiceQuality q = (AVSpeechSynthesisVoiceQuality)[coder decodeIntegerForKey:@"quality"];
    AVSpeechSynthesisVoiceGender g = (AVSpeechSynthesisVoiceGender)[coder decodeIntegerForKey:@"gender"];
    return [self initWithLanguage:lang ?: @"en-US"
                       identifier:ident ?: @"com.edenos.voice.en-US.Samantha"
                             name:name ?: @"Samantha"
                          quality:q ? q : AVSpeechSynthesisVoiceQualityDefault
                           gender:g];
}

+ (NSArray *)speechVoices {
    static NSArray *s_voices = nil;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        s_voices = @[
            [[AVSpeechSynthesisVoice alloc] initWithLanguage:@"en-US"
                                                  identifier:@"com.edenos.voice.en-US.Samantha"
                                                        name:@"Samantha"
                                                     quality:AVSpeechSynthesisVoiceQualityDefault
                                                      gender:AVSpeechSynthesisVoiceGenderFemale],
            [[AVSpeechSynthesisVoice alloc] initWithLanguage:@"en-GB"
                                                  identifier:@"com.edenos.voice.en-GB.Daniel"
                                                        name:@"Daniel"
                                                     quality:AVSpeechSynthesisVoiceQualityDefault
                                                      gender:AVSpeechSynthesisVoiceGenderMale],
            [[AVSpeechSynthesisVoice alloc] initWithLanguage:@"es-ES"
                                                  identifier:@"com.edenos.voice.es-ES.Monica"
                                                        name:@"Monica"
                                                     quality:AVSpeechSynthesisVoiceQualityDefault
                                                      gender:AVSpeechSynthesisVoiceGenderFemale],
            [[AVSpeechSynthesisVoice alloc] initWithLanguage:@"fr-FR"
                                                  identifier:@"com.edenos.voice.fr-FR.Thomas"
                                                        name:@"Thomas"
                                                     quality:AVSpeechSynthesisVoiceQualityDefault
                                                      gender:AVSpeechSynthesisVoiceGenderMale],
            [[AVSpeechSynthesisVoice alloc] initWithLanguage:@"de-DE"
                                                  identifier:@"com.edenos.voice.de-DE.Anna"
                                                        name:@"Anna"
                                                     quality:AVSpeechSynthesisVoiceQualityDefault
                                                      gender:AVSpeechSynthesisVoiceGenderFemale],
            [[AVSpeechSynthesisVoice alloc] initWithLanguage:@"ja-JP"
                                                  identifier:@"com.edenos.voice.ja-JP.Kyoko"
                                                        name:@"Kyoko"
                                                     quality:AVSpeechSynthesisVoiceQualityDefault
                                                      gender:AVSpeechSynthesisVoiceGenderFemale],
        ];
    });
    return s_voices;
}

+ (NSString *)currentLanguageCode {
    return @"en-US";
}

+ (instancetype)voiceWithLanguage:(NSString *)languageCode {
    NSArray *voices = [self speechVoices];
    if (!languageCode) {
        return voices.count > 0 ? voices[0] : nil;
    }
    if (languageCode.length == 0) {
        return nil;
    }
    NSString *norm = [[languageCode stringByReplacingOccurrencesOfString:@"_" withString:@"-"] lowercaseString];
    for (AVSpeechSynthesisVoice *v in voices) {
        if ([[v.language lowercaseString] isEqualToString:norm]) {
            return v;
        }
    }
    /* Prefix match (e.g. "en" -> "en-US") */
    NSRange dash = [norm rangeOfString:@"-"];
    NSString *prefix = (dash.location != NSNotFound) ? [norm substringToIndex:dash.location] : norm;
    for (AVSpeechSynthesisVoice *v in voices) {
        NSString *vl = [v.language lowercaseString];
        if ([vl isEqualToString:prefix] || [vl hasPrefix:[prefix stringByAppendingString:@"-"]]) {
            return v;
        }
    }
    return nil;
}

+ (instancetype)voiceWithIdentifier:(NSString *)identifier {
    if (!identifier) {
        return nil;
    }
    for (AVSpeechSynthesisVoice *v in [self speechVoices]) {
        if ([v.identifier isEqualToString:identifier]) {
            return v;
        }
    }
    return nil;
}

- (NSString *)language {
    return _language;
}

- (NSString *)identifier {
    return _identifier;
}

- (NSString *)name {
    return _name;
}

- (AVSpeechSynthesisVoiceQuality)quality {
    return _quality;
}

- (AVSpeechSynthesisVoiceGender)gender {
    return _gender;
}

@end

/* ========================================================================
 * AVSpeechUtterance
 * ======================================================================== */

@implementation AVSpeechUtterance {
    AVSpeechSynthesisVoice *_voice;
    NSString *_speechString;
    NSAttributedString *_attributedSpeechString;
    float _rate;
    float _pitchMultiplier;
    float _volume;
    NSTimeInterval _preUtteranceDelay;
    NSTimeInterval _postUtteranceDelay;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

+ (instancetype)speechUtteranceWithString:(NSString *)string {
    return [[self alloc] initWithString:string];
}

+ (instancetype)speechUtteranceWithAttributedString:(NSAttributedString *)string {
    return [[self alloc] initWithAttributedString:string];
}

- (instancetype)initWithString:(NSString *)string {
    self = [super init];
    if (self) {
        _speechString = string ? [string copy] : @"";
        _attributedSpeechString = nil;
        _voice = nil;
        _rate = AVSpeechUtteranceDefaultSpeechRate;
        _pitchMultiplier = 1.0f;
        _volume = 1.0f;
        _preUtteranceDelay = 0.0;
        _postUtteranceDelay = 0.0;
    }
    return self;
}

- (instancetype)initWithAttributedString:(NSAttributedString *)string {
    self = [super init];
    if (self) {
        _attributedSpeechString = string ? [string copy] : [[NSAttributedString alloc] initWithString:@""];
        _speechString = [_attributedSpeechString.string copy] ?: @"";
        _voice = nil;
        _rate = AVSpeechUtteranceDefaultSpeechRate;
        _pitchMultiplier = 1.0f;
        _volume = 1.0f;
        _preUtteranceDelay = 0.0;
        _postUtteranceDelay = 0.0;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    AVSpeechUtterance *copy;
    if (_attributedSpeechString) {
        copy = [[[self class] allocWithZone:zone] initWithAttributedString:_attributedSpeechString];
    } else {
        copy = [[[self class] allocWithZone:zone] initWithString:_speechString];
    }
    copy.voice = _voice;
    copy.rate = _rate;
    copy.pitchMultiplier = _pitchMultiplier;
    copy.volume = _volume;
    copy.preUtteranceDelay = _preUtteranceDelay;
    copy.postUtteranceDelay = _postUtteranceDelay;
    return copy;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_speechString forKey:@"speechString"];
    [coder encodeObject:_attributedSpeechString forKey:@"attributedSpeechString"];
    [coder encodeObject:_voice forKey:@"voice"];
    [coder encodeFloat:_rate forKey:@"rate"];
    [coder encodeFloat:_pitchMultiplier forKey:@"pitchMultiplier"];
    [coder encodeFloat:_volume forKey:@"volume"];
    [coder encodeDouble:_preUtteranceDelay forKey:@"preUtteranceDelay"];
    [coder encodeDouble:_postUtteranceDelay forKey:@"postUtteranceDelay"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSString *s = [coder decodeObjectOfClass:[NSString class] forKey:@"speechString"];
    NSAttributedString *as = [coder decodeObjectOfClass:[NSAttributedString class] forKey:@"attributedSpeechString"];
    if (as) {
        self = [self initWithAttributedString:as];
    } else {
        self = [self initWithString:s ?: @""];
    }
    if (self) {
        _voice = [coder decodeObjectOfClass:[AVSpeechSynthesisVoice class] forKey:@"voice"];
        _rate = [coder decodeFloatForKey:@"rate"];
        _pitchMultiplier = [coder decodeFloatForKey:@"pitchMultiplier"];
        _volume = [coder decodeFloatForKey:@"volume"];
        _preUtteranceDelay = [coder decodeDoubleForKey:@"preUtteranceDelay"];
        _postUtteranceDelay = [coder decodeDoubleForKey:@"postUtteranceDelay"];
    }
    return self;
}

- (AVSpeechSynthesisVoice *)voice {
    return _voice;
}

- (void)setVoice:(AVSpeechSynthesisVoice *)voice {
    _voice = voice;
}

- (NSString *)speechString {
    return _speechString;
}

- (NSAttributedString *)attributedSpeechString {
    return _attributedSpeechString;
}

- (float)rate {
    return _rate;
}

- (void)setRate:(float)rate {
    if (rate < AVSpeechUtteranceMinimumSpeechRate) {
        rate = AVSpeechUtteranceMinimumSpeechRate;
    }
    _rate = rate;
}

- (float)pitchMultiplier {
    return _pitchMultiplier;
}

- (void)setPitchMultiplier:(float)p {
    if (p < 0.5f) {
        p = 0.5f;
    }
    _pitchMultiplier = p;
}

- (float)volume {
    return _volume;
}

- (void)setVolume:(float)v {
    if (v < 0.0f) {
        v = 0.0f;
    }
    _volume = v;
}

- (NSTimeInterval)preUtteranceDelay {
    return _preUtteranceDelay;
}

- (void)setPreUtteranceDelay:(NSTimeInterval)d {
    _preUtteranceDelay = d;
}

- (NSTimeInterval)postUtteranceDelay {
    return _postUtteranceDelay;
}

- (void)setPostUtteranceDelay:(NSTimeInterval)d {
    _postUtteranceDelay = d;
}

@end

/* ========================================================================
 * AVSpeechSynthesizer
 * ======================================================================== */

@implementation AVSpeechSynthesizer {
    pthread_mutex_t _lock;
    __weak id<AVSpeechSynthesizerDelegate> _delegate;
    dispatch_queue_t _workQueue;
    NSMutableArray *_queue;
    AVSpeechUtterance *_currentUtterance;
    BOOL _speaking;
    BOOL _paused;
    uint64_t _generation;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        pthread_mutexattr_t attr;
        pthread_mutexattr_init(&attr);
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init(&_lock, &attr);
        pthread_mutexattr_destroy(&attr);
        _workQueue = dispatch_queue_create("org.edenos.avfaudio.speech", DISPATCH_QUEUE_SERIAL);
        _queue = [[NSMutableArray alloc] init];
        _currentUtterance = nil;
        _speaking = NO;
        _paused = NO;
        _generation = 0;
    }
    return self;
}

- (void)dealloc {
    pthread_mutex_lock(&_lock);
    _generation++;
    [_queue removeAllObjects];
    _currentUtterance = nil;
    _speaking = NO;
    _paused = NO;
    pthread_mutex_unlock(&_lock);
    pthread_mutex_destroy(&_lock);
}

- (id<AVSpeechSynthesizerDelegate>)delegate {
    pthread_mutex_lock(&_lock);
    id<AVSpeechSynthesizerDelegate> d = _delegate;
    pthread_mutex_unlock(&_lock);
    return d;
}

- (void)setDelegate:(id<AVSpeechSynthesizerDelegate>)delegate {
    pthread_mutex_lock(&_lock);
    _delegate = delegate;
    pthread_mutex_unlock(&_lock);
}

- (BOOL)isSpeaking {
    pthread_mutex_lock(&_lock);
    BOOL s = _speaking;
    pthread_mutex_unlock(&_lock);
    return s;
}

- (BOOL)isPaused {
    pthread_mutex_lock(&_lock);
    BOOL p = _paused;
    pthread_mutex_unlock(&_lock);
    return p;
}

- (void)_drainNextWithGeneration:(uint64_t)gen {
    pthread_mutex_lock(&_lock);
    if (gen != _generation || _paused) {
        pthread_mutex_unlock(&_lock);
        return;
    }
    if (_queue.count == 0) {
        _currentUtterance = nil;
        _speaking = NO;
        pthread_mutex_unlock(&_lock);
        return;
    }
    AVSpeechUtterance *utt = _queue[0];
    [_queue removeObjectAtIndex:0];
    _currentUtterance = utt;
    _speaking = YES;
    id<AVSpeechSynthesizerDelegate> del = _delegate;
    pthread_mutex_unlock(&_lock);

    if (del && [del respondsToSelector:@selector(speechSynthesizer:didStartSpeechUtterance:)]) {
        [del speechSynthesizer:self didStartSpeechUtterance:utt];
    }

    pthread_mutex_lock(&_lock);
    BOOL cancelled = (gen != _generation);
    BOOL paused = _paused;
    del = _delegate;
    pthread_mutex_unlock(&_lock);

    if (cancelled || paused) {
        return;
    }

    NSUInteger len = utt.speechString.length;
    if (len > 0 && del && [del respondsToSelector:@selector(speechSynthesizer:willSpeakRangeOfSpeechString:utterance:)]) {
        [del speechSynthesizer:self willSpeakRangeOfSpeechString:NSMakeRange(0, len) utterance:utt];
    }

    pthread_mutex_lock(&_lock);
    if (gen != _generation || _paused) {
        pthread_mutex_unlock(&_lock);
        return;
    }
    _currentUtterance = nil;
    BOOL more = (_queue.count > 0);
    if (!more) {
        _speaking = NO;
    }
    del = _delegate;
    pthread_mutex_unlock(&_lock);

    if (del && [del respondsToSelector:@selector(speechSynthesizer:didFinishSpeechUtterance:)]) {
        [del speechSynthesizer:self didFinishSpeechUtterance:utt];
    }

    if (more) {
        dispatch_async(_workQueue, ^{
            [self _drainNextWithGeneration:gen];
        });
    }
}

- (void)speakUtterance:(AVSpeechUtterance *)utterance {
    if (!utterance) {
        return;
    }
    pthread_mutex_lock(&_lock);
    [_queue addObject:utterance];
    BOOL shouldKick = (!_speaking && !_paused);
    if (shouldKick) {
        _speaking = YES;
    }
    uint64_t gen = _generation;
    pthread_mutex_unlock(&_lock);

    if (shouldKick) {
        dispatch_async(_workQueue, ^{
            [self _drainNextWithGeneration:gen];
        });
    }
}

- (BOOL)stopSpeakingAtBoundary:(AVSpeechBoundary)boundary {
    (void)boundary;
    pthread_mutex_lock(&_lock);
    BOOL wasActive = (_speaking || _currentUtterance != nil || _queue.count > 0);
    if (!wasActive) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }
    _generation++;
    AVSpeechUtterance *cur = _currentUtterance;
    _currentUtterance = nil;
    [_queue removeAllObjects];
    _speaking = NO;
    _paused = NO;
    id<AVSpeechSynthesizerDelegate> del = _delegate;
    pthread_mutex_unlock(&_lock);

    if (cur && del && [del respondsToSelector:@selector(speechSynthesizer:didCancelSpeechUtterance:)]) {
        [del speechSynthesizer:self didCancelSpeechUtterance:cur];
    }
    return YES;
}

- (BOOL)pauseSpeakingAtBoundary:(AVSpeechBoundary)boundary {
    (void)boundary;
    pthread_mutex_lock(&_lock);
    if (!_speaking || _paused) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }
    _paused = YES;
    AVSpeechUtterance *cur = _currentUtterance;
    id<AVSpeechSynthesizerDelegate> del = _delegate;
    pthread_mutex_unlock(&_lock);

    if (cur && del && [del respondsToSelector:@selector(speechSynthesizer:didPauseSpeechUtterance:)]) {
        [del speechSynthesizer:self didPauseSpeechUtterance:cur];
    }
    return YES;
}

- (BOOL)continueSpeaking {
    pthread_mutex_lock(&_lock);
    if (!_speaking || !_paused) {
        pthread_mutex_unlock(&_lock);
        return NO;
    }
    _paused = NO;
    AVSpeechUtterance *cur = _currentUtterance;
    if (cur) {
        [_queue insertObject:cur atIndex:0];
        _currentUtterance = nil;
    }
    uint64_t gen = _generation;
    id<AVSpeechSynthesizerDelegate> del = _delegate;
    pthread_mutex_unlock(&_lock);

    if (cur && del && [del respondsToSelector:@selector(speechSynthesizer:didContinueSpeechUtterance:)]) {
        [del speechSynthesizer:self didContinueSpeechUtterance:cur];
    }
    dispatch_async(_workQueue, ^{
        [self _drainNextWithGeneration:gen];
    });
    return YES;
}

@end

/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSpeechSynthesizer.h -- Clean-room AppKit speech synthesizer interface.
 */

#import <AppKit/AppKitExport.h>
#import <Foundation/Foundation.h>

@class NSSpeechSynthesizer;

typedef NSUInteger NSSpeechBoundary;
enum {
    NSSpeechImmediateBoundary = 0,
    NSSpeechWordBoundary = 1,
    NSSpeechSentenceBoundary = 2
};

APPKIT_EXPORT NSString *const NSVoiceName;
APPKIT_EXPORT NSString *const NSVoiceIdentifier;
APPKIT_EXPORT NSString *const NSVoiceAge;
APPKIT_EXPORT NSString *const NSVoiceGender;
APPKIT_EXPORT NSString *const NSVoiceDemoText;
APPKIT_EXPORT NSString *const NSVoiceLocaleIdentifier;
APPKIT_EXPORT NSString *const NSVoiceLanguage;

@protocol NSSpeechSynthesizerDelegate <NSObject>
@optional
- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender didFinishSpeaking:(BOOL)finishedSpeaking;
- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender
            willSpeakWord:(NSRange)characterRange
                 ofString:(NSString *)string;
- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender willSpeakPhoneme:(short)phonemeOpcode;
@end

@interface NSSpeechSynthesizer : NSObject {
    NSString *_voice;
    id _delegate;
    float _volume;
    float _rate;
    BOOL _speaking;
    BOOL _usesFeedbackWindow;
}

+ (NSArray *)availableVoices;
+ (NSString *)defaultVoice;
+ (NSDictionary *)attributesForVoice:(NSString *)voice;
+ (BOOL)isAnyApplicationSpeaking;

- (id)initWithVoice:(NSString *)voice;

- (BOOL)startSpeakingString:(NSString *)string;
- (BOOL)startSpeakingString:(NSString *)string toURL:(NSURL *)url;
- (void)stopSpeaking;
- (void)stopSpeakingAtBoundary:(NSSpeechBoundary)boundary;
- (void)pauseSpeakingAtBoundary:(NSSpeechBoundary)boundary;
- (void)continueSpeaking;

- (BOOL)isSpeaking;
- (NSString *)voice;
- (BOOL)setVoice:(NSString *)voice;
- (float)volume;
- (void)setVolume:(float)volume;
- (float)rate;
- (void)setRate:(float)rate;
- (BOOL)usesFeedbackWindow;
- (void)setUsesFeedbackWindow:(BOOL)flag;
- (id)delegate;
- (void)setDelegate:(id)delegate;

@end

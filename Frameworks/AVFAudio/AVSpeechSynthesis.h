/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFAUDIO_AVSPEECHSYNTHESIS_H
#define EDEN_AVFAUDIO_AVSPEECHSYNTHESIS_H

#import <Foundation/Foundation.h>

#ifndef AVF_EXPORT
#define AVF_EXPORT extern __attribute__((visibility("default")))
#endif

AVF_EXPORT const float AVSpeechUtteranceMinimumSpeechRate;
AVF_EXPORT const float AVSpeechUtteranceMaximumSpeechRate;
AVF_EXPORT const float AVSpeechUtteranceDefaultSpeechRate;
AVF_EXPORT NSString *const AVSpeechSynthesisVoiceIdentifierAlex;

typedef NS_ENUM(NSInteger, AVSpeechBoundary) {
    AVSpeechBoundaryImmediate = 0,
    AVSpeechBoundaryWord = 1
};

typedef NS_ENUM(NSInteger, AVSpeechSynthesisVoiceQuality) {
    AVSpeechSynthesisVoiceQualityDefault = 1,
    AVSpeechSynthesisVoiceQualityEnhanced = 2,
    AVSpeechSynthesisVoiceQualityPremium = 3
};

typedef NS_ENUM(NSInteger, AVSpeechSynthesisVoiceGender) {
    AVSpeechSynthesisVoiceGenderUnspecified = 0,
    AVSpeechSynthesisVoiceGenderMale = 1,
    AVSpeechSynthesisVoiceGenderFemale = 2
};

@interface AVSpeechSynthesisVoice : NSObject <NSSecureCoding>

+ (NSArray *)speechVoices;
+ (NSString *)currentLanguageCode;
+ (instancetype)voiceWithLanguage:(NSString *)languageCode;
+ (instancetype)voiceWithIdentifier:(NSString *)identifier;

@property (nonatomic, readonly) NSString *language;
@property (nonatomic, readonly) NSString *identifier;
@property (nonatomic, readonly) NSString *name;
@property (nonatomic, readonly) AVSpeechSynthesisVoiceQuality quality;
@property (nonatomic, readonly) AVSpeechSynthesisVoiceGender gender;

@end

@interface AVSpeechUtterance : NSObject <NSCopying, NSSecureCoding>

+ (instancetype)speechUtteranceWithString:(NSString *)string;
+ (instancetype)speechUtteranceWithAttributedString:(NSAttributedString *)string;

- (instancetype)initWithString:(NSString *)string;
- (instancetype)initWithAttributedString:(NSAttributedString *)string;

@property (nonatomic, retain) AVSpeechSynthesisVoice *voice;
@property (nonatomic, readonly) NSString *speechString;
@property (nonatomic, readonly) NSAttributedString *attributedSpeechString;
@property (nonatomic) float rate;
@property (nonatomic) float pitchMultiplier;
@property (nonatomic) float volume;
@property (nonatomic) NSTimeInterval preUtteranceDelay;
@property (nonatomic) NSTimeInterval postUtteranceDelay;

@end

@class AVSpeechSynthesizer;

@protocol AVSpeechSynthesizerDelegate <NSObject>
@optional
- (void)speechSynthesizer:(AVSpeechSynthesizer *)synthesizer didStartSpeechUtterance:(AVSpeechUtterance *)utterance;
- (void)speechSynthesizer:(AVSpeechSynthesizer *)synthesizer didFinishSpeechUtterance:(AVSpeechUtterance *)utterance;
- (void)speechSynthesizer:(AVSpeechSynthesizer *)synthesizer didPauseSpeechUtterance:(AVSpeechUtterance *)utterance;
- (void)speechSynthesizer:(AVSpeechSynthesizer *)synthesizer didContinueSpeechUtterance:(AVSpeechUtterance *)utterance;
- (void)speechSynthesizer:(AVSpeechSynthesizer *)synthesizer didCancelSpeechUtterance:(AVSpeechUtterance *)utterance;
- (void)speechSynthesizer:(AVSpeechSynthesizer *)synthesizer
willSpeakRangeOfSpeechString:(NSRange)characterRange
                utterance:(AVSpeechUtterance *)utterance;
@end

@interface AVSpeechSynthesizer : NSObject

@property (nonatomic, weak) id<AVSpeechSynthesizerDelegate> delegate;
@property (nonatomic, readonly, getter=isSpeaking) BOOL speaking;
@property (nonatomic, readonly, getter=isPaused) BOOL paused;

- (void)speakUtterance:(AVSpeechUtterance *)utterance;
- (BOOL)stopSpeakingAtBoundary:(AVSpeechBoundary)boundary;
- (BOOL)pauseSpeakingAtBoundary:(AVSpeechBoundary)boundary;
- (BOOL)continueSpeaking;

@end

#endif /* EDEN_AVFAUDIO_AVSPEECHSYNTHESIS_H */

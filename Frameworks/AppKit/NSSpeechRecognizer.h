/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSpeechRecognizer — command-grammar speech recognizer model. */
#ifndef EDEN_NS_SPEECH_RECOGNIZER_H
#define EDEN_NS_SPEECH_RECOGNIZER_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class NSSpeechRecognizer;

@protocol NSSpeechRecognizerDelegate <NSObject>
@optional
- (void)speechRecognizer:(NSSpeechRecognizer *)sender
     didRecognizeCommand:(NSString *)command;
@end

@interface NSSpeechRecognizer : NSObject

@property (nullable, weak) id<NSSpeechRecognizerDelegate> delegate;
@property (nullable, copy) NSArray<NSString *> *commands;
@property (nullable, copy) NSString *displayedCommandsTitle;
@property BOOL listensInForegroundOnly;
@property BOOL blocksOtherRecognizers;

- (void)startListening;
- (void)stopListening;

@property (readonly, getter=isListening) BOOL listening;

- (void)_processRecognitionResult:(nullable NSString *)command;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_SPEECH_RECOGNIZER_H */

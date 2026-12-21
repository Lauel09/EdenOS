/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVAUDIOPLAYER_H
#define EDEN_AVFOUNDATION_AVAUDIOPLAYER_H

#import <Foundation/Foundation.h>
#import <AVFoundation/AVAudioFormat.h>

@class AVAudioPlayer;

@protocol AVAudioPlayerDelegate <NSObject>
@optional
- (void)audioPlayerDidFinishPlaying:(AVAudioPlayer *)player successfully:(BOOL)flag;
- (void)audioPlayerDecodeErrorDidOccur:(AVAudioPlayer *)player error:(NSError *)error;
@end

@interface AVAudioPlayer : NSObject

- (instancetype)initWithContentsOfURL:(NSURL *)url error:(NSError **)outError;
- (instancetype)initWithData:(NSData *)data error:(NSError **)outError;

- (BOOL)prepareToPlay;
- (BOOL)play;
- (void)pause;
- (void)stop;

@property (weak) id<AVAudioPlayerDelegate> delegate;
@property (readonly, getter=isPlaying) BOOL playing;
@property (readonly) NSUInteger numberOfChannels;
@property (readonly) NSTimeInterval duration;
@property (readonly) NSURL *url;
@property (readonly) NSData *data;
@property NSTimeInterval currentTime;
@property float volume;
@property float pan;
@property BOOL enableRate;
@property float rate;
@property NSInteger numberOfLoops;
@property (readonly) NSDictionary *settings;
@property (readonly) AVAudioFormat *format;

@end

#endif /* EDEN_AVFOUNDATION_AVAUDIOPLAYER_H */

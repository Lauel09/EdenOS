/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVAUDIOFILE_H
#define EDEN_AVFOUNDATION_AVAUDIOFILE_H

#import <Foundation/Foundation.h>
#import <AVFoundation/AVAudioFormat.h>
#import <AVFoundation/AVAudioBuffer.h>

@interface AVAudioFile : NSObject

- (instancetype)initForReading:(NSURL *)fileURL error:(NSError **)outError;
- (instancetype)initForReading:(NSURL *)fileURL
                  commonFormat:(AVAudioCommonFormat)format
                   interleaved:(BOOL)interleaved
                         error:(NSError **)outError;

- (BOOL)readIntoBuffer:(AVAudioPCMBuffer *)buffer error:(NSError **)outError;
- (BOOL)readIntoBuffer:(AVAudioPCMBuffer *)buffer
            frameCount:(AVAudioFrameCount)frames
                 error:(NSError **)outError;

@property (nonatomic, readonly) NSURL *url;
@property (nonatomic, readonly) AVAudioFormat *fileFormat;
@property (nonatomic, readonly) AVAudioFormat *processingFormat;
@property (nonatomic, readonly) AVAudioFramePosition length;
@property (nonatomic) AVAudioFramePosition framePosition;

@end

#endif /* EDEN_AVFOUNDATION_AVAUDIOFILE_H */

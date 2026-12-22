/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _MEDIAPLAYER_MPREMOTECOMMANDEVENT_H_
#define _MEDIAPLAYER_MPREMOTECOMMANDEVENT_H_

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class MPRemoteCommand;

typedef NS_ENUM(NSInteger, MPShuffleType) {
    MPShuffleTypeOff = 0,
    MPShuffleTypeItems,
    MPShuffleTypeCollections
};

typedef NS_ENUM(NSInteger, MPRepeatType) { MPRepeatTypeOff = 0, MPRepeatTypeOne, MPRepeatTypeAll };

typedef NS_ENUM(NSUInteger, MPSeekCommandEventType) {
    MPSeekCommandEventTypeBeginSeeking = 0,
    MPSeekCommandEventTypeEndSeeking
};

@interface MPRemoteCommandEvent : NSObject {
  @private
    MPRemoteCommand *_command;
    NSTimeInterval _timestamp;
}

@property (nonatomic, readonly) MPRemoteCommand *command;
@property (nonatomic, readonly) NSTimeInterval timestamp;

@end

@interface MPSkipIntervalCommandEvent : MPRemoteCommandEvent {
  @private
    NSTimeInterval _interval;
}

@property (nonatomic, readonly) NSTimeInterval interval;

@end

@interface MPSeekCommandEvent : MPRemoteCommandEvent {
  @private
    MPSeekCommandEventType _type;
}

@property (nonatomic, readonly) MPSeekCommandEventType type;

@end

@interface MPRatingCommandEvent : MPRemoteCommandEvent {
  @private
    float _rating;
}

@property (nonatomic, readonly) float rating;

@end

@interface MPChangePlaybackRateCommandEvent : MPRemoteCommandEvent {
  @private
    float _playbackRate;
}

@property (nonatomic, readonly) float playbackRate;

@end

@interface MPFeedbackCommandEvent : MPRemoteCommandEvent {
  @private
    BOOL _negative;
}

@property (nonatomic, readonly, getter=isNegative) BOOL negative;

@end

@interface MPChangePlaybackPositionCommandEvent : MPRemoteCommandEvent {
  @private
    NSTimeInterval _positionTime;
}

@property (nonatomic, readonly) NSTimeInterval positionTime;

@end

@interface MPChangeShuffleModeCommandEvent : MPRemoteCommandEvent {
  @private
    MPShuffleType _shuffleType;
    BOOL _preservesShuffleMode;
}

@property (nonatomic, readonly) MPShuffleType shuffleType;
@property (nonatomic, readonly) BOOL preservesShuffleMode;

@end

@interface MPChangeRepeatModeCommandEvent : MPRemoteCommandEvent {
  @private
    MPRepeatType _repeatType;
    BOOL _preservesRepeatMode;
}

@property (nonatomic, readonly) MPRepeatType repeatType;
@property (nonatomic, readonly) BOOL preservesRepeatMode;

@end

NS_ASSUME_NONNULL_END

#endif /* _MEDIAPLAYER_MPREMOTECOMMANDEVENT_H_ */

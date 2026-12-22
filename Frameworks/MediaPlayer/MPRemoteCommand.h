/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _MEDIAPLAYER_MPREMOTECOMMAND_H_
#define _MEDIAPLAYER_MPREMOTECOMMAND_H_

#import <Foundation/Foundation.h>
#import <MediaPlayer/MPRemoteCommandEvent.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MPRemoteCommandHandlerStatus) {
    MPRemoteCommandHandlerStatusSuccess = 0,
    MPRemoteCommandHandlerStatusNoSuchContent = 100,
    MPRemoteCommandHandlerStatusNoActionableNowPlayingItem = 110,
    MPRemoteCommandHandlerStatusDeviceNotFound = 120,
    MPRemoteCommandHandlerStatusCommandFailed = 200
};

@interface MPRemoteCommand : NSObject {
  @private
    BOOL _enabled;
    NSMutableArray *_targets;
}

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

@property (nonatomic, assign, getter=isEnabled) BOOL enabled;

- (void)addTarget:(id)target action:(SEL)action;
- (void)removeTarget:(id)target action:(nullable SEL)action;
- (void)removeTarget:(nullable id)target;

- (id)addTargetWithHandler:(MPRemoteCommandHandlerStatus (^)(MPRemoteCommandEvent *event))handler;

@end

@interface MPSkipIntervalCommand : MPRemoteCommand {
  @private
    NSArray *_preferredIntervals;
}

@property (nonatomic, copy) NSArray *preferredIntervals;

@end

@interface MPFeedbackCommand : MPRemoteCommand {
  @private
    BOOL _active;
    NSString *_localizedTitle;
    NSString *_localizedShortTitle;
}

@property (nonatomic, assign, getter=isActive) BOOL active;
@property (nonatomic, copy) NSString *localizedTitle;
@property (nonatomic, copy) NSString *localizedShortTitle;

@end

@interface MPRatingCommand : MPRemoteCommand {
  @private
    float _minimumRating;
    float _maximumRating;
}

@property (nonatomic, assign) float minimumRating;
@property (nonatomic, assign) float maximumRating;

@end

@interface MPChangePlaybackRateCommand : MPRemoteCommand {
  @private
    NSArray *_supportedPlaybackRates;
}

@property (nonatomic, copy) NSArray *supportedPlaybackRates;

@end

@interface MPChangePlaybackPositionCommand : MPRemoteCommand
@end

@interface MPChangeShuffleModeCommand : MPRemoteCommand {
  @private
    MPShuffleType _currentShuffleType;
}

@property (nonatomic, assign) MPShuffleType currentShuffleType;

@end

@interface MPChangeRepeatModeCommand : MPRemoteCommand {
  @private
    MPRepeatType _currentRepeatType;
}

@property (nonatomic, assign) MPRepeatType currentRepeatType;

@end

NS_ASSUME_NONNULL_END

#endif /* _MEDIAPLAYER_MPREMOTECOMMAND_H_ */

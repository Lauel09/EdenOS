/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _MEDIAPLAYER_MPNOWPLAYINGINFOCENTER_H_
#define _MEDIAPLAYER_MPNOWPLAYINGINFOCENTER_H_

#import <Foundation/Foundation.h>

#ifndef MP_EXTERN
#ifdef __cplusplus
#define MP_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define MP_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSUInteger, MPNowPlayingInfoMediaType) {
    MPNowPlayingInfoMediaTypeNone = 0,
    MPNowPlayingInfoMediaTypeAudio,
    MPNowPlayingInfoMediaTypeVideo
};

typedef NS_ENUM(NSUInteger, MPNowPlayingPlaybackState) {
    MPNowPlayingPlaybackStateUnknown = 0,
    MPNowPlayingPlaybackStatePlaying,
    MPNowPlayingPlaybackStatePaused,
    MPNowPlayingPlaybackStateStopped,
    MPNowPlayingPlaybackStateInterrupted
};

@interface MPNowPlayingInfoCenter : NSObject {
  @private
    NSDictionary *_nowPlayingInfo;
    MPNowPlayingPlaybackState _playbackState;
}

+ (MPNowPlayingInfoCenter *)defaultCenter;

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

@property (nonatomic, copy, nullable) NSDictionary *nowPlayingInfo;
@property (nonatomic) MPNowPlayingPlaybackState playbackState;

@end

MP_EXTERN NSString *const MPNowPlayingInfoPropertyElapsedPlaybackTime;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyPlaybackRate;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyDefaultPlaybackRate;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyPlaybackQueueIndex;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyPlaybackQueueCount;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyChapterNumber;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyChapterCount;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyIsLiveStream;
MP_EXTERN NSString *const MPNowPlayingInfoCollectionIdentifier;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyExternalContentIdentifier;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyExternalUserProfileIdentifier;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyServiceIdentifier;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyPlaybackProgress;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyMediaType;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyAssetURL;
MP_EXTERN NSString *const MPNowPlayingInfoPropertyCurrentPlaybackDate;

NS_ASSUME_NONNULL_END

#endif /* _MEDIAPLAYER_MPNOWPLAYINGINFOCENTER_H_ */

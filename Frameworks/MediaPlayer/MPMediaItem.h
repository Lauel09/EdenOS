/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _MEDIAPLAYER_MPMEDIAITEM_H_
#define _MEDIAPLAYER_MPMEDIAITEM_H_

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

#ifndef MP_EXTERN
#ifdef __cplusplus
#define MP_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define MP_EXTERN extern __attribute__((visibility("default")))
#endif
#endif

NS_ASSUME_NONNULL_BEGIN

@class NSImage;

typedef NS_OPTIONS(NSUInteger, MPMediaType) {
    MPMediaTypeMusic = 1UL << 0,
    MPMediaTypePodcast = 1UL << 1,
    MPMediaTypeAudioBook = 1UL << 2,
    MPMediaTypeAudioITunesU = 1UL << 3,
    MPMediaTypeAnyAudio = 0x00ffUL,

    MPMediaTypeMovie = 1UL << 8,
    MPMediaTypeTVShow = 1UL << 9,
    MPMediaTypeVideoPodcast = 1UL << 10,
    MPMediaTypeMusicVideo = 1UL << 11,
    MPMediaTypeVideoITunesU = 1UL << 12,
    MPMediaTypeHomeVideo = 1UL << 13,
    MPMediaTypeAnyVideo = 0xff00UL,

    MPMediaTypeAny = ~0UL
};

MP_EXTERN NSString *const MPMediaItemPropertyPersistentID;
MP_EXTERN NSString *const MPMediaItemPropertyMediaType;
MP_EXTERN NSString *const MPMediaItemPropertyTitle;
MP_EXTERN NSString *const MPMediaItemPropertyAlbumTitle;
MP_EXTERN NSString *const MPMediaItemPropertyArtist;
MP_EXTERN NSString *const MPMediaItemPropertyAlbumArtist;
MP_EXTERN NSString *const MPMediaItemPropertyGenre;
MP_EXTERN NSString *const MPMediaItemPropertyComposer;
MP_EXTERN NSString *const MPMediaItemPropertyPlaybackDuration;
MP_EXTERN NSString *const MPMediaItemPropertyAlbumTrackNumber;
MP_EXTERN NSString *const MPMediaItemPropertyAlbumTrackCount;
MP_EXTERN NSString *const MPMediaItemPropertyDiscNumber;
MP_EXTERN NSString *const MPMediaItemPropertyDiscCount;
MP_EXTERN NSString *const MPMediaItemPropertyArtwork;

@interface MPMediaItemArtwork : NSObject {
  @private
    CGRect _bounds;
    NSImage *_Nullable (^_requestHandler)(CGSize size);
}

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

- (instancetype)initWithBoundsSize:(CGSize)boundsSize
                    requestHandler:(NSImage * (^)(CGSize size))requestHandler
    NS_DESIGNATED_INITIALIZER;

- (nullable NSImage *)imageWithSize:(CGSize)size;

@property (nonatomic, readonly) CGRect bounds;
@property (nonatomic, readonly) CGRect imageCropRect;

@end

NS_ASSUME_NONNULL_END

#endif /* _MEDIAPLAYER_MPMEDIAITEM_H_ */

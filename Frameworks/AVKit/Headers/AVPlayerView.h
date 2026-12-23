/* SPDX-License-Identifier: MPL-2.0 */
/* AVPlayerView interface matching macOS AVKit. */

#ifndef AVKIT_AVPLAYERVIEW_H
#define AVKIT_AVPLAYERVIEW_H

#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@protocol AVPlayerViewDelegate;
@protocol AVPlayerViewPictureInPictureDelegate;

typedef NS_ENUM(NSInteger, AVPlayerViewControlsStyle) {
    AVPlayerViewControlsStyleNone = 0,
    AVPlayerViewControlsStyleInline = 1,
    AVPlayerViewControlsStyleFloating = 2,
    AVPlayerViewControlsStyleMinimal = 3,
    AVPlayerViewControlsStyleDefault = AVPlayerViewControlsStyleInline,
};

typedef NS_ENUM(NSInteger, AVPlayerViewTrimResult) {
    AVPlayerViewTrimOKButton = 0,
    AVPlayerViewTrimCancelButton = 1,
};

@interface AVPlayerView : NSView

@property (nullable, strong) AVPlayer *player;
@property AVPlayerViewControlsStyle controlsStyle;
@property (copy) AVLayerVideoGravity videoGravity;
@property (readonly, getter=isReadyForDisplay) BOOL readyForDisplay;
@property (readonly) NSRect videoBounds;
@property (readonly, nullable) NSView *contentOverlayView;
@property BOOL updatesNowPlayingInfoCenter;
@property (nonatomic, readwrite, nullable, weak) id<AVPlayerViewDelegate> delegate;
@property (nonatomic) BOOL allowsMagnification;
@property (nonatomic) CGFloat magnification;
- (void)setMagnification:(CGFloat)magnification centeredAtPoint:(CGPoint)point;

/* Customization */
@property BOOL showsFrameSteppingButtons;
@property BOOL showsSharingServiceButton;
@property (nullable, strong) NSMenu *actionPopUpButtonMenu;
@property BOOL showsFullScreenToggleButton;
@property BOOL showsTimecodes;

/* Trimming */
@property (readonly) BOOL canBeginTrimming;
- (void)beginTrimmingWithCompletionHandler:
    (nullable void (^)(AVPlayerViewTrimResult result))handler;

/* Chapter Indicator */
- (void)flashChapterNumber:(NSUInteger)chapterNumber
              chapterTitle:(nullable NSString *)chapterTitle;

/* Picture in Picture */
@property BOOL allowsPictureInPicturePlayback;
@property (nonatomic, readwrite, nullable, weak)
    id<AVPlayerViewPictureInPictureDelegate>
        pictureInPictureDelegate;

@end

@protocol AVPlayerViewDelegate <NSObject>
@optional
- (void)playerViewWillEnterFullScreen:(AVPlayerView *)playerView;
- (void)playerViewDidEnterFullScreen:(AVPlayerView *)playerView;
- (void)playerViewWillExitFullScreen:(AVPlayerView *)playerView;
- (void)playerViewDidExitFullScreen:(AVPlayerView *)playerView;
@end

@protocol AVPlayerViewPictureInPictureDelegate <NSObject>
@optional
- (void)playerViewWillStartPictureInPicture:(AVPlayerView *)playerView;
- (void)playerViewDidStartPictureInPicture:(AVPlayerView *)playerView;
- (void)playerView:(AVPlayerView *)playerView
    failedToStartPictureInPictureWithError:(NSError *)error;
- (void)playerViewWillStopPictureInPicture:(AVPlayerView *)playerView;
- (void)playerViewDidStopPictureInPicture:(AVPlayerView *)playerView;
@end

NS_ASSUME_NONNULL_END

#endif /* AVKIT_AVPLAYERVIEW_H */

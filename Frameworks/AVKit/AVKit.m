/* SPDX-License-Identifier: MPL-2.0 */
/* Clean-room AVKit AVPlayerView implementation matching macOS defaults. */

#import "AVKit.h"

@implementation AVPlayerView {
    AVPlayer *_player;
    AVPlayerLayer *_playerLayer;
    AVPlayerViewControlsStyle _controlsStyle;
    AVLayerVideoGravity _videoGravity;
    BOOL _readyForDisplay;
    NSRect _videoBounds;
    NSView *_contentOverlayView;
    BOOL _updatesNowPlayingInfoCenter;
    __weak id<AVPlayerViewDelegate> _delegate;
    BOOL _allowsMagnification;
    CGFloat _magnification;
    BOOL _showsFrameSteppingButtons;
    BOOL _showsSharingServiceButton;
    NSMenu *_actionPopUpButtonMenu;
    BOOL _showsFullScreenToggleButton;
    BOOL _showsTimecodes;
    BOOL _allowsPictureInPicturePlayback;
    __weak id<AVPlayerViewPictureInPictureDelegate> _pictureInPictureDelegate;
}

- (void)_avkitCommonInit {
    _player = nil;
    _playerLayer = nil;
    _controlsStyle = AVPlayerViewControlsStyleDefault;
    _videoGravity = [AVLayerVideoGravityResizeAspect copy];
    _readyForDisplay = NO;
    _videoBounds = NSZeroRect;
    _contentOverlayView = [[NSView alloc] initWithFrame:self.bounds];
    _contentOverlayView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [self addSubview:_contentOverlayView];
    _updatesNowPlayingInfoCenter = YES;
    _delegate = nil;
    _allowsMagnification = NO;
    _magnification = 1.0;
    _showsFrameSteppingButtons = NO;
    _showsSharingServiceButton = NO;
    _actionPopUpButtonMenu = nil;
    _showsFullScreenToggleButton = NO;
    _showsTimecodes = NO;
    _allowsPictureInPicturePlayback = NO;
    _pictureInPictureDelegate = nil;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        [self _avkitCommonInit];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self) {
        [self _avkitCommonInit];
    }
    return self;
}

- (AVPlayer *)player {
    return _player;
}

- (void)setPlayer:(AVPlayer *)player {
    _player = player;
    if (_player) {
        if (!_playerLayer) {
            _playerLayer = [AVPlayerLayer playerLayerWithPlayer:_player];
            _playerLayer.videoGravity = _videoGravity;
        } else {
            _playerLayer.player = _player;
        }
    } else if (_playerLayer) {
        _playerLayer.player = nil;
    }
}

- (AVPlayerViewControlsStyle)controlsStyle {
    return _controlsStyle;
}

- (void)setControlsStyle:(AVPlayerViewControlsStyle)controlsStyle {
    _controlsStyle = controlsStyle;
}

- (AVLayerVideoGravity)videoGravity {
    return _videoGravity;
}

- (void)setVideoGravity:(AVLayerVideoGravity)videoGravity {
    _videoGravity =
        videoGravity ? [videoGravity copy] : [AVLayerVideoGravityResizeAspect copy];
    if (_playerLayer) {
        _playerLayer.videoGravity = _videoGravity;
    }
}

- (BOOL)isReadyForDisplay {
    return _readyForDisplay;
}

- (NSRect)videoBounds {
    return _videoBounds;
}

- (NSView *)contentOverlayView {
    return _contentOverlayView;
}

- (BOOL)updatesNowPlayingInfoCenter {
    return _updatesNowPlayingInfoCenter;
}

- (void)setUpdatesNowPlayingInfoCenter:(BOOL)updatesNowPlayingInfoCenter {
    _updatesNowPlayingInfoCenter = updatesNowPlayingInfoCenter;
}

- (id<AVPlayerViewDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<AVPlayerViewDelegate>)delegate {
    _delegate = delegate;
}

- (BOOL)allowsMagnification {
    return _allowsMagnification;
}

- (void)setAllowsMagnification:(BOOL)allowsMagnification {
    _allowsMagnification = allowsMagnification;
}

- (CGFloat)magnification {
    return _magnification;
}

- (void)setMagnification:(CGFloat)magnification {
    if (magnification < 1.0) {
        magnification = 1.0;
    } else if (magnification > 64.0) {
        magnification = 64.0;
    }
    _magnification = magnification;
}

- (void)setMagnification:(CGFloat)magnification centeredAtPoint:(CGPoint)point {
    (void)point;
    [self setMagnification:magnification];
}

- (BOOL)showsFrameSteppingButtons {
    return _showsFrameSteppingButtons;
}

- (void)setShowsFrameSteppingButtons:(BOOL)showsFrameSteppingButtons {
    _showsFrameSteppingButtons = showsFrameSteppingButtons;
}

- (BOOL)showsSharingServiceButton {
    return _showsSharingServiceButton;
}

- (void)setShowsSharingServiceButton:(BOOL)showsSharingServiceButton {
    _showsSharingServiceButton = showsSharingServiceButton;
}

- (NSMenu *)actionPopUpButtonMenu {
    return _actionPopUpButtonMenu;
}

- (void)setActionPopUpButtonMenu:(NSMenu *)actionPopUpButtonMenu {
    _actionPopUpButtonMenu = actionPopUpButtonMenu;
}

- (BOOL)showsFullScreenToggleButton {
    return _showsFullScreenToggleButton;
}

- (void)setShowsFullScreenToggleButton:(BOOL)showsFullScreenToggleButton {
    _showsFullScreenToggleButton = showsFullScreenToggleButton;
}

- (BOOL)showsTimecodes {
    return _showsTimecodes;
}

- (void)setShowsTimecodes:(BOOL)showsTimecodes {
    _showsTimecodes = showsTimecodes;
}

- (BOOL)canBeginTrimming {
    return NO;
}

- (void)beginTrimmingWithCompletionHandler:
    (nullable void (^)(AVPlayerViewTrimResult result))handler {
    if (handler) {
        handler(AVPlayerViewTrimCancelButton);
    }
}

- (void)flashChapterNumber:(NSUInteger)chapterNumber
              chapterTitle:(nullable NSString *)chapterTitle {
    (void)chapterNumber;
    (void)chapterTitle;
}

- (BOOL)allowsPictureInPicturePlayback {
    return _allowsPictureInPicturePlayback;
}

- (void)setAllowsPictureInPicturePlayback:(BOOL)allowsPictureInPicturePlayback {
    _allowsPictureInPicturePlayback = allowsPictureInPicturePlayback;
}

- (id<AVPlayerViewPictureInPictureDelegate>)pictureInPictureDelegate {
    return _pictureInPictureDelegate;
}

- (void)setPictureInPictureDelegate:
    (id<AVPlayerViewPictureInPictureDelegate>)pictureInPictureDelegate {
    _pictureInPictureDelegate = pictureInPictureDelegate;
}

@end

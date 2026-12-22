/* SPDX-License-Identifier: MPL-2.0 */
#import <MediaPlayer/MediaPlayer.h>
#import <objc/message.h>
#include <dispatch/dispatch.h>

/* -------------------------------------------------------------------------- */
/* Media item property constants (verified against host macOS MediaPlayer)    */
/* -------------------------------------------------------------------------- */

NSString *const MPMediaItemPropertyPersistentID = @"persistentID";
NSString *const MPMediaItemPropertyMediaType = @"mediaType";
NSString *const MPMediaItemPropertyTitle = @"title";
NSString *const MPMediaItemPropertyAlbumTitle = @"albumTitle";
NSString *const MPMediaItemPropertyArtist = @"artist";
NSString *const MPMediaItemPropertyAlbumArtist = @"albumArtist";
NSString *const MPMediaItemPropertyGenre = @"genre";
NSString *const MPMediaItemPropertyComposer = @"composer";
NSString *const MPMediaItemPropertyPlaybackDuration = @"playbackDuration";
NSString *const MPMediaItemPropertyAlbumTrackNumber = @"albumTrackNumber";
NSString *const MPMediaItemPropertyAlbumTrackCount = @"albumTrackCount";
NSString *const MPMediaItemPropertyDiscNumber = @"discNumber";
NSString *const MPMediaItemPropertyDiscCount = @"discCount";
NSString *const MPMediaItemPropertyArtwork = @"artwork";

/* -------------------------------------------------------------------------- */
/* Now playing info property constants                                        */
/* -------------------------------------------------------------------------- */

NSString *const MPNowPlayingInfoPropertyElapsedPlaybackTime =
    @"MPNowPlayingInfoPropertyElapsedPlaybackTime";
NSString *const MPNowPlayingInfoPropertyPlaybackRate = @"MPNowPlayingInfoPropertyPlaybackRate";
NSString *const MPNowPlayingInfoPropertyDefaultPlaybackRate =
    @"MPNowPlayingInfoPropertyDefaultPlaybackRate";
NSString *const MPNowPlayingInfoPropertyPlaybackQueueIndex =
    @"MPNowPlayingInfoPropertyPlaybackQueueIndex";
NSString *const MPNowPlayingInfoPropertyPlaybackQueueCount =
    @"MPNowPlayingInfoPropertyPlaybackQueueCount";
NSString *const MPNowPlayingInfoPropertyChapterNumber = @"MPNowPlayingInfoPropertyChapterNumber";
NSString *const MPNowPlayingInfoPropertyChapterCount = @"MPNowPlayingInfoPropertyChapterCount";
NSString *const MPNowPlayingInfoPropertyIsLiveStream = @"MPNowPlayingInfoPropertyIsLiveStream";
NSString *const MPNowPlayingInfoCollectionIdentifier = @"MPNowPlayingInfoCollectionIdentifier";
NSString *const MPNowPlayingInfoPropertyExternalContentIdentifier =
    @"MPNowPlayingInfoPropertyExternalContentIdentifier";
NSString *const MPNowPlayingInfoPropertyExternalUserProfileIdentifier =
    @"MPNowPlayingInfoPropertyExternalUserProfileIdentifier";
NSString *const MPNowPlayingInfoPropertyServiceIdentifier =
    @"MPNowPlayingInfoPropertyServiceIdentifier";
NSString *const MPNowPlayingInfoPropertyPlaybackProgress =
    @"MPNowPlayingInfoPropertyPlaybackProgress";
NSString *const MPNowPlayingInfoPropertyMediaType = @"MPNowPlayingInfoPropertyMediaType";
NSString *const MPNowPlayingInfoPropertyAssetURL = @"MPNowPlayingInfoPropertyAssetURL";
NSString *const MPNowPlayingInfoPropertyCurrentPlaybackDate =
    @"MPNowPlayingInfoPropertyCurrentPlaybackDate";

/* -------------------------------------------------------------------------- */
/* MPMediaItemArtwork                                                         */
/* -------------------------------------------------------------------------- */

@implementation MPMediaItemArtwork

- (instancetype)initWithBoundsSize:(CGSize)boundsSize
                    requestHandler:(NSImage * (^)(CGSize size))requestHandler {
    self = [super init];
    if (self != nil) {
        _bounds = CGRectMake(0.0, 0.0, boundsSize.width, boundsSize.height);
        _requestHandler = [requestHandler copy];
    }
    return self;
}

- (void)dealloc {
    [_requestHandler release];
    [super dealloc];
}

- (NSImage *)imageWithSize:(CGSize)size {
    if (_requestHandler == nil) {
        return nil;
    }
    return _requestHandler(size);
}

- (CGRect)bounds {
    return _bounds;
}

- (CGRect)imageCropRect {
    return CGRectZero;
}

@end

/* -------------------------------------------------------------------------- */
/* MPNowPlayingInfoCenter                                                     */
/* -------------------------------------------------------------------------- */

@implementation MPNowPlayingInfoCenter

- (instancetype)_initDefaultCenter {
    self = [super init];
    if (self != nil) {
        _nowPlayingInfo = nil;
        _playbackState = MPNowPlayingPlaybackStateUnknown;
    }
    return self;
}

+ (MPNowPlayingInfoCenter *)defaultCenter {
    static MPNowPlayingInfoCenter *sDefaultCenter = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sDefaultCenter = [[MPNowPlayingInfoCenter alloc] _initDefaultCenter];
    });
    return sDefaultCenter;
}

- (void)dealloc {
    [_nowPlayingInfo release];
    [super dealloc];
}

- (NSDictionary *)nowPlayingInfo {
    @synchronized(self) {
        return [[_nowPlayingInfo retain] autorelease];
    }
}

- (void)setNowPlayingInfo:(NSDictionary *)nowPlayingInfo {
    @synchronized(self) {
        NSDictionary *copied = [nowPlayingInfo copy];
        [_nowPlayingInfo release];
        _nowPlayingInfo = copied;
    }
}

- (MPNowPlayingPlaybackState)playbackState {
    @synchronized(self) {
        return _playbackState;
    }
}

- (void)setPlaybackState:(MPNowPlayingPlaybackState)playbackState {
    @synchronized(self) {
        _playbackState = playbackState;
    }
}

@end

/* -------------------------------------------------------------------------- */
/* MPRemoteCommandEvent & subclasses                                          */
/* -------------------------------------------------------------------------- */

@implementation MPRemoteCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command timestamp:(NSTimeInterval)timestamp {
    self = [super init];
    if (self != nil) {
        _command = [command retain];
        _timestamp = timestamp;
    }
    return self;
}

- (void)dealloc {
    [_command release];
    [super dealloc];
}

- (MPRemoteCommand *)command {
    return _command;
}

- (NSTimeInterval)timestamp {
    return _timestamp;
}

@end

@implementation MPSkipIntervalCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                        interval:(NSTimeInterval)interval {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _interval = interval;
    }
    return self;
}

- (NSTimeInterval)interval {
    return _interval;
}

@end

@implementation MPSeekCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                            type:(MPSeekCommandEventType)type {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _type = type;
    }
    return self;
}

- (MPSeekCommandEventType)type {
    return _type;
}

@end

@implementation MPRatingCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                          rating:(float)rating {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _rating = rating;
    }
    return self;
}

- (float)rating {
    return _rating;
}

@end

@implementation MPChangePlaybackRateCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                    playbackRate:(float)playbackRate {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _playbackRate = playbackRate;
    }
    return self;
}

- (float)playbackRate {
    return _playbackRate;
}

@end

@implementation MPFeedbackCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                        negative:(BOOL)negative {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _negative = negative;
    }
    return self;
}

- (BOOL)isNegative {
    return _negative;
}

@end

@implementation MPChangePlaybackPositionCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                    positionTime:(NSTimeInterval)positionTime {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _positionTime = positionTime;
    }
    return self;
}

- (NSTimeInterval)positionTime {
    return _positionTime;
}

@end

@implementation MPChangeShuffleModeCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                     shuffleType:(MPShuffleType)shuffleType
            preservesShuffleMode:(BOOL)preservesShuffleMode {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _shuffleType = shuffleType;
        _preservesShuffleMode = preservesShuffleMode;
    }
    return self;
}

- (MPShuffleType)shuffleType {
    return _shuffleType;
}

- (BOOL)preservesShuffleMode {
    return _preservesShuffleMode;
}

@end

@implementation MPChangeRepeatModeCommandEvent

- (instancetype)_initWithCommand:(MPRemoteCommand *)command
                       timestamp:(NSTimeInterval)timestamp
                      repeatType:(MPRepeatType)repeatType
             preservesRepeatMode:(BOOL)preservesRepeatMode {
    self = [super _initWithCommand:command timestamp:timestamp];
    if (self != nil) {
        _repeatType = repeatType;
        _preservesRepeatMode = preservesRepeatMode;
    }
    return self;
}

- (MPRepeatType)repeatType {
    return _repeatType;
}

- (BOOL)preservesRepeatMode {
    return _preservesRepeatMode;
}

@end

/* -------------------------------------------------------------------------- */
/* MPRemoteCommand & subclasses                                               */
/* -------------------------------------------------------------------------- */

typedef MPRemoteCommandHandlerStatus (*MPRemoteCommandActionFn)(id, SEL, MPRemoteCommandEvent *);

@interface _MPRemoteCommandTargetEntry : NSObject {
  @public
    id _target;
    SEL _action;
    NSString *_token;
    MPRemoteCommandHandlerStatus (^_handler)(MPRemoteCommandEvent *);
}
@end

@implementation _MPRemoteCommandTargetEntry

- (void)dealloc {
    [_token release];
    [_handler release];
    [super dealloc];
}

@end

@implementation MPRemoteCommand

- (instancetype)_initCommand {
    self = [super init];
    if (self != nil) {
        _enabled = YES;
        _targets = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_targets release];
    [super dealloc];
}

- (BOOL)isEnabled {
    @synchronized(self) {
        return _enabled;
    }
}

- (void)setEnabled:(BOOL)enabled {
    @synchronized(self) {
        _enabled = enabled;
    }
}

- (void)addTarget:(id)target action:(SEL)action {
    if (target == nil || action == NULL) {
        return;
    }
    @synchronized(self) {
        for (_MPRemoteCommandTargetEntry *entry in _targets) {
            if (entry->_target == target && entry->_action == action) {
                return;
            }
        }
        _MPRemoteCommandTargetEntry *entry = [[_MPRemoteCommandTargetEntry alloc] init];
        entry->_target = target;
        entry->_action = action;
        [_targets addObject:entry];
        [entry release];
    }
}

- (void)removeTarget:(id)target action:(SEL)action {
    if (target == nil) {
        return;
    }
    @synchronized(self) {
        NSMutableIndexSet *toRemove = [NSMutableIndexSet indexSet];
        NSUInteger count = [_targets count];
        for (NSUInteger i = 0; i < count; i++) {
            _MPRemoteCommandTargetEntry *entry = [_targets objectAtIndex:i];
            if (entry->_token != nil) {
                if (action == NULL && (entry->_token == target || [entry->_token isEqual:target])) {
                    [toRemove addIndex:i];
                }
            } else if (entry->_target == target && (action == NULL || entry->_action == action)) {
                [toRemove addIndex:i];
            }
        }
        [_targets removeObjectsAtIndexes:toRemove];
    }
}

- (void)removeTarget:(id)target {
    if (target == nil) {
        @synchronized(self) {
            [_targets removeAllObjects];
        }
        return;
    }
    [self removeTarget:target action:NULL];
}

- (id)addTargetWithHandler:(MPRemoteCommandHandlerStatus (^)(MPRemoteCommandEvent *event))handler {
    NSString *token = [[[NSUUID UUID] UUIDString] copy];
    if (handler != nil) {
        @synchronized(self) {
            _MPRemoteCommandTargetEntry *entry = [[_MPRemoteCommandTargetEntry alloc] init];
            entry->_token = [token retain];
            entry->_handler = [handler copy];
            [_targets addObject:entry];
            [entry release];
        }
    }
    return [token autorelease];
}

- (MPRemoteCommandHandlerStatus)_invokeWithEvent:(MPRemoteCommandEvent *)event {
    NSArray *snapshot = nil;
    @synchronized(self) {
        if (!_enabled || [_targets count] == 0) {
            return MPRemoteCommandHandlerStatusCommandFailed;
        }
        snapshot = [[NSArray alloc] initWithArray:_targets];
    }

    MPRemoteCommandEvent *ev = event;
    if (ev == nil) {
        ev = [[[MPRemoteCommandEvent alloc]
            _initWithCommand:self
                   timestamp:[NSDate timeIntervalSinceReferenceDate]] autorelease];
    }

    MPRemoteCommandHandlerStatus finalStatus = MPRemoteCommandHandlerStatusSuccess;
    for (_MPRemoteCommandTargetEntry *entry in snapshot) {
        MPRemoteCommandHandlerStatus st = MPRemoteCommandHandlerStatusSuccess;
        if (entry->_handler != nil) {
            st = entry->_handler(ev);
        } else if (entry->_target != nil && entry->_action != NULL) {
            MPRemoteCommandActionFn fn = (MPRemoteCommandActionFn)objc_msgSend;
            st = fn(entry->_target, entry->_action, ev);
        }
        if (st != MPRemoteCommandHandlerStatusSuccess) {
            finalStatus = st;
        }
    }

    [snapshot release];
    return finalStatus;
}

@end

@implementation MPSkipIntervalCommand

- (instancetype)_initCommand {
    self = [super _initCommand];
    if (self != nil) {
        _preferredIntervals =
            [[NSArray alloc] initWithObjects:[NSNumber numberWithDouble:10.0], nil];
    }
    return self;
}

- (void)dealloc {
    [_preferredIntervals release];
    [super dealloc];
}

- (NSArray *)preferredIntervals {
    @synchronized(self) {
        return [[_preferredIntervals retain] autorelease];
    }
}

- (void)setPreferredIntervals:(NSArray *)preferredIntervals {
    @synchronized(self) {
        NSArray *copied = [preferredIntervals copy];
        [_preferredIntervals release];
        _preferredIntervals = copied;
    }
}

@end

@implementation MPFeedbackCommand

- (instancetype)_initCommand {
    self = [super _initCommand];
    if (self != nil) {
        _active = NO;
        _localizedTitle = nil;
        _localizedShortTitle = nil;
    }
    return self;
}

- (void)dealloc {
    [_localizedTitle release];
    [_localizedShortTitle release];
    [super dealloc];
}

- (BOOL)isActive {
    @synchronized(self) {
        return _active;
    }
}

- (void)setActive:(BOOL)active {
    @synchronized(self) {
        _active = active;
    }
}

- (NSString *)localizedTitle {
    @synchronized(self) {
        return [[_localizedTitle retain] autorelease];
    }
}

- (void)setLocalizedTitle:(NSString *)localizedTitle {
    @synchronized(self) {
        NSString *copied = [localizedTitle copy];
        [_localizedTitle release];
        _localizedTitle = copied;
    }
}

- (NSString *)localizedShortTitle {
    @synchronized(self) {
        return [[_localizedShortTitle retain] autorelease];
    }
}

- (void)setLocalizedShortTitle:(NSString *)localizedShortTitle {
    @synchronized(self) {
        NSString *copied = [localizedShortTitle copy];
        [_localizedShortTitle release];
        _localizedShortTitle = copied;
    }
}

@end

@implementation MPRatingCommand

- (instancetype)_initCommand {
    self = [super _initCommand];
    if (self != nil) {
        _minimumRating = 0.0f;
        _maximumRating = 0.0f;
    }
    return self;
}

- (float)minimumRating {
    @synchronized(self) {
        return _minimumRating;
    }
}

- (void)setMinimumRating:(float)minimumRating {
    @synchronized(self) {
        _minimumRating = minimumRating;
    }
}

- (float)maximumRating {
    @synchronized(self) {
        return _maximumRating;
    }
}

- (void)setMaximumRating:(float)maximumRating {
    @synchronized(self) {
        _maximumRating = maximumRating;
    }
}

@end

@implementation MPChangePlaybackRateCommand

- (instancetype)_initCommand {
    self = [super _initCommand];
    if (self != nil) {
        _supportedPlaybackRates = nil;
    }
    return self;
}

- (void)dealloc {
    [_supportedPlaybackRates release];
    [super dealloc];
}

- (NSArray *)supportedPlaybackRates {
    @synchronized(self) {
        return [[_supportedPlaybackRates retain] autorelease];
    }
}

- (void)setSupportedPlaybackRates:(NSArray *)supportedPlaybackRates {
    @synchronized(self) {
        NSArray *copied = [supportedPlaybackRates copy];
        [_supportedPlaybackRates release];
        _supportedPlaybackRates = copied;
    }
}

@end

@implementation MPChangePlaybackPositionCommand
@end

@implementation MPChangeShuffleModeCommand

- (instancetype)_initCommand {
    self = [super _initCommand];
    if (self != nil) {
        _currentShuffleType = MPShuffleTypeOff;
    }
    return self;
}

- (MPShuffleType)currentShuffleType {
    @synchronized(self) {
        return _currentShuffleType;
    }
}

- (void)setCurrentShuffleType:(MPShuffleType)currentShuffleType {
    @synchronized(self) {
        _currentShuffleType = currentShuffleType;
    }
}

@end

@implementation MPChangeRepeatModeCommand

- (instancetype)_initCommand {
    self = [super _initCommand];
    if (self != nil) {
        _currentRepeatType = MPRepeatTypeOff;
    }
    return self;
}

- (MPRepeatType)currentRepeatType {
    @synchronized(self) {
        return _currentRepeatType;
    }
}

- (void)setCurrentRepeatType:(MPRepeatType)currentRepeatType {
    @synchronized(self) {
        _currentRepeatType = currentRepeatType;
    }
}

@end

/* -------------------------------------------------------------------------- */
/* MPRemoteCommandCenter                                                      */
/* -------------------------------------------------------------------------- */

@implementation MPRemoteCommandCenter

- (instancetype)_initSharedCenter {
    self = [super init];
    if (self != nil) {
        _pauseCommand = [[MPRemoteCommand alloc] _initCommand];
        _playCommand = [[MPRemoteCommand alloc] _initCommand];
        _stopCommand = [[MPRemoteCommand alloc] _initCommand];
        _togglePlayPauseCommand = [[MPRemoteCommand alloc] _initCommand];
        _enableLanguageOptionCommand = [[MPRemoteCommand alloc] _initCommand];
        _disableLanguageOptionCommand = [[MPRemoteCommand alloc] _initCommand];
        _changePlaybackRateCommand = [[MPChangePlaybackRateCommand alloc] _initCommand];
        _changeRepeatModeCommand = [[MPChangeRepeatModeCommand alloc] _initCommand];
        _changeShuffleModeCommand = [[MPChangeShuffleModeCommand alloc] _initCommand];
        _nextTrackCommand = [[MPRemoteCommand alloc] _initCommand];
        _previousTrackCommand = [[MPRemoteCommand alloc] _initCommand];
        _skipForwardCommand = [[MPSkipIntervalCommand alloc] _initCommand];
        _skipBackwardCommand = [[MPSkipIntervalCommand alloc] _initCommand];
        _seekForwardCommand = [[MPRemoteCommand alloc] _initCommand];
        _seekBackwardCommand = [[MPRemoteCommand alloc] _initCommand];
        _changePlaybackPositionCommand = [[MPChangePlaybackPositionCommand alloc] _initCommand];
        _ratingCommand = [[MPRatingCommand alloc] _initCommand];
        _likeCommand = [[MPFeedbackCommand alloc] _initCommand];
        _dislikeCommand = [[MPFeedbackCommand alloc] _initCommand];
        _bookmarkCommand = [[MPFeedbackCommand alloc] _initCommand];
    }
    return self;
}

+ (MPRemoteCommandCenter *)sharedCommandCenter {
    static MPRemoteCommandCenter *sSharedCenter = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sSharedCenter = [[MPRemoteCommandCenter alloc] _initSharedCenter];
    });
    return sSharedCenter;
}

- (void)dealloc {
    [_pauseCommand release];
    [_playCommand release];
    [_stopCommand release];
    [_togglePlayPauseCommand release];
    [_enableLanguageOptionCommand release];
    [_disableLanguageOptionCommand release];
    [_changePlaybackRateCommand release];
    [_changeRepeatModeCommand release];
    [_changeShuffleModeCommand release];
    [_nextTrackCommand release];
    [_previousTrackCommand release];
    [_skipForwardCommand release];
    [_skipBackwardCommand release];
    [_seekForwardCommand release];
    [_seekBackwardCommand release];
    [_changePlaybackPositionCommand release];
    [_ratingCommand release];
    [_likeCommand release];
    [_dislikeCommand release];
    [_bookmarkCommand release];
    [super dealloc];
}

- (MPRemoteCommand *)pauseCommand {
    return _pauseCommand;
}

- (MPRemoteCommand *)playCommand {
    return _playCommand;
}

- (MPRemoteCommand *)stopCommand {
    return _stopCommand;
}

- (MPRemoteCommand *)togglePlayPauseCommand {
    return _togglePlayPauseCommand;
}

- (MPRemoteCommand *)enableLanguageOptionCommand {
    return _enableLanguageOptionCommand;
}

- (MPRemoteCommand *)disableLanguageOptionCommand {
    return _disableLanguageOptionCommand;
}

- (MPChangePlaybackRateCommand *)changePlaybackRateCommand {
    return _changePlaybackRateCommand;
}

- (MPChangeRepeatModeCommand *)changeRepeatModeCommand {
    return _changeRepeatModeCommand;
}

- (MPChangeShuffleModeCommand *)changeShuffleModeCommand {
    return _changeShuffleModeCommand;
}

- (MPRemoteCommand *)nextTrackCommand {
    return _nextTrackCommand;
}

- (MPRemoteCommand *)previousTrackCommand {
    return _previousTrackCommand;
}

- (MPSkipIntervalCommand *)skipForwardCommand {
    return _skipForwardCommand;
}

- (MPSkipIntervalCommand *)skipBackwardCommand {
    return _skipBackwardCommand;
}

- (MPRemoteCommand *)seekForwardCommand {
    return _seekForwardCommand;
}

- (MPRemoteCommand *)seekBackwardCommand {
    return _seekBackwardCommand;
}

- (MPChangePlaybackPositionCommand *)changePlaybackPositionCommand {
    return _changePlaybackPositionCommand;
}

- (MPRatingCommand *)ratingCommand {
    return _ratingCommand;
}

- (MPFeedbackCommand *)likeCommand {
    return _likeCommand;
}

- (MPFeedbackCommand *)dislikeCommand {
    return _dislikeCommand;
}

- (MPFeedbackCommand *)bookmarkCommand {
    return _bookmarkCommand;
}

@end

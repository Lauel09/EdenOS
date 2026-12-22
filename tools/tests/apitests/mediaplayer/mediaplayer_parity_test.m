/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <MediaPlayer/MediaPlayer.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

static void check_double(const char *key, double actual, double expected) {
    g_checks++;
    printf("CHECK %s: %.3f\n", key, actual);
    if (fabs(actual - expected) > 1e-6) {
        g_fails++;
    }
}

static void check_str(const char *key, const char *actual, const char *expected) {
    const char *safe = actual != NULL ? actual : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, safe);
    if (expected == NULL || actual == NULL || strcmp(actual, expected) != 0) {
        g_fails++;
    }
}

@interface MPParityTarget : NSObject
@property (nonatomic, assign) NSInteger count;
- (MPRemoteCommandHandlerStatus)handlePlay:(MPRemoteCommandEvent *)event;
- (MPRemoteCommandHandlerStatus)handlePause:(MPRemoteCommandEvent *)event;
@end

@implementation MPParityTarget
- (MPRemoteCommandHandlerStatus)handlePlay:(MPRemoteCommandEvent *)event {
    (void)event;
    self.count++;
    return MPRemoteCommandHandlerStatusSuccess;
}
- (MPRemoteCommandHandlerStatus)handlePause:(MPRemoteCommandEvent *)event {
    (void)event;
    self.count++;
    return MPRemoteCommandHandlerStatusSuccess;
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Required MediaItem & NowPlayingInfo string constants */
        check_str("const.albumTitle", [MPMediaItemPropertyAlbumTitle UTF8String], "albumTitle");
        check_str("const.artist", [MPMediaItemPropertyArtist UTF8String], "artist");
        check_str("const.artwork", [MPMediaItemPropertyArtwork UTF8String], "artwork");
        check_str("const.playbackDuration", [MPMediaItemPropertyPlaybackDuration UTF8String],
                  "playbackDuration");
        check_str("const.title", [MPMediaItemPropertyTitle UTF8String], "title");
        check_str("const.currentPlaybackDate",
                  [MPNowPlayingInfoPropertyCurrentPlaybackDate UTF8String],
                  "MPNowPlayingInfoPropertyCurrentPlaybackDate");
        check_str("const.elapsedPlaybackTime",
                  [MPNowPlayingInfoPropertyElapsedPlaybackTime UTF8String],
                  "MPNowPlayingInfoPropertyElapsedPlaybackTime");
        check_str("const.playbackRate", [MPNowPlayingInfoPropertyPlaybackRate UTF8String],
                  "MPNowPlayingInfoPropertyPlaybackRate");

        /* Additional common constants */
        check_str("const.defaultPlaybackRate",
                  [MPNowPlayingInfoPropertyDefaultPlaybackRate UTF8String],
                  "MPNowPlayingInfoPropertyDefaultPlaybackRate");
        check_str("const.queueIndex", [MPNowPlayingInfoPropertyPlaybackQueueIndex UTF8String],
                  "MPNowPlayingInfoPropertyPlaybackQueueIndex");
        check_str("const.queueCount", [MPNowPlayingInfoPropertyPlaybackQueueCount UTF8String],
                  "MPNowPlayingInfoPropertyPlaybackQueueCount");
        check_str("const.isLiveStream", [MPNowPlayingInfoPropertyIsLiveStream UTF8String],
                  "MPNowPlayingInfoPropertyIsLiveStream");
        check_str("const.mediaType", [MPNowPlayingInfoPropertyMediaType UTF8String],
                  "MPNowPlayingInfoPropertyMediaType");

        /* 2. Enum values */
        check_int("enum.playbackState.unknown", (long)MPNowPlayingPlaybackStateUnknown, 0);
        check_int("enum.playbackState.playing", (long)MPNowPlayingPlaybackStatePlaying, 1);
        check_int("enum.playbackState.paused", (long)MPNowPlayingPlaybackStatePaused, 2);
        check_int("enum.playbackState.stopped", (long)MPNowPlayingPlaybackStateStopped, 3);
        check_int("enum.playbackState.interrupted", (long)MPNowPlayingPlaybackStateInterrupted, 4);
        check_int("enum.handlerStatus.success", (long)MPRemoteCommandHandlerStatusSuccess, 0);
        check_int("enum.handlerStatus.noSuchContent",
                  (long)MPRemoteCommandHandlerStatusNoSuchContent, 100);
        check_int("enum.handlerStatus.noActionable",
                  (long)MPRemoteCommandHandlerStatusNoActionableNowPlayingItem, 110);
        check_int("enum.handlerStatus.deviceNotFound",
                  (long)MPRemoteCommandHandlerStatusDeviceNotFound, 120);
        check_int("enum.handlerStatus.commandFailed",
                  (long)MPRemoteCommandHandlerStatusCommandFailed, 200);

        /* 3. MPMediaItemArtwork */
        __block int handlerCalls = 0;
        __block CGSize lastReqSize = CGSizeZero;
        MPMediaItemArtwork *artwork =
            [[MPMediaItemArtwork alloc] initWithBoundsSize:CGSizeMake(240.0, 180.0)
                                            requestHandler:^NSImage *(CGSize size) {
                                                handlerCalls++;
                                                lastReqSize = size;
                                                return [[NSImage alloc] initWithSize:size];
                                            }];
        check_int("artwork.nonnil", artwork != nil ? 1 : 0, 1);
        check_double("artwork.bounds.x", artwork.bounds.origin.x, 0.0);
        check_double("artwork.bounds.y", artwork.bounds.origin.y, 0.0);
        check_double("artwork.bounds.w", artwork.bounds.size.width, 240.0);
        check_double("artwork.bounds.h", artwork.bounds.size.height, 180.0);

        NSImage *img1 = [artwork imageWithSize:CGSizeMake(64.0, 64.0)];
        check_int("artwork.img1.nonnil", img1 != nil ? 1 : 0, 1);
        check_int("artwork.calls1", handlerCalls, 1);
        check_double("artwork.req1.w", lastReqSize.width, 64.0);
        check_double("artwork.req1.h", lastReqSize.height, 64.0);
        check_double("artwork.img1.w", img1.size.width, 64.0);
        check_double("artwork.img1.h", img1.size.height, 64.0);

        NSImage *img2 = [artwork imageWithSize:CGSizeMake(128.0, 96.0)];
        check_int("artwork.img2.nonnil", img2 != nil ? 1 : 0, 1);
        check_int("artwork.calls2", handlerCalls, 2);
        check_double("artwork.req2.w", lastReqSize.width, 128.0);
        check_double("artwork.req2.h", lastReqSize.height, 96.0);

        /* 4. MPNowPlayingInfoCenter */
        MPNowPlayingInfoCenter *center1 = [MPNowPlayingInfoCenter defaultCenter];
        MPNowPlayingInfoCenter *center2 = [MPNowPlayingInfoCenter defaultCenter];
        check_int("npic.nonnil", center1 != nil ? 1 : 0, 1);
        check_int("npic.singleton", center1 == center2 ? 1 : 0, 1);
        check_int("npic.initInfoNil", center1.nowPlayingInfo == nil ? 1 : 0, 1);
        check_int("npic.initState", (long)center1.playbackState,
                  (long)MPNowPlayingPlaybackStateUnknown);

        NSDate *nowDate = [NSDate dateWithTimeIntervalSince1970:1700000000.0];
        NSMutableDictionary<NSString *, id> *mutInfo = [NSMutableDictionary
            dictionaryWithObjectsAndKeys:@"Midnight Run", MPMediaItemPropertyTitle,
                                         @"Synth Ensemble", MPMediaItemPropertyArtist,
                                         @"Night Drive", MPMediaItemPropertyAlbumTitle, @(215.5),
                                         MPMediaItemPropertyPlaybackDuration, @(42.25),
                                         MPNowPlayingInfoPropertyElapsedPlaybackTime, @(1.0),
                                         MPNowPlayingInfoPropertyPlaybackRate, nowDate,
                                         MPNowPlayingInfoPropertyCurrentPlaybackDate, artwork,
                                         MPMediaItemPropertyArtwork, nil];
        center1.nowPlayingInfo = mutInfo;
        [mutInfo setObject:@"Mutated Title" forKey:MPMediaItemPropertyTitle];

        NSDictionary<NSString *, id> *stored = center1.nowPlayingInfo;
        check_int("npic.storedNonNil", stored != nil ? 1 : 0, 1);
        check_str("npic.titleIsolated", [stored[MPMediaItemPropertyTitle] UTF8String],
                  "Midnight Run");
        check_str("npic.artist", [stored[MPMediaItemPropertyArtist] UTF8String], "Synth Ensemble");
        check_str("npic.album", [stored[MPMediaItemPropertyAlbumTitle] UTF8String], "Night Drive");
        check_double("npic.duration", [stored[MPMediaItemPropertyPlaybackDuration] doubleValue],
                     215.5);
        check_double("npic.elapsed",
                     [stored[MPNowPlayingInfoPropertyElapsedPlaybackTime] doubleValue], 42.25);
        check_double("npic.rate", [stored[MPNowPlayingInfoPropertyPlaybackRate] doubleValue], 1.0);
        check_double("npic.date",
                     [stored[MPNowPlayingInfoPropertyCurrentPlaybackDate] timeIntervalSince1970],
                     1700000000.0);
        check_int("npic.artworkSame", stored[MPMediaItemPropertyArtwork] == artwork ? 1 : 0, 1);

        center1.playbackState = MPNowPlayingPlaybackStatePlaying;
        check_int("npic.statePlaying", (long)center1.playbackState,
                  (long)MPNowPlayingPlaybackStatePlaying);
        center1.playbackState = MPNowPlayingPlaybackStatePaused;
        check_int("npic.statePaused", (long)center1.playbackState,
                  (long)MPNowPlayingPlaybackStatePaused);
        center1.nowPlayingInfo = nil;
        check_int("npic.clearedNil", center1.nowPlayingInfo == nil ? 1 : 0, 1);
        center1.playbackState = MPNowPlayingPlaybackStateStopped;
        check_int("npic.stateStopped", (long)center1.playbackState,
                  (long)MPNowPlayingPlaybackStateStopped);

        /* 5. MPRemoteCommandCenter & command subclasses */
        MPRemoteCommandCenter *rcc1 = [MPRemoteCommandCenter sharedCommandCenter];
        MPRemoteCommandCenter *rcc2 = [MPRemoteCommandCenter sharedCommandCenter];
        check_int("rcc.nonnil", rcc1 != nil ? 1 : 0, 1);
        check_int("rcc.singleton", rcc1 == rcc2 ? 1 : 0, 1);

        NSArray<MPRemoteCommand *> *allCmds = @[
            rcc1.playCommand,
            rcc1.pauseCommand,
            rcc1.stopCommand,
            rcc1.togglePlayPauseCommand,
            rcc1.nextTrackCommand,
            rcc1.previousTrackCommand,
            rcc1.changePlaybackPositionCommand,
            rcc1.skipForwardCommand,
            rcc1.skipBackwardCommand,
            rcc1.seekForwardCommand,
            rcc1.seekBackwardCommand,
            rcc1.changePlaybackRateCommand,
            rcc1.changeRepeatModeCommand,
            rcc1.changeShuffleModeCommand,
            rcc1.ratingCommand,
            rcc1.likeCommand,
            rcc1.dislikeCommand,
            rcc1.bookmarkCommand,
            rcc1.enableLanguageOptionCommand,
            rcc1.disableLanguageOptionCommand,
        ];
        NSSet *uniqueCmds = [NSSet setWithArray:allCmds];
        check_int("rcc.cmdCount", (long)allCmds.count, 20);
        check_int("rcc.allDistinct", (long)uniqueCmds.count, 20);

        check_int("rcc.class.skipFwd",
                  [rcc1.skipForwardCommand isKindOfClass:[MPSkipIntervalCommand class]] ? 1 : 0, 1);
        check_int("rcc.class.skipBack",
                  [rcc1.skipBackwardCommand isKindOfClass:[MPSkipIntervalCommand class]] ? 1 : 0,
                  1);
        check_int("rcc.class.changePos",
                  [rcc1.changePlaybackPositionCommand
                      isKindOfClass:[MPChangePlaybackPositionCommand class]]
                      ? 1
                      : 0,
                  1);
        check_int("rcc.class.changeRate",
                  [rcc1.changePlaybackRateCommand isKindOfClass:[MPChangePlaybackRateCommand class]]
                      ? 1
                      : 0,
                  1);
        check_int("rcc.class.like",
                  [rcc1.likeCommand isKindOfClass:[MPFeedbackCommand class]] ? 1 : 0, 1);
        check_int("rcc.class.rating",
                  [rcc1.ratingCommand isKindOfClass:[MPRatingCommand class]] ? 1 : 0, 1);
        check_int("rcc.class.shuffle",
                  [rcc1.changeShuffleModeCommand isKindOfClass:[MPChangeShuffleModeCommand class]]
                      ? 1
                      : 0,
                  1);
        check_int(
            "rcc.class.repeat",
            [rcc1.changeRepeatModeCommand isKindOfClass:[MPChangeRepeatModeCommand class]] ? 1 : 0,
            1);

        /* Command properties */
        check_int("cmd.play.defaultEnabled", rcc1.playCommand.enabled ? 1 : 0, 1);
        rcc1.playCommand.enabled = NO;
        check_int("cmd.play.disabled", rcc1.playCommand.enabled ? 1 : 0, 0);
        rcc1.playCommand.enabled = YES;
        check_int("cmd.play.reenabled", rcc1.playCommand.enabled ? 1 : 0, 1);

        check_int("cmd.skip.defaultCount", (long)rcc1.skipForwardCommand.preferredIntervals.count,
                  1);
        check_double("cmd.skip.defaultVal",
                     [rcc1.skipForwardCommand.preferredIntervals.firstObject doubleValue], 10.0);
        rcc1.skipForwardCommand.preferredIntervals = @[ @(15.0), @(30.0) ];
        check_int("cmd.skip.updatedCount", (long)rcc1.skipForwardCommand.preferredIntervals.count,
                  2);
        check_double("cmd.skip.updatedVal0",
                     [rcc1.skipForwardCommand.preferredIntervals[0] doubleValue], 15.0);

        rcc1.changePlaybackRateCommand.supportedPlaybackRates = @[ @(0.5f), @(1.0f), @(2.0f) ];
        check_int("cmd.rate.count",
                  (long)rcc1.changePlaybackRateCommand.supportedPlaybackRates.count, 3);

        check_int("cmd.like.defaultActive", rcc1.likeCommand.active ? 1 : 0, 0);
        rcc1.likeCommand.active = YES;
        rcc1.likeCommand.localizedTitle = @"Favorite";
        check_int("cmd.like.active", rcc1.likeCommand.active ? 1 : 0, 1);
        check_str("cmd.like.title", [rcc1.likeCommand.localizedTitle UTF8String], "Favorite");

        rcc1.ratingCommand.minimumRating = 1.0f;
        rcc1.ratingCommand.maximumRating = 5.0f;
        check_double("cmd.rating.min", (double)rcc1.ratingCommand.minimumRating, 1.0);
        check_double("cmd.rating.max", (double)rcc1.ratingCommand.maximumRating, 5.0);

        rcc1.changeShuffleModeCommand.currentShuffleType = MPShuffleTypeItems;
        check_int("cmd.shuffle.type", (long)rcc1.changeShuffleModeCommand.currentShuffleType,
                  (long)MPShuffleTypeItems);
        rcc1.changeRepeatModeCommand.currentRepeatType = MPRepeatTypeAll;
        check_int("cmd.repeat.type", (long)rcc1.changeRepeatModeCommand.currentRepeatType,
                  (long)MPRepeatTypeAll);

        /* 6. Target/action & block handler registration/removal */
        MPParityTarget *target = [[MPParityTarget alloc] init];
        [rcc1.playCommand addTarget:target action:@selector(handlePlay:)];
        [rcc1.pauseCommand addTarget:target action:@selector(handlePause:)];
        id tok1 = [rcc1.playCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
                (void)event;
                return MPRemoteCommandHandlerStatusSuccess;
            }];
        id tok2 = [rcc1.changePlaybackPositionCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
                (void)event;
                return MPRemoteCommandHandlerStatusSuccess;
            }];
        check_int("cmd.tok1.nonnil", tok1 != nil ? 1 : 0, 1);
        check_int("cmd.tok2.nonnil", tok2 != nil ? 1 : 0, 1);
        check_int("cmd.toks.distinct", ![tok1 isEqual:tok2] ? 1 : 0, 1);

        [rcc1.playCommand removeTarget:target action:@selector(handlePlay:)];
        [rcc1.playCommand removeTarget:tok1];
        [rcc1.pauseCommand removeTarget:target];
        [rcc1.changePlaybackPositionCommand removeTarget:nil];

        /* 7. Event class hierarchy */
        check_int(
            "event.posSubclass",
            [MPChangePlaybackPositionCommandEvent isSubclassOfClass:[MPRemoteCommandEvent class]]
                ? 1
                : 0,
            1);
        check_int(
            "event.skipSubclass",
            [MPSkipIntervalCommandEvent isSubclassOfClass:[MPRemoteCommandEvent class]] ? 1 : 0, 1);
        check_int("event.rateSubclass",
                  [MPChangePlaybackRateCommandEvent isSubclassOfClass:[MPRemoteCommandEvent class]]
                      ? 1
                      : 0,
                  1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-FF-MEDIAPLAYER-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}

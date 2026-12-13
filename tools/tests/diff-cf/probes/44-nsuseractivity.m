#import <Foundation/Foundation.h>
#include <stdio.h>

@interface ProbeDelegate : NSObject
@property int willSaveCount;
@end
@implementation ProbeDelegate
- (void)userActivityWillSave:(NSUserActivity *)a {
    self.willSaveCount++;
    printf("willSave count=%d needsSaveDuring=%d type=%s\n", self.willSaveCount, a.needsSave, [a.activityType UTF8String]);
}
@end

static void show(const char *l, NSUserActivity *a) {
    printf("%s type=%s title=%s userInfoCount=%lu userInfoNil=%d reqKeysNil=%d needsSave=%d webpage=%s referrerNil=%d expNil=%d keywordsNil=%d supports=%d handoff=%d search=%d indexing=%d persistNil=%d target=%s\n",
        l,
        a.activityType ? [a.activityType UTF8String] : "(nil)",
        a.title ? [a.title UTF8String] : "(nil)",
        (unsigned long)[a.userInfo count],
        a.userInfo == nil,
        a.requiredUserInfoKeys == nil,
        a.needsSave,
        a.webpageURL ? [[a.webpageURL absoluteString] UTF8String] : "(nil)",
        a.referrerURL == nil,
        a.expirationDate == nil,
        a.keywords == nil,
        a.supportsContinuationStreams, a.isEligibleForHandoff, a.isEligibleForSearch, a.isEligibleForPublicIndexing,
        a.persistentIdentifier == nil,
        a.targetContentIdentifier ? [a.targetContentIdentifier UTF8String] : "(nil)");
}

int main(void) {
    @autoreleasepool {
        NSUserActivity *a = [[NSUserActivity alloc] initWithActivityType:@"com.example.act"];
        show("init", a);
        a.title = @"My Title";
        a.userInfo = @{@"k1": @"v1", @"n": @42};
        a.webpageURL = [NSURL URLWithString:@"https://example.com/x"];
        a.requiredUserInfoKeys = [NSSet setWithObject:@"k1"];
        a.keywords = [NSSet setWithObjects:@"alpha", @"beta", nil];
        a.expirationDate = [NSDate dateWithTimeIntervalSince1970:1700000000];
        a.targetContentIdentifier = @"tid";
        a.supportsContinuationStreams = YES;
        show("set", a);
        printf("set k1=%s n=%s reqHasK1=%d kwHasAlpha=%d exp=%s\n",
            [[a.userInfo objectForKey:@"k1"] UTF8String],
            [[a.userInfo objectForKey:@"n"] description].UTF8String,
            [a.requiredUserInfoKeys containsObject:@"k1"],
            [a.keywords containsObject:@"alpha"],
            [[a.expirationDate description] UTF8String]);
        [a addUserInfoEntriesFromDictionary:@{@"k2": @"v2", @"k1": @"over"}];
        printf("addentries k1=%s k2=%s count=%lu\n",
            [[a.userInfo objectForKey:@"k1"] UTF8String],
            [[a.userInfo objectForKey:@"k2"] UTF8String],
            (unsigned long)[a.userInfo count]);
        [a addUserInfoEntriesFromDictionary:nil];
        printf("addnil count=%lu\n", (unsigned long)[a.userInfo count]);
        a.userInfo = nil;
        printf("userInfo-nil-setter nil=%d count=%lu\n", a.userInfo == nil, (unsigned long)[a.userInfo count]);

        NSUserActivity *b = [[NSUserActivity alloc] initWithActivityType:@"com.example.b"];
        ProbeDelegate *d = [[ProbeDelegate alloc] init];
        b.delegate = (id)d;
        b.userInfo = @{@"k": @"v"};
        [b becomeCurrent];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        printf("become1 willSave=%d needsSave=%d\n", d.willSaveCount, b.needsSave);
        [b becomeCurrent];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        printf("become2 willSave=%d needsSave=%d\n", d.willSaveCount, b.needsSave);
        [b resignCurrent];
        printf("resign willSave=%d needsSave=%d\n", d.willSaveCount, b.needsSave);
        b.needsSave = YES;
        [b invalidate];
        printf("invalidate willSave=%d needsSave=%d\n", d.willSaveCount, b.needsSave);
        [b becomeCurrent];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        printf("become-after-invalidate willSave=%d needsSave=%d\n", d.willSaveCount, b.needsSave);

        NSUserActivity *c = [[NSUserActivity alloc] initWithActivityType:@"com.example.c"];
        [c becomeCurrent];
        printf("nodelegate-become needsSave=%d\n", c.needsSave);

        printf("-- streams unsupported\n");
        [c getContinuationStreamsWithCompletionHandler:^(NSInputStream *i, NSOutputStream *o, NSError *e) {
            NSError *under = [e userInfo][NSUnderlyingErrorKey];
            printf("streams-err inNil=%d outNil=%d domain=%s code=%ld underDomain=%s underCode=%ld underLoc=[%s] loc=[%s]\n",
                i == nil, o == nil, [e.domain UTF8String], (long)e.code,
                [under.domain UTF8String], (long)under.code,
                [under.localizedDescription UTF8String], [e.localizedDescription UTF8String]);
        }];
        NSUserActivity *s = [[NSUserActivity alloc] initWithActivityType:@"com.example.s"];
        s.supportsContinuationStreams = YES;
        printf("-- streams not-current\n");
        [s getContinuationStreamsWithCompletionHandler:^(NSInputStream *i, NSOutputStream *o, NSError *e) {
            printf("streams-notcurrent inNil=%d outNil=%d errNil=%d code=%ld\n", i == nil, o == nil, e == nil, (long)e.code);
        }];
        [s resignCurrent];
        printf("-- streams after become+resign\n");
        [s becomeCurrent];
        [s resignCurrent];
        [s getContinuationStreamsWithCompletionHandler:^(NSInputStream *i, NSOutputStream *o, NSError *e) {
            printf("streams-resigned inNil=%d outNil=%d errNil=%d code=%ld\n", i == nil, o == nil, e == nil, (long)e.code);
        }];

        __block int deleteCount = 0;
        [NSUserActivity deleteAllSavedUserActivitiesWithCompletionHandler:^{ deleteCount++; }];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        printf("deleteAll count=%d\n", deleteCount);
        [NSUserActivity deleteSavedUserActivitiesWithPersistentIdentifiers:@[@"x"] completionHandler:^{ deleteCount++; }];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        printf("deleteSaved count=%d\n", deleteCount);

        @try {
            NSUserActivity *z = [[NSUserActivity alloc] initWithActivityType:nil];
            printf("nil-init ok type=%s\n", z.activityType ? [z.activityType UTF8String] : "(nil)");
        } @catch (NSException *ex) {
            printf("nil-init EXC name=%s reason=%s\n", [ex.name UTF8String], [ex.reason UTF8String]);
        }
    }
    return 0;
}

/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * app_shared_usernotifications_test.m -- APP-SHARED-USERNOTIFICATIONS-1
 * Differential macOS parity probe for UserNotifications.framework covering
 * symbols and behaviors used by transmission 4.1.5, iterm2 3.7.10, and
 * vscodium 1.143.17232.
 */

#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>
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
        fprintf(stderr, "FAIL %s: actual=%ld expected=%ld\n", key, actual, expected);
    }
}

static void check_str(const char *key, NSString *actual, NSString *expected) {
    g_checks++;
    const char *act = actual ? [actual UTF8String] : "(null)";
    const char *exp = expected ? [expected UTF8String] : "(null)";
    printf("CHECK %s: %s\n", key, act);
    BOOL ok = (actual == nil && expected == nil) ||
              (actual != nil && expected != nil && [actual isEqualToString:expected]);
    if (!ok) {
        g_fails++;
        fprintf(stderr, "FAIL %s: actual=%s expected=%s\n", key, act, exp);
    }
}

@interface UNTestDelegate : NSObject <UNUserNotificationCenterDelegate>
@end

@implementation UNTestDelegate
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:
             (void (^)(UNNotificationPresentationOptions options))completionHandler {
    (void)center;
    (void)notification;
    if (completionHandler) {
        completionHandler(UNNotificationPresentationOptionBanner |
                          UNNotificationPresentationOptionSound);
    }
}
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
    didReceiveNotificationResponse:(UNNotificationResponse *)response
             withCompletionHandler:(void (^)(void))completionHandler {
    (void)center;
    (void)response;
    if (completionHandler) {
        completionHandler();
    }
}
@end

static void test_constants_and_enums(void) {
    check_str("const.error_domain", UNErrorDomain, @"UNErrorDomain");
    check_str("const.default_action_id", UNNotificationDefaultActionIdentifier,
              @"com.apple.UNNotificationDefaultActionIdentifier");
    check_str("const.dismiss_action_id", UNNotificationDismissActionIdentifier,
              @"com.apple.UNNotificationDismissActionIdentifier");
    check_str("const.att_type_hint_key", UNNotificationAttachmentOptionsTypeHintKey, @"typeHint");
    check_str("const.att_thumb_hidden_key", UNNotificationAttachmentOptionsThumbnailHiddenKey,
              @"thumbnailHidden");
    check_str("const.att_thumb_clip_key", UNNotificationAttachmentOptionsThumbnailClippingRectKey,
              @"thumbnailClippingRect");
    check_str("const.att_thumb_time_key", UNNotificationAttachmentOptionsThumbnailTimeKey,
              @"thumbnailTime");

    check_int("enum.err_not_allowed", (long)UNErrorCodeNotificationsNotAllowed, 1);
    check_int("enum.err_att_invalid_url", (long)UNErrorCodeAttachmentInvalidURL, 100);
    check_int("enum.err_att_unrecognized", (long)UNErrorCodeAttachmentUnrecognizedType, 101);
    check_int("enum.err_att_invalid_size", (long)UNErrorCodeAttachmentInvalidFileSize, 102);
    check_int("enum.err_badge_invalid", (long)UNErrorCodeBadgeInputInvalid, 1600);

    check_int("enum.auth_badge", (long)UNAuthorizationOptionBadge, 1);
    check_int("enum.auth_sound", (long)UNAuthorizationOptionSound, 2);
    check_int("enum.auth_alert", (long)UNAuthorizationOptionAlert, 4);
    check_int("enum.auth_critical", (long)UNAuthorizationOptionCriticalAlert, 16);
    check_int("enum.auth_provisional", (long)UNAuthorizationOptionProvisional, 64);

    check_int("enum.status_not_det", (long)UNAuthorizationStatusNotDetermined, 0);
    check_int("enum.status_denied", (long)UNAuthorizationStatusDenied, 1);
    check_int("enum.status_authorized", (long)UNAuthorizationStatusAuthorized, 2);

    check_int("enum.action_auth", (long)UNNotificationActionOptionAuthenticationRequired, 1);
    check_int("enum.action_destructive", (long)UNNotificationActionOptionDestructive, 2);
    check_int("enum.action_foreground", (long)UNNotificationActionOptionForeground, 4);

    check_int("enum.cat_custom_dismiss", (long)UNNotificationCategoryOptionCustomDismissAction, 1);
    check_int("enum.interr_passive", (long)UNNotificationInterruptionLevelPassive, 0);
    check_int("enum.interr_active", (long)UNNotificationInterruptionLevelActive, 1);
    check_int("enum.interr_time_sens", (long)UNNotificationInterruptionLevelTimeSensitive, 2);
    check_int("enum.interr_critical", (long)UNNotificationInterruptionLevelCritical, 3);
    check_int("enum.previews_always", (long)UNShowPreviewsSettingAlways, 0);
    check_int("enum.previews_when_auth", (long)UNShowPreviewsSettingWhenAuthenticated, 1);
    check_int("enum.previews_never", (long)UNShowPreviewsSettingNever, 2);
}

static void test_sound(void) {
    UNNotificationSound *def1 = [UNNotificationSound defaultSound];
    UNNotificationSound *def2 = [UNNotificationSound defaultSound];
    UNNotificationSound *named1 = [UNNotificationSound soundNamed:@"Ping"];
    UNNotificationSound *named2 = [UNNotificationSound soundNamed:@"Ping"];
    UNNotificationSound *critDef = [UNNotificationSound defaultCriticalSound];
    UNNotificationSound *critVol1 = [UNNotificationSound defaultCriticalSoundWithAudioVolume:0.5f];
    UNNotificationSound *critVol2 = [UNNotificationSound defaultCriticalSoundWithAudioVolume:0.5f];
    UNNotificationSound *critVol3 = [UNNotificationSound defaultCriticalSoundWithAudioVolume:0.9f];
    UNNotificationSound *critNamed = [UNNotificationSound criticalSoundNamed:@"Ping"
                                                             withAudioVolume:0.75f];

    check_int("sound.secure_coding", [UNNotificationSound supportsSecureCoding] ? 1 : 0, 1);
    check_int("sound.default_nonnil", def1 != nil ? 1 : 0, 1);
    check_int("sound.default_eq", [def1 isEqual:def2] ? 1 : 0, 1);
    check_int("sound.named_eq", [named1 isEqual:named2] ? 1 : 0, 1);
    check_int("sound.named_hash_eq", [named1 hash] == [named2 hash] ? 1 : 0, 1);
    check_int("sound.def_neq_named", [def1 isEqual:named1] ? 1 : 0, 0);
    check_int("sound.def_neq_crit", [def1 isEqual:critDef] ? 1 : 0, 0);
    check_int("sound.crit_vol_eq", [critVol1 isEqual:critVol2] ? 1 : 0, 1);
    check_int("sound.crit_vol_neq", [critVol1 isEqual:critVol3] ? 1 : 0, 0);
    check_int("sound.crit_named_nonnil", critNamed != nil ? 1 : 0, 1);

    UNNotificationSound *copied = [named1 copy];
    check_int("sound.copy_eq", [copied isEqual:named1] ? 1 : 0, 1);

    NSError *err = nil;
    NSData *data = [NSKeyedArchiver archivedDataWithRootObject:named1
                                         requiringSecureCoding:YES
                                                         error:&err];
    UNNotificationSound *decoded =
        data ? [NSKeyedUnarchiver unarchivedObjectOfClass:[UNNotificationSound class]
                                                 fromData:data
                                                    error:&err]
             : nil;
    check_int("sound.archive_eq", (decoded != nil && [decoded isEqual:named1]) ? 1 : 0, 1);
}

static void test_content(void) {
    UNMutableNotificationContent *mc = [[UNMutableNotificationContent alloc] init];
    check_int("content.default_title_nil", mc.title == nil ? 1 : 0, 1);
    check_int("content.default_subtitle_nil", mc.subtitle == nil ? 1 : 0, 1);
    check_int("content.default_body_nil", mc.body == nil ? 1 : 0, 1);
    check_str("content.default_category", mc.categoryIdentifier, @"");
    check_str("content.default_thread", mc.threadIdentifier, @"");
    check_int("content.default_badge_nil", mc.badge == nil ? 1 : 0, 1);
    check_int("content.default_sound_nil", mc.sound == nil ? 1 : 0, 1);
    check_int("content.default_target_nil", mc.targetContentIdentifier == nil ? 1 : 0, 1);
    check_int("content.default_filter_nil", mc.filterCriteria == nil ? 1 : 0, 1);
    check_int("content.default_att_count", (long)mc.attachments.count, 0);
    check_int("content.default_userinfo_count", (long)mc.userInfo.count, 0);
    check_int("content.default_interr", (long)mc.interruptionLevel,
              (long)UNNotificationInterruptionLevelActive);
    check_int("content.default_rel_zero", fabs(mc.relevanceScore) < 1e-6 ? 1 : 0, 1);

    UNMutableNotificationContent *mcEmpty = [[UNMutableNotificationContent alloc] init];
    mcEmpty.title = @"";
    check_int("content.nil_vs_empty_neq", [mc isEqual:mcEmpty] ? 1 : 0, 0);

    mc.title = @"Download Complete";
    mc.subtitle = @"Transmission";
    mc.body = @"eden.iso finished";
    mc.badge = @3;
    mc.sound = [UNNotificationSound defaultSound];
    mc.categoryIdentifier = @"DOWNLOAD_CAT";
    mc.threadIdentifier = @"torrent-42";
    mc.targetContentIdentifier = @"target-1";
    mc.filterCriteria = @"work";
    mc.interruptionLevel = UNNotificationInterruptionLevelTimeSensitive;
    mc.relevanceScore = 0.75;
    mc.userInfo = @{@"id" : @42, @"name" : @"eden.iso"};

    UNNotificationContent *ic = [mc copy];
    check_str("content.copy_class", NSStringFromClass([ic class]), @"UNNotificationContent");
    check_int("content.copy_eq_mutable", [ic isEqual:mc] ? 1 : 0, 1);
    check_int("content.copy_hash_eq", [ic hash] == [mc hash] ? 1 : 0, 1);

    mc.title = @"Mutated";
    check_str("content.copy_isolated", ic.title, @"Download Complete");
    check_int("content.copy_neq_after_mutate", [ic isEqual:mc] ? 1 : 0, 0);

    UNMutableNotificationContent *mc2 = [ic mutableCopy];
    check_str("content.mutcopy_class", NSStringFromClass([mc2 class]),
              @"UNMutableNotificationContent");
    check_int("content.mutcopy_eq", [mc2 isEqual:ic] ? 1 : 0, 1);
    check_int("content.mutcopy_interr", (long)mc2.interruptionLevel,
              (long)UNNotificationInterruptionLevelTimeSensitive);
    check_int("content.mutcopy_rel", fabs(mc2.relevanceScore - 0.75) < 1e-6 ? 1 : 0, 1);
    check_str("content.mutcopy_filter", mc2.filterCriteria, @"work");

    NSError *err = nil;
    NSData *data = [NSKeyedArchiver archivedDataWithRootObject:ic
                                         requiringSecureCoding:YES
                                                         error:&err];
    UNNotificationContent *dec =
        data ? [NSKeyedUnarchiver unarchivedObjectOfClass:[UNNotificationContent class]
                                                 fromData:data
                                                    error:&err]
             : nil;
    check_int("content.archive_ok", dec != nil ? 1 : 0, 1);
    check_str("content.archive_title", dec.title, @"Download Complete");
    check_str("content.archive_body", dec.body, @"eden.iso finished");
    check_int("content.archive_badge", dec.badge ? [dec.badge longValue] : -1, 3);
    check_str("content.archive_cat", dec.categoryIdentifier, @"DOWNLOAD_CAT");
    check_int("content.archive_eq", [dec isEqual:ic] ? 1 : 0, 1);
}

static void test_actions_and_categories(void) {
    UNNotificationAction *a1 =
        [UNNotificationAction actionWithIdentifier:@"OPEN"
                                             title:@"Open"
                                           options:UNNotificationActionOptionForeground];
    UNNotificationAction *a2 =
        [UNNotificationAction actionWithIdentifier:@"OPEN"
                                             title:@"Open"
                                           options:UNNotificationActionOptionForeground];
    UNNotificationAction *a3 =
        [UNNotificationAction actionWithIdentifier:@"DEL"
                                             title:@"Delete"
                                           options:UNNotificationActionOptionDestructive];
    check_int("action.secure_coding", [UNNotificationAction supportsSecureCoding] ? 1 : 0, 1);
    check_str("action.id", a1.identifier, @"OPEN");
    check_str("action.title", a1.title, @"Open");
    check_int("action.options", (long)a1.options, (long)UNNotificationActionOptionForeground);
    check_int("action.eq", [a1 isEqual:a2] ? 1 : 0, 1);
    check_int("action.hash_eq", [a1 hash] == [a2 hash] ? 1 : 0, 1);
    check_int("action.neq", [a1 isEqual:a3] ? 1 : 0, 0);

    UNTextInputNotificationAction *ta1 =
        [UNTextInputNotificationAction actionWithIdentifier:@"REPLY"
                                                      title:@"Reply"
                                                    options:UNNotificationActionOptionNone
                                       textInputButtonTitle:@"Send"
                                       textInputPlaceholder:@"Write a reply..."];
    UNTextInputNotificationAction *ta2 =
        [UNTextInputNotificationAction actionWithIdentifier:@"REPLY"
                                                      title:@"Reply"
                                                    options:UNNotificationActionOptionNone
                                       textInputButtonTitle:@"Send"
                                       textInputPlaceholder:@"Write a reply..."];
    UNTextInputNotificationAction *ta3 =
        [UNTextInputNotificationAction actionWithIdentifier:@"REPLY"
                                                      title:@"Reply"
                                                    options:UNNotificationActionOptionNone
                                       textInputButtonTitle:@"Post"
                                       textInputPlaceholder:@"Write a reply..."];
    check_int("text_action.is_subclass", [ta1 isKindOfClass:[UNNotificationAction class]] ? 1 : 0,
              1);
    check_str("text_action.btn_title", ta1.textInputButtonTitle, @"Send");
    check_str("text_action.placeholder", ta1.textInputPlaceholder, @"Write a reply...");
    check_int("text_action.eq", [ta1 isEqual:ta2] ? 1 : 0, 1);
    check_int("text_action.neq_btn", [ta1 isEqual:ta3] ? 1 : 0, 0);
    check_int("text_action.copy_eq", [[ta1 copy] isEqual:ta1] ? 1 : 0, 1);

    UNNotificationCategory *c1 = [UNNotificationCategory
        categoryWithIdentifier:@"MSG_CAT"
                       actions:@[ a1, ta1 ]
             intentIdentifiers:@[ @"intent.msg" ]
                       options:UNNotificationCategoryOptionCustomDismissAction];
    UNNotificationCategory *c2 = [UNNotificationCategory
        categoryWithIdentifier:@"MSG_CAT"
                       actions:@[ a2, ta2 ]
             intentIdentifiers:@[ @"intent.msg" ]
                       options:UNNotificationCategoryOptionCustomDismissAction];
    UNNotificationCategory *c3 =
        [UNNotificationCategory categoryWithIdentifier:@"OTHER_CAT"
                                               actions:@[ a3 ]
                                     intentIdentifiers:@[]
                                               options:UNNotificationCategoryOptionNone];
    check_int("cat.secure_coding", [UNNotificationCategory supportsSecureCoding] ? 1 : 0, 1);
    check_str("cat.id", c1.identifier, @"MSG_CAT");
    check_int("cat.action_count", (long)c1.actions.count, 2);
    check_int("cat.intent_count", (long)c1.intentIdentifiers.count, 1);
    check_int("cat.options", (long)c1.options,
              (long)UNNotificationCategoryOptionCustomDismissAction);
    check_int("cat.eq", [c1 isEqual:c2] ? 1 : 0, 1);
    check_int("cat.hash_eq", [c1 hash] == [c2 hash] ? 1 : 0, 1);
    check_int("cat.neq", [c1 isEqual:c3] ? 1 : 0, 0);

    NSSet *catSet = [NSSet setWithObjects:c1, c2, c3, nil];
    check_int("cat.set_dedup_count", (long)catSet.count, 2);

    NSError *err = nil;
    NSData *catData = [NSKeyedArchiver archivedDataWithRootObject:c1
                                            requiringSecureCoding:YES
                                                            error:&err];
    UNNotificationCategory *catDec =
        catData ? [NSKeyedUnarchiver unarchivedObjectOfClass:[UNNotificationCategory class]
                                                    fromData:catData
                                                       error:&err]
                : nil;
    check_int("cat.archive_ok", catDec != nil ? 1 : 0, 1);
    check_int("cat.archive_eq", [catDec isEqual:c1] ? 1 : 0, 1);
    check_int("cat.archive_text_action_class",
              (catDec.actions.count == 2 &&
               [catDec.actions[1] isKindOfClass:[UNTextInputNotificationAction class]])
                  ? 1
                  : 0,
              1);
    if (catDec.actions.count == 2 &&
        [catDec.actions[1] isKindOfClass:[UNTextInputNotificationAction class]]) {
        UNTextInputNotificationAction *decTa = (UNTextInputNotificationAction *)catDec.actions[1];
        check_str("cat.archive_text_btn", decTa.textInputButtonTitle, @"Send");
        check_str("cat.archive_text_placeholder", decTa.textInputPlaceholder, @"Write a reply...");
    } else {
        check_str("cat.archive_text_btn", nil, @"Send");
        check_str("cat.archive_text_placeholder", nil, @"Write a reply...");
    }
}

static void test_triggers_and_requests(void) {
    UNTimeIntervalNotificationTrigger *ti1 =
        [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:65.0 repeats:YES];
    UNTimeIntervalNotificationTrigger *ti2 =
        [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:65.0 repeats:YES];
    UNTimeIntervalNotificationTrigger *ti3 =
        [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:10.0 repeats:NO];

    check_int("trig.ti_secure_coding",
              [UNTimeIntervalNotificationTrigger supportsSecureCoding] ? 1 : 0, 1);
    check_int("trig.ti_repeats", ti1.repeats ? 1 : 0, 1);
    check_int("trig.ti_interval", (long)llround(ti1.timeInterval), 65);
    check_int("trig.ti_eq", [ti1 isEqual:ti2] ? 1 : 0, 1);
    check_int("trig.ti_neq", [ti1 isEqual:ti3] ? 1 : 0, 0);
    NSDate *nextTi = [ti1 nextTriggerDate];
    check_int("trig.ti_next_future", (nextTi != nil && [nextTi timeIntervalSinceNow] > 0.0) ? 1 : 0,
              1);

    BOOL threwZero = NO;
    @try {
        (void)[UNTimeIntervalNotificationTrigger triggerWithTimeInterval:0.0 repeats:NO];
    } @catch (NSException *ex) {
        threwZero = [ex.name isEqualToString:NSInternalInconsistencyException];
    }
    check_int("trig.ti_zero_throws", threwZero ? 1 : 0, 1);

    BOOL threwShortRepeat = NO;
    @try {
        (void)[UNTimeIntervalNotificationTrigger triggerWithTimeInterval:30.0 repeats:YES];
    } @catch (NSException *ex) {
        threwShortRepeat = [ex.name isEqualToString:NSInternalInconsistencyException];
    }
    check_int("trig.ti_short_repeat_throws", threwShortRepeat ? 1 : 0, 1);

    NSDateComponents *dc = [[NSDateComponents alloc] init];
    dc.hour = 9;
    dc.minute = 30;
    UNCalendarNotificationTrigger *cal1 =
        [UNCalendarNotificationTrigger triggerWithDateMatchingComponents:dc repeats:YES];
    UNCalendarNotificationTrigger *cal2 =
        [UNCalendarNotificationTrigger triggerWithDateMatchingComponents:dc repeats:YES];
    NSDate *nextCal = [cal1 nextTriggerDate];
    check_int("trig.cal_secure_coding",
              [UNCalendarNotificationTrigger supportsSecureCoding] ? 1 : 0, 1);
    check_int("trig.cal_eq", [cal1 isEqual:cal2] ? 1 : 0, 1);
    check_int("trig.cal_next_future",
              (nextCal != nil && [nextCal timeIntervalSinceNow] > 0.0) ? 1 : 0, 1);

    UNMutableNotificationContent *mc = [[UNMutableNotificationContent alloc] init];
    mc.title = @"Build Done";
    mc.body = @"All checks passed";
    UNNotificationRequest *req1 = [UNNotificationRequest requestWithIdentifier:@"req-1"
                                                                       content:mc
                                                                       trigger:ti1];
    UNNotificationRequest *req2 = [UNNotificationRequest requestWithIdentifier:@"req-1"
                                                                       content:[mc copy]
                                                                       trigger:ti2];
    UNNotificationRequest *reqNilTrig = [UNNotificationRequest requestWithIdentifier:@"req-2"
                                                                             content:mc
                                                                             trigger:nil];

    check_int("req.secure_coding", [UNNotificationRequest supportsSecureCoding] ? 1 : 0, 1);
    check_str("req.id", req1.identifier, @"req-1");
    check_str("req.content_class", NSStringFromClass([req1.content class]),
              @"UNNotificationContent");
    check_int("req.eq", [req1 isEqual:req2] ? 1 : 0, 1);
    check_int("req.hash_eq", [req1 hash] == [req2 hash] ? 1 : 0, 1);
    check_int("req.neq", [req1 isEqual:reqNilTrig] ? 1 : 0, 0);
    check_int("req.nil_trigger", reqNilTrig.trigger == nil ? 1 : 0, 1);

    NSError *err = nil;
    NSData *reqData = [NSKeyedArchiver archivedDataWithRootObject:req1
                                            requiringSecureCoding:YES
                                                            error:&err];
    UNNotificationRequest *reqDec =
        reqData ? [NSKeyedUnarchiver unarchivedObjectOfClass:[UNNotificationRequest class]
                                                    fromData:reqData
                                                       error:&err]
                : nil;
    check_int("req.archive_ok", reqDec != nil ? 1 : 0, 1);
    check_int("req.archive_eq", [reqDec isEqual:req1] ? 1 : 0, 1);
}

static void test_classes_and_protocols(void) {
    check_int("cls.notif_secure_coding", [UNNotification supportsSecureCoding] ? 1 : 0, 1);
    check_int("cls.resp_secure_coding", [UNNotificationResponse supportsSecureCoding] ? 1 : 0, 1);
    check_int(
        "cls.text_resp_subclass",
        [[UNTextInputNotificationResponse class] isSubclassOfClass:[UNNotificationResponse class]]
            ? 1
            : 0,
        1);
    check_int("cls.text_resp_usertext_sel",
              [UNTextInputNotificationResponse instancesRespondToSelector:@selector(userText)] ? 1
                                                                                               : 0,
              1);
    check_int("cls.settings_secure_coding", [UNNotificationSettings supportsSecureCoding] ? 1 : 0,
              1);
    check_int(
        "cls.settings_show_previews_sel",
        [UNNotificationSettings instancesRespondToSelector:@selector(showPreviewsSetting)] ? 1 : 0,
        1);
    check_int(
        "cls.settings_critical_sel",
        [UNNotificationSettings instancesRespondToSelector:@selector(criticalAlertSetting)] ? 1 : 0,
        1);
    check_int("cls.att_secure_coding", [UNNotificationAttachment supportsSecureCoding] ? 1 : 0, 1);
    check_int("cls.center_set_badge_sel",
              [UNUserNotificationCenter
                  instancesRespondToSelector:@selector(setBadgeCount:withCompletionHandler:)]
                  ? 1
                  : 0,
              1);
}

static void test_attachments(void) {
    NSString *dir = NSTemporaryDirectory();
    NSString *pngPath = [dir stringByAppendingPathComponent:@"un_probe_1x1.png"];
    NSString *datPath = [dir stringByAppendingPathComponent:@"un_probe_1x1.dat"];
    const unsigned char pngBytes[] = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48,
        0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00,
        0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00, 0x00, 0x00, 0x0A, 0x49, 0x44, 0x41, 0x54, 0x78,
        0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01, 0x0D, 0x0A, 0x2D, 0xB4, 0x00,
        0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    NSData *pngData = [NSData dataWithBytes:pngBytes length:sizeof(pngBytes)];
    [pngData writeToFile:pngPath atomically:YES];
    [pngData writeToFile:datPath atomically:YES];

    NSError *err = nil;
    UNNotificationAttachment *badExt =
        [UNNotificationAttachment attachmentWithIdentifier:@"bad"
                                                       URL:[NSURL fileURLWithPath:datPath]
                                                   options:nil
                                                     error:&err];
    check_int("att.bad_ext_nil", badExt == nil ? 1 : 0, 1);
    check_str("att.bad_ext_domain", err.domain, UNErrorDomain);
    check_int("att.bad_ext_code", (long)err.code, (long)UNErrorCodeAttachmentUnrecognizedType);

    err = nil;
    UNNotificationAttachment *attPng =
        [UNNotificationAttachment attachmentWithIdentifier:@"att-1"
                                                       URL:[NSURL fileURLWithPath:pngPath]
                                                   options:nil
                                                     error:&err];
    if (attPng != nil) {
        /* Full attachment suite (unsandboxed macOS and EdenOS guest). */
        check_int("att.suite_ok", 1, 1);
        check_str("att.png_id", attPng.identifier, @"att-1");
        check_str("att.png_type", attPng.type, @"public.png");

        err = nil;
        UNNotificationAttachment *attAuto =
            [UNNotificationAttachment attachmentWithIdentifier:@""
                                                           URL:[NSURL fileURLWithPath:pngPath]
                                                       options:nil
                                                         error:&err];
        check_int("att.empty_id_preserved",
                  (attAuto != nil && [attAuto.identifier isEqualToString:@""]) ? 1 : 0, 1);

        err = nil;
        UNNotificationAttachment *attHint = [UNNotificationAttachment
            attachmentWithIdentifier:@"att-hint"
                                 URL:[NSURL fileURLWithPath:datPath]
                             options:@{UNNotificationAttachmentOptionsTypeHintKey : @"public.png"}
                               error:&err];
        check_int("att.type_hint_ok",
                  (attHint != nil && [attHint.type isEqualToString:@"public.png"]) ? 1 : 0, 1);

        err = nil;
        UNNotificationAttachment *attHttp = [UNNotificationAttachment
            attachmentWithIdentifier:@"att-http"
                                 URL:[NSURL URLWithString:@"https://example.com/a.png"]
                             options:nil
                               error:&err];
        check_int(
            "att.http_allowed",
            (attHttp != nil && err == nil && [attHttp.type isEqualToString:@"public.png"]) ? 1 : 0,
            1);

        err = nil;
        UNNotificationAttachment *attMissing = [UNNotificationAttachment
            attachmentWithIdentifier:@"att-miss"
                                 URL:[NSURL fileURLWithPath:@"/tmp/nonexistent_un_probe.png"]
                             options:nil
                               error:&err];
        check_int(
            "att.missing_allowed",
            (attMissing != nil && err == nil && [attMissing.type isEqualToString:@"public.png"])
                ? 1
                : 0,
            1);

        UNNotificationAttachment *attCopy = [attPng copy];
        check_int("att.copy_eq", [attCopy isEqual:attPng] ? 1 : 0, 1);

        NSError *archErr = nil;
        NSData *archData = [NSKeyedArchiver archivedDataWithRootObject:attPng
                                                 requiringSecureCoding:YES
                                                                 error:&archErr];
        UNNotificationAttachment *attDec =
            archData ? [NSKeyedUnarchiver unarchivedObjectOfClass:[UNNotificationAttachment class]
                                                         fromData:archData
                                                            error:&archErr]
                     : nil;
        check_int("att.archive_eq", (attDec != nil && [attDec isEqual:attPng]) ? 1 : 0, 1);
    } else {
        /* Host macOS Seatbelt sandbox blocks LaunchServices UTType DB. */
        printf("CHECK att.suite_ok: 0\n");
    }

    [[NSFileManager defaultManager] removeItemAtPath:pngPath error:nil];
    [[NSFileManager defaultManager] removeItemAtPath:datPath error:nil];
}

static void test_notification_center(void) {
    UNUserNotificationCenter *c1 = [UNUserNotificationCenter currentNotificationCenter];
    UNUserNotificationCenter *c2 = [UNUserNotificationCenter currentNotificationCenter];
    check_int("center.nonnil", c1 != nil ? 1 : 0, 1);
    check_int("center.singleton", c1 == c2 ? 1 : 0, 1);
    check_int("center.supports_ext", c1.supportsContentExtensions ? 1 : 0, 1);

    UNTestDelegate *del = [[UNTestDelegate alloc] init];
    c1.delegate = del;
    check_int("center.delegate_set", c1.delegate == del ? 1 : 0, 1);
    c1.delegate = nil;
    check_int("center.delegate_clear", c1.delegate == nil ? 1 : 0, 1);

    /* Live daemon round-trip (EdenOS usernoted or unsandboxed macOS). */
    UNNotificationAction *act =
        [UNNotificationAction actionWithIdentifier:@"OPEN"
                                             title:@"Open"
                                           options:UNNotificationActionOptionForeground];
    UNTextInputNotificationAction *reply =
        [UNTextInputNotificationAction actionWithIdentifier:@"REPLY"
                                                      title:@"Reply"
                                                    options:UNNotificationActionOptionNone
                                       textInputButtonTitle:@"Send"
                                       textInputPlaceholder:@"Reply..."];
    UNNotificationCategory *cat = [UNNotificationCategory
        categoryWithIdentifier:@"PROBE_CAT"
                       actions:@[ act, reply ]
             intentIdentifiers:@[]
                       options:UNNotificationCategoryOptionCustomDismissAction];
    [c1 setNotificationCategories:[NSSet setWithObject:cat]];

    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    __block NSSet<UNNotificationCategory *> *gotCats = nil;
    [c1 getNotificationCategoriesWithCompletionHandler:^(
            NSSet<UNNotificationCategory *> *categories) {
        gotCats = categories;
        dispatch_semaphore_signal(sem);
    }];
    long waitRc = dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
    if (waitRc == 0 && gotCats != nil && gotCats.count > 0) {
        check_int("center.daemon_suite_ok", 1, 1);
        check_int("center.cats_roundtrip", [gotCats containsObject:cat] ? 1 : 0, 1);

        /* Auth & settings */
        __block BOOL authGranted = NO;
        __block NSError *authErr = nil;
        [c1 requestAuthorizationWithOptions:(UNAuthorizationOptionAlert |
                                             UNAuthorizationOptionSound |
                                             UNAuthorizationOptionBadge)
                          completionHandler:^(BOOL granted, NSError *error) {
                              authGranted = granted;
                              authErr = error;
                              dispatch_semaphore_signal(sem);
                          }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.auth_ok", (authGranted && authErr == nil) ? 1 : 0, 1);

        __block UNNotificationSettings *gotSettings = nil;
        [c1 getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings *settings) {
            gotSettings = settings;
            dispatch_semaphore_signal(sem);
        }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.settings_ok",
                  (gotSettings != nil &&
                   gotSettings.authorizationStatus == UNAuthorizationStatusAuthorized)
                      ? 1
                      : 0,
                  1);

        /* Pending request add / list / remove */
        [c1 removeAllPendingNotificationRequests];
        UNMutableNotificationContent *mc = [[UNMutableNotificationContent alloc] init];
        mc.title = @"Pending Probe";
        mc.body = @"Scheduled";
        mc.categoryIdentifier = @"PROBE_CAT";
        UNTimeIntervalNotificationTrigger *trig =
            [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:120.0 repeats:NO];
        UNNotificationRequest *req = [UNNotificationRequest requestWithIdentifier:@"probe-pend-1"
                                                                          content:mc
                                                                          trigger:trig];
        __block NSError *addErr = nil;
        [c1 addNotificationRequest:req
             withCompletionHandler:^(NSError *error) {
                 addErr = error;
                 dispatch_semaphore_signal(sem);
             }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.add_pending_ok", addErr == nil ? 1 : 0, 1);

        __block BOOL foundPending = NO;
        [c1 getPendingNotificationRequestsWithCompletionHandler:^(
                NSArray<UNNotificationRequest *> *requests) {
            for (UNNotificationRequest *r in requests) {
                if ([r.identifier isEqualToString:@"probe-pend-1"]) {
                    foundPending = YES;
                }
            }
            dispatch_semaphore_signal(sem);
        }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.get_pending_found", foundPending ? 1 : 0, 1);

        [c1 removePendingNotificationRequestsWithIdentifiers:@[ @"probe-pend-1" ]];
        __block NSUInteger afterRemoveCount = 999;
        [c1 getPendingNotificationRequestsWithCompletionHandler:^(
                NSArray<UNNotificationRequest *> *requests) {
            afterRemoveCount = requests.count;
            dispatch_semaphore_signal(sem);
        }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.remove_pending_zero", (long)afterRemoveCount, 0);

        /* Immediate delivery & cleanup */
        [c1 removeAllDeliveredNotifications];
        UNMutableNotificationContent *imm = [[UNMutableNotificationContent alloc] init];
        imm.title = @"Immediate Probe";
        imm.body = @"Delivered now";
        UNNotificationRequest *immReq =
            [UNNotificationRequest requestWithIdentifier:@"probe-deliv-1" content:imm trigger:nil];
        __block NSError *immErr = nil;
        [c1 addNotificationRequest:immReq
             withCompletionHandler:^(NSError *error) {
                 immErr = error;
                 dispatch_semaphore_signal(sem);
             }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.add_delivered_ok", immErr == nil ? 1 : 0, 1);

        __block BOOL foundDeliv = NO;
        [c1 getDeliveredNotificationsWithCompletionHandler:^(
                NSArray<UNNotification *> *notifications) {
            for (UNNotification *n in notifications) {
                if ([n.request.identifier isEqualToString:@"probe-deliv-1"]) {
                    foundDeliv = YES;
                }
            }
            dispatch_semaphore_signal(sem);
        }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.get_delivered_found", foundDeliv ? 1 : 0, 1);

        [c1 removeAllDeliveredNotifications];

        /* Badge count validation */
        __block NSError *badgeOkErr = nil;
        [c1 setBadgeCount:2
            withCompletionHandler:^(NSError *error) {
                badgeOkErr = error;
                dispatch_semaphore_signal(sem);
            }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.set_badge_ok", badgeOkErr == nil ? 1 : 0, 1);

        __block NSError *badgeBadErr = nil;
        [c1 setBadgeCount:-1
            withCompletionHandler:^(NSError *error) {
                badgeBadErr = error;
                dispatch_semaphore_signal(sem);
            }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        check_int("center.set_badge_neg_err",
                  (badgeBadErr != nil && badgeBadErr.code == UNErrorCodeBadgeInputInvalid) ? 1 : 0,
                  1);
    } else {
        /* Host macOS Seatbelt sandbox blocks usernoted XPC. */
        printf("CHECK center.daemon_suite_ok: 0\n");
    }
}

int main(void) {
    @autoreleasepool {
        test_constants_and_enums();
        test_sound();
        test_content();
        test_actions_and_categories();
        test_triggers_and_requests();
        test_classes_and_protocols();
        test_attachments();
        test_notification_center();
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SHARED-USERNOTIFICATIONS-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}

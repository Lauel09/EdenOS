/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for APP-VSCODIUM-USERNOTIF-1 (UNNotificationAttachment). */

#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>
#import <objc/runtime.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static BOOL is_lsd_sandbox_blocked(NSURL *fileURL) {
    id typeId = nil;
    NSError *rErr = nil;
    BOOL ok = [fileURL getResourceValue:&typeId forKey:NSURLTypeIdentifierKey error:&rErr];
    if (ok) {
        return NO;
    }
    NSError *underlying = rErr.userInfo[NSUnderlyingErrorKey];
    if (underlying && [underlying.domain isEqualToString:NSOSStatusErrorDomain] &&
        underlying.code == -10813) {
        return YES;
    }
    return NO;
}

int main(void) {
    @autoreleasepool {
        /* 1. Exported option key string constants */
        check("const_type_hint_key",
              [UNNotificationAttachmentOptionsTypeHintKey isEqualToString:@"typeHint"]);
        check("const_thumbnail_hidden_key", [UNNotificationAttachmentOptionsThumbnailHiddenKey
                                                isEqualToString:@"thumbnailHidden"]);
        check("const_thumbnail_clipping_rect_key",
              [UNNotificationAttachmentOptionsThumbnailClippingRectKey
                  isEqualToString:@"thumbnailClippingRect"]);
        check("const_thumbnail_time_key",
              [UNNotificationAttachmentOptionsThumbnailTimeKey isEqualToString:@"thumbnailTime"]);
        check("const_error_domain", [UNErrorDomain isEqualToString:@"UNErrorDomain"]);

        /* 2. UNErrorCode enum values */
        check("enum_error_codes", UNErrorCodeNotificationsNotAllowed == 1 &&
                                      UNErrorCodeAttachmentInvalidURL == 100 &&
                                      UNErrorCodeAttachmentUnrecognizedType == 101 &&
                                      UNErrorCodeAttachmentInvalidFileSize == 102 &&
                                      UNErrorCodeAttachmentNotInDataStore == 103 &&
                                      UNErrorCodeAttachmentMoveIntoDataStoreFailed == 104 &&
                                      UNErrorCodeAttachmentCorrupt == 105 &&
                                      UNErrorCodeNotificationInvalidNoDate == 1400 &&
                                      UNErrorCodeNotificationInvalidNoContent == 1401 &&
                                      UNErrorCodeContentProvidingObjectNotAllowed == 1500 &&
                                      UNErrorCodeContentProvidingInvalid == 1501 &&
                                      UNErrorCodeBadgeInputInvalid == 1600);

        /* 3. Class hierarchy & protocol conformance */
        Protocol *pCopying = objc_getProtocol("NSCopying");
        Protocol *pMutableCopying = objc_getProtocol("NSMutableCopying");
        Protocol *pSecureCoding = objc_getProtocol("NSSecureCoding");
        check("cls_attachment_super",
              class_getSuperclass([UNNotificationAttachment class]) == [NSObject class]);
        check("cls_attachment_protocols",
              pCopying != NULL && pSecureCoding != NULL &&
                  [UNNotificationAttachment conformsToProtocol:pCopying] &&
                  [UNNotificationAttachment conformsToProtocol:pSecureCoding] &&
                  [UNNotificationAttachment supportsSecureCoding]);
        check("cls_content_protocols",
              pCopying != NULL && pMutableCopying != NULL && pSecureCoding != NULL &&
                  [UNNotificationContent conformsToProtocol:pCopying] &&
                  [UNNotificationContent conformsToProtocol:pMutableCopying] &&
                  [UNNotificationContent conformsToProtocol:pSecureCoding] &&
                  [UNNotificationContent supportsSecureCoding]);

        /* 4. UNMutableNotificationContent default attachments & copy/coding */
        UNMutableNotificationContent *emptyMut = [[UNMutableNotificationContent alloc] init];
        check("content_default_attachments_empty",
              emptyMut.attachments != nil && emptyMut.attachments.count == 0);
        UNNotificationContent *emptyImm = [emptyMut copy];
        check("content_empty_copy",
              emptyImm != nil && emptyImm.attachments != nil && emptyImm.attachments.count == 0);

        /* 5. Prepare temp files for UNNotificationAttachment tests */
        NSString *tmpBase = @"/tmp/eden_un_att_test";
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm createDirectoryAtPath:tmpBase withIntermediateDirectories:YES attributes:nil error:nil];

        NSString *pngB64 = @"iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQ"
                           @"GAhKmMIQAAAABJRU5ErkJggg==";
        NSData *pngData = [[NSData alloc] initWithBase64EncodedString:pngB64 options:0];

        NSString *pngPath = [tmpBase stringByAppendingPathComponent:@"sample.png"];
        NSString *jpgPath = [tmpBase stringByAppendingPathComponent:@"sample.jpg"];
        NSString *gifPath = [tmpBase stringByAppendingPathComponent:@"sample.gif"];
        NSString *mp3Path = [tmpBase stringByAppendingPathComponent:@"sample.mp3"];
        NSString *mp4Path = [tmpBase stringByAppendingPathComponent:@"sample.mp4"];
        NSString *binPath = [tmpBase stringByAppendingPathComponent:@"sample.bin"];
        NSString *txtPath = [tmpBase stringByAppendingPathComponent:@"sample.txt"];
        NSString *missingPath = [tmpBase stringByAppendingPathComponent:@"does_not_exist.png"];

        [pngData writeToFile:pngPath atomically:YES];
        [pngData writeToFile:jpgPath atomically:YES];
        [pngData writeToFile:gifPath atomically:YES];
        [pngData writeToFile:mp3Path atomically:YES];
        [pngData writeToFile:mp4Path atomically:YES];
        [pngData writeToFile:binPath atomically:YES];
        [@"plain text" writeToFile:txtPath atomically:YES encoding:NSUTF8StringEncoding error:nil];
        [fm removeItemAtPath:missingPath error:nil];

        NSURL *pngURL = [NSURL fileURLWithPath:pngPath];

        if (!is_lsd_sandbox_blocked(pngURL)) {
            /* 6. Valid file attachment with explicit identifier */
            NSError *err = nil;
            UNNotificationAttachment *att1 =
                [UNNotificationAttachment attachmentWithIdentifier:@"att-png-1"
                                                               URL:pngURL
                                                           options:nil
                                                             error:&err];
            check("att_valid_png", att1 != nil && err == nil &&
                                       [att1.identifier isEqualToString:@"att-png-1"] &&
                                       [att1.type isEqualToString:@"public.png"] &&
                                       [att1.URL.path isEqualToString:pngPath]);

            /* 7. Empty identifier generates UUID */
            err = nil;
            UNNotificationAttachment *attUUID =
                [UNNotificationAttachment attachmentWithIdentifier:@""
                                                               URL:pngURL
                                                           options:nil
                                                             error:&err];
            check("att_empty_id_uuid",
                  attUUID != nil && err == nil && attUUID.identifier.length > 0 &&
                      [[NSUUID alloc] initWithUUIDString:attUUID.identifier] != nil);

            /* 8. Type hint override on unknown extension */
            err = nil;
            UNNotificationAttachment *attHint = [UNNotificationAttachment
                attachmentWithIdentifier:@"att-hint-1"
                                     URL:[NSURL fileURLWithPath:binPath]
                                 options:@{
                                     UNNotificationAttachmentOptionsTypeHintKey : @"public.png",
                                     UNNotificationAttachmentOptionsThumbnailHiddenKey : @YES,
                                 }
                                   error:&err];
            check("att_type_hint_override",
                  attHint != nil && err == nil &&
                      [attHint.identifier isEqualToString:@"att-hint-1"] &&
                      [attHint.type isEqualToString:@"public.png"]);

            /* 9. Extension UTI inference */
            err = nil;
            UNNotificationAttachment *attJpg =
                [UNNotificationAttachment attachmentWithIdentifier:@"att-jpg"
                                                               URL:[NSURL fileURLWithPath:jpgPath]
                                                           options:nil
                                                             error:&err];
            check("att_ext_jpg",
                  attJpg != nil && err == nil && [attJpg.type isEqualToString:@"public.jpeg"]);

            err = nil;
            UNNotificationAttachment *attGif =
                [UNNotificationAttachment attachmentWithIdentifier:@"att-gif"
                                                               URL:[NSURL fileURLWithPath:gifPath]
                                                           options:nil
                                                             error:&err];
            check("att_ext_gif", attGif != nil && err == nil &&
                                     [attGif.type isEqualToString:@"com.compuserve.gif"]);

            err = nil;
            UNNotificationAttachment *attMp3 =
                [UNNotificationAttachment attachmentWithIdentifier:@"att-mp3"
                                                               URL:[NSURL fileURLWithPath:mp3Path]
                                                           options:nil
                                                             error:&err];
            check("att_ext_mp3",
                  attMp3 != nil && err == nil && [attMp3.type isEqualToString:@"public.mp3"]);

            err = nil;
            UNNotificationAttachment *attMp4 =
                [UNNotificationAttachment attachmentWithIdentifier:@"att-mp4"
                                                               URL:[NSURL fileURLWithPath:mp4Path]
                                                           options:nil
                                                             error:&err];
            check("att_ext_mp4",
                  attMp4 != nil && err == nil && [attMp4.type isEqualToString:@"public.mpeg-4"]);

            /* 10. Error cases: non-file URL, missing file, unrecognized type */
            err = nil;
            UNNotificationAttachment *attHTTP = [UNNotificationAttachment
                attachmentWithIdentifier:@"att-http"
                                     URL:[NSURL URLWithString:@"https://example.com/icon.png"]
                                 options:nil
                                   error:&err];
            check("att_err_non_file_url", attHTTP == nil && err != nil &&
                                              [err.domain isEqualToString:UNErrorDomain] &&
                                              err.code == UNErrorCodeAttachmentInvalidURL);

            err = nil;
            UNNotificationAttachment *attMissing = [UNNotificationAttachment
                attachmentWithIdentifier:@"att-missing"
                                     URL:[NSURL fileURLWithPath:missingPath]
                                 options:nil
                                   error:&err];
            check("att_err_missing_file", attMissing == nil && err != nil &&
                                              [err.domain isEqualToString:UNErrorDomain] &&
                                              err.code == UNErrorCodeAttachmentInvalidURL);

            err = nil;
            UNNotificationAttachment *attTxt =
                [UNNotificationAttachment attachmentWithIdentifier:@"att-txt"
                                                               URL:[NSURL fileURLWithPath:txtPath]
                                                           options:nil
                                                             error:&err];
            check("att_err_unrecognized_ext",
                  attTxt == nil && err != nil && [err.domain isEqualToString:UNErrorDomain] &&
                      err.code == UNErrorCodeAttachmentUnrecognizedType);

            err = nil;
            UNNotificationAttachment *attBadHint = [UNNotificationAttachment
                attachmentWithIdentifier:@"att-bad-hint"
                                     URL:[NSURL fileURLWithPath:binPath]
                                 options:@{
                                     UNNotificationAttachmentOptionsTypeHintKey :
                                         @"com.example.unsupported"
                                 }
                                   error:&err];
            check("att_err_unrecognized_hint",
                  attBadHint == nil && err != nil && [err.domain isEqualToString:UNErrorDomain] &&
                      err.code == UNErrorCodeAttachmentUnrecognizedType);

            /* 11. NSCopying */
            UNNotificationAttachment *attCopy = [att1 copy];
            check("att_copy", attCopy != nil && [att1 isEqual:attCopy] &&
                                  [attCopy.identifier isEqualToString:att1.identifier] &&
                                  [attCopy.type isEqualToString:att1.type] &&
                                  [attCopy.URL isEqual:att1.URL]);

            /* 12. NSSecureCoding round-trip for UNNotificationAttachment */
            NSError *archErr = nil;
            NSData *attData = [NSKeyedArchiver archivedDataWithRootObject:att1
                                                    requiringSecureCoding:YES
                                                                    error:&archErr];
            UNNotificationAttachment *attDecoded =
                [NSKeyedUnarchiver unarchivedObjectOfClass:[UNNotificationAttachment class]
                                                  fromData:attData
                                                     error:&archErr];
            check("att_secure_coding",
                  attData != nil && attDecoded != nil &&
                      [attDecoded.identifier isEqualToString:att1.identifier] &&
                      [attDecoded.type isEqualToString:att1.type] &&
                      [attDecoded.URL isEqual:att1.URL]);

            /* 13. UNMutableNotificationContent.attachments copy, mutableCopy & coding */
            UNMutableNotificationContent *mutContent = [[UNMutableNotificationContent alloc] init];
            mutContent.title = @"Build Complete";
            mutContent.body = @"Attachment test";
            mutContent.attachments = @[ att1, attHint ];

            UNNotificationContent *immContent = [mutContent copy];
            UNMutableNotificationContent *mutContent2 = [immContent mutableCopy];
            check("content_attachments_copy",
                  immContent.attachments.count == 2 &&
                      [immContent.attachments[0].identifier isEqualToString:@"att-png-1"] &&
                      [immContent.attachments[1].identifier isEqualToString:@"att-hint-1"]);
            check("content_attachments_mutable_copy",
                  mutContent2.attachments.count == 2 &&
                      [mutContent2.attachments[0].identifier isEqualToString:@"att-png-1"] &&
                      [mutContent2.attachments[1].identifier isEqualToString:@"att-hint-1"]);

            NSData *contentData = [NSKeyedArchiver archivedDataWithRootObject:immContent
                                                        requiringSecureCoding:YES
                                                                        error:&archErr];
            UNNotificationContent *contentDecoded =
                [NSKeyedUnarchiver unarchivedObjectOfClass:[UNNotificationContent class]
                                                  fromData:contentData
                                                     error:&archErr];
            check("content_attachments_secure_coding",
                  contentData != nil && contentDecoded != nil &&
                      contentDecoded.attachments.count == 2 &&
                      [contentDecoded.attachments[0].identifier isEqualToString:@"att-png-1"] &&
                      [contentDecoded.attachments[1].identifier isEqualToString:@"att-hint-1"] &&
                      [contentDecoded.title isEqualToString:@"Build Complete"]);
        }

        [fm removeItemAtPath:tmpBase error:nil];
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-USERNOTIF-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

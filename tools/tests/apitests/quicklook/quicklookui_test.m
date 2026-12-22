/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Host-first differential parity test for QuickLookUI.framework & Quartz.framework
 * (APP-TRANSMISSION-QLUI).
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <Quartz/Quartz.h>
#import <QuickLookUI/QuickLookUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

@interface QLTestPreviewProvider : QLPreviewProvider
@end

@implementation QLTestPreviewProvider
@end

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, int actual, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", key, actual);
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: expected=%d got=%d\n", key, expected, actual);
        g_fails++;
    }
}

static void check_str(const char *key, NSString *actual, const char *expected) {
    const char *s = actual != nil ? [actual UTF8String] : "<nil>";
    g_checks++;
    printf("CHECK %s: %s\n", key, s);
    if (actual == nil || strcmp(s, expected) != 0) {
        fprintf(stderr, "FAIL %s: expected='%s' got='%s'\n", key, expected, s);
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* Class hierarchy & singleton existence before creation */
        check_int("panel_is_nspanel",
                  [[QLPreviewPanel class] isSubclassOfClass:[NSPanel class]] ? 1 : 0, 1);
        check_int("panel_exists_before", [QLPreviewPanel sharedPreviewPanelExists] ? 1 : 0, 0);
        check_int("panel_responds_shared",
                  [[QLPreviewPanel class] respondsToSelector:@selector(sharedPreviewPanel)] ? 1 : 0,
                  1);
        check_int("panel_instances_reload",
                  [QLPreviewPanel instancesRespondToSelector:@selector(reloadData)] ? 1 : 0, 1);
        check_int("panel_instances_refresh",
                  [QLPreviewPanel instancesRespondToSelector:@selector(refreshCurrentPreviewItem)]
                      ? 1
                      : 0,
                  1);
        check_int("panel_instances_update_ctrl",
                  [QLPreviewPanel instancesRespondToSelector:@selector(updateController)] ? 1 : 0,
                  1);
        check_int(
            "panel_instances_enter_fs",
            [QLPreviewPanel instancesRespondToSelector:@selector(enterFullScreenMode:withOptions:)]
                ? 1
                : 0,
            1);
        check_int(
            "panel_instances_exit_fs",
            [QLPreviewPanel instancesRespondToSelector:@selector(exitFullScreenModeWithOptions:)]
                ? 1
                : 0,
            1);

        /* NSURL (QLPreviewConvenienceAdditions) */
        NSURL *sampleURL = [NSURL fileURLWithPath:@"/tmp/sample.txt"];
        Protocol *qlItemProto = objc_getProtocol("QLPreviewItem");
        check_int("url_conforms_qlitem",
                  (qlItemProto != nil && [sampleURL conformsToProtocol:qlItemProto]) ? 1 : 0, 1);
        check_int("url_preview_item_eq", [[sampleURL previewItemURL] isEqual:sampleURL] ? 1 : 0, 1);

        /* QLPreviewView */
        check_int("view_is_nsview",
                  [[QLPreviewView class] isSubclassOfClass:[NSView class]] ? 1 : 0, 1);
        QLPreviewView *pvNormal = [[QLPreviewView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)
                                                                 style:QLPreviewViewStyleNormal];
        check_int("pv_normal_nonnil", pvNormal != nil ? 1 : 0, 1);
        check_int("pv_default_autostarts", pvNormal.autostarts ? 1 : 0, 0);
        check_int("pv_default_should_close", pvNormal.shouldCloseWithWindow ? 1 : 0, 1);
        check_int("pv_default_item_nil", pvNormal.previewItem == nil ? 1 : 0, 1);
        pvNormal.autostarts = YES;
        pvNormal.shouldCloseWithWindow = NO;
        check_int("pv_autostarts_set", pvNormal.autostarts ? 1 : 0, 1);
        check_int("pv_should_close_set", pvNormal.shouldCloseWithWindow ? 1 : 0, 0);
        [pvNormal close];

        /* QLPreviewProvider subclassing (exports metaclass) */
        QLTestPreviewProvider *provider = [[QLTestPreviewProvider alloc] init];
        check_int("provider_nonnil", provider != nil ? 1 : 0, 1);
        check_int("provider_is_kind", [provider isKindOfClass:[QLPreviewProvider class]] ? 1 : 0,
                  1);

        /* QLPreviewReplyAttachment */
        NSData *attBytes = [@"hello" dataUsingEncoding:NSUTF8StringEncoding];
        QLPreviewReplyAttachment *att =
            [[QLPreviewReplyAttachment alloc] initWithData:attBytes contentType:UTTypePlainText];
        check_int("att_nonnil", att != nil ? 1 : 0, 1);
        check_int("att_data_len", (int)att.data.length, 5);
        check_str("att_content_type", att.contentType.identifier, "public.plain-text");

        /* QLPreviewReply initializers & properties */
        QLPreviewReply *rFile = [[QLPreviewReply alloc] initWithFileURL:sampleURL];
        check_int("rfile_nonnil", rFile != nil ? 1 : 0, 1);
        check_int("rfile_default_encoding", (int)rFile.stringEncoding, (int)NSUTF8StringEncoding);
        check_str("rfile_default_title", rFile.title, "");
        check_int("rfile_default_att_count", (int)rFile.attachments.count, 0);

        QLPreviewReply *rData = [[QLPreviewReply alloc]
            initWithDataOfContentType:UTTypeHTML
                          contentSize:CGSizeMake(640, 480)
                    dataCreationBlock:^NSData *(QLPreviewReply *reply, NSError **error) {
                        (void)reply;
                        (void)error;
                        return [@"<html></html>" dataUsingEncoding:NSUTF8StringEncoding];
                    }];
        rData.title = @"Preview Title";
        rData.stringEncoding = NSUTF8StringEncoding;
        rData.attachments = @{@"a.txt" : att};
        check_int("rdata_nonnil", rData != nil ? 1 : 0, 1);
        check_str("rdata_title", rData.title, "Preview Title");
        check_int("rdata_encoding", (int)rData.stringEncoding, (int)NSUTF8StringEncoding);
        check_int("rdata_att_count", (int)rData.attachments.count, 1);

        QLPreviewReply *rCtx = [[QLPreviewReply alloc]
            initWithContextSize:CGSizeMake(200, 100)
                       isBitmap:YES
                   drawingBlock:^BOOL(CGContextRef ctx, QLPreviewReply *reply, NSError **error) {
                       (void)ctx;
                       (void)reply;
                       (void)error;
                       return YES;
                   }];
        check_int("rctx_nonnil", rCtx != nil ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-TRANSMISSION-QLUI-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}

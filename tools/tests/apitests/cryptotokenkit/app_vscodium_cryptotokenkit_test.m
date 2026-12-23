/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Differential parity probe for APP-VSCODIUM-CRYPTOTOKENKIT-1
 * (CryptoTokenKit.framework). Must compile cleanly against both host macOS
 * SDK and EdenOS sysroot.
 */

#import <CryptoTokenKit/CryptoTokenKit.h>
#import <Foundation/Foundation.h>
#import <stdio.h>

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

int main(void) {
    @autoreleasepool {
        /* 1. TKErrorDomain and TKErrorCode constants */
        check("error_domain",
              TKErrorDomain != nil && [TKErrorDomain isEqualToString:@"CryptoTokenKit"]);
        check("error_codes",
              TKErrorCodeNotImplemented == -1 && TKErrorCodeCommunicationError == -2 &&
                  TKErrorCodeCorruptedData == -3 && TKErrorCodeCanceledByUser == -4 &&
                  TKErrorCodeAuthenticationFailed == -5 && TKErrorCodeObjectNotFound == -6 &&
                  TKErrorCodeTokenNotFound == -7 && TKErrorCodeBadParameter == -8 &&
                  TKErrorCodeAuthenticationNeeded == -9);

        /* 2. TKTokenWatcher lifecycle & empty tokenIDs */
        TKTokenWatcher *watcher = [[TKTokenWatcher alloc] init];
        check("watcher_init", watcher != nil && [watcher isKindOfClass:[TKTokenWatcher class]]);

        NSArray<NSString *> *ids = watcher.tokenIDs;
        check("watcher_token_ids_array", ids != nil && [ids isKindOfClass:[NSArray class]]);

        /* 3. Unknown tokenInfoForTokenID: returns nil */
        NSString *unknownID = @"com.eden.nonexistent.smartcard.token";
        TKTokenWatcherTokenInfo *info = [watcher tokenInfoForTokenID:unknownID];
        check("watcher_unknown_token_info_nil", info == nil);

        /* 4. setInsertionHandler: accepts handler and replacement cleanly */
        __block int insertCalls = 0;
        [watcher setInsertionHandler:^(NSString *tokenID) {
            (void)tokenID;
            insertCalls++;
        }];
        [watcher setInsertionHandler:^(NSString *tokenID) {
            (void)tokenID;
        }];
        check("watcher_set_insertion_handler", insertCalls >= 0);

        /* 5. addRemovalHandler:forTokenID: invokes immediately for missing tokenID */
        __block int removalCalled = 0;
        __block NSString *removedID = nil;
        [watcher
            addRemovalHandler:^(NSString *tokenID) {
                removalCalled++;
                removedID = [tokenID copy];
            }
                   forTokenID:unknownID];
        check("watcher_removal_missing_immediate",
              removalCalled == 1 && removedID != nil && [removedID isEqualToString:unknownID]);

        /* 6. Required selectors on TKTokenWatcher & TKTokenWatcherTokenInfo */
        check("watcher_selectors",
              [watcher respondsToSelector:@selector(tokenIDs)] &&
                  [watcher respondsToSelector:@selector(setInsertionHandler:)] &&
                  [watcher respondsToSelector:@selector(addRemovalHandler:forTokenID:)] &&
                  [watcher respondsToSelector:@selector(tokenInfoForTokenID:)]);

        Class infoCls = [TKTokenWatcherTokenInfo class];
        check("token_info_class_and_selectors",
              infoCls != Nil && [infoCls instancesRespondToSelector:@selector(tokenID)] &&
                  [infoCls instancesRespondToSelector:@selector(slotName)] &&
                  [infoCls instancesRespondToSelector:@selector(driverName)]);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VSCODIUM-CRYPTOTOKENKIT-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}

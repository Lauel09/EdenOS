/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for FND-STOREKIT-1 (StoreKit.framework). */

#import <Foundation/Foundation.h>
#import <StoreKit/StoreKit.h>
#import <dispatch/dispatch.h>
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

@interface SKProbeObserver : NSObject <SKPaymentTransactionObserver>
@end

@implementation SKProbeObserver
- (void)paymentQueue:(SKPaymentQueue *)queue
    updatedTransactions:(NSArray<SKPaymentTransaction *> *)transactions {
    (void)queue;
    (void)transactions;
}
@end

@interface SKProbeProductsDelegate : NSObject <SKProductsRequestDelegate>
@property (nonatomic, strong) dispatch_semaphore_t sem;
@property (nonatomic, assign) int gotResponse;
@property (nonatomic, assign) int gotFinish;
@property (nonatomic, assign) int gotFail;
@property (nonatomic, strong) SKProductsResponse *response;
@property (nonatomic, strong) NSError *error;
@end

@implementation SKProbeProductsDelegate
- (void)productsRequest:(SKProductsRequest *)request
     didReceiveResponse:(SKProductsResponse *)response {
    (void)request;
    self.gotResponse++;
    self.response = response;
}

- (void)requestDidFinish:(SKRequest *)request {
    (void)request;
    self.gotFinish++;
    if (self.sem != nil) {
        dispatch_semaphore_signal(self.sem);
    }
}

- (void)request:(SKRequest *)request didFailWithError:(NSError *)error {
    (void)request;
    self.gotFail++;
    self.error = error;
    if (self.sem != nil) {
        dispatch_semaphore_signal(self.sem);
    }
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Constants & enums */
        check("const_error_domain", [SKErrorDomain isEqualToString:@"SKErrorDomain"]);
        check("const_download_time_unknown", SKDownloadTimeRemainingUnknown == -1.0);
        check("enum_skerror_core",
              SKErrorUnknown == 0 && SKErrorClientInvalid == 1 && SKErrorPaymentCancelled == 2 &&
                  SKErrorPaymentInvalid == 3 && SKErrorPaymentNotAllowed == 4 &&
                  SKErrorStoreProductNotAvailable == 5 &&
                  SKErrorCloudServicePermissionDenied == 6 &&
                  SKErrorCloudServiceNetworkConnectionFailed == 7 &&
                  SKErrorCloudServiceRevoked == 8 && SKErrorPrivacyAcknowledgementRequired == 9 &&
                  SKErrorUnauthorizedRequestData == 10 && SKErrorInvalidOfferIdentifier == 11 &&
                  SKErrorInvalidSignature == 12 && SKErrorMissingOfferParams == 13 &&
                  SKErrorInvalidOfferPrice == 14 && SKErrorOverlayCancelled == 15 &&
                  SKErrorIneligibleForOffer == 18 && SKErrorUnsupportedPlatform == 19);
        check("enum_tx_state",
              SKPaymentTransactionStatePurchasing == 0 && SKPaymentTransactionStatePurchased == 1 &&
                  SKPaymentTransactionStateFailed == 2 && SKPaymentTransactionStateRestored == 3 &&
                  SKPaymentTransactionStateDeferred == 4);
        check("enum_download_state",
              SKDownloadStateWaiting == 0 && SKDownloadStateActive == 1 &&
                  SKDownloadStatePaused == 2 && SKDownloadStateFinished == 3 &&
                  SKDownloadStateFailed == 4 && SKDownloadStateCancelled == 5);

        /* 2. Class hierarchy matching macOS */
        check("cls_request_super", class_getSuperclass([SKRequest class]) == [NSObject class]);
        check("cls_products_req_super",
              class_getSuperclass([SKProductsRequest class]) == [SKRequest class]);
        check("cls_products_resp_super",
              class_getSuperclass([SKProductsResponse class]) == [NSObject class]);
        check("cls_product_super", class_getSuperclass([SKProduct class]) == [NSObject class]);
        check("cls_payment_super", class_getSuperclass([SKPayment class]) == [NSObject class]);
        check("cls_mutable_payment_super",
              class_getSuperclass([SKMutablePayment class]) == [SKPayment class]);
        check("cls_tx_super",
              class_getSuperclass([SKPaymentTransaction class]) == [NSObject class]);
        check("cls_queue_super", class_getSuperclass([SKPaymentQueue class]) == [NSObject class]);
        check("cls_download_super", class_getSuperclass([SKDownload class]) == [NSObject class]);

        /* 3. SKPayment & SKMutablePayment defaults, mutators, copy/mutableCopy */
        SKMutablePayment *mp = [[SKMutablePayment alloc] init];
        check("mp_defaults", mp != nil && mp.productIdentifier == nil && mp.quantity == 1 &&
                                 mp.requestData == nil && mp.applicationUsername == nil &&
                                 mp.simulatesAskToBuyInSandbox == NO);

        NSData *payload = [@"eden-payload" dataUsingEncoding:NSUTF8StringEncoding];
        mp.productIdentifier = @"com.eden.pro.monthly";
        mp.quantity = 3;
        mp.requestData = payload;
        mp.applicationUsername = @"user-42";
        mp.simulatesAskToBuyInSandbox = YES;
        check("mp_mutated", [mp.productIdentifier isEqualToString:@"com.eden.pro.monthly"] &&
                                mp.quantity == 3 && [mp.requestData isEqualToData:payload] &&
                                [mp.applicationUsername isEqualToString:@"user-42"] &&
                                mp.simulatesAskToBuyInSandbox == YES);

        SKPayment *cp = [mp copy];
        check("mp_copy_immutable",
              cp != nil && [cp isKindOfClass:[SKPayment class]] &&
                  ![cp isKindOfClass:[SKMutablePayment class]] &&
                  [cp.productIdentifier isEqualToString:@"com.eden.pro.monthly"] &&
                  cp.quantity == 3 && [cp.requestData isEqualToData:payload] &&
                  [cp.applicationUsername isEqualToString:@"user-42"] &&
                  cp.simulatesAskToBuyInSandbox == YES);

        SKMutablePayment *mcp = [cp mutableCopy];
        check("cp_mutable_copy",
              mcp != nil && [mcp isKindOfClass:[SKMutablePayment class]] &&
                  [mcp.productIdentifier isEqualToString:@"com.eden.pro.monthly"] &&
                  mcp.quantity == 3 && [mcp.requestData isEqualToData:payload] &&
                  [mcp.applicationUsername isEqualToString:@"user-42"] &&
                  mcp.simulatesAskToBuyInSandbox == YES);

        mcp.quantity = 5;
        mcp.productIdentifier = @"com.eden.pro.annual";
        check("cp_isolated_from_mcp",
              cp.quantity == 3 && [cp.productIdentifier isEqualToString:@"com.eden.pro.monthly"] &&
                  mcp.quantity == 5 &&
                  [mcp.productIdentifier isEqualToString:@"com.eden.pro.annual"]);

        /* 4. SKProduct, SKPayment +paymentWithProduct:, SKPaymentTransaction, SKProductsResponse */
        SKProduct *prod = [[SKProduct alloc] init];
        check("product_defaults", prod != nil && prod.localizedTitle == nil &&
                                      prod.localizedDescription == nil && prod.price == nil &&
                                      prod.priceLocale == nil && prod.productIdentifier == nil &&
                                      prod.isDownloadable == NO);

        SKPayment *fromProd = [SKPayment paymentWithProduct:prod];
        check("payment_with_product",
              fromProd != nil && fromProd.quantity == 1 && fromProd.productIdentifier == nil);

        SKPaymentTransaction *tx = [[SKPaymentTransaction alloc] init];
        check("tx_defaults",
              tx != nil && tx.transactionState == SKPaymentTransactionStatePurchasing &&
                  tx.payment == nil && tx.error == nil && tx.originalTransaction == nil &&
                  tx.transactionIdentifier == nil && tx.transactionDate == nil);

        SKProductsResponse *emptyResp = [[SKProductsResponse alloc] init];
        check("resp_defaults", emptyResp != nil && emptyResp.products.count == 0 &&
                                   emptyResp.invalidProductIdentifiers.count == 0);

        /* 5. SKPaymentQueue singleton, canMakePayments, observer registration/removal */
        SKPaymentQueue *q1 = [SKPaymentQueue defaultQueue];
        SKPaymentQueue *q2 = [SKPaymentQueue defaultQueue];
        check("queue_singleton", q1 != nil && q1 == q2 && [SKPaymentQueue canMakePayments] == YES &&
                                     q1.transactions != nil && q1.transactions.count == 0 &&
                                     q1.transactionObservers != nil &&
                                     q1.transactionObservers.count == 0);

        SKProbeObserver *obs1 = [[SKProbeObserver alloc] init];
        SKProbeObserver *obs2 = [[SKProbeObserver alloc] init];
        [q1 addTransactionObserver:obs1];
        check("queue_add_obs1",
              q1.transactionObservers.count == 1 && [q1.transactionObservers containsObject:obs1]);
        [q1 addTransactionObserver:obs1];
        check("queue_add_obs1_dedup", q1.transactionObservers.count == 1);
        [q1 addTransactionObserver:obs2];
        check("queue_add_obs2",
              q1.transactionObservers.count == 2 && [q1.transactionObservers containsObject:obs2]);
        [q1 removeTransactionObserver:obs1];
        check("queue_remove_obs1", q1.transactionObservers.count == 1 &&
                                       ![q1.transactionObservers containsObject:obs1] &&
                                       [q1.transactionObservers containsObject:obs2]);
        [q1 removeTransactionObserver:obs2];
        [q1 removeTransactionObserver:obs2];
        check("queue_remove_all", q1.transactionObservers.count == 0);

        /* 6. SKProductsRequest async completion & cancel safety */
        NSSet<NSString *> *ids = [NSSet setWithObjects:@"com.eden.test.a", @"com.eden.test.b", nil];
        SKProductsRequest *req = [[SKProductsRequest alloc] initWithProductIdentifiers:ids];
        SKProbeProductsDelegate *del = [[SKProbeProductsDelegate alloc] init];
        del.sem = dispatch_semaphore_create(0);
        req.delegate = del;
        [req start];
        long waited =
            dispatch_semaphore_wait(del.sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        int offlineOk =
            (del.gotResponse == 1 && del.gotFinish == 1 && del.response != nil &&
             del.response.products.count == 0 &&
             del.response.invalidProductIdentifiers.count == 2 &&
             [del.response.invalidProductIdentifiers containsObject:@"com.eden.test.a"] &&
             [del.response.invalidProductIdentifiers containsObject:@"com.eden.test.b"]);
        int hostCliFailOk = (del.gotFail == 1 && del.error != nil);
        check("products_req_async_complete", waited == 0 && (offlineOk || hostCliFailOk));
        [req cancel];

        SKProductsRequest *cancelReq = [[SKProductsRequest alloc] initWithProductIdentifiers:ids];
        [cancelReq cancel];
        check("products_req_cancel_safe", 1);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-STOREKIT-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

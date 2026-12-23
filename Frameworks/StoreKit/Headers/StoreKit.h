/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _STOREKIT_STOREKIT_H_
#define _STOREKIT_STOREKIT_H_

#import <Foundation/Foundation.h>

#ifdef __cplusplus
#define SK_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define SK_EXTERN extern __attribute__((visibility("default")))
#endif

#define SK_EXTERN_CLASS __attribute__((visibility("default")))

NS_ASSUME_NONNULL_BEGIN

/* -------------------------------------------------------------------------- */
/* Errors                                                                     */
/* -------------------------------------------------------------------------- */

SK_EXTERN NSString *const SKErrorDomain;

typedef NS_ENUM(NSInteger, SKErrorCode) {
    SKErrorUnknown = 0,
    SKErrorClientInvalid = 1,
    SKErrorPaymentCancelled = 2,
    SKErrorPaymentInvalid = 3,
    SKErrorPaymentNotAllowed = 4,
    SKErrorStoreProductNotAvailable = 5,
    SKErrorCloudServicePermissionDenied = 6,
    SKErrorCloudServiceNetworkConnectionFailed = 7,
    SKErrorCloudServiceRevoked = 8,
    SKErrorPrivacyAcknowledgementRequired = 9,
    SKErrorUnauthorizedRequestData = 10,
    SKErrorInvalidOfferIdentifier = 11,
    SKErrorInvalidSignature = 12,
    SKErrorMissingOfferParams = 13,
    SKErrorInvalidOfferPrice = 14,
    SKErrorOverlayCancelled = 15,
    SKErrorOverlayInvalidConfiguration = 16,
    SKErrorOverlayTimeout = 17,
    SKErrorIneligibleForOffer = 18,
    SKErrorUnsupportedPlatform = 19,
    SKErrorOverlayPresentedInBackgroundScene = 20,
};

/* -------------------------------------------------------------------------- */
/* Enums & Constants                                                          */
/* -------------------------------------------------------------------------- */

typedef NS_ENUM(NSInteger, SKPaymentTransactionState) {
    SKPaymentTransactionStatePurchasing = 0,
    SKPaymentTransactionStatePurchased = 1,
    SKPaymentTransactionStateFailed = 2,
    SKPaymentTransactionStateRestored = 3,
    SKPaymentTransactionStateDeferred = 4,
};

typedef NS_ENUM(NSInteger, SKDownloadState) {
    SKDownloadStateWaiting = 0,
    SKDownloadStateActive = 1,
    SKDownloadStatePaused = 2,
    SKDownloadStateFinished = 3,
    SKDownloadStateFailed = 4,
    SKDownloadStateCancelled = 5,
};

typedef NS_ENUM(NSUInteger, SKProductPeriodUnit) {
    SKProductPeriodUnitDay = 0,
    SKProductPeriodUnitWeek = 1,
    SKProductPeriodUnitMonth = 2,
    SKProductPeriodUnitYear = 3,
};

SK_EXTERN NSTimeInterval SKDownloadTimeRemainingUnknown;

@class SKDownload;
@class SKPayment;
@class SKPaymentQueue;
@class SKPaymentTransaction;
@class SKProduct;
@class SKProductsRequest;
@class SKProductsResponse;
@class SKRequest;
@class SKStorefront;

/* -------------------------------------------------------------------------- */
/* Delegates & Observers                                                      */
/* -------------------------------------------------------------------------- */

@protocol SKRequestDelegate <NSObject>
@optional
- (void)requestDidFinish:(SKRequest *)request;
- (void)request:(SKRequest *)request didFailWithError:(NSError *)error;
@end

@protocol SKProductsRequestDelegate <SKRequestDelegate>
@required
- (void)productsRequest:(SKProductsRequest *)request
     didReceiveResponse:(SKProductsResponse *)response;
@end

@protocol SKPaymentQueueDelegate <NSObject>
@optional
- (BOOL)paymentQueue:(SKPaymentQueue *)paymentQueue
    shouldContinueTransaction:(SKPaymentTransaction *)transaction
                 inStorefront:(SKStorefront *)newStorefront;
@end

@protocol SKPaymentTransactionObserver <NSObject>
@required
- (void)paymentQueue:(SKPaymentQueue *)queue
    updatedTransactions:(NSArray<SKPaymentTransaction *> *)transactions;
@optional
- (void)paymentQueue:(SKPaymentQueue *)queue
    removedTransactions:(NSArray<SKPaymentTransaction *> *)transactions;
- (void)paymentQueue:(SKPaymentQueue *)queue
    restoreCompletedTransactionsFailedWithError:(NSError *)error;
- (void)paymentQueueRestoreCompletedTransactionsFinished:(SKPaymentQueue *)queue;
- (void)paymentQueue:(SKPaymentQueue *)queue
    updatedDownloads:(NSArray<SKDownload *> *)downloads;
- (BOOL)paymentQueue:(SKPaymentQueue *)queue
    shouldAddStorePayment:(SKPayment *)payment
               forProduct:(SKProduct *)product;
- (void)paymentQueueDidChangeStorefront:(SKPaymentQueue *)queue;
- (void)paymentQueue:(SKPaymentQueue *)queue
    didRevokeEntitlementsForProductIdentifiers:(NSArray<NSString *> *)productIdentifiers;
@end

/* -------------------------------------------------------------------------- */
/* SKRequest & SKProductsRequest / SKProductsResponse                         */
/* -------------------------------------------------------------------------- */

SK_EXTERN_CLASS
@interface SKRequest : NSObject {
@protected
    id<SKRequestDelegate> _delegate;
    BOOL _started;
    BOOL _cancelled;
}

@property(nonatomic, assign, nullable) id<SKRequestDelegate> delegate;

- (void)cancel;
- (void)start;

@end

SK_EXTERN_CLASS
@interface SKProductsRequest : SKRequest {
@private
    NSSet *_productIdentifiers;
}

- (instancetype)initWithProductIdentifiers:(NSSet *)productIdentifiers;

@property(nonatomic, assign, nullable) id<SKProductsRequestDelegate> delegate;

@end

SK_EXTERN_CLASS
@interface SKProductsResponse : NSObject {
@private
    NSArray<SKProduct *> *_products;
    NSArray<NSString *> *_invalidProductIdentifiers;
}

@property(nonatomic, readonly, nullable) NSArray<SKProduct *> *products;
@property(nonatomic, readonly, nullable) NSArray<NSString *> *invalidProductIdentifiers;

@end

/* -------------------------------------------------------------------------- */
/* SKProduct & SKProductSubscriptionPeriod                                    */
/* -------------------------------------------------------------------------- */

SK_EXTERN_CLASS
@interface SKProductSubscriptionPeriod : NSObject {
@private
    NSUInteger _numberOfUnits;
    SKProductPeriodUnit _unit;
}

@property(nonatomic, readonly) NSUInteger numberOfUnits;
@property(nonatomic, readonly) SKProductPeriodUnit unit;

@end

SK_EXTERN_CLASS
@interface SKProduct : NSObject {
@private
    NSString *_localizedDescription;
    NSString *_localizedTitle;
    NSDecimalNumber *_price;
    NSLocale *_priceLocale;
    NSString *_productIdentifier;
    BOOL _downloadable;
    BOOL _familyShareable;
    NSArray<NSNumber *> *_contentLengths;
    NSString *_contentVersion;
    SKProductSubscriptionPeriod *_subscriptionPeriod;
    NSString *_subscriptionGroupIdentifier;
}

@property(nonatomic, readonly, nullable) NSString *localizedDescription;
@property(nonatomic, readonly, nullable) NSString *localizedTitle;
@property(nonatomic, readonly, nullable) NSDecimalNumber *price;
@property(nonatomic, readonly, nullable) NSLocale *priceLocale;
@property(nonatomic, readonly, nullable) NSString *productIdentifier;
@property(nonatomic, readonly) BOOL isDownloadable;
@property(nonatomic, readonly) BOOL downloadable;
@property(nonatomic, readonly) BOOL isFamilyShareable;
@property(nonatomic, readonly, nullable) NSArray<NSNumber *> *contentLengths;
@property(nonatomic, readonly, nullable) NSArray<NSNumber *> *downloadContentLengths;
@property(nonatomic, readonly, nullable) NSString *contentVersion;
@property(nonatomic, readonly, nullable) NSString *downloadContentVersion;
@property(nonatomic, readonly, nullable) SKProductSubscriptionPeriod *subscriptionPeriod;
@property(nonatomic, readonly, nullable) NSString *subscriptionGroupIdentifier;

@end

/* -------------------------------------------------------------------------- */
/* SKPayment & SKMutablePayment                                               */
/* -------------------------------------------------------------------------- */

SK_EXTERN_CLASS
@interface SKPayment : NSObject <NSCopying, NSMutableCopying> {
@protected
    NSString *_productIdentifier;
    NSData *_requestData;
    NSInteger _quantity;
    NSString *_applicationUsername;
    BOOL _simulatesAskToBuyInSandbox;
}

+ (instancetype)paymentWithProduct:(SKProduct *)product;

@property(nonatomic, copy, readonly, nullable) NSString *productIdentifier;
@property(nonatomic, copy, readonly, nullable) NSData *requestData;
@property(nonatomic, readonly) NSInteger quantity;
@property(nonatomic, copy, readonly, nullable) NSString *applicationUsername;
@property(nonatomic, readonly) BOOL simulatesAskToBuyInSandbox;

@end

SK_EXTERN_CLASS
@interface SKMutablePayment : SKPayment

@property(nonatomic, copy, readwrite, nullable) NSString *applicationUsername;
@property(nonatomic, copy, readwrite, nullable) NSString *productIdentifier;
@property(nonatomic, readwrite) NSInteger quantity;
@property(nonatomic, copy, readwrite, nullable) NSData *requestData;
@property(nonatomic, readwrite) BOOL simulatesAskToBuyInSandbox;

@end

/* -------------------------------------------------------------------------- */
/* SKDownload & SKPaymentTransaction & SKStorefront                           */
/* -------------------------------------------------------------------------- */

SK_EXTERN_CLASS
@interface SKDownload : NSObject {
@private
    SKDownloadState _state;
    long long _expectedContentLength;
    NSString *_contentIdentifier;
    NSURL *_contentURL;
    NSString *_contentVersion;
    NSError *_error;
    float _progress;
    NSTimeInterval _timeRemaining;
    SKPaymentTransaction *_transaction;
}

@property(nonatomic, readonly) SKDownloadState state;
@property(nonatomic, readonly) long long expectedContentLength;
@property(nonatomic, copy, readonly) NSNumber *contentLength;
@property(nonatomic, readonly, nullable) NSString *contentIdentifier;
@property(nonatomic, readonly, nullable) NSURL *contentURL;
@property(nonatomic, readonly, nullable) NSString *contentVersion;
@property(nonatomic, readonly, nullable) NSError *error;
@property(nonatomic, readonly) float progress;
@property(nonatomic, readonly) NSTimeInterval timeRemaining;
@property(nonatomic, readonly, nullable) SKPaymentTransaction *transaction;

+ (nullable NSURL *)contentURLForProductID:(NSString *)productID;
+ (void)deleteContentForProductID:(NSString *)productID;

@end

SK_EXTERN_CLASS
@interface SKPaymentTransaction : NSObject {
@private
    NSError *_error;
    SKPaymentTransaction *_originalTransaction;
    SKPayment *_payment;
    NSArray<SKDownload *> *_downloads;
    NSDate *_transactionDate;
    NSString *_transactionIdentifier;
    SKPaymentTransactionState _transactionState;
}

@property(nonatomic, readonly, nullable) NSError *error;
@property(nonatomic, readonly, nullable) SKPaymentTransaction *originalTransaction;
@property(nonatomic, readonly, nullable) SKPayment *payment;
@property(nonatomic, readonly) NSArray<SKDownload *> *downloads;
@property(nonatomic, readonly, nullable) NSDate *transactionDate;
@property(nonatomic, readonly, nullable) NSString *transactionIdentifier;
@property(nonatomic, readonly) SKPaymentTransactionState transactionState;

@end

SK_EXTERN_CLASS
@interface SKStorefront : NSObject {
@private
    NSString *_countryCode;
    NSString *_identifier;
}

@property(nonatomic, readonly) NSString *countryCode;
@property(nonatomic, readonly) NSString *identifier;

@end

/* -------------------------------------------------------------------------- */
/* SKPaymentQueue                                                             */
/* -------------------------------------------------------------------------- */

SK_EXTERN_CLASS
@interface SKPaymentQueue : NSObject {
@private
    id<SKPaymentQueueDelegate> _delegate;
    SKStorefront *_storefront;
    NSMutableArray *_transactions;
    void *_observers;
}

@property(nonatomic, assign, nullable) id<SKPaymentQueueDelegate> delegate;
@property(nonatomic, readonly, nullable) SKStorefront *storefront;
@property(nonatomic, readonly) NSArray<id<SKPaymentTransactionObserver>> *transactionObservers;
@property(nonatomic, readonly) NSArray<SKPaymentTransaction *> *transactions;

+ (instancetype)defaultQueue;
+ (BOOL)canMakePayments;

- (void)addPayment:(SKPayment *)payment;
- (void)restoreCompletedTransactions;
- (void)restoreCompletedTransactionsWithApplicationUsername:(nullable NSString *)username;
- (void)finishTransaction:(SKPaymentTransaction *)transaction;

- (void)startDownloads:(NSArray<SKDownload *> *)downloads;
- (void)pauseDownloads:(NSArray<SKDownload *> *)downloads;
- (void)resumeDownloads:(NSArray<SKDownload *> *)downloads;
- (void)cancelDownloads:(NSArray<SKDownload *> *)downloads;

- (void)addTransactionObserver:(id<SKPaymentTransactionObserver>)observer;
- (void)removeTransactionObserver:(id<SKPaymentTransactionObserver>)observer;

@end

NS_ASSUME_NONNULL_END

#endif /* _STOREKIT_STOREKIT_H_ */

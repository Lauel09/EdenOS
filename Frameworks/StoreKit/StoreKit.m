/* SPDX-License-Identifier: MPL-2.0 */
#import "StoreKit.h"
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>

/* -------------------------------------------------------------------------- */
/* Exported Constants                                                         */
/* -------------------------------------------------------------------------- */

NSString *const SKErrorDomain = @"SKErrorDomain";
NSTimeInterval SKDownloadTimeRemainingUnknown = -1.0;

/* -------------------------------------------------------------------------- */
/* Internal Initializers                                                      */
/* -------------------------------------------------------------------------- */

@interface SKProductsResponse (EdenInternal)
- (instancetype)_initWithProducts:(NSArray<SKProduct *> *)products
        invalidProductIdentifiers:(NSArray<NSString *> *)invalidProductIdentifiers;
@end

@interface SKPaymentTransaction (EdenInternal)
- (instancetype)_initWithPayment:(SKPayment *)payment
                           state:(SKPaymentTransactionState)state
                           error:(nullable NSError *)error;
@end

/* -------------------------------------------------------------------------- */
/* SKRequest & SKProductsRequest / SKProductsResponse                         */
/* -------------------------------------------------------------------------- */

@implementation SKRequest

@synthesize delegate = _delegate;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _delegate = nil;
        _started = NO;
        _cancelled = NO;
    }
    return self;
}

- (void)start {
    @synchronized(self) {
        if (_started || _cancelled) {
            return;
        }
        _started = YES;
    }

    [self retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        @autoreleasepool {
            BOOL cancelled = NO;
            id<SKRequestDelegate> del = nil;
            @synchronized(self) {
                cancelled = _cancelled;
                del = _delegate;
            }
            if (!cancelled && del != nil &&
                [del respondsToSelector:@selector(requestDidFinish:)]) {
                [del requestDidFinish:self];
            }
            [self release];
        }
    });
}

- (void)cancel {
    @synchronized(self) {
        _cancelled = YES;
    }
}

@end

@implementation SKProductsResponse

@synthesize products = _products;
@synthesize invalidProductIdentifiers = _invalidProductIdentifiers;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _products = nil;
        _invalidProductIdentifiers = nil;
    }
    return self;
}

- (instancetype)_initWithProducts:(NSArray<SKProduct *> *)products
        invalidProductIdentifiers:(NSArray<NSString *> *)invalidProductIdentifiers {
    self = [super init];
    if (self != nil) {
        _products = [products copy];
        _invalidProductIdentifiers = [invalidProductIdentifiers copy];
    }
    return self;
}

- (void)dealloc {
    [_products release];
    [_invalidProductIdentifiers release];
    [super dealloc];
}

@end

@implementation SKProductsRequest

@dynamic delegate;

- (instancetype)init {
    return [self initWithProductIdentifiers:[NSSet set]];
}

- (instancetype)initWithProductIdentifiers:(NSSet *)productIdentifiers {
    self = [super init];
    if (self != nil) {
        _productIdentifiers =
            productIdentifiers != nil ? [productIdentifiers copy] : [[NSSet alloc] init];
    }
    return self;
}

- (id<SKProductsRequestDelegate>)delegate {
    return (id<SKProductsRequestDelegate>)[super delegate];
}

- (void)setDelegate:(id<SKProductsRequestDelegate>)delegate {
    [super setDelegate:delegate];
}

- (void)start {
    @synchronized(self) {
        if (_started || _cancelled) {
            return;
        }
        _started = YES;
    }

    /* Offline/privacy-first: zero cloud phone-home. Report all requested IDs
       as invalid when no store backend is connected. */
    NSArray<NSString *> *invalidIds = [[[_productIdentifiers allObjects]
        sortedArrayUsingSelector:@selector(compare:)] retain];

    [self retain];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        @autoreleasepool {
            BOOL cancelled = NO;
            id<SKProductsRequestDelegate> del = nil;
            @synchronized(self) {
                cancelled = _cancelled;
                del = (id<SKProductsRequestDelegate>)_delegate;
            }
            if (!cancelled && del != nil) {
                SKProductsResponse *response =
                    [[SKProductsResponse alloc] _initWithProducts:@[]
                                        invalidProductIdentifiers:invalidIds];
                if ([del respondsToSelector:@selector(productsRequest:didReceiveResponse:)]) {
                    [del productsRequest:self didReceiveResponse:response];
                }
                [response release];

                @synchronized(self) {
                    cancelled = _cancelled;
                }
                if (!cancelled && [del respondsToSelector:@selector(requestDidFinish:)]) {
                    [del requestDidFinish:self];
                }
            }
            [invalidIds release];
            [self release];
        }
    });
}

- (void)dealloc {
    [_productIdentifiers release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* SKProduct & SKProductSubscriptionPeriod                                    */
/* -------------------------------------------------------------------------- */

@implementation SKProductSubscriptionPeriod

@synthesize numberOfUnits = _numberOfUnits;
@synthesize unit = _unit;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _numberOfUnits = 0;
        _unit = SKProductPeriodUnitDay;
    }
    return self;
}

@end

@implementation SKProduct

@synthesize localizedDescription = _localizedDescription;
@synthesize localizedTitle = _localizedTitle;
@synthesize price = _price;
@synthesize priceLocale = _priceLocale;
@synthesize productIdentifier = _productIdentifier;
@synthesize downloadable = _downloadable;
@synthesize contentLengths = _contentLengths;
@synthesize contentVersion = _contentVersion;
@synthesize subscriptionPeriod = _subscriptionPeriod;
@synthesize subscriptionGroupIdentifier = _subscriptionGroupIdentifier;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _localizedDescription = nil;
        _localizedTitle = nil;
        _price = nil;
        _priceLocale = nil;
        _productIdentifier = nil;
        _downloadable = NO;
        _familyShareable = NO;
        _contentLengths = nil;
        _contentVersion = nil;
        _subscriptionPeriod = nil;
        _subscriptionGroupIdentifier = nil;
    }
    return self;
}

- (BOOL)isDownloadable {
    return _downloadable;
}

- (BOOL)isFamilyShareable {
    return _familyShareable;
}

- (nullable NSArray<NSNumber *> *)downloadContentLengths {
    return _contentLengths;
}

- (nullable NSString *)downloadContentVersion {
    return _contentVersion;
}

- (void)dealloc {
    [_localizedDescription release];
    [_localizedTitle release];
    [_price release];
    [_priceLocale release];
    [_productIdentifier release];
    [_contentLengths release];
    [_contentVersion release];
    [_subscriptionPeriod release];
    [_subscriptionGroupIdentifier release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* SKPayment & SKMutablePayment                                               */
/* -------------------------------------------------------------------------- */

@implementation SKPayment

@synthesize productIdentifier = _productIdentifier;
@synthesize requestData = _requestData;
@synthesize quantity = _quantity;
@synthesize applicationUsername = _applicationUsername;
@synthesize simulatesAskToBuyInSandbox = _simulatesAskToBuyInSandbox;

+ (instancetype)paymentWithProduct:(SKProduct *)product {
    SKPayment *payment = [[[self alloc] init] autorelease];
    if (payment != nil && product != nil) {
        [payment->_productIdentifier release];
        payment->_productIdentifier = [product.productIdentifier copy];
    }
    return payment;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _productIdentifier = nil;
        _requestData = nil;
        _quantity = 1;
        _applicationUsername = nil;
        _simulatesAskToBuyInSandbox = NO;
    }
    return self;
}

- (void)_copyFieldsFrom:(SKPayment *)other zone:(NSZone *)zone {
    (void)zone;
    [_productIdentifier release];
    _productIdentifier = [other->_productIdentifier copy];
    [_requestData release];
    _requestData = [other->_requestData copy];
    _quantity = other->_quantity;
    [_applicationUsername release];
    _applicationUsername = [other->_applicationUsername copy];
    _simulatesAskToBuyInSandbox = other->_simulatesAskToBuyInSandbox;
}

- (id)copyWithZone:(NSZone *)zone {
    SKPayment *copy = [[SKPayment allocWithZone:zone] init];
    if (copy != nil) {
        [copy _copyFieldsFrom:self zone:zone];
    }
    return copy;
}

- (id)mutableCopyWithZone:(NSZone *)zone {
    SKMutablePayment *copy = [[SKMutablePayment allocWithZone:zone] init];
    if (copy != nil) {
        [copy _copyFieldsFrom:self zone:zone];
    }
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (self == object) {
        return YES;
    }
    if (![object isKindOfClass:[SKPayment class]]) {
        return NO;
    }
    SKPayment *other = (SKPayment *)object;
    if (_quantity != other->_quantity ||
        _simulatesAskToBuyInSandbox != other->_simulatesAskToBuyInSandbox) {
        return NO;
    }
    if (_productIdentifier != other->_productIdentifier &&
        ![_productIdentifier isEqualToString:other->_productIdentifier]) {
        return NO;
    }
    if (_requestData != other->_requestData && ![_requestData isEqualToData:other->_requestData]) {
        return NO;
    }
    if (_applicationUsername != other->_applicationUsername &&
        ![_applicationUsername isEqualToString:other->_applicationUsername]) {
        return NO;
    }
    return YES;
}

- (NSUInteger)hash {
    return [_productIdentifier hash] ^ (NSUInteger)_quantity ^ [_applicationUsername hash];
}

- (void)dealloc {
    [_productIdentifier release];
    [_requestData release];
    [_applicationUsername release];
    [super dealloc];
}

@end

@implementation SKMutablePayment

@dynamic productIdentifier;
@dynamic requestData;
@dynamic quantity;
@dynamic applicationUsername;
@dynamic simulatesAskToBuyInSandbox;

- (void)setProductIdentifier:(nullable NSString *)productIdentifier {
    if (_productIdentifier != productIdentifier) {
        [_productIdentifier release];
        _productIdentifier = [productIdentifier copy];
    }
}

- (void)setRequestData:(nullable NSData *)requestData {
    if (_requestData != requestData) {
        [_requestData release];
        _requestData = [requestData copy];
    }
}

- (void)setQuantity:(NSInteger)quantity {
    _quantity = quantity;
}

- (void)setApplicationUsername:(nullable NSString *)applicationUsername {
    if (_applicationUsername != applicationUsername) {
        [_applicationUsername release];
        _applicationUsername = [applicationUsername copy];
    }
}

- (void)setSimulatesAskToBuyInSandbox:(BOOL)simulatesAskToBuyInSandbox {
    _simulatesAskToBuyInSandbox = simulatesAskToBuyInSandbox;
}

@end

/* -------------------------------------------------------------------------- */
/* SKDownload & SKPaymentTransaction & SKStorefront                           */
/* -------------------------------------------------------------------------- */

@implementation SKDownload

@synthesize state = _state;
@synthesize expectedContentLength = _expectedContentLength;
@synthesize contentIdentifier = _contentIdentifier;
@synthesize contentURL = _contentURL;
@synthesize contentVersion = _contentVersion;
@synthesize error = _error;
@synthesize progress = _progress;
@synthesize timeRemaining = _timeRemaining;
@synthesize transaction = _transaction;

+ (nullable NSURL *)contentURLForProductID:(NSString *)productID {
    (void)productID;
    return nil;
}

+ (void)deleteContentForProductID:(NSString *)productID {
    (void)productID;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _state = SKDownloadStateWaiting;
        _expectedContentLength = 0;
        _contentIdentifier = nil;
        _contentURL = nil;
        _contentVersion = nil;
        _error = nil;
        _progress = 0.0f;
        _timeRemaining = SKDownloadTimeRemainingUnknown;
        _transaction = nil;
    }
    return self;
}

- (NSNumber *)contentLength {
    return [NSNumber numberWithLongLong:_expectedContentLength];
}

- (void)dealloc {
    [_contentIdentifier release];
    [_contentURL release];
    [_contentVersion release];
    [_error release];
    [_transaction release];
    [super dealloc];
}

@end

@implementation SKPaymentTransaction

@synthesize error = _error;
@synthesize originalTransaction = _originalTransaction;
@synthesize payment = _payment;
@synthesize downloads = _downloads;
@synthesize transactionDate = _transactionDate;
@synthesize transactionIdentifier = _transactionIdentifier;
@synthesize transactionState = _transactionState;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _error = nil;
        _originalTransaction = nil;
        _payment = nil;
        _downloads = [[NSArray alloc] init];
        _transactionDate = nil;
        _transactionIdentifier = nil;
        _transactionState = SKPaymentTransactionStatePurchasing;
    }
    return self;
}

- (instancetype)_initWithPayment:(SKPayment *)payment
                           state:(SKPaymentTransactionState)state
                           error:(nullable NSError *)error {
    self = [self init];
    if (self != nil) {
        _payment = [payment copy];
        _transactionState = state;
        _error = [error retain];
        if (state == SKPaymentTransactionStatePurchased ||
            state == SKPaymentTransactionStateRestored) {
            _transactionDate = [[NSDate date] retain];
            _transactionIdentifier = [[[NSUUID UUID] UUIDString] copy];
        }
    }
    return self;
}

- (void)dealloc {
    [_error release];
    [_originalTransaction release];
    [_payment release];
    [_downloads release];
    [_transactionDate release];
    [_transactionIdentifier release];
    [super dealloc];
}

@end

@implementation SKStorefront

@synthesize countryCode = _countryCode;
@synthesize identifier = _identifier;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _countryCode = [@"" copy];
        _identifier = [@"" copy];
    }
    return self;
}

- (void)dealloc {
    [_countryCode release];
    [_identifier release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* SKPaymentQueue                                                             */
/* -------------------------------------------------------------------------- */

@implementation SKPaymentQueue

@synthesize delegate = _delegate;
@synthesize storefront = _storefront;

+ (instancetype)defaultQueue {
    static SKPaymentQueue *sDefaultQueue = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sDefaultQueue = [[SKPaymentQueue alloc] init];
    });
    return sDefaultQueue;
}

+ (BOOL)canMakePayments {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _delegate = nil;
        _storefront = nil;
        _transactions = [[NSMutableArray alloc] init];
        /* Non-retaining observer list matching Apple StoreKit contract. */
        _observers = (void *)CFArrayCreateMutable(kCFAllocatorDefault, 0, NULL);
    }
    return self;
}

- (NSArray<id<SKPaymentTransactionObserver>> *)_snapshotObservers {
    NSMutableArray *snapshot = [NSMutableArray array];
    @synchronized(self) {
        CFMutableArrayRef arr = (CFMutableArrayRef)_observers;
        if (arr != NULL) {
            CFIndex count = CFArrayGetCount(arr);
            for (CFIndex i = 0; i < count; i++) {
                id obs = (id)CFArrayGetValueAtIndex(arr, i);
                if (obs != nil) {
                    [snapshot addObject:obs];
                }
            }
        }
    }
    return snapshot;
}

- (NSArray<id<SKPaymentTransactionObserver>> *)transactionObservers {
    return [[[self _snapshotObservers] copy] autorelease];
}

- (NSArray<SKPaymentTransaction *> *)transactions {
    @synchronized(self) {
        return [[_transactions copy] autorelease];
    }
}

- (void)addTransactionObserver:(id<SKPaymentTransactionObserver>)observer {
    if (observer == nil) {
        return;
    }
    @synchronized(self) {
        CFMutableArrayRef arr = (CFMutableArrayRef)_observers;
        if (arr == NULL) {
            return;
        }
        CFIndex count = CFArrayGetCount(arr);
        for (CFIndex i = 0; i < count; i++) {
            if (CFArrayGetValueAtIndex(arr, i) == (const void *)observer) {
                return;
            }
        }
        CFArrayAppendValue(arr, (const void *)observer);
    }
}

- (void)removeTransactionObserver:(id<SKPaymentTransactionObserver>)observer {
    if (observer == nil) {
        return;
    }
    @synchronized(self) {
        CFMutableArrayRef arr = (CFMutableArrayRef)_observers;
        if (arr == NULL) {
            return;
        }
        CFIndex count = CFArrayGetCount(arr);
        for (CFIndex i = count - 1; i >= 0; i--) {
            if (CFArrayGetValueAtIndex(arr, i) == (const void *)observer) {
                CFArrayRemoveValueAtIndex(arr, i);
            }
        }
    }
}

- (void)addPayment:(SKPayment *)payment {
    if (payment == nil) {
        return;
    }
    /* Offline/privacy-first: fail immediately with SKErrorPaymentNotAllowed
       without any network/store call. */
    NSError *err = [NSError errorWithDomain:SKErrorDomain
                                       code:SKErrorPaymentNotAllowed
                                   userInfo:@{
                                       NSLocalizedDescriptionKey : @"Store backend unavailable",
                                   }];
    SKPaymentTransaction *tx =
        [[SKPaymentTransaction alloc] _initWithPayment:payment
                                                 state:SKPaymentTransactionStateFailed
                                                 error:err];
    @synchronized(self) {
        [_transactions addObject:tx];
    }
    NSArray<SKPaymentTransaction *> *updated = [[NSArray alloc] initWithObjects:tx, nil];
    [tx release];

    NSArray<id<SKPaymentTransactionObserver>> *observers = [[self _snapshotObservers] retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        @autoreleasepool {
            for (id<SKPaymentTransactionObserver> obs in observers) {
                if ([obs respondsToSelector:@selector(paymentQueue:updatedTransactions:)]) {
                    [obs paymentQueue:self updatedTransactions:updated];
                }
            }
            [observers release];
            [updated release];
        }
    });
}

- (void)finishTransaction:(SKPaymentTransaction *)transaction {
    if (transaction == nil) {
        return;
    }
    if (transaction.transactionState == SKPaymentTransactionStatePurchasing) {
        [NSException raise:NSInvalidArgumentException
                    format:@"Cannot finish a purchasing transaction"];
    }
    BOOL removed = NO;
    @synchronized(self) {
        NSUInteger idx = [_transactions indexOfObjectIdenticalTo:transaction];
        if (idx != NSNotFound) {
            [_transactions removeObjectAtIndex:idx];
            removed = YES;
        }
    }
    if (!removed) {
        return;
    }
    NSArray<SKPaymentTransaction *> *removedList =
        [[NSArray alloc] initWithObjects:transaction, nil];
    NSArray<id<SKPaymentTransactionObserver>> *observers = [[self _snapshotObservers] retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        @autoreleasepool {
            for (id<SKPaymentTransactionObserver> obs in observers) {
                if ([obs respondsToSelector:@selector(paymentQueue:removedTransactions:)]) {
                    [obs paymentQueue:self removedTransactions:removedList];
                }
            }
            [observers release];
            [removedList release];
        }
    });
}

- (void)restoreCompletedTransactions {
    [self restoreCompletedTransactionsWithApplicationUsername:nil];
}

- (void)restoreCompletedTransactionsWithApplicationUsername:(nullable NSString *)username {
    (void)username;
    NSArray<id<SKPaymentTransactionObserver>> *observers = [[self _snapshotObservers] retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        @autoreleasepool {
            for (id<SKPaymentTransactionObserver> obs in observers) {
                if ([obs respondsToSelector:@selector(paymentQueueRestoreCompletedTransactionsFinished:)]) {
                    [obs paymentQueueRestoreCompletedTransactionsFinished:self];
                }
            }
            [observers release];
        }
    });
}

- (void)startDownloads:(NSArray<SKDownload *> *)downloads {
    (void)downloads;
}

- (void)pauseDownloads:(NSArray<SKDownload *> *)downloads {
    (void)downloads;
}

- (void)resumeDownloads:(NSArray<SKDownload *> *)downloads {
    (void)downloads;
}

- (void)cancelDownloads:(NSArray<SKDownload *> *)downloads {
    (void)downloads;
}

- (void)dealloc {
    [_storefront release];
    [_transactions release];
    if (_observers != NULL) {
        CFRelease((CFTypeRef)_observers);
        _observers = NULL;
    }
    [super dealloc];
}

@end

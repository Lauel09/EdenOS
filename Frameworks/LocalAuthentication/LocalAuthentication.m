/* SPDX-License-Identifier: MPL-2.0 */
#import <LocalAuthentication/LocalAuthentication.h>
#import <dispatch/dispatch.h>

NSString *const LAErrorDomain = @"com.apple.LocalAuthentication";

const NSTimeInterval LATouchIDAuthenticationMaximumAllowableReuseDuration = 300.0;

static NSError *la_make_error(LAError code, NSString *description) {
    NSDictionary *info = nil;
    if (description != nil) {
        info = [NSDictionary dictionaryWithObject:description forKey:NSLocalizedDescriptionKey];
    }
    return [NSError errorWithDomain:LAErrorDomain code:code userInfo:info];
}

static NSError *la_error_for_policy(BOOL invalidated, BOOL interactionNotAllowed, LAPolicy policy) {
    if (invalidated) {
        return la_make_error(LAErrorInvalidContext, @"Context has been invalidated.");
    }
    switch (policy) {
        case LAPolicyDeviceOwnerAuthenticationWithBiometrics:
        case LAPolicyDeviceOwnerAuthenticationWithBiometricsOrWatch:
            return la_make_error(LAErrorBiometryNotAvailable,
                                 @"Biometry is not available on this device.");
        case LAPolicyDeviceOwnerAuthenticationWithWatch:
            return la_make_error(LAErrorWatchNotAvailable,
                                 @"Companion authentication is not available on this device.");
        case LAPolicyDeviceOwnerAuthentication:
            if (interactionNotAllowed) {
                return la_make_error(LAErrorNotInteractive,
                                     @"Authentication requires user interaction.");
            }
            return la_make_error(LAErrorPasscodeNotSet,
                                 @"Device owner authentication is not configured.");
        default:
            return la_make_error(LAErrorInvalidContext, @"Unsupported authentication policy.");
    }
}

@implementation LAContext

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _invalidated = NO;
        _touchIDAuthenticationAllowableReuseDuration = 0.0;
        _localizedFallbackTitle = nil;
        _localizedCancelTitle = nil;
        _localizedReason = nil;
        _interactionNotAllowed = NO;
        _maxBiometryFailures = nil;
        _credentials = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_localizedFallbackTitle release];
    [_localizedCancelTitle release];
    [_localizedReason release];
    [_maxBiometryFailures release];
    [_credentials release];
    [super dealloc];
}

- (LABiometryType)biometryType {
    return LABiometryTypeNone;
}

- (NSData *)evaluatedPolicyDomainState {
    return nil;
}

- (NSTimeInterval)touchIDAuthenticationAllowableReuseDuration {
    @synchronized(self) {
        return _touchIDAuthenticationAllowableReuseDuration;
    }
}

- (void)setTouchIDAuthenticationAllowableReuseDuration:(NSTimeInterval)duration {
    @synchronized(self) {
        if (duration < 0.0) {
            duration = 0.0;
        } else if (duration > LATouchIDAuthenticationMaximumAllowableReuseDuration) {
            duration = LATouchIDAuthenticationMaximumAllowableReuseDuration;
        }
        _touchIDAuthenticationAllowableReuseDuration = duration;
    }
}

- (NSString *)localizedFallbackTitle {
    @synchronized(self) {
        return [[_localizedFallbackTitle retain] autorelease];
    }
}

- (void)setLocalizedFallbackTitle:(NSString *)localizedFallbackTitle {
    @synchronized(self) {
        if (_localizedFallbackTitle != localizedFallbackTitle) {
            [_localizedFallbackTitle release];
            _localizedFallbackTitle = [localizedFallbackTitle copy];
        }
    }
}

- (NSString *)localizedCancelTitle {
    @synchronized(self) {
        return [[_localizedCancelTitle retain] autorelease];
    }
}

- (void)setLocalizedCancelTitle:(NSString *)localizedCancelTitle {
    @synchronized(self) {
        if (_localizedCancelTitle != localizedCancelTitle) {
            [_localizedCancelTitle release];
            _localizedCancelTitle = [localizedCancelTitle copy];
        }
    }
}

- (NSString *)localizedReason {
    @synchronized(self) {
        return [[_localizedReason retain] autorelease];
    }
}

- (void)setLocalizedReason:(NSString *)localizedReason {
    @synchronized(self) {
        if (_localizedReason != localizedReason) {
            [_localizedReason release];
            _localizedReason = [localizedReason copy];
        }
    }
}

- (BOOL)interactionNotAllowed {
    @synchronized(self) {
        return _interactionNotAllowed;
    }
}

- (void)setInteractionNotAllowed:(BOOL)interactionNotAllowed {
    @synchronized(self) {
        _interactionNotAllowed = interactionNotAllowed;
    }
}

- (NSNumber *)maxBiometryFailures {
    @synchronized(self) {
        return [[_maxBiometryFailures retain] autorelease];
    }
}

- (void)setMaxBiometryFailures:(NSNumber *)maxBiometryFailures {
    @synchronized(self) {
        if (_maxBiometryFailures != maxBiometryFailures) {
            [_maxBiometryFailures release];
            _maxBiometryFailures = [maxBiometryFailures retain];
        }
    }
}

- (void)invalidate {
    @synchronized(self) {
        _invalidated = YES;
        [_credentials removeAllObjects];
    }
}

- (BOOL)setCredential:(NSData *)credential type:(LACredentialType)type {
    @synchronized(self) {
        if (_invalidated) {
            return NO;
        }
        if (type != LACredentialTypeApplicationPassword && type != LACredentialTypeSmartCardPIN) {
            return NO;
        }
        NSNumber *key = [NSNumber numberWithInteger:(NSInteger)type];
        if (credential == nil) {
            [_credentials removeObjectForKey:key];
            return YES;
        }
        NSData *copy = [credential copy];
        if (copy == nil) {
            return NO;
        }
        [_credentials setObject:copy forKey:key];
        [copy release];
        return YES;
    }
}

- (BOOL)isCredentialSet:(LACredentialType)type {
    @synchronized(self) {
        if (_invalidated) {
            return NO;
        }
        NSNumber *key = [NSNumber numberWithInteger:(NSInteger)type];
        return [_credentials objectForKey:key] != nil;
    }
}

- (BOOL)canEvaluatePolicy:(LAPolicy)policy error:(NSError *__autoreleasing *)error {
    BOOL invalidated = NO;
    BOOL interactionNotAllowed = NO;
    @synchronized(self) {
        invalidated = _invalidated;
        interactionNotAllowed = _interactionNotAllowed;
    }
    NSError *err = la_error_for_policy(invalidated, interactionNotAllowed, policy);
    if (error != NULL) {
        *error = err;
    }
    return NO;
}

- (void)evaluatePolicy:(LAPolicy)policy
       localizedReason:(NSString *)localizedReason
                 reply:(void (^)(BOOL success, NSError *error))reply {
    if (localizedReason == nil || [localizedReason length] == 0) {
        [[NSException exceptionWithName:NSInvalidArgumentException
                                 reason:@"localizedReason must not be nil or empty"
                               userInfo:nil] raise];
    }
    if (reply == nil) {
        return;
    }

    BOOL invalidated = NO;
    BOOL interactionNotAllowed = NO;
    @synchronized(self) {
        invalidated = _invalidated;
        interactionNotAllowed = _interactionNotAllowed;
    }

    NSError *err = [la_error_for_policy(invalidated, interactionNotAllowed, policy) retain];
    void (^copiedReply)(BOOL, NSError *) = [reply copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        copiedReply(NO, err);
        [copiedReply release];
        [err release];
    });
}

- (void)evaluateAccessControl:(SecAccessControlRef)accessControl
                    operation:(LAAccessControlOperation)operation
              localizedReason:(NSString *)localizedReason
                        reply:(void (^)(BOOL success, NSError *error))reply {
    (void)accessControl;
    (void)operation;

    if (localizedReason == nil || [localizedReason length] == 0) {
        [[NSException exceptionWithName:NSInvalidArgumentException
                                 reason:@"localizedReason must not be nil or empty"
                               userInfo:nil] raise];
    }
    if (reply == nil) {
        return;
    }

    BOOL invalidated = NO;
    BOOL interactionNotAllowed = NO;
    @synchronized(self) {
        invalidated = _invalidated;
        interactionNotAllowed = _interactionNotAllowed;
    }

    NSError *err = nil;
    if (invalidated) {
        err = [la_make_error(LAErrorInvalidContext, @"Context has been invalidated.") retain];
    } else if (interactionNotAllowed) {
        err = [la_make_error(LAErrorNotInteractive, @"Authentication requires user interaction.")
            retain];
    } else {
        err = [la_make_error(LAErrorBiometryNotAvailable,
                             @"Biometry is not available on this device.") retain];
    }

    void (^copiedReply)(BOOL, NSError *) = [reply copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        copiedReply(NO, err);
        [copiedReply release];
        [err release];
    });
}

@end

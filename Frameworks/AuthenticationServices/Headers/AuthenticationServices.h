/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AUTHENTICATIONSERVICES_H
#define EDEN_AUTHENTICATIONSERVICES_H

#import <Foundation/Foundation.h>

#ifdef __cplusplus
#define AS_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define AS_EXTERN extern __attribute__((visibility("default")))
#endif

#if __has_feature(objc_arc)
#define AS_WEAK_ATTR weak
#else
#define AS_WEAK_ATTR assign
#endif

NS_ASSUME_NONNULL_BEGIN

@class NSWindow;
typedef NSWindow *ASPresentationAnchor;

/* -------------------------------------------------------------------------- */
/* Error Domains & Error Enums                                                */
/* -------------------------------------------------------------------------- */

AS_EXTERN NSString *const ASAuthorizationErrorDomain;
AS_EXTERN NSString *const ASWebAuthenticationSessionErrorDomain;

typedef NS_ENUM(NSInteger, ASAuthorizationError) {
    ASAuthorizationErrorUnknown = 1000,
    ASAuthorizationErrorCanceled = 1001,
    ASAuthorizationErrorInvalidResponse = 1002,
    ASAuthorizationErrorNotHandled = 1003,
    ASAuthorizationErrorFailed = 1004,
    ASAuthorizationErrorNotInteractive = 1005,
    ASAuthorizationErrorMatchedExcludedCredential = 1006,
    ASAuthorizationErrorCredentialImport = 1007,
    ASAuthorizationErrorCredentialExport = 1008,
    ASAuthorizationErrorPreferSignInWithApple = 1009,
    ASAuthorizationErrorDeviceNotConfiguredForPasskeyCreation = 1010,
};

typedef NS_ENUM(NSInteger, ASWebAuthenticationSessionErrorCode) {
    ASWebAuthenticationSessionErrorCodeCanceledLogin = 1,
    ASWebAuthenticationSessionErrorCodePresentationContextNotProvided = 2,
    ASWebAuthenticationSessionErrorCodePresentationContextInvalid = 3,
};

/* -------------------------------------------------------------------------- */
/* Authorization Constants & Types                                            */
/* -------------------------------------------------------------------------- */

typedef NSString *ASAuthorizationScope;
AS_EXTERN ASAuthorizationScope const ASAuthorizationScopeFullName;
AS_EXTERN ASAuthorizationScope const ASAuthorizationScopeEmail;

typedef NSString *ASAuthorizationOpenIDOperation;
AS_EXTERN ASAuthorizationOpenIDOperation const ASAuthorizationOperationImplicit;
AS_EXTERN ASAuthorizationOpenIDOperation const ASAuthorizationOperationLogin;
AS_EXTERN ASAuthorizationOpenIDOperation const ASAuthorizationOperationRefresh;
AS_EXTERN ASAuthorizationOpenIDOperation const ASAuthorizationOperationLogout;

typedef NSString *ASAuthorizationPublicKeyCredentialUserVerificationPreference;
AS_EXTERN ASAuthorizationPublicKeyCredentialUserVerificationPreference const
    ASAuthorizationPublicKeyCredentialUserVerificationPreferencePreferred;
AS_EXTERN ASAuthorizationPublicKeyCredentialUserVerificationPreference const
    ASAuthorizationPublicKeyCredentialUserVerificationPreferenceRequired;
AS_EXTERN ASAuthorizationPublicKeyCredentialUserVerificationPreference const
    ASAuthorizationPublicKeyCredentialUserVerificationPreferenceDiscouraged;

typedef NSString *ASAuthorizationPublicKeyCredentialAttestationKind;
AS_EXTERN ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindNone;
AS_EXTERN ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindDirect;
AS_EXTERN ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindIndirect;
AS_EXTERN ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindEnterprise;

typedef NSString *ASAuthorizationPublicKeyCredentialResidentKeyPreference;
AS_EXTERN ASAuthorizationPublicKeyCredentialResidentKeyPreference const
    ASAuthorizationPublicKeyCredentialResidentKeyPreferenceDiscouraged;
AS_EXTERN ASAuthorizationPublicKeyCredentialResidentKeyPreference const
    ASAuthorizationPublicKeyCredentialResidentKeyPreferencePreferred;
AS_EXTERN ASAuthorizationPublicKeyCredentialResidentKeyPreference const
    ASAuthorizationPublicKeyCredentialResidentKeyPreferenceRequired;

typedef NS_ENUM(NSInteger, ASAuthorizationPublicKeyCredentialAttachment) {
    ASAuthorizationPublicKeyCredentialAttachmentPlatform = 0,
    ASAuthorizationPublicKeyCredentialAttachmentCrossPlatform = 1,
};

typedef NS_ENUM(NSInteger, ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyle) {
    ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyleStandard = 0,
    ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyleConditional = 1,
};

typedef NS_OPTIONS(NSUInteger, ASAuthorizationControllerRequestOptions) {
    ASAuthorizationControllerRequestOptionPreferImmediatelyAvailableCredentials = 1 << 0,
};

/* -------------------------------------------------------------------------- */
/* Core Authorization Protocols & Base Classes                                */
/* -------------------------------------------------------------------------- */

@class ASAuthorization;
@class ASAuthorizationRequest;
@class ASAuthorizationController;

AS_EXTERN
@protocol ASAuthorizationProvider <NSObject>
@end

AS_EXTERN
@protocol ASAuthorizationCredential <NSObject, NSCopying, NSSecureCoding>
@end

AS_EXTERN
@interface ASAuthorization : NSObject {
  @private
    id<ASAuthorizationProvider> _provider;
    id<ASAuthorizationCredential> _credential;
}

@property(nonatomic, readonly, strong) id<ASAuthorizationProvider> provider;
@property(nonatomic, readonly, strong) id<ASAuthorizationCredential> credential;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASAuthorizationRequest : NSObject <NSCopying, NSSecureCoding> {
  @protected
    id<ASAuthorizationProvider> _provider;
}

@property(nonatomic, readonly, strong) id<ASAuthorizationProvider> provider;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASAuthorizationOpenIDRequest : ASAuthorizationRequest {
  @private
    NSArray<ASAuthorizationScope> *_requestedScopes;
    NSString *_state;
    NSString *_nonce;
    ASAuthorizationOpenIDOperation _requestedOperation;
}

@property(nonatomic, copy, nullable) NSArray<ASAuthorizationScope> *requestedScopes;
@property(nonatomic, copy, nullable) NSString *state;
@property(nonatomic, copy, nullable) NSString *nonce;
@property(nonatomic, copy, nullable) ASAuthorizationOpenIDOperation requestedOperation;

@end

/* -------------------------------------------------------------------------- */
/* ASAuthorizationController                                                  */
/* -------------------------------------------------------------------------- */

AS_EXTERN
@protocol ASAuthorizationControllerDelegate <NSObject>
@optional
- (void)authorizationController:(ASAuthorizationController *)controller
    didCompleteWithAuthorization:(ASAuthorization *)authorization;
- (void)authorizationController:(ASAuthorizationController *)controller
           didCompleteWithError:(NSError *)error;
@end

AS_EXTERN
@protocol ASAuthorizationControllerPresentationContextProviding <NSObject>
@required
- (ASPresentationAnchor)presentationAnchorForAuthorizationController:
    (ASAuthorizationController *)controller;
@end

AS_EXTERN
@interface ASAuthorizationController : NSObject {
  @private
    NSArray<ASAuthorizationRequest *> *_authorizationRequests;
    id<ASAuthorizationControllerDelegate> _delegate;
    id<ASAuthorizationControllerPresentationContextProviding> _presentationContextProvider;
    BOOL _inProgress;
    BOOL _canceled;
}

@property(nonatomic, readonly, strong) NSArray<ASAuthorizationRequest *> *authorizationRequests;
@property(nonatomic, AS_WEAK_ATTR, nullable) id<ASAuthorizationControllerDelegate> delegate;
@property(nonatomic, AS_WEAK_ATTR, nullable)
    id<ASAuthorizationControllerPresentationContextProviding>
        presentationContextProvider;

- (instancetype)initWithAuthorizationRequests:
    (NSArray<ASAuthorizationRequest *> *)authorizationRequests NS_DESIGNATED_INITIALIZER;
- (void)performRequests;
- (void)performRequestsWithOptions:(ASAuthorizationControllerRequestOptions)options;
- (void)cancel;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

/* -------------------------------------------------------------------------- */
/* Single Sign-On (SSO)                                                       */
/* -------------------------------------------------------------------------- */

@class ASAuthorizationSingleSignOnRequest;

AS_EXTERN
@interface ASAuthorizationSingleSignOnProvider : NSObject <ASAuthorizationProvider> {
  @private
    NSURL *_url;
}

+ (instancetype)authorizationProviderWithIdentityProviderURL:(NSURL *)url;
- (ASAuthorizationSingleSignOnRequest *)createRequest;

@property(nonatomic, readonly) NSURL *url;
@property(nonatomic, readonly, assign) BOOL canPerformAuthorization;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASAuthorizationSingleSignOnRequest : ASAuthorizationOpenIDRequest {
  @private
    NSArray<NSURLQueryItem *> *_authorizationOptions;
    BOOL _userInterfaceEnabled;
}

@property(nonatomic, copy, nullable) NSArray<NSURLQueryItem *> *authorizationOptions;
@property(nonatomic, getter=isUserInterfaceEnabled) BOOL userInterfaceEnabled;

@end

AS_EXTERN
@interface ASAuthorizationSingleSignOnCredential : NSObject <ASAuthorizationCredential> {
  @private
    NSString *_state;
    NSData *_accessToken;
    NSData *_identityToken;
    NSArray<ASAuthorizationScope> *_authorizedScopes;
    NSHTTPURLResponse *_authenticatedResponse;
    NSArray *_privateKeys;
}

@property(nonatomic, readonly, copy, nullable) NSString *state;
@property(nonatomic, readonly, copy, nullable) NSData *accessToken;
@property(nonatomic, readonly, copy, nullable) NSData *identityToken;
@property(nonatomic, readonly, copy) NSArray<ASAuthorizationScope> *authorizedScopes;
@property(nonatomic, copy, readonly, nullable) NSHTTPURLResponse *authenticatedResponse;
@property(nonatomic, readonly) NSArray *privateKeys;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

/* -------------------------------------------------------------------------- */
/* Platform Public Key Credentials (WebAuthn / Passkeys)                      */
/* -------------------------------------------------------------------------- */

@protocol ASPublicKeyCredential <ASAuthorizationCredential>
@property(nonatomic, readonly, copy) NSData *rawClientDataJSON;
@property(nonatomic, readonly, copy) NSData *credentialID;
@end

@protocol ASAuthorizationPublicKeyCredentialDescriptor <NSObject, NSSecureCoding, NSCopying>
@property(nonatomic, copy) NSData *credentialID;
@end

@protocol ASAuthorizationPublicKeyCredentialAssertion <ASPublicKeyCredential>
@property(nonatomic, readonly, copy) NSData *rawAuthenticatorData;
@property(nonatomic, readonly, copy) NSData *userID;
@property(nonatomic, readonly, copy) NSData *signature;
@end

@protocol ASAuthorizationPublicKeyCredentialAssertionRequest <NSObject, NSSecureCoding, NSCopying>
@property(nonatomic, copy) NSData *challenge;
@property(nonatomic, copy) NSString *relyingPartyIdentifier;
@property(nonatomic, copy, nullable)
    NSArray<id<ASAuthorizationPublicKeyCredentialDescriptor>> *allowedCredentials;
@property(nonatomic)
    ASAuthorizationPublicKeyCredentialUserVerificationPreference userVerificationPreference;
@end

@protocol ASAuthorizationPublicKeyCredentialRegistration <ASPublicKeyCredential>
@property(nonatomic, readonly, nullable, copy) NSData *rawAttestationObject;
@end

@protocol ASAuthorizationPublicKeyCredentialRegistrationRequest <NSObject, NSSecureCoding, NSCopying>
@property(nonatomic, readonly, copy) NSString *relyingPartyIdentifier;
@property(nonatomic, copy) NSData *userID;
@property(nonatomic, copy) NSString *name;
@property(nonatomic, nullable, copy) NSString *displayName;
@property(nonatomic, copy) NSData *challenge;
@property(nonatomic)
    ASAuthorizationPublicKeyCredentialUserVerificationPreference userVerificationPreference;
@property(nonatomic) ASAuthorizationPublicKeyCredentialAttestationKind attestationPreference;
@end

AS_EXTERN
@interface ASAuthorizationPlatformPublicKeyCredentialDescriptor
    : NSObject <ASAuthorizationPublicKeyCredentialDescriptor> {
  @private
    NSData *_credentialID;
}

- (instancetype)initWithCredentialID:(NSData *)credentialID NS_DESIGNATED_INITIALIZER;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

@class ASAuthorizationPlatformPublicKeyCredentialAssertionRequest;
@class ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest;

AS_EXTERN
@interface ASAuthorizationPlatformPublicKeyCredentialProvider : NSObject <ASAuthorizationProvider> {
  @private
    NSString *_relyingPartyIdentifier;
}

- (instancetype)initWithRelyingPartyIdentifier:(NSString *)relyingPartyIdentifier
    NS_DESIGNATED_INITIALIZER;
- (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest *)
    createCredentialRegistrationRequestWithChallenge:(NSData *)challenge
                                                name:(NSString *)name
                                              userID:(NSData *)userID;
- (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest *)
    createCredentialRegistrationRequestWithChallenge:(NSData *)challenge
                                                name:(NSString *)name
                                              userID:(NSData *)userID
                                        requestStyle:
                                            (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyle)
                                                requestStyle;
- (ASAuthorizationPlatformPublicKeyCredentialAssertionRequest *)
    createCredentialAssertionRequestWithChallenge:(NSData *)challenge;

@property(nonatomic, readonly, copy) NSString *relyingPartyIdentifier;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASAuthorizationPlatformPublicKeyCredentialAssertion
    : NSObject <ASAuthorizationPublicKeyCredentialAssertion> {
  @private
    NSData *_rawClientDataJSON;
    NSData *_credentialID;
    NSData *_rawAuthenticatorData;
    NSData *_userID;
    NSData *_signature;
    ASAuthorizationPublicKeyCredentialAttachment _attachment;
}

@property(nonatomic, readonly) ASAuthorizationPublicKeyCredentialAttachment attachment;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASAuthorizationPlatformPublicKeyCredentialAssertionRequest
    : ASAuthorizationRequest <ASAuthorizationPublicKeyCredentialAssertionRequest> {
  @private
    NSData *_challenge;
    NSString *_relyingPartyIdentifier;
    NSArray<ASAuthorizationPlatformPublicKeyCredentialDescriptor *> *_allowedCredentials;
    ASAuthorizationPublicKeyCredentialUserVerificationPreference _userVerificationPreference;
}

@property(nonatomic, copy, nullable)
    NSArray<ASAuthorizationPlatformPublicKeyCredentialDescriptor *> *allowedCredentials;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASAuthorizationPlatformPublicKeyCredentialRegistration
    : NSObject <ASAuthorizationPublicKeyCredentialRegistration> {
  @private
    NSData *_rawClientDataJSON;
    NSData *_credentialID;
    NSData *_rawAttestationObject;
    ASAuthorizationPublicKeyCredentialAttachment _attachment;
}

@property(nonatomic, readonly) ASAuthorizationPublicKeyCredentialAttachment attachment;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest
    : ASAuthorizationRequest <ASAuthorizationPublicKeyCredentialRegistrationRequest> {
  @private
    NSString *_relyingPartyIdentifier;
    NSData *_userID;
    NSString *_name;
    NSString *_displayName;
    NSData *_challenge;
    ASAuthorizationPublicKeyCredentialUserVerificationPreference _userVerificationPreference;
    ASAuthorizationPublicKeyCredentialAttestationKind _attestationPreference;
    ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyle _requestStyle;
}

@property(nonatomic)
    ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyle requestStyle;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

/* -------------------------------------------------------------------------- */
/* Web Authentication Session                                                 */
/* -------------------------------------------------------------------------- */

@class ASWebAuthenticationSession;
@class ASWebAuthenticationSessionCallback;
@class ASWebAuthenticationSessionRequest;

typedef void (^ASWebAuthenticationSessionCompletionHandler)(NSURL *_Nullable callbackURL,
                                                            NSError *_Nullable error);

@protocol ASWebAuthenticationPresentationContextProviding <NSObject>
- (ASPresentationAnchor)presentationAnchorForWebAuthenticationSession:
    (ASWebAuthenticationSession *)session;
@end

AS_EXTERN
@interface ASWebAuthenticationSessionCallback : NSObject {
  @private
    NSString *_customScheme;
    NSString *_httpsHost;
    NSString *_httpsPath;
}

+ (instancetype)callbackWithCustomScheme:(NSString *)customScheme;
+ (instancetype)callbackWithHTTPSHost:(NSString *)host path:(NSString *)path;
- (BOOL)matchesURL:(NSURL *)url;

- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;

@end

AS_EXTERN
@interface ASWebAuthenticationSession : NSObject {
  @private
    NSURL *_url;
    NSString *_callbackURLScheme;
    ASWebAuthenticationSessionCallback *_callback;
    ASWebAuthenticationSessionCompletionHandler _completionHandler;
    id<ASWebAuthenticationPresentationContextProviding> _presentationContextProvider;
    BOOL _prefersEphemeralWebBrowserSession;
    NSDictionary *_additionalHeaderFields;
    BOOL _started;
    BOOL _canceled;
}

- (instancetype)initWithURL:(NSURL *)URL
          callbackURLScheme:(nullable NSString *)callbackURLScheme
          completionHandler:(ASWebAuthenticationSessionCompletionHandler)completionHandler;
- (instancetype)initWithURL:(NSURL *)URL
                   callback:(ASWebAuthenticationSessionCallback *)callback
          completionHandler:(ASWebAuthenticationSessionCompletionHandler)completionHandler;

@property(nonatomic, AS_WEAK_ATTR, nullable)
    id<ASWebAuthenticationPresentationContextProviding>
        presentationContextProvider;
@property(nonatomic) BOOL prefersEphemeralWebBrowserSession;
@property(nonatomic, nullable, copy) NSDictionary *additionalHeaderFields;
@property(nonatomic, readonly) BOOL canStart;

- (BOOL)start;
- (void)cancel;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@end

AS_EXTERN
@protocol ASWebAuthenticationSessionRequestDelegate <NSObject>
@optional
- (void)authenticationSessionRequest:(ASWebAuthenticationSessionRequest *)authenticationSessionRequest
          didCompleteWithCallbackURL:(NSURL *)callbackURL;
- (void)authenticationSessionRequest:(ASWebAuthenticationSessionRequest *)authenticationSessionRequest
                  didCancelWithError:(NSError *)error;
@end

AS_EXTERN
@interface ASWebAuthenticationSessionRequest : NSObject <NSSecureCoding, NSCopying> {
  @private
    NSUUID *_uuid;
    NSURL *_url;
    NSString *_callbackURLScheme;
    BOOL _shouldUseEphemeralSession;
    id<ASWebAuthenticationSessionRequestDelegate> _delegate;
    NSDictionary *_additionalHeaderFields;
    ASWebAuthenticationSessionCallback *_callback;
}

@property(readonly, nonatomic) NSUUID *UUID;
@property(readonly, nonatomic) NSURL *URL;
@property(nullable, readonly, nonatomic, copy) NSString *callbackURLScheme;
@property(readonly, nonatomic) BOOL shouldUseEphemeralSession;
@property(nullable, nonatomic, AS_WEAK_ATTR)
    id<ASWebAuthenticationSessionRequestDelegate>
        delegate;
@property(nonatomic, nullable, readonly)
    NSDictionary *additionalHeaderFields;
@property(nonatomic, nullable, readonly) ASWebAuthenticationSessionCallback *callback;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;
- (void)cancelWithError:(NSError *)error;
- (void)completeWithCallbackURL:(NSURL *)url;

@end

AS_EXTERN
@protocol ASWebAuthenticationSessionWebBrowserSessionHandling
- (void)beginHandlingWebAuthenticationSessionRequest:(ASWebAuthenticationSessionRequest *)request;
- (void)cancelWebAuthenticationSessionRequest:(ASWebAuthenticationSessionRequest *)request;
@end

AS_EXTERN
@interface ASWebAuthenticationSessionWebBrowserSessionManager : NSObject {
  @private
    id<ASWebAuthenticationSessionWebBrowserSessionHandling> _sessionHandler;
    BOOL _wasLaunchedByAuthenticationServices;
}

@property(class, readonly, nonatomic)
    ASWebAuthenticationSessionWebBrowserSessionManager *sharedManager;
@property(nonatomic, strong, nullable)
    id<ASWebAuthenticationSessionWebBrowserSessionHandling>
        sessionHandler;
@property(nonatomic, readonly) BOOL wasLaunchedByAuthenticationServices;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_AUTHENTICATIONSERVICES_H */

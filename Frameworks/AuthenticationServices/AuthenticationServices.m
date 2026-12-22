/* SPDX-License-Identifier: MPL-2.0 */
#import "AuthenticationServices.h"
#include <dispatch/dispatch.h>

/* -------------------------------------------------------------------------- */
/* Exported String Constants                                                  */
/* -------------------------------------------------------------------------- */

NSString *const ASAuthorizationErrorDomain =
    @"com.apple.AuthenticationServices.AuthorizationError";
NSString *const ASWebAuthenticationSessionErrorDomain =
    @"com.apple.AuthenticationServices.WebAuthenticationSession";

ASAuthorizationScope const ASAuthorizationScopeFullName = @"full_name";
ASAuthorizationScope const ASAuthorizationScopeEmail = @"email";

ASAuthorizationOpenIDOperation const ASAuthorizationOperationImplicit = @"implicit";
ASAuthorizationOpenIDOperation const ASAuthorizationOperationLogin = @"login";
ASAuthorizationOpenIDOperation const ASAuthorizationOperationRefresh = @"refresh";
ASAuthorizationOpenIDOperation const ASAuthorizationOperationLogout = @"logout";

ASAuthorizationPublicKeyCredentialUserVerificationPreference const
    ASAuthorizationPublicKeyCredentialUserVerificationPreferencePreferred = @"preferred";
ASAuthorizationPublicKeyCredentialUserVerificationPreference const
    ASAuthorizationPublicKeyCredentialUserVerificationPreferenceRequired = @"required";
ASAuthorizationPublicKeyCredentialUserVerificationPreference const
    ASAuthorizationPublicKeyCredentialUserVerificationPreferenceDiscouraged = @"discouraged";

ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindNone = @"none";
ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindDirect = @"direct";
ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindIndirect = @"indirect";
ASAuthorizationPublicKeyCredentialAttestationKind const
    ASAuthorizationPublicKeyCredentialAttestationKindEnterprise = @"enterprise";

ASAuthorizationPublicKeyCredentialResidentKeyPreference const
    ASAuthorizationPublicKeyCredentialResidentKeyPreferenceDiscouraged = @"discouraged";
ASAuthorizationPublicKeyCredentialResidentKeyPreference const
    ASAuthorizationPublicKeyCredentialResidentKeyPreferencePreferred = @"preferred";
ASAuthorizationPublicKeyCredentialResidentKeyPreference const
    ASAuthorizationPublicKeyCredentialResidentKeyPreferenceRequired = @"required";

/* -------------------------------------------------------------------------- */
/* Internal Initializers                                                      */
/* -------------------------------------------------------------------------- */

@interface ASAuthorizationRequest (EdenInternal)
- (instancetype)_initWithProvider:(id<ASAuthorizationProvider>)provider;
@end

@interface ASAuthorizationSingleSignOnRequest (EdenInternal)
- (instancetype)_initWithSSOProvider:(ASAuthorizationSingleSignOnProvider *)provider;
@end

@interface ASAuthorizationPlatformPublicKeyCredentialAssertionRequest (EdenInternal)
- (instancetype)_initWithProvider:(ASAuthorizationPlatformPublicKeyCredentialProvider *)provider
                        challenge:(NSData *)challenge
           relyingPartyIdentifier:(NSString *)rpID;
@end

@interface ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest (EdenInternal)
- (instancetype)_initWithProvider:(ASAuthorizationPlatformPublicKeyCredentialProvider *)provider
                        challenge:(NSData *)challenge
                             name:(NSString *)name
                           userID:(NSData *)userID
           relyingPartyIdentifier:(NSString *)rpID
                     requestStyle:
                         (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyle)style;
@end

/* -------------------------------------------------------------------------- */
/* ASAuthorization                                                            */
/* -------------------------------------------------------------------------- */

@implementation ASAuthorization

@synthesize provider = _provider;
@synthesize credential = _credential;

- (instancetype)_initWithProvider:(id<ASAuthorizationProvider>)provider
                       credential:(id<ASAuthorizationCredential>)credential {
    self = [super init];
    if (self != nil) {
        _provider = [provider retain];
        _credential = [credential retain];
    }
    return self;
}

- (void)dealloc {
    [_provider release];
    [_credential release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* ASAuthorizationRequest                                                     */
/* -------------------------------------------------------------------------- */

@implementation ASAuthorizationRequest

@synthesize provider = _provider;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initWithProvider:(id<ASAuthorizationProvider>)provider {
    self = [super init];
    if (self != nil) {
        _provider = [provider retain];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self _initWithProvider:nil];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [[[self class] alloc] _initWithProvider:_provider];
}

- (void)dealloc {
    [_provider release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* ASAuthorizationOpenIDRequest                                               */
/* -------------------------------------------------------------------------- */

@implementation ASAuthorizationOpenIDRequest

@synthesize requestedScopes = _requestedScopes;
@synthesize state = _state;
@synthesize nonce = _nonce;
@synthesize requestedOperation = _requestedOperation;

- (id)copyWithZone:(NSZone *)zone {
    ASAuthorizationOpenIDRequest *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy.requestedScopes = _requestedScopes;
        copy.state = _state;
        copy.nonce = _nonce;
        copy.requestedOperation = _requestedOperation;
    }
    return copy;
}

- (void)dealloc {
    [_requestedScopes release];
    [_state release];
    [_nonce release];
    [_requestedOperation release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* ASAuthorizationController                                                  */
/* -------------------------------------------------------------------------- */

@implementation ASAuthorizationController

@synthesize authorizationRequests = _authorizationRequests;
@synthesize delegate = _delegate;
@synthesize presentationContextProvider = _presentationContextProvider;

- (instancetype)initWithAuthorizationRequests:
    (NSArray<ASAuthorizationRequest *> *)authorizationRequests {
    self = [super init];
    if (self != nil) {
        _authorizationRequests =
            authorizationRequests != nil ? [authorizationRequests copy] : [[NSArray alloc] init];
        _delegate = nil;
        _presentationContextProvider = nil;
        _inProgress = NO;
        _canceled = NO;
    }
    return self;
}

- (void)dealloc {
    [_authorizationRequests release];
    [super dealloc];
}

- (void)_finishWithErrorCode:(ASAuthorizationError)code {
    id<ASAuthorizationControllerDelegate> del = _delegate;
    _inProgress = NO;
    if (del != nil &&
        [del respondsToSelector:@selector(authorizationController:didCompleteWithError:)]) {
        NSError *err = [NSError errorWithDomain:ASAuthorizationErrorDomain code:code userInfo:nil];
        [del authorizationController:self didCompleteWithError:err];
    }
}

- (void)performRequests {
    [self performRequestsWithOptions:0];
}

- (void)performRequestsWithOptions:(ASAuthorizationControllerRequestOptions)options {
    (void)options;
    if (_canceled) {
        return;
    }
    _inProgress = YES;
    /* Offline-first: no cloud or hardware credential provider is enrolled. */
    [self _finishWithErrorCode:ASAuthorizationErrorNotHandled];
}

- (void)cancel {
    if (_canceled) {
        return;
    }
    _canceled = YES;
    if (_inProgress) {
        [self _finishWithErrorCode:ASAuthorizationErrorCanceled];
    }
}

@end

/* -------------------------------------------------------------------------- */
/* ASAuthorizationSingleSignOnProvider / Request / Credential                 */
/* -------------------------------------------------------------------------- */

@implementation ASAuthorizationSingleSignOnProvider

@synthesize url = _url;

- (instancetype)_initWithURL:(NSURL *)url {
    self = [super init];
    if (self != nil) {
        _url = [url copy];
    }
    return self;
}

+ (instancetype)authorizationProviderWithIdentityProviderURL:(NSURL *)url {
    return [[[self alloc] _initWithURL:url] autorelease];
}

- (ASAuthorizationSingleSignOnRequest *)createRequest {
    ASAuthorizationSingleSignOnProvider *reqProvider =
        [ASAuthorizationSingleSignOnProvider authorizationProviderWithIdentityProviderURL:_url];
    return [[[ASAuthorizationSingleSignOnRequest alloc] _initWithSSOProvider:reqProvider]
        autorelease];
}

- (BOOL)canPerformAuthorization {
    /* No MDM/SSO extension is configured on this system. */
    return NO;
}

- (void)dealloc {
    [_url release];
    [super dealloc];
}

@end

@implementation ASAuthorizationSingleSignOnRequest

@synthesize authorizationOptions = _authorizationOptions;
@synthesize userInterfaceEnabled = _userInterfaceEnabled;

- (instancetype)_initWithSSOProvider:(ASAuthorizationSingleSignOnProvider *)provider {
    self = [super _initWithProvider:provider];
    if (self != nil) {
        _authorizationOptions = nil;
        _userInterfaceEnabled = YES;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    ASAuthorizationSingleSignOnRequest *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy.authorizationOptions = _authorizationOptions;
        copy.userInterfaceEnabled = _userInterfaceEnabled;
    }
    return copy;
}

- (void)dealloc {
    [_authorizationOptions release];
    [super dealloc];
}

@end

@implementation ASAuthorizationSingleSignOnCredential

@synthesize state = _state;
@synthesize accessToken = _accessToken;
@synthesize identityToken = _identityToken;
@synthesize authorizedScopes = _authorizedScopes;
@synthesize authenticatedResponse = _authenticatedResponse;
@synthesize privateKeys = _privateKeys;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initEmpty {
    self = [super init];
    if (self != nil) {
        _authorizedScopes = [[NSArray alloc] init];
        _privateKeys = [[NSArray alloc] init];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self _initEmpty];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (void)dealloc {
    [_state release];
    [_accessToken release];
    [_identityToken release];
    [_authorizedScopes release];
    [_authenticatedResponse release];
    [_privateKeys release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* Platform Public Key Credentials                                            */
/* -------------------------------------------------------------------------- */

@implementation ASAuthorizationPlatformPublicKeyCredentialDescriptor

@synthesize credentialID = _credentialID;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithCredentialID:(NSData *)credentialID {
    self = [super init];
    if (self != nil) {
        _credentialID = [credentialID copy];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSData *cid = [coder decodeObjectOfClass:[NSData class] forKey:@"credentialID"];
    return [self initWithCredentialID:cid != nil ? cid : [NSData data]];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_credentialID != nil) {
        [coder encodeObject:_credentialID forKey:@"credentialID"];
    }
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [[ASAuthorizationPlatformPublicKeyCredentialDescriptor alloc]
        initWithCredentialID:_credentialID];
}

- (void)dealloc {
    [_credentialID release];
    [super dealloc];
}

@end

@implementation ASAuthorizationPlatformPublicKeyCredentialProvider

@synthesize relyingPartyIdentifier = _relyingPartyIdentifier;

- (instancetype)initWithRelyingPartyIdentifier:(NSString *)relyingPartyIdentifier {
    self = [super init];
    if (self != nil) {
        _relyingPartyIdentifier = [relyingPartyIdentifier copy];
    }
    return self;
}

- (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest *)
    createCredentialRegistrationRequestWithChallenge:(NSData *)challenge
                                                name:(NSString *)name
                                              userID:(NSData *)userID {
    return [self
        createCredentialRegistrationRequestWithChallenge:challenge
                                                    name:name
                                                  userID:userID
                                            requestStyle:
                                                ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyleStandard];
}

- (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest *)
    createCredentialRegistrationRequestWithChallenge:(NSData *)challenge
                                                name:(NSString *)name
                                              userID:(NSData *)userID
                                        requestStyle:
                                            (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyle)
                                                requestStyle {
    return [[[ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest alloc]
              _initWithProvider:self
                      challenge:challenge
                           name:name
                         userID:userID
         relyingPartyIdentifier:_relyingPartyIdentifier
                   requestStyle:requestStyle] autorelease];
}

- (ASAuthorizationPlatformPublicKeyCredentialAssertionRequest *)
    createCredentialAssertionRequestWithChallenge:(NSData *)challenge {
    return [[[ASAuthorizationPlatformPublicKeyCredentialAssertionRequest alloc]
              _initWithProvider:self
                      challenge:challenge
         relyingPartyIdentifier:_relyingPartyIdentifier] autorelease];
}

- (void)dealloc {
    [_relyingPartyIdentifier release];
    [super dealloc];
}

@end

@implementation ASAuthorizationPlatformPublicKeyCredentialAssertion

@synthesize rawClientDataJSON = _rawClientDataJSON;
@synthesize credentialID = _credentialID;
@synthesize rawAuthenticatorData = _rawAuthenticatorData;
@synthesize userID = _userID;
@synthesize signature = _signature;
@synthesize attachment = _attachment;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    self = [super init];
    if (self != nil) {
        _rawClientDataJSON = [[NSData alloc] init];
        _credentialID = [[NSData alloc] init];
        _rawAuthenticatorData = [[NSData alloc] init];
        _userID = [[NSData alloc] init];
        _signature = [[NSData alloc] init];
        _attachment = ASAuthorizationPublicKeyCredentialAttachmentPlatform;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (void)dealloc {
    [_rawClientDataJSON release];
    [_credentialID release];
    [_rawAuthenticatorData release];
    [_userID release];
    [_signature release];
    [super dealloc];
}

@end

@implementation ASAuthorizationPlatformPublicKeyCredentialAssertionRequest

@synthesize challenge = _challenge;
@synthesize relyingPartyIdentifier = _relyingPartyIdentifier;
@synthesize allowedCredentials = _allowedCredentials;
@synthesize userVerificationPreference = _userVerificationPreference;

- (instancetype)_initWithProvider:(ASAuthorizationPlatformPublicKeyCredentialProvider *)provider
                        challenge:(NSData *)challenge
           relyingPartyIdentifier:(NSString *)rpID {
    self = [super _initWithProvider:provider];
    if (self != nil) {
        _challenge = [challenge copy];
        _relyingPartyIdentifier = [rpID copy];
        _allowedCredentials = nil;
        _userVerificationPreference =
            [ASAuthorizationPublicKeyCredentialUserVerificationPreferencePreferred copy];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    ASAuthorizationPlatformPublicKeyCredentialAssertionRequest *copy =
        [[ASAuthorizationPlatformPublicKeyCredentialAssertionRequest alloc]
                  _initWithProvider:(ASAuthorizationPlatformPublicKeyCredentialProvider *)_provider
                          challenge:_challenge
             relyingPartyIdentifier:_relyingPartyIdentifier];
    if (copy != nil) {
        copy.allowedCredentials = _allowedCredentials;
        copy.userVerificationPreference = _userVerificationPreference;
    }
    return copy;
}

- (void)dealloc {
    [_challenge release];
    [_relyingPartyIdentifier release];
    [_allowedCredentials release];
    [_userVerificationPreference release];
    [super dealloc];
}

@end

@implementation ASAuthorizationPlatformPublicKeyCredentialRegistration

@synthesize rawClientDataJSON = _rawClientDataJSON;
@synthesize credentialID = _credentialID;
@synthesize rawAttestationObject = _rawAttestationObject;
@synthesize attachment = _attachment;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    self = [super init];
    if (self != nil) {
        _rawClientDataJSON = [[NSData alloc] init];
        _credentialID = [[NSData alloc] init];
        _rawAttestationObject = nil;
        _attachment = ASAuthorizationPublicKeyCredentialAttachmentPlatform;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [self retain];
}

- (void)dealloc {
    [_rawClientDataJSON release];
    [_credentialID release];
    [_rawAttestationObject release];
    [super dealloc];
}

@end

@implementation ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest

@synthesize relyingPartyIdentifier = _relyingPartyIdentifier;
@synthesize userID = _userID;
@synthesize name = _name;
@synthesize displayName = _displayName;
@synthesize challenge = _challenge;
@synthesize userVerificationPreference = _userVerificationPreference;
@synthesize attestationPreference = _attestationPreference;
@synthesize requestStyle = _requestStyle;

- (instancetype)_initWithProvider:(ASAuthorizationPlatformPublicKeyCredentialProvider *)provider
                        challenge:(NSData *)challenge
                             name:(NSString *)name
                           userID:(NSData *)userID
           relyingPartyIdentifier:(NSString *)rpID
                     requestStyle:
                         (ASAuthorizationPlatformPublicKeyCredentialRegistrationRequestStyle)style {
    self = [super _initWithProvider:provider];
    if (self != nil) {
        _relyingPartyIdentifier = [rpID copy];
        _challenge = [challenge copy];
        _name = [name copy];
        _displayName = [@"" copy];
        _userID = [userID copy];
        _userVerificationPreference =
            [ASAuthorizationPublicKeyCredentialUserVerificationPreferencePreferred copy];
        _attestationPreference = [ASAuthorizationPublicKeyCredentialAttestationKindNone copy];
        _requestStyle = style;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest *copy =
        [[ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest alloc]
                  _initWithProvider:(ASAuthorizationPlatformPublicKeyCredentialProvider *)_provider
                          challenge:_challenge
                               name:_name
                             userID:_userID
             relyingPartyIdentifier:_relyingPartyIdentifier
                       requestStyle:_requestStyle];
    if (copy != nil) {
        copy.displayName = _displayName;
        copy.userVerificationPreference = _userVerificationPreference;
        copy.attestationPreference = _attestationPreference;
    }
    return copy;
}

- (void)dealloc {
    [_relyingPartyIdentifier release];
    [_userID release];
    [_name release];
    [_displayName release];
    [_challenge release];
    [_userVerificationPreference release];
    [_attestationPreference release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* Web Authentication Session                                                 */
/* -------------------------------------------------------------------------- */

@implementation ASWebAuthenticationSessionCallback

- (instancetype)_initWithCustomScheme:(NSString *)scheme {
    self = [super init];
    if (self != nil) {
        _customScheme = [scheme copy];
        _httpsHost = nil;
        _httpsPath = nil;
    }
    return self;
}

- (instancetype)_initWithHTTPSHost:(NSString *)host path:(NSString *)path {
    self = [super init];
    if (self != nil) {
        _customScheme = nil;
        _httpsHost = [host copy];
        _httpsPath = [path copy];
    }
    return self;
}

+ (instancetype)callbackWithCustomScheme:(NSString *)customScheme {
    return [[[self alloc] _initWithCustomScheme:customScheme] autorelease];
}

+ (instancetype)callbackWithHTTPSHost:(NSString *)host path:(NSString *)path {
    return [[[self alloc] _initWithHTTPSHost:host path:path] autorelease];
}

- (BOOL)matchesURL:(NSURL *)url {
    if (url == nil) {
        return NO;
    }
    if (_customScheme != nil) {
        NSString *scheme = [url scheme];
        return scheme != nil && [scheme caseInsensitiveCompare:_customScheme] == NSOrderedSame;
    }
    if (_httpsHost != nil) {
        NSString *host = [url host];
        NSString *path = [url path];
        if (host == nil || [host caseInsensitiveCompare:_httpsHost] != NSOrderedSame) {
            return NO;
        }
        if (_httpsPath == nil || [_httpsPath length] == 0) {
            return YES;
        }
        return path != nil && [path isEqualToString:_httpsPath];
    }
    return NO;
}

- (void)dealloc {
    [_customScheme release];
    [_httpsHost release];
    [_httpsPath release];
    [super dealloc];
}

@end

@implementation ASWebAuthenticationSession

@synthesize presentationContextProvider = _presentationContextProvider;
@synthesize prefersEphemeralWebBrowserSession = _prefersEphemeralWebBrowserSession;
@synthesize additionalHeaderFields = _additionalHeaderFields;

- (instancetype)initWithURL:(NSURL *)URL
          callbackURLScheme:(nullable NSString *)callbackURLScheme
          completionHandler:(ASWebAuthenticationSessionCompletionHandler)completionHandler {
    ASWebAuthenticationSessionCallback *cb =
        callbackURLScheme != nil
            ? [ASWebAuthenticationSessionCallback callbackWithCustomScheme:callbackURLScheme]
            : nil;
    self = [self initWithURL:URL callback:cb completionHandler:completionHandler];
    if (self != nil) {
        _callbackURLScheme = [callbackURLScheme copy];
    }
    return self;
}

- (instancetype)initWithURL:(NSURL *)URL
                   callback:(ASWebAuthenticationSessionCallback *)callback
          completionHandler:(ASWebAuthenticationSessionCompletionHandler)completionHandler {
    self = [super init];
    if (self != nil) {
        _url = [URL copy];
        _callbackURLScheme = nil;
        _callback = [callback retain];
        _completionHandler = [completionHandler copy];
        _presentationContextProvider = nil;
        _prefersEphemeralWebBrowserSession = NO;
        _additionalHeaderFields = nil;
        _started = NO;
        _canceled = NO;
    }
    return self;
}

- (void)dealloc {
    [_url release];
    [_callbackURLScheme release];
    [_callback release];
    [_completionHandler release];
    [_additionalHeaderFields release];
    [super dealloc];
}

- (BOOL)_urlSchemeIsWeb {
    NSString *scheme = [_url scheme];
    if (scheme == nil) {
        return NO;
    }
    return [scheme caseInsensitiveCompare:@"http"] == NSOrderedSame ||
           [scheme caseInsensitiveCompare:@"https"] == NSOrderedSame;
}

- (BOOL)canStart {
    if (_started || _canceled || ![self _urlSchemeIsWeb]) {
        return NO;
    }
    return _presentationContextProvider != nil;
}

- (void)_invokeCompletionWithURL:(nullable NSURL *)url error:(nullable NSError *)error {
    ASWebAuthenticationSessionCompletionHandler handler = _completionHandler;
    _completionHandler = nil;
    if (handler != nil) {
        handler(url, error);
        [handler release];
    }
}

- (BOOL)start {
    if (_started || _canceled) {
        return NO;
    }
    if (_presentationContextProvider == nil) {
        _started = YES;
        NSError *err =
            [NSError errorWithDomain:ASWebAuthenticationSessionErrorDomain
                                code:ASWebAuthenticationSessionErrorCodePresentationContextNotProvided
                            userInfo:nil];
        [self _invokeCompletionWithURL:nil error:err];
        return NO;
    }
    if (![self _urlSchemeIsWeb]) {
        return NO;
    }
    _started = YES;
    /* Offline-first: do not launch background network auth; fail cleanly with cancel. */
    NSError *err = [NSError errorWithDomain:ASWebAuthenticationSessionErrorDomain
                                       code:ASWebAuthenticationSessionErrorCodeCanceledLogin
                                   userInfo:nil];
    [self _invokeCompletionWithURL:nil error:err];
    return YES;
}

- (void)cancel {
    if (_canceled) {
        return;
    }
    _canceled = YES;
    if (_started) {
        NSError *err = [NSError errorWithDomain:ASWebAuthenticationSessionErrorDomain
                                           code:ASWebAuthenticationSessionErrorCodeCanceledLogin
                                       userInfo:nil];
        [self _invokeCompletionWithURL:nil error:err];
    }
}

@end

@implementation ASWebAuthenticationSessionRequest

@synthesize UUID = _uuid;
@synthesize URL = _url;
@synthesize callbackURLScheme = _callbackURLScheme;
@synthesize shouldUseEphemeralSession = _shouldUseEphemeralSession;
@synthesize delegate = _delegate;
@synthesize additionalHeaderFields = _additionalHeaderFields;
@synthesize callback = _callback;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initWithUUID:(NSUUID *)uuid
                          URL:(NSURL *)url
            callbackURLScheme:(nullable NSString *)scheme
     shouldUseEphemeralSession:(BOOL)ephemeral {
    self = [super init];
    if (self != nil) {
        _uuid = [uuid copy];
        _url = [url copy];
        _callbackURLScheme = [scheme copy];
        _shouldUseEphemeralSession = ephemeral;
        _delegate = nil;
        _additionalHeaderFields = nil;
        _callback = scheme != nil
                        ? [[ASWebAuthenticationSessionCallback callbackWithCustomScheme:scheme]
                              retain]
                        : nil;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSUUID *uuid = [coder decodeObjectOfClass:[NSUUID class] forKey:@"UUID"];
    NSURL *url = [coder decodeObjectOfClass:[NSURL class] forKey:@"URL"];
    NSString *scheme = [coder decodeObjectOfClass:[NSString class] forKey:@"callbackURLScheme"];
    BOOL ephemeral = [coder decodeBoolForKey:@"shouldUseEphemeralSession"];
    return [self _initWithUUID:(uuid != nil ? uuid : [NSUUID UUID])
                           URL:url
             callbackURLScheme:scheme
      shouldUseEphemeralSession:ephemeral];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_uuid != nil) {
        [coder encodeObject:_uuid forKey:@"UUID"];
    }
    if (_url != nil) {
        [coder encodeObject:_url forKey:@"URL"];
    }
    if (_callbackURLScheme != nil) {
        [coder encodeObject:_callbackURLScheme forKey:@"callbackURLScheme"];
    }
    [coder encodeBool:_shouldUseEphemeralSession forKey:@"shouldUseEphemeralSession"];
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return [[ASWebAuthenticationSessionRequest alloc] _initWithUUID:_uuid
                                                                URL:_url
                                                  callbackURLScheme:_callbackURLScheme
                                           shouldUseEphemeralSession:_shouldUseEphemeralSession];
}

- (void)cancelWithError:(NSError *)error {
    id<ASWebAuthenticationSessionRequestDelegate> del = _delegate;
    if (del != nil &&
        [del respondsToSelector:@selector(authenticationSessionRequest:didCancelWithError:)]) {
        [del authenticationSessionRequest:self didCancelWithError:error];
    }
}

- (void)completeWithCallbackURL:(NSURL *)url {
    id<ASWebAuthenticationSessionRequestDelegate> del = _delegate;
    if (del != nil && [del respondsToSelector:@selector(authenticationSessionRequest:
                                                   didCompleteWithCallbackURL:)]) {
        [del authenticationSessionRequest:self didCompleteWithCallbackURL:url];
    }
}

- (void)dealloc {
    [_uuid release];
    [_url release];
    [_callbackURLScheme release];
    [_additionalHeaderFields release];
    [_callback release];
    [super dealloc];
}

@end

@implementation ASWebAuthenticationSessionWebBrowserSessionManager

@synthesize sessionHandler = _sessionHandler;
@synthesize wasLaunchedByAuthenticationServices = _wasLaunchedByAuthenticationServices;

+ (ASWebAuthenticationSessionWebBrowserSessionManager *)sharedManager {
    static ASWebAuthenticationSessionWebBrowserSessionManager *sShared = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sShared = [[ASWebAuthenticationSessionWebBrowserSessionManager alloc] init];
    });
    return sShared;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _sessionHandler = nil;
        _wasLaunchedByAuthenticationServices = NO;
    }
    return self;
}

- (void)dealloc {
    [_sessionHandler release];
    [super dealloc];
}

@end

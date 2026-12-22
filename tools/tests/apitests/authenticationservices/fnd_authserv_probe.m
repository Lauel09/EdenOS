/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for FND-AUTHSERV-1 (AuthenticationServices.framework). */

#import <AuthenticationServices/AuthenticationServices.h>
#import <Foundation/Foundation.h>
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

static NSURL *make_url(NSString *scheme, NSString *host, NSString *path, NSString *query) {
    NSURLComponents *c = [[NSURLComponents alloc] init];
    c.scheme = scheme;
    c.host = host;
    if (path != nil) {
        c.path = path;
    }
    if (query != nil) {
        c.query = query;
    }
    return [c URL];
}

@interface DummyWebSessionHandler : NSObject <ASWebAuthenticationSessionWebBrowserSessionHandling>
@end

@implementation DummyWebSessionHandler
- (void)beginHandlingWebAuthenticationSessionRequest:(ASWebAuthenticationSessionRequest *)request {
    (void)request;
}
- (void)cancelWebAuthenticationSessionRequest:(ASWebAuthenticationSessionRequest *)request {
    (void)request;
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Exported string constants */
        check("const_auth_error_domain",
              [ASAuthorizationErrorDomain
                  isEqualToString:@"com.apple.AuthenticationServices.AuthorizationError"]);
        check("const_web_error_domain",
              [ASWebAuthenticationSessionErrorDomain
                  isEqualToString:@"com.apple.AuthenticationServices.WebAuthenticationSession"]);
        check("const_scope_full_name", [ASAuthorizationScopeFullName isEqualToString:@"full_name"]);
        check("const_scope_email", [ASAuthorizationScopeEmail isEqualToString:@"email"]);
        check("const_op_implicit", [ASAuthorizationOperationImplicit isEqualToString:@"implicit"]);
        check("const_op_login", [ASAuthorizationOperationLogin isEqualToString:@"login"]);
        check("const_op_refresh", [ASAuthorizationOperationRefresh isEqualToString:@"refresh"]);
        check("const_op_logout", [ASAuthorizationOperationLogout isEqualToString:@"logout"]);
        check("const_att_none",
              [ASAuthorizationPublicKeyCredentialAttestationKindNone isEqualToString:@"none"]);
        check("const_att_direct",
              [ASAuthorizationPublicKeyCredentialAttestationKindDirect isEqualToString:@"direct"]);
        check("const_att_indirect", [ASAuthorizationPublicKeyCredentialAttestationKindIndirect
                                        isEqualToString:@"indirect"]);
        check("const_att_enterprise", [ASAuthorizationPublicKeyCredentialAttestationKindEnterprise
                                          isEqualToString:@"enterprise"]);
        check("const_uv_preferred",
              [ASAuthorizationPublicKeyCredentialUserVerificationPreferencePreferred
                  isEqualToString:@"preferred"]);
        check("const_uv_required",
              [ASAuthorizationPublicKeyCredentialUserVerificationPreferenceRequired
                  isEqualToString:@"required"]);
        check("const_uv_discouraged",
              [ASAuthorizationPublicKeyCredentialUserVerificationPreferenceDiscouraged
                  isEqualToString:@"discouraged"]);
        check("const_rk_discouraged",
              [ASAuthorizationPublicKeyCredentialResidentKeyPreferenceDiscouraged
                  isEqualToString:@"discouraged"]);
        check("const_rk_preferred",
              [ASAuthorizationPublicKeyCredentialResidentKeyPreferencePreferred
                  isEqualToString:@"preferred"]);
        check("const_rk_required", [ASAuthorizationPublicKeyCredentialResidentKeyPreferenceRequired
                                       isEqualToString:@"required"]);

        /* 2. Error enum values */
        check("enum_auth_err_values",
              ASAuthorizationErrorUnknown == 1000 && ASAuthorizationErrorCanceled == 1001 &&
                  ASAuthorizationErrorInvalidResponse == 1002 &&
                  ASAuthorizationErrorNotHandled == 1003 && ASAuthorizationErrorFailed == 1004 &&
                  ASAuthorizationErrorNotInteractive == 1005);
        check("enum_web_err_values",
              ASWebAuthenticationSessionErrorCodeCanceledLogin == 1 &&
                  ASWebAuthenticationSessionErrorCodePresentationContextNotProvided == 2 &&
                  ASWebAuthenticationSessionErrorCodePresentationContextInvalid == 3);

        /* 3. Class hierarchy & protocol conformance */
        check("cls_controller_super",
              class_getSuperclass([ASAuthorizationController class]) == [NSObject class]);
        check("cls_openid_req_super", class_getSuperclass([ASAuthorizationOpenIDRequest class]) ==
                                          [ASAuthorizationRequest class]);
        check("cls_sso_req_super", class_getSuperclass([ASAuthorizationSingleSignOnRequest
                                       class]) == [ASAuthorizationOpenIDRequest class]);
        check("cls_pk_assert_req_super",
              class_getSuperclass([ASAuthorizationPlatformPublicKeyCredentialAssertionRequest
                  class]) == [ASAuthorizationRequest class]);
        check("cls_pk_reg_req_super",
              class_getSuperclass([ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest
                  class]) == [ASAuthorizationRequest class]);

        check("proto_sso_provider",
              objc_getProtocol("ASAuthorizationProvider") != NULL &&
                  [ASAuthorizationSingleSignOnProvider
                      conformsToProtocol:objc_getProtocol("ASAuthorizationProvider")]);
        check("proto_pk_provider",
              objc_getProtocol("ASAuthorizationProvider") != NULL &&
                  [ASAuthorizationPlatformPublicKeyCredentialProvider
                      conformsToProtocol:objc_getProtocol("ASAuthorizationProvider")]);
        check("proto_sso_cred",
              objc_getProtocol("ASAuthorizationCredential") != NULL &&
                  [ASAuthorizationSingleSignOnCredential
                      conformsToProtocol:objc_getProtocol("ASAuthorizationCredential")]);
        check("proto_pk_desc",
              objc_getProtocol("ASAuthorizationPublicKeyCredentialDescriptor") != NULL &&
                  [ASAuthorizationPlatformPublicKeyCredentialDescriptor
                      conformsToProtocol:objc_getProtocol(
                                             "ASAuthorizationPublicKeyCredentialDescriptor")]);
        check("proto_pk_assert",
              objc_getProtocol("ASAuthorizationPublicKeyCredentialAssertion") != NULL &&
                  [ASAuthorizationPlatformPublicKeyCredentialAssertion
                      conformsToProtocol:objc_getProtocol(
                                             "ASAuthorizationPublicKeyCredentialAssertion")]);
        check("proto_pk_reg",
              objc_getProtocol("ASAuthorizationPublicKeyCredentialRegistration") != NULL &&
                  [ASAuthorizationPlatformPublicKeyCredentialRegistration
                      conformsToProtocol:objc_getProtocol(
                                             "ASAuthorizationPublicKeyCredentialRegistration")]);

        check("secure_coding_classes",
              [ASAuthorizationRequest supportsSecureCoding] &&
                  [ASAuthorizationPlatformPublicKeyCredentialDescriptor supportsSecureCoding] &&
                  [ASAuthorizationSingleSignOnCredential supportsSecureCoding] &&
                  [ASWebAuthenticationSessionRequest supportsSecureCoding]);

        /* 4. Single Sign-On Provider & Request */
        NSURL *idpURL = make_url(@"https", @"idp.local", @"/auth", nil);
        ASAuthorizationSingleSignOnProvider *ssoProv = [ASAuthorizationSingleSignOnProvider
            authorizationProviderWithIdentityProviderURL:idpURL];
        check("sso_prov_nonnull", ssoProv != nil);
        check("sso_prov_url", [ssoProv.url isEqual:idpURL]);
        check("sso_prov_can_perform_no", !ssoProv.canPerformAuthorization);

        ASAuthorizationSingleSignOnRequest *ssoReq = [ssoProv createRequest];
        check("sso_req_nonnull", ssoReq != nil);
        check("sso_req_is_openid", [ssoReq isKindOfClass:[ASAuthorizationOpenIDRequest class]]);
        check("sso_req_default_ui_enabled", ssoReq.isUserInterfaceEnabled == YES);
        check("sso_req_default_op_nil", ssoReq.requestedOperation == nil);
        check("sso_req_default_opts_nil", ssoReq.authorizationOptions == nil);

        ssoReq.requestedOperation = ASAuthorizationOperationLogin;
        ssoReq.state = @"state-xyz";
        ssoReq.nonce = @"nonce-abc";
        ssoReq.requestedScopes = @[ ASAuthorizationScopeEmail, ASAuthorizationScopeFullName ];
        check("sso_req_mutators",
              [ssoReq.requestedOperation isEqualToString:ASAuthorizationOperationLogin] &&
                  [ssoReq.state isEqualToString:@"state-xyz"] &&
                  [ssoReq.nonce isEqualToString:@"nonce-abc"] && ssoReq.requestedScopes.count == 2);

        /* 5. Platform Public Key Credential Provider, Requests & Descriptor */
        ASAuthorizationPlatformPublicKeyCredentialProvider *pkProv =
            [[ASAuthorizationPlatformPublicKeyCredentialProvider alloc]
                initWithRelyingPartyIdentifier:@"rp.local"];
        check("pk_prov_rp", [pkProv.relyingPartyIdentifier isEqualToString:@"rp.local"]);

        NSData *challenge = [@"challenge-bytes" dataUsingEncoding:NSUTF8StringEncoding];
        NSData *userID = [@"user-123" dataUsingEncoding:NSUTF8StringEncoding];
        ASAuthorizationPlatformPublicKeyCredentialRegistrationRequest *regReq =
            [pkProv createCredentialRegistrationRequestWithChallenge:challenge
                                                                name:@"alice"
                                                              userID:userID];
        check("pk_reg_req_fields",
              regReq != nil && [regReq.relyingPartyIdentifier isEqualToString:@"rp.local"] &&
                  [regReq.name isEqualToString:@"alice"] && [regReq.userID isEqualToData:userID] &&
                  [regReq.challenge isEqualToData:challenge] &&
                  [regReq.userVerificationPreference
                      isEqualToString:
                          ASAuthorizationPublicKeyCredentialUserVerificationPreferencePreferred] &&
                  [regReq.attestationPreference
                      isEqualToString:ASAuthorizationPublicKeyCredentialAttestationKindNone]);

        ASAuthorizationPlatformPublicKeyCredentialAssertionRequest *assertReq =
            [pkProv createCredentialAssertionRequestWithChallenge:challenge];
        check("pk_assert_req_fields",
              assertReq != nil && [assertReq.relyingPartyIdentifier isEqualToString:@"rp.local"] &&
                  [assertReq.challenge isEqualToData:challenge] &&
                  [assertReq.userVerificationPreference
                      isEqualToString:
                          ASAuthorizationPublicKeyCredentialUserVerificationPreferencePreferred] &&
                  assertReq.allowedCredentials == nil);

        NSData *credID = [@"cred-01" dataUsingEncoding:NSUTF8StringEncoding];
        ASAuthorizationPlatformPublicKeyCredentialDescriptor *desc =
            [[ASAuthorizationPlatformPublicKeyCredentialDescriptor alloc]
                initWithCredentialID:credID];
        ASAuthorizationPlatformPublicKeyCredentialDescriptor *descCopy = [desc copy];
        check("pk_desc_copy", desc != nil && [desc.credentialID isEqualToData:credID] &&
                                  descCopy != nil && [descCopy.credentialID isEqualToData:credID]);

        assertReq.allowedCredentials = @[ desc ];
        assertReq.userVerificationPreference =
            ASAuthorizationPublicKeyCredentialUserVerificationPreferenceRequired;
        check("pk_assert_req_mutators",
              assertReq.allowedCredentials.count == 1 &&
                  [assertReq.userVerificationPreference
                      isEqualToString:
                          ASAuthorizationPublicKeyCredentialUserVerificationPreferenceRequired]);

        /* 6. ASAuthorizationController */
        ASAuthorizationController *ctrl = [[ASAuthorizationController alloc]
            initWithAuthorizationRequests:@[ ssoReq, assertReq ]];
        check("ctrl_requests_count", ctrl != nil && ctrl.authorizationRequests.count == 2);
        [ctrl cancel];
        check("ctrl_cancel_safe", 1);

        /* 7. ASWebAuthenticationSessionCallback */
        ASWebAuthenticationSessionCallback *cbScheme =
            [ASWebAuthenticationSessionCallback callbackWithCustomScheme:@"myapp"];
        check("web_cb_scheme_match",
              [cbScheme matchesURL:make_url(@"myapp", @"cb", nil, nil)] &&
                  ![cbScheme matchesURL:make_url(@"https", @"x.local", @"/cb", nil)]);

        ASWebAuthenticationSessionCallback *cbHTTPS =
            [ASWebAuthenticationSessionCallback callbackWithHTTPSHost:@"auth.local"
                                                                 path:@"/callback"];
        check("web_cb_https_match",
              [cbHTTPS matchesURL:make_url(@"https", @"auth.local", @"/callback", @"code=1")] &&
                  ![cbHTTPS matchesURL:make_url(@"https", @"other.local", @"/callback", nil)]);

        /* 8. ASWebAuthenticationSession creation, start without context, cancel */
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block NSError *gotErr = nil;
        ASWebAuthenticationSession *sess = [[ASWebAuthenticationSession alloc]
                  initWithURL:make_url(@"https", @"auth.local", @"/login", nil)
            callbackURLScheme:@"myapp"
            completionHandler:^(NSURL *cb, NSError *err) {
                (void)cb;
                gotErr = err;
                dispatch_semaphore_signal(sem);
            }];
        check("web_sess_defaults",
              sess != nil && !sess.prefersEphemeralWebBrowserSession && !sess.canStart);
        BOOL started = [sess start];
        long waited = dispatch_semaphore_wait(
            sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2 * NSEC_PER_SEC)));
        check("web_sess_start_no_provider",
              !started && waited == 0 && gotErr != nil &&
                  [gotErr.domain isEqualToString:ASWebAuthenticationSessionErrorDomain] &&
                  gotErr.code == ASWebAuthenticationSessionErrorCodePresentationContextNotProvided);
        [sess cancel];
        check("web_sess_can_start_after_cancel", !sess.canStart);

        /* 9. ASWebAuthenticationSessionWebBrowserSessionManager */
        ASWebAuthenticationSessionWebBrowserSessionManager *mgr =
            [ASWebAuthenticationSessionWebBrowserSessionManager sharedManager];
        check("web_mgr_singleton",
              mgr != nil &&
                  mgr == [ASWebAuthenticationSessionWebBrowserSessionManager sharedManager] &&
                  !mgr.wasLaunchedByAuthenticationServices && mgr.sessionHandler == nil);
        DummyWebSessionHandler *handler = [[DummyWebSessionHandler alloc] init];
        mgr.sessionHandler = handler;
        check("web_mgr_handler_roundtrip", mgr.sessionHandler == handler);
        DummyWebSessionHandler *handler2 = [[DummyWebSessionHandler alloc] init];
        mgr.sessionHandler = handler2;
        check("web_mgr_handler_replace", mgr.sessionHandler == handler2);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-AUTHSERV-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

/* SPDX-License-Identifier: MPL-2.0 */
#import "SecurityInterface.h"
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <objc/message.h>

enum {
    SFModalResponseCancel = 0, /* NSCancelButton / NSModalResponseCancel */
    SFModalResponseOK = 1,     /* NSOKButton / NSModalResponseOK */
};

static void sf_invoke_did_end(NSWindow *sheet, id delegate, SEL didEndSelector,
                              NSInteger returnCode, void *contextInfo) {
    if (delegate == nil || didEndSelector == NULL ||
        ![delegate respondsToSelector:didEndSelector]) {
        return;
    }
    NSWindow *retainedSheet = [sheet retain];
    id retainedDelegate = [delegate retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        void (*fn)(id, SEL, NSWindow *, NSInteger, void *) =
            (void (*)(id, SEL, NSWindow *, NSInteger, void *))objc_msgSend;
        fn(retainedDelegate, didEndSelector, retainedSheet, returnCode, contextInfo);
        [retainedDelegate release];
        [retainedSheet release];
    });
}

static CFArrayRef sf_copy_policies_array(id policies, BOOL defaultBasic) {
    if (policies == nil) {
        if (!defaultBasic) {
            return NULL;
        }
        SecPolicyRef basic = SecPolicyCreateBasicX509();
        if (basic != NULL) {
            const void *vals[1] = {basic};
            CFArrayRef arr =
                CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
            CFRelease(basic);
            return arr;
        }
        return CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    }

    CFTypeRef ref = (CFTypeRef)policies;
    if (CFGetTypeID(ref) == CFArrayGetTypeID()) {
        return CFArrayCreateCopy(kCFAllocatorDefault, (CFArrayRef)ref);
    }
    const void *vals[1] = {ref};
    return CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
}

/* -------------------------------------------------------------------------
 * SFCertificatePanel
 * ------------------------------------------------------------------------- */

@implementation SFCertificatePanel {
    CFArrayRef _policies;
    NSString *_defaultButtonTitle;
    NSString *_alternateButtonTitle;
    BOOL _showsHelp;
    NSString *_helpAnchor;
    SFCertificateView *_certificateView;
}

+ (SFCertificatePanel *)sharedCertificatePanel {
    static SFCertificatePanel *sharedPanel = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sharedPanel = [[SFCertificatePanel alloc] init];
    });
    return sharedPanel;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _showsHelp = YES;
        _policies = sf_copy_policies_array(nil, YES);
        _defaultButtonTitle = nil;
        _alternateButtonTitle = nil;
        _helpAnchor = nil;
        _certificateView = nil;
    }
    return self;
}

- (void)dealloc {
    if (_policies != NULL) {
        CFRelease(_policies);
        _policies = NULL;
    }
    [_defaultButtonTitle release];
    [_alternateButtonTitle release];
    [_helpAnchor release];
    [_certificateView release];
    [super dealloc];
}

- (void)setPolicies:(id)policies {
    CFArrayRef next = sf_copy_policies_array(policies, YES);
    if (_policies != NULL) {
        CFRelease(_policies);
    }
    _policies = next;
}

- (NSArray *)policies {
    if (_policies == NULL) {
        return nil;
    }
    CFArrayRef copy = CFArrayCreateCopy(kCFAllocatorDefault, _policies);
    return [(NSArray *)copy autorelease];
}

- (void)setDefaultButtonTitle:(NSString *)title {
    if (_defaultButtonTitle != title) {
        [_defaultButtonTitle release];
        _defaultButtonTitle = [title copy];
    }
}

- (void)setAlternateButtonTitle:(NSString *)title {
    if (_alternateButtonTitle != title) {
        [_alternateButtonTitle release];
        _alternateButtonTitle = [title copy];
    }
}

- (void)setShowsHelp:(BOOL)showsHelp {
    _showsHelp = showsHelp;
}

- (BOOL)showsHelp {
    return _showsHelp;
}

- (void)setHelpAnchor:(NSString *)anchor {
    if (_helpAnchor != anchor) {
        [_helpAnchor release];
        _helpAnchor = [anchor copy];
    }
}

- (NSString *)helpAnchor {
    return _helpAnchor;
}

- (void)setCertificateView:(SFCertificateView *)view {
    if (_certificateView != view) {
        [_certificateView release];
        _certificateView = [view retain];
    }
}

- (SFCertificateView *)certificateView {
    return _certificateView;
}

- (NSInteger)runModalForTrust:(SecTrustRef)trust showGroup:(BOOL)showGroup {
    (void)trust;
    (void)showGroup;
    return SFModalResponseOK;
}

- (NSInteger)runModalForCertificates:(NSArray *)certificates showGroup:(BOOL)showGroup {
    (void)certificates;
    (void)showGroup;
    return SFModalResponseOK;
}

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
                      trust:(SecTrustRef)trust
                  showGroup:(BOOL)showGroup {
    (void)docWindow;
    (void)trust;
    (void)showGroup;
    sf_invoke_did_end(self, delegate, didEndSelector, SFModalResponseOK, contextInfo);
}

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
               certificates:(NSArray *)certificates
                  showGroup:(BOOL)showGroup {
    (void)docWindow;
    (void)certificates;
    (void)showGroup;
    sf_invoke_did_end(self, delegate, didEndSelector, SFModalResponseOK, contextInfo);
}

@end

/* -------------------------------------------------------------------------
 * SFCertificateTrustPanel
 * ------------------------------------------------------------------------- */

@implementation SFCertificateTrustPanel {
    NSString *_informativeText;
}

+ (SFCertificateTrustPanel *)sharedCertificateTrustPanel {
    static SFCertificateTrustPanel *sharedPanel = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sharedPanel = [[SFCertificateTrustPanel alloc] init];
    });
    return sharedPanel;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _informativeText = nil;
    }
    return self;
}

- (void)dealloc {
    [_informativeText release];
    [super dealloc];
}

- (void)setInformativeText:(NSString *)informativeText {
    if (_informativeText != informativeText) {
        [_informativeText release];
        _informativeText = [informativeText copy];
    }
}

- (NSString *)informativeText {
    return _informativeText;
}

- (NSInteger)runModalForTrust:(SecTrustRef)trust message:(NSString *)message {
    (void)trust;
    (void)message;
    return SFModalResponseCancel;
}

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
                      trust:(SecTrustRef)trust
                    message:(NSString *)message {
    (void)docWindow;
    (void)trust;
    (void)message;
    sf_invoke_did_end(self, delegate, didEndSelector, SFModalResponseCancel, contextInfo);
}

@end

/* -------------------------------------------------------------------------
 * SFChooseIdentityPanel
 * ------------------------------------------------------------------------- */

@implementation SFChooseIdentityPanel {
    SecIdentityRef _identity;
    CFArrayRef _policies;
    NSString *_defaultButtonTitle;
    NSString *_alternateButtonTitle;
    BOOL _showsHelp;
    NSString *_helpAnchor;
    NSString *_informativeText;
    NSString *_domain;
}

+ (SFChooseIdentityPanel *)sharedChooseIdentityPanel {
    static SFChooseIdentityPanel *sharedPanel = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sharedPanel = [[SFChooseIdentityPanel alloc] init];
    });
    return sharedPanel;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _identity = NULL;
        _policies = NULL;
        _defaultButtonTitle = nil;
        _alternateButtonTitle = nil;
        _showsHelp = NO;
        _helpAnchor = nil;
        _informativeText = nil;
        _domain = nil;
    }
    return self;
}

- (void)dealloc {
    if (_identity != NULL) {
        CFRelease(_identity);
        _identity = NULL;
    }
    if (_policies != NULL) {
        CFRelease(_policies);
        _policies = NULL;
    }
    [_defaultButtonTitle release];
    [_alternateButtonTitle release];
    [_helpAnchor release];
    [_informativeText release];
    [_domain release];
    [super dealloc];
}

- (SecIdentityRef)identity {
    return _identity;
}

- (void)setPolicies:(id)policies {
    CFArrayRef next = sf_copy_policies_array(policies, NO);
    if (_policies != NULL) {
        CFRelease(_policies);
    }
    _policies = next;
}

- (NSArray *)policies {
    if (_policies == NULL) {
        return nil;
    }
    CFArrayRef copy = CFArrayCreateCopy(kCFAllocatorDefault, _policies);
    return [(NSArray *)copy autorelease];
}

- (void)setDefaultButtonTitle:(NSString *)title {
    if (_defaultButtonTitle != title) {
        [_defaultButtonTitle release];
        _defaultButtonTitle = [title copy];
    }
}

- (void)setAlternateButtonTitle:(NSString *)title {
    if (_alternateButtonTitle != title) {
        [_alternateButtonTitle release];
        _alternateButtonTitle = [title copy];
    }
}

- (void)setShowsHelp:(BOOL)showsHelp {
    _showsHelp = showsHelp;
}

- (BOOL)showsHelp {
    return _showsHelp;
}

- (void)setHelpAnchor:(NSString *)anchor {
    if (_helpAnchor != anchor) {
        [_helpAnchor release];
        _helpAnchor = [anchor copy];
    }
}

- (NSString *)helpAnchor {
    return _helpAnchor;
}

- (void)setInformativeText:(NSString *)informativeText {
    if (_informativeText != informativeText) {
        [_informativeText release];
        _informativeText = [informativeText copy];
    }
}

- (NSString *)informativeText {
    return _informativeText;
}

- (void)setDomain:(NSString *)domainString {
    if (_domain != domainString) {
        [_domain release];
        _domain = [domainString copy];
    }
}

- (NSString *)domain {
    return _domain;
}

- (NSInteger)runModalForIdentities:(NSArray *)identities message:(NSString *)message {
    (void)identities;
    (void)message;
    return SFModalResponseCancel;
}

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
                 identities:(NSArray *)identities
                    message:(NSString *)message {
    (void)docWindow;
    (void)identities;
    (void)message;
    sf_invoke_did_end(self, delegate, didEndSelector, SFModalResponseCancel, contextInfo);
}

@end

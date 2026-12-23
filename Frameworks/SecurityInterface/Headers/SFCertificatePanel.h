/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _SFCERTIFICATEPANEL_H_
#define _SFCERTIFICATEPANEL_H_

#import <AppKit/AppKit.h>
#include <Security/SecCertificate.h>
#include <Security/SecPolicy.h>
#include <Security/SecTrust.h>

@class SFCertificateView;

@interface SFCertificatePanel : NSPanel

+ (SFCertificatePanel *)sharedCertificatePanel;

- (NSInteger)runModalForTrust:(SecTrustRef)trust showGroup:(BOOL)showGroup;
- (NSInteger)runModalForCertificates:(NSArray *)certificates showGroup:(BOOL)showGroup;

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
                      trust:(SecTrustRef)trust
                  showGroup:(BOOL)showGroup;

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
               certificates:(NSArray *)certificates
                  showGroup:(BOOL)showGroup;

- (void)setPolicies:(id)policies;
- (NSArray *)policies;

- (void)setDefaultButtonTitle:(NSString *)title;
- (void)setAlternateButtonTitle:(NSString *)title;

- (void)setShowsHelp:(BOOL)showsHelp;
- (BOOL)showsHelp;

- (void)setHelpAnchor:(NSString *)anchor;
- (NSString *)helpAnchor;

- (void)setCertificateView:(SFCertificateView *)view;
- (SFCertificateView *)certificateView;

@end

@interface NSObject (SFCertificatePanelDelegate)
- (BOOL)certificatePanelShowHelp:(SFCertificatePanel *)sender;
@end

#endif /* _SFCERTIFICATEPANEL_H_ */

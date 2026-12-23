/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _SFCERTIFICATETRUSTPANEL_H_
#define _SFCERTIFICATETRUSTPANEL_H_

#import <AppKit/AppKit.h>
#import "SFCertificatePanel.h"
#include <Security/SecTrust.h>

@interface SFCertificateTrustPanel : SFCertificatePanel

+ (SFCertificateTrustPanel *)sharedCertificateTrustPanel;

- (NSInteger)runModalForTrust:(SecTrustRef)trust message:(NSString *)message;

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
                      trust:(SecTrustRef)trust
                    message:(NSString *)message;

- (void)setInformativeText:(NSString *)informativeText;
- (NSString *)informativeText;

@end

#endif /* _SFCERTIFICATETRUSTPANEL_H_ */

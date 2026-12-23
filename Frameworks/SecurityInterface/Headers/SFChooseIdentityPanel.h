/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _SFCHOOSEIDENTITYPANEL_H_
#define _SFCHOOSEIDENTITYPANEL_H_

#import <AppKit/AppKit.h>
#include <Security/SecBase.h>
#include <Security/SecPolicy.h>

@interface SFChooseIdentityPanel : NSPanel

+ (SFChooseIdentityPanel *)sharedChooseIdentityPanel;

- (NSInteger)runModalForIdentities:(NSArray *)identities message:(NSString *)message;

- (void)beginSheetForWindow:(NSWindow *)docWindow
              modalDelegate:(id)delegate
             didEndSelector:(SEL)didEndSelector
                contextInfo:(void *)contextInfo
                 identities:(NSArray *)identities
                    message:(NSString *)message;

- (SecIdentityRef)identity;

- (void)setPolicies:(id)policies;
- (NSArray *)policies;

- (void)setDefaultButtonTitle:(NSString *)title;
- (void)setAlternateButtonTitle:(NSString *)title;

- (void)setShowsHelp:(BOOL)showsHelp;
- (BOOL)showsHelp;

- (void)setHelpAnchor:(NSString *)anchor;
- (NSString *)helpAnchor;

- (void)setInformativeText:(NSString *)informativeText;
- (NSString *)informativeText;

- (void)setDomain:(NSString *)domainString;
- (NSString *)domain;

@end

@interface NSObject (SFChooseIdentityPanelDelegate)
- (BOOL)chooseIdentityPanelShowHelp:(SFChooseIdentityPanel *)sender;
@end

#endif /* _SFCHOOSEIDENTITYPANEL_H_ */

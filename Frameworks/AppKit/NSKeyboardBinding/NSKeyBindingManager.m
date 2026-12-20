/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSKeyBindingManager.h>
#import <AppKit/NSKeyboardBindingManager.h>
#import <AppKit/NSKeyboardBinding.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSResponder.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>

@implementation NSKeyBindingManager

+ (NSKeyBindingManager *)sharedKeyBindingManager {
    static NSKeyBindingManager *shared = nil;
    if (shared == nil) {
        shared = [[self alloc] initWithDictionary:[NSDictionary dictionary]];
    }
    return shared;
}

- (instancetype)initWithDictionary:(NSDictionary *)dictionary {
    self = [super init];
    if (self) {
        _dictionary = [dictionary copy];
    }
    return self;
}

- (id)init {
    return [self initWithDictionary:[NSDictionary dictionary]];
}

- (void)dealloc {
    [_dictionary release];
    [super dealloc];
}

- (NSDictionary *)dictionary {
    return _dictionary ? _dictionary : [NSDictionary dictionary];
}

- (void)setDictionary:(NSDictionary *)dictionary {
    dictionary = [dictionary copy];
    [_dictionary release];
    _dictionary = dictionary;
}

- (void)interpretEventAsCommand:(NSEvent *)event forClient:(id)client {
    if (event == nil || client == nil)
        return;

    NSString *chars = [event charactersIgnoringModifiers];
    if (chars == nil)
        chars = [event characters];
    NSUInteger flags = [event modifierFlags];

    NSKeyboardBindingManager *mgr = [NSKeyboardBindingManager defaultKeyBindingManager];
    NSKeyboardBinding *binding = (mgr != nil && chars != nil)
        ? [mgr keyBindingWithString:chars modifierFlags:(unsigned)flags]
        : nil;

    if (binding != nil) {
        NSArray *selectors = [binding selectorNames];
        for (NSString *selName in selectors) {
            SEL sel = NSSelectorFromString(selName);
            if (sel != NULL && [client respondsToSelector:@selector(doCommandBySelector:)]) {
                [client doCommandBySelector:sel];
            }
        }
        return;
    }

    NSString *insertChars = [event characters];
    if (insertChars != nil && [insertChars length] > 0) {
        unichar ch = [insertChars characterAtIndex:0];
        if (ch >= 0x20 && ch != 0x7F && (flags & (NSCommandKeyMask | NSControlKeyMask)) == 0) {
            if ([client respondsToSelector:@selector(insertText:)]) {
                [client insertText:insertChars];
            }
        }
    }
}

- (void)interpretKeyEvents:(NSArray *)eventArray forClient:(id)client {
    for (NSEvent *event in eventArray) {
        [self interpretEventAsCommand:event forClient:client];
    }
}

@end

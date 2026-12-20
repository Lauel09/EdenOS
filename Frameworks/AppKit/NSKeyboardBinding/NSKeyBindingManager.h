/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <AppKit/AppKitExport.h>

@class NSDictionary, NSArray, NSEvent;

@interface NSKeyBindingManager : NSObject {
    NSDictionary *_dictionary;
}

+ (NSKeyBindingManager *)sharedKeyBindingManager;

- (instancetype)initWithDictionary:(NSDictionary *)dictionary;

- (NSDictionary *)dictionary;
- (void)setDictionary:(NSDictionary *)dictionary;

- (void)interpretEventAsCommand:(NSEvent *)event forClient:(id)client;
- (void)interpretKeyEvents:(NSArray *)eventArray forClient:(id)client;

@end

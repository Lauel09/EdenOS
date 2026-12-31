#import <Foundation/NSObject.h>

@protocol NSValidatedUserInterfaceItem
- (NSInteger)tag;
- (SEL)action;
@end
#ifndef EDEN_NS_USER_INTERFACE_VALIDATIONS_DEFINED
#define EDEN_NS_USER_INTERFACE_VALIDATIONS_DEFINED
@protocol NSUserInterfaceValidations
- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)item;
@end
#endif

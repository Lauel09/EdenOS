#import <Foundation/Foundation.h>
#import <AppKit/NSImageRep.h>

@interface NSICNSImageRep : NSImageRep
+ (NSArray *)imageUnfilteredFileTypes;
+ (BOOL)canInitWithData:(NSData *)data;
+ (NSArray *)imageRepsWithData:(NSData *)data;
- (id)initWithData:(NSData *)data;
- (BOOL)draw;
@end

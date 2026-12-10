/* NSICNSImageRep — clean-room .icns reader, facts from Docs/specs/icns.md.
 * Registered with NSImageRep from +load so -[NSImage initWithContentsOfFile:]
 * can read unmodified host app icons.  ravyn-original code, no Apple code.
 */
#import <Foundation/Foundation.h>
#import <AppKit/NSImageRep.h>

@interface NSICNSImageRep : NSImageRep
+ (NSArray *)imageUnfilteredFileTypes;
+ (BOOL)canInitWithData:(NSData *)data;
+ (NSArray *)imageRepsWithData:(NSData *)data;
- (id)initWithData:(NSData *)data;
- (BOOL)draw;
@end

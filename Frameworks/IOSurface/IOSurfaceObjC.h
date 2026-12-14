/* SPDX-License-Identifier: MPL-2.0 */
#ifndef IOSURFACE_OBJC_H
#define IOSURFACE_OBJC_H 1
#if defined(__OBJC__)
#import <IOSurface/IOSurfaceTypes.h>
#import <IOSurface/IOSurfaceRef.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSZone.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSData.h>
#import <Foundation/NSException.h>
#import <Foundation/NSCoder.h>
#if __has_include(<Foundation/NSSecureCoding.h>)
#import <Foundation/NSSecureCoding.h>
#define IOSURFACE_HAS_NSSECURECODING 1
#else
#define IOSURFACE_HAS_NSSECURECODING 0
#endif

typedef NSString *IOSurfacePropertyKey;
extern const CFStringRef IOSurfacePropertyAllocSizeKey;

#if IOSURFACE_HAS_NSSECURECODING
@interface IOSurface : NSObject <NSSecureCoding>
#else
@interface IOSurface : NSObject
#endif
{
@package
    void *_impl;
}
- (instancetype)initWithProperties:(NSDictionary *)properties;
- (kern_return_t)lockWithOptions:(IOSurfaceLockOptions)options seed:(uint32_t *)seed;
- (kern_return_t)unlockWithOptions:(IOSurfaceLockOptions)options seed:(uint32_t *)seed;
@property (readonly) NSInteger allocationSize;
@property (readonly) NSInteger width;
@property (readonly) NSInteger height;
@property (readonly) void *baseAddress;
@property (readonly) OSType pixelFormat;
@property (readonly) NSInteger bytesPerRow;
@property (readonly) NSInteger bytesPerElement;
@property (readonly) NSInteger elementWidth;
@property (readonly) NSInteger elementHeight;
@property (readonly) uint32_t surfaceID;
@property (readonly) uint32_t seed;
@property (readonly) NSUInteger planeCount;
- (NSInteger)widthOfPlaneAtIndex:(NSUInteger)planeIndex;
- (NSInteger)heightOfPlaneAtIndex:(NSUInteger)planeIndex;
- (NSInteger)bytesPerRowOfPlaneAtIndex:(NSUInteger)planeIndex;
- (NSInteger)bytesPerElementOfPlaneAtIndex:(NSUInteger)planeIndex;
- (NSInteger)elementWidthOfPlaneAtIndex:(NSUInteger)planeIndex;
- (NSInteger)elementHeightOfPlaneAtIndex:(NSUInteger)planeIndex;
- (void *)baseAddressOfPlaneAtIndex:(NSUInteger)planeIndex;
- (void)setAttachment:(id)anObject forKey:(NSString *)key;
- (id)attachmentForKey:(NSString *)key;
- (void)removeAttachmentForKey:(NSString *)key;
- (void)setAllAttachments:(NSDictionary *)dict;
- (NSDictionary *)allAttachments;
- (void)removeAllAttachments;
@property (readonly, getter=isInUse) BOOL inUse;
- (void)incrementUseCount;
- (void)decrementUseCount;
@property (readonly) int32_t localUseCount;
@property (readonly) BOOL allowsPixelSizeCasting;
- (kern_return_t)setPurgeable:(IOSurfacePurgeabilityState)newState oldState:(IOSurfacePurgeabilityState *)oldState;
@end

@interface IOSurface (SPI)
- (instancetype)initWithSurfaceID:(IOSurfaceID)surfaceID;
- (instancetype)initWithMachPort:(mach_port_t)port;
- (NSString *)formattedDescription:(uint64_t)flags;
@property (readonly) uint64_t registryID;
@property (readonly) uint64_t traceID;
@property (readonly) uint64_t protectionOptions;
- (BOOL)supportsProtectionOptions:(uint64_t)options;
- (BOOL)isDisplayable;
- (BOOL)isSysMemOnly;
- (uint64_t)timestampAtIndex:(uint64_t)index;
- (void)setTimestamp:(uint64_t)timestamp atIndex:(uint64_t)index;
+ (uint32_t)numberOfUseCountCategories;
- (void)incrementUseCountForCategory:(uint32_t)category;
- (void)decrementUseCountForCategory:(uint32_t)category;
- (BOOL)isInUseForCategory:(uint32_t)category;
- (BOOL)isInUseForAnyOtherCategory:(uint32_t)category;
- (IOSurface *)newChildSurfaceWithProperties:(NSDictionary *)properties;
- (id)newWiringAssertion;
@end

@interface IOSurfaceWiringAssertion : NSObject {
    IOSurfaceRef _surface;
}
- (instancetype)initWithIOSurface:(IOSurfaceRef)surface;
@end

static inline IOSurface *_IOSurfaceRefToObj(IOSurfaceRef ref) {
    return (__bridge IOSurface *)ref;
}
static inline IOSurfaceRef _IOSurfaceObjToRef(IOSurface *obj) {
    return (__bridge IOSurfaceRef)obj;
}
#endif
#endif

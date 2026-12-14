#import <Foundation/NSObject.h>
#import <ApplicationServices/ApplicationServices.h>
#if __has_include(<CoreVideo/CoreVideo.h>)
#import <CoreVideo/CoreVideo.h>
#endif

@class CALayer, O2Surface;

@interface CARenderer : NSObject {
    void *_cglContext;
    CGRect _bounds;
    CALayer *_rootLayer;
}

@property(assign) CGRect bounds;
@property(retain) CALayer *layer;

+ (CARenderer *)rendererWithCGLContext:(void *)cglContext options:(NSDictionary *)options;

#if __has_include(<CoreVideo/CoreVideo.h>)
- (void)beginFrameAtTime:(CFTimeInterval)currentTime timeStamp:(CVTimeStamp *)timeStamp;
#endif

- (void)render;

- (void)endFrame;

@end

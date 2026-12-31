#import <AppKit/NSOpenGLDrawable.h>
#import <AppKit/NSOpenGLPixelFormat.h>
#import <AppKit/NSView.h>
#import <AppKit/NSWindow.h>
#import <objc/runtime.h>
#include <math.h>

static char kGLDrawablePixelFormatKey;
static char kGLDrawableViewKey;
static char kGLDrawableContextKey;

@implementation NSOpenGLDrawable

-(id)initWithPixelFormat:(NSOpenGLPixelFormat *)pixelFormat view:(NSView *)view {
   self=[super init];
   if(self!=nil){
      objc_setAssociatedObject(self,&kGLDrawablePixelFormatKey,pixelFormat,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      objc_setAssociatedObject(self,&kGLDrawableViewKey,view,OBJC_ASSOCIATION_ASSIGN);
   }
   return self;
}

-(void)dealloc {
   [self invalidate];
   [super dealloc];
}

-(CGLContextObj)createGLContext {
   NSValue *existing=objc_getAssociatedObject(self,&kGLDrawableContextKey);
   if(existing!=nil)
      return (CGLContextObj)[existing pointerValue];
   NSOpenGLPixelFormat *pixelFormat=objc_getAssociatedObject(self,&kGLDrawablePixelFormatKey);
   if(pixelFormat==nil)
      return NULL;
   CGLContextObj context=NULL;
   if(CGLCreateContext((CGLPixelFormatObj)[pixelFormat CGLPixelFormatObj],NULL,&context)!=kCGLNoError)
      return NULL;
   objc_setAssociatedObject(self,&kGLDrawableContextKey,[NSValue valueWithPointer:context],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   [self updateWithView:objc_getAssociatedObject(self,&kGLDrawableViewKey)];
   return context;
}

-(void)invalidate {
   NSValue *existing=objc_getAssociatedObject(self,&kGLDrawableContextKey);
   if(existing!=nil){
      CGLContextObj context=(CGLContextObj)[existing pointerValue];
      CGLSetCurrentContext(NULL);
      CGLReleaseContext(context);
      objc_setAssociatedObject(self,&kGLDrawableContextKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   objc_setAssociatedObject(self,&kGLDrawableViewKey,nil,OBJC_ASSOCIATION_ASSIGN);
}

-(void)updateWithView:(NSView *)view {
   objc_setAssociatedObject(self,&kGLDrawableViewKey,view,OBJC_ASSOCIATION_ASSIGN);
   NSValue *existing=objc_getAssociatedObject(self,&kGLDrawableContextKey);
   if(existing==nil)
      return;
   CGLContextObj context=(CGLContextObj)[existing pointerValue];
   if(context==NULL)
      return;
   if(view==nil){
      GLint hidden[1]={1};
      CGLSetParameter(context,kCGLCPSurfaceHidden,hidden);
      return;
   }
   NSWindow *window=[view window];
   GLint windowNumber[1]={(GLint)(window!=nil ? [window windowNumber] : 0)};
   CGLSetParameter(context,kCGLCPSurfaceWindowNumber,windowNumber);
   NSRect bounds=[view bounds];
   CGFloat scale=(window!=nil) ? [window backingScaleFactor] : 1.0;
   if(scale<1.0)
      scale=1.0;
   GLint size[2]={(GLint)llround(bounds.size.width*scale),(GLint)llround(bounds.size.height*scale)};
   if(size[0]<1)
      size[0]=1;
   if(size[1]<1)
      size[1]=1;
   CGLSetParameter(context,kCGLCPSurfaceBackingSize,size);
   GLint hidden[1]={[view isHidden] ? 1 : 0};
   CGLSetParameter(context,kCGLCPSurfaceHidden,hidden);
}

-(void)makeCurrentWithGLContext:(CGLContextObj)glContext {
   if(glContext!=NULL)
      CGLSetCurrentContext(glContext);
}

-(void)clearCurrentWithGLContext:(CGLContextObj)glContext {
   if(glContext==NULL || CGLGetCurrentContext()==glContext)
      CGLSetCurrentContext(NULL);
}

-(void)swapBuffers {
   NSValue *existing=objc_getAssociatedObject(self,&kGLDrawableContextKey);
   if(existing!=nil){
      CGLContextObj context=(CGLContextObj)[existing pointerValue];
      if(context!=NULL)
         CGLFlushDrawable(context);
   }
}

@end

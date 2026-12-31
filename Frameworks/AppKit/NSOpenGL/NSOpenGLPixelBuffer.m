/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSOpenGLPixelBuffer.h>
#import <AppKit/NSRaise.h>
#import <Foundation/NSNumber.h>
#import <objc/runtime.h>

static char kGLPBTextureTargetKey;
static char kGLPBTextureFormatKey;
static char kGLPBMaxMipMapKey;
static char kGLPBWidthKey;
static char kGLPBHeightKey;

@implementation NSOpenGLPixelBuffer

-(id)initWithTextureTarget:(GLenum)textureTarget textureInternalFormat:(GLenum)textureFormat textureMaxMipMapLevel:(GLint)mipMapLevel pixelsWide:(GLsizei)pixelsWide pixelsHigh:(GLsizei)pixelsHigh {
   self=[super init];
   if(self!=nil){
      objc_setAssociatedObject(self,&kGLPBTextureTargetKey,[NSNumber numberWithUnsignedInt:textureTarget],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      objc_setAssociatedObject(self,&kGLPBTextureFormatKey,[NSNumber numberWithUnsignedInt:textureFormat],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      objc_setAssociatedObject(self,&kGLPBMaxMipMapKey,[NSNumber numberWithInt:mipMapLevel],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      objc_setAssociatedObject(self,&kGLPBWidthKey,[NSNumber numberWithInt:pixelsWide],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      objc_setAssociatedObject(self,&kGLPBHeightKey,[NSNumber numberWithInt:pixelsHigh],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   return self;
}

-(GLenum)textureTarget {
   return (GLenum)[objc_getAssociatedObject(self,&kGLPBTextureTargetKey) unsignedIntValue];
}

-(GLenum)textureInternalFormat {
   return (GLenum)[objc_getAssociatedObject(self,&kGLPBTextureFormatKey) unsignedIntValue];
}

-(GLint)textureMaxMipMapLevel {
   return (GLint)[objc_getAssociatedObject(self,&kGLPBMaxMipMapKey) intValue];
}

-(GLsizei)pixelsWide {
   return (GLsizei)[objc_getAssociatedObject(self,&kGLPBWidthKey) intValue];
}

-(GLsizei)pixelsHigh {
   return (GLsizei)[objc_getAssociatedObject(self,&kGLPBHeightKey) intValue];
}

@end

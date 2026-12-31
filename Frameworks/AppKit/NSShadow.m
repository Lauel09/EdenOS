/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSShadow.h>
#import <AppKit/NSGraphicsContext.h>
#import <ApplicationServices/ApplicationServices.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSColor.h>

@interface NSColor(NSAppKitPrivate)
-(CGColorRef)CGColorRef;
@end

@implementation NSShadow

-(id)init {
   _offset=NSMakeSize(0,0); // what is the default?
   _color=[[NSColor colorWithCalibratedRed:0 green:0 blue:0 alpha:1.0/3.0] retain];
   _blurRadius=0;
   return self;
}

-(void)dealloc {
   [_color release];
   [super dealloc];
}

- (instancetype)initWithShadow:(NSShadow *)shadow {
   self = [self init];
   if (self != nil && shadow != nil) {
      _offset = shadow.shadowOffset;
      _blurRadius = shadow.shadowBlurRadius;
      NSColor *color = [shadow.shadowColor copy];
      [_color release];
      _color = color;
   }
   return self;
}

- (BOOL)isEqual:(id)object {
   if (self == object)
      return YES;
   if (![object isKindOfClass:[NSShadow class]])
      return NO;
   NSShadow *other = (NSShadow *)object;
   if (_offset.width != other.shadowOffset.width ||
       _offset.height != other.shadowOffset.height ||
       _blurRadius != other.shadowBlurRadius)
      return NO;
   if (_color == other.shadowColor)
      return YES;
   if (_color == nil || other.shadowColor == nil)
      return NO;
   return [_color isEqual:other.shadowColor];
}

- (NSUInteger)hash {
   NSUInteger hash = (NSUInteger)_offset.width * 31u + (NSUInteger)_offset.height;
   hash = hash * 31u + (NSUInteger)_blurRadius;
   hash = hash * 31u + [_color hash];
   return hash;
}

-(id)initWithCoder:(NSCoder *)coder {
   self=[self init];
   if(self!=nil){
      if([coder allowsKeyedCoding]){
         _offset=[coder decodeSizeForKey:@"NSOffset"];
         _blurRadius=[coder decodeDoubleForKey:@"NSBlurRadius"];
         NSColor *color=[coder decodeObjectForKey:@"NSColor"];
         if(color!=nil){
            [_color release];
            _color=[color copy];
         }
      } else {
         NSSize offset;
         float blur=0.0f;
         id color=nil;
         [coder decodeValueOfObjCType:@encode(NSSize) at:&offset];
         [coder decodeValueOfObjCType:@encode(float) at:&blur];
         color=[coder decodeObject];
         _offset=offset;
         _blurRadius=blur;
         if(color!=nil){
            [_color release];
            _color=[color copy];
         }
      }
   }
   return self;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
      [coder encodeSize:_offset forKey:@"NSOffset"];
      [coder encodeDouble:_blurRadius forKey:@"NSBlurRadius"];
      [coder encodeObject:_color forKey:@"NSColor"];
   } else {
      NSSize offset=_offset;
      float blur=(float)_blurRadius;
      [coder encodeValueOfObjCType:@encode(NSSize) at:&offset];
      [coder encodeValueOfObjCType:@encode(float) at:&blur];
      [coder encodeObject:_color];
   }
}

-(id)copyWithZone:(NSZone *)zone {
   NSShadow *copy=NSCopyObject(self,0,zone);
   
   copy->_color=[_color copy];
   
   return copy;
}

-(NSSize)shadowOffset {
   return _offset;
}

-(NSColor *)shadowColor {
   return _color;
}

-(CGFloat)shadowBlurRadius {
   return _blurRadius;
}

-(void)setShadowOffset:(NSSize)offset {
   _offset=offset;
}

-(void)setShadowColor:(NSColor *)color {
   color=[color copy];
   [_color release];
   _color=color;
}

-(void)setShadowBlurRadius:(CGFloat)radius {
   _blurRadius=radius;
}

-(void)set {
   CGContextRef context=[[NSGraphicsContext currentContext] graphicsPort];
   CGColorRef   color=[_color CGColorRef];
   
   CGContextSetShadowWithColor(context,_offset,_blurRadius,color);

   CGColorRelease(color);
}

@end

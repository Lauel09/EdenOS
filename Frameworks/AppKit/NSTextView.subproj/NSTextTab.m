/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <Foundation/NSKeyedArchiver.h>

#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSTextTab.h>

NSString *NSTabColumnTerminatorsAttributeName = @"NSTabColumnTerminatorsAttributeName";

@implementation NSTextTab

- (id)initWithTextAlignment:(NSTextAlignment)alignment location:(CGFloat)location options:(NSDictionary *)options
{
    NSTextTabType type = NSLeftTabStopType;
    switch (alignment) {
        case NSLeftTextAlignment:
        case NSJustifiedTextAlignment:
            type = NSLeftTabStopType;
            break;
        
        case NSRightTextAlignment:
            type = NSRightTabStopType;
            break;
            
        case NSCenterTextAlignment:
            type = NSCenterTabStopType;
            break;
    
        case NSNaturalTextAlignment:
            if ([[NSParagraphStyle defaultParagraphStyle] baseWritingDirection] == NSWritingDirectionRightToLeft) {
                type = NSRightTabStopType;
            }
            break;
    }
    self = [self initWithType:type location:location];
    if (self != nil) {
        [_options release];
        _options = [options copy];
    }
    return self;
}

-(id)initWithType:(NSTextTabType)type location:(CGFloat)location {
   self = [super init];
   if (self != nil) {
      _type=type;
      _location=location;
      if (type == NSDecimalTabStopType) {
         _options = [[NSDictionary alloc] initWithObjectsAndKeys:
            [NSCharacterSet decimalDigitCharacterSet], NSTabColumnTerminatorsAttributeName, nil];
      } else {
         _options = [[NSDictionary alloc] init];
      }
   }
   return self;
}

- (void)dealloc {
   [_options release];
   [super dealloc];
}

- (id)initWithCoder:(NSCoder *)aDecoder
{
	if ((self = [super init])) {
		if ([aDecoder isKindOfClass: [NSKeyedUnarchiver class]]) {
			_type = [aDecoder decodeIntForKey: @"Type"];
			_location = [aDecoder decodeDoubleForKey: @"Location"];
		} else {
			int type=0;
			double location=0.0;
			[aDecoder decodeValueOfObjCType:@encode(int) at:&type];
			[aDecoder decodeValueOfObjCType:@encode(double) at:&location];
			_type=(NSTextTabType)type;
			_location=(CGFloat)location;
		}
		if (_type == NSDecimalTabStopType) {
			_options = [[NSDictionary alloc] initWithObjectsAndKeys:
				[NSCharacterSet decimalDigitCharacterSet], NSTabColumnTerminatorsAttributeName, nil];
		} else if (_options == nil) {
			_options = [[NSDictionary alloc] init];
		}
	}
	return self;
}

- (void)encodeWithCoder:(NSCoder *)aCoder
{
	if ([aCoder isKindOfClass: [NSKeyedArchiver class]]) {
		[aCoder encodeInt: _type forKey: @"Type"];
		[aCoder encodeDouble: _location forKey: @"Location"];
	} else {
		int type=(int)_type;
		double location=(double)_location;
		[aCoder encodeValueOfObjCType:@encode(int) at:&type];
		[aCoder encodeValueOfObjCType:@encode(double) at:&location];
	}
}

-(id)copyWithZone:(NSZone *)zone {
   return [self retain];
}

- (NSTextAlignment)alignment {
    
    NSTextAlignment alignment = NSLeftTextAlignment;

    switch (_type) {
        case NSLeftTabStopType:
            alignment = NSLeftTextAlignment;
            break;
        case NSRightTabStopType:
            alignment = NSRightTextAlignment;
            break;
        case NSCenterTabStopType:
            alignment = NSCenterTextAlignment;
            break;
        case NSDecimalTabStopType:
            alignment = NSNaturalTextAlignment;
            break;
    }
    
    return alignment;
}

-(NSDictionary *)options {
    return _options != nil ? _options : [NSDictionary dictionary];
}

-(NSTextTabType)tabStopType {
   return _type;
}

-(CGFloat)location {
   return _location;
}

- (BOOL)isEqual:(id)object
{
    if (self == object)  {
        return YES;
    }
    if (![object isKindOfClass:[NSTextTab class]]) {
        return NO;
    }
    NSTextTab *other = (NSTextTab *)object;
    return self.location == other.location && self.tabStopType == other.tabStopType;
}
@end

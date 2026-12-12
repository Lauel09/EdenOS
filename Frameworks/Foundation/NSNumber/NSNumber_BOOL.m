/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import "NSNumber_BOOL.h"
#import <Foundation/NSStringFormatter.h>

#if defined(__APPLE__)
#import "NSNumber_BOOL_const.h"
#else
#import "NSNumber_BOOL_const_impl.h"
#endif

@implementation NSNumber_BOOL

/* Boolean singletons are CF booleans, so CFHash/CFEqual (no dispatch for CF
   instances) give Apple's hashes and keep -hash/-isEqual consistent with CF. */
-(NSUInteger)hash { return (NSUInteger)CFHash((CFTypeRef)self); }
-(BOOL)isEqual:other {
   if(other==nil)
    return NO;
   if(![other isKindOfClass:objc_lookUpClass("NSNumber")])
    return NO;
   return (BOOL)CFEqual((CFTypeRef)self, (CFTypeRef)other);
}

NSNumber *NSNumber_BOOLNew(NSZone *zone,BOOL value) {
   return value?kNSNumberTrue:kNSNumberFalse;
}

+ (id) allocWithZone:(NSZone *)zone {
   [NSException raise:NSInternalInconsistencyException format:@"Private class NSNumber_BOOL is not intended to be alloced."];
   return nil;
}

// Being constant singletons (doubletons?), boolean numbers can't be released.
-(void)dealloc {
   return;
   [super dealloc];  // Silence compiler warning
}

-(id)retain {
   return self;
}


- (oneway void)release
{
}


-(id)autorelease {
   return self;
}

-(NSUInteger)retainCount {
   /* Host probe: [__NSCFBoolean retainCount] == 1, not UINT_MAX. */
   return 1;
}

-(void)getValue:(void *)value {
   *((BOOL *)value)=((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(const char *)objCType {
   /* Host probe: [__NSCFBoolean objCType] is "c" (char), not "B". */
   return @encode(char);
}

-(char)charValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(unsigned char)unsignedCharValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(short)shortValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(unsigned short)unsignedShortValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(int)intValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(unsigned int)unsignedIntValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(long)longValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(unsigned long)unsignedLongValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(long long)longLongValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(unsigned long long)unsignedLongLongValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(float)floatValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(double)doubleValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(BOOL)boolValue {
   return ((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(NSInteger)integerValue {
   return (NSInteger)((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(NSUInteger)unsignedIntegerValue {
   return (NSUInteger)((self == (id)kCFBooleanTrue) ? 1 : 0);
}

-(NSString *)descriptionWithLocale:(NSDictionary *)locale {
   // Apple: NSNumber's boolean singletons are __NSCFBoolean and describe as
   // "1"/"0".  In ravyn NSNumber_BOOLNew() returns CoreFoundation's
   // kCFBooleanTrue/False, whose storage is only CFRuntimeBase -- reading the
   // declared _value ivar at that offset returned garbage ("-96"/"-32").
   // Derive the value from the singleton identity instead (host probe:
   // X5-fprobe S1_desc_numbool).
   int value = ((id)self == (id)kCFBooleanTrue) ? 1 : 0;
   return NSStringWithFormatAndLocale(@"%i",locale,value);
}

@end

#import <Foundation/NSCFTypeID.h>

@implementation NSNumber_BOOL (CFTypeID)

- (unsigned) _cfTypeID
{
   return kNSCFTypeBoolean;
}

@end

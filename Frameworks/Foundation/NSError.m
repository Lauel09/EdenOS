/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSError.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSZone.h>
#include <string.h>
#include <errno.h>

NSString * const NSPOSIXErrorDomain=@"NSPOSIXErrorDomain";
NSString * const NSOSStatusErrorDomain=@"NSOSStatusErrorDomain";
NSString * const NSWINSOCKErrorDomain=@"NSWINSOCKErrorDomain";
NSString * const NSWin32ErrorDomain=@"NSWin32ErrorDomain";
NSString * const NSCocoaErrorDomain=@"NSCocoaErrorDomain";

NSString * const NSUnderlyingErrorKey=@"NSUnderlyingErrorKey";
NSString * const NSLocalizedDescriptionKey=@"NSLocalizedDescriptionKey";
NSString * const NSLocalizedFailureReasonErrorKey=@"NSLocalizedFailureReasonErrorKey";
NSString * const NSLocalizedRecoveryOptionsErrorKey=@"NSLocalizedRecoveryOptionsErrorKey";
NSString * const NSLocalizedRecoverySuggestionErrorKey=@"NSLocalizedRecoverySuggestionErrorKey";
NSString * const NSRecoveryAttempterErrorKey=@"NSRecoveryAttempterErrorKey";

@implementation NSError

-initWithDomain:(NSString *)domain code:(NSInteger)code userInfo:(NSDictionary *)userInfo {
   _domain=[domain copy];
   _code=code;
   _userInfo=[userInfo retain];
   return self;
}

-(void)dealloc {
   [_domain release];
   [_userInfo release];
   [super dealloc];
}

-(void)encodeWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
}

-initWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
   return self;
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

+errorWithDomain:(NSString *)domain code:(NSInteger)code userInfo:(NSDictionary *)userInfo {
   return [[[self alloc] initWithDomain:domain code:code userInfo:userInfo] autorelease];
}

-(NSString *)domain {
   return _domain;
}

-(NSInteger)code {
   return _code;
}

-(NSDictionary *)userInfo {
   return _userInfo;
}

/* Apple's NSError presentation strings (public API / host probe only).
 * -description always quotes the short domain description, and only appends
 * UserInfo when the dictionary is non-empty. */
-(NSString *)_shortDescription {
   if ([_domain isEqualToString:NSPOSIXErrorDomain]) {
      const char *s = strerror((int)_code);
      if (s != NULL) return [NSString stringWithUTF8String:s];
   }
   if ([_domain isEqualToString:NSCocoaErrorDomain]) {
      switch (_code) {
         case 1: return @"The operation couldn’t be completed. (Cocoa error 1.)";
         case 4: return @"The file doesn’t exist.";
         case 5: return @"The file couldn’t be saved.";
         case 2048: {
            NSString *ld = [_userInfo objectForKey:NSLocalizedDescriptionKey];
            if (ld != nil) return ld;
            id v = [_userInfo objectForKey:@"NSInvalidValue"];
            if (v != nil) return [NSString stringWithFormat:@"The value “%@” is invalid.", v];
            return @"The value is invalid.";
         }
         default: break;
      }
   }
   NSString *localizedDescription = [_userInfo objectForKey:NSLocalizedDescriptionKey];
   if (localizedDescription != nil) return localizedDescription;
   return [NSString stringWithFormat:@"(%@ error %ld)", _domain, (long)_code];
}

-(NSString *)localizedDescription {
   NSString *localizedDescription = [_userInfo objectForKey:NSLocalizedDescriptionKey];
   if (localizedDescription != nil)
      return localizedDescription;

   NSString *shortDesc = [self _shortDescription];
   if ([shortDesc hasPrefix:@"("]) {
      return [NSString stringWithFormat:@"The operation couldn’t be completed. %@", shortDesc];
   }
   if ([_domain isEqualToString:NSPOSIXErrorDomain])
      return [NSString stringWithFormat:@"The operation couldn’t be completed. %@", shortDesc];
   return shortDesc;
}

-(NSString *)localizedFailureReason {
   return [_userInfo objectForKey:NSLocalizedFailureReasonErrorKey];
}

-(NSArray *)localizedRecoveryOptions {
   return [_userInfo objectForKey:NSLocalizedRecoveryOptionsErrorKey];
}

-(NSString *)localizedRecoverySuggestion {
   return [_userInfo objectForKey:NSLocalizedRecoverySuggestionErrorKey];
}

-(id)recoveryAttempter {
   return [_userInfo objectForKey:NSRecoveryAttempterErrorKey];
}

-(id)description {
   NSString *result = [NSString stringWithFormat:@"Error Domain=%@ Code=%ld \"%@\"",
                       _domain, (long)_code, [self _shortDescription]];
   if ([_userInfo count] > 0)
      result = [result stringByAppendingFormat:@" UserInfo=%@", _userInfo];
   return result;
}

@end

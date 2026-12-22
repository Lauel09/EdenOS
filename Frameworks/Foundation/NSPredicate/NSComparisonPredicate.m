/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSArray.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSComparisonPredicate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSExpression.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSRegularExpression.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSTextCheckingResult.h>
#import "NSExpression_operator.h"
#include <stdlib.h>

static BOOL edenLikeMatch(NSString *string, NSString *pattern) {
   NSUInteger s = 0, p = 0, starP = NSNotFound, starS = 0;
   NSUInteger slen = [string length], plen = [pattern length];
   while (s < slen) {
      if (p < plen) {
         unichar pc = [pattern characterAtIndex:p];
         if (pc == '*') {
            starP = p++;
            starS = s;
            continue;
         }
         if (pc == '?') {
            p++;
            s++;
            continue;
         }
         if (pc == '\\' && p + 1 < plen) {
            if ([string characterAtIndex:s] == [pattern characterAtIndex:p + 1]) {
               p += 2;
               s++;
               continue;
            }
         } else if ([string characterAtIndex:s] == pc) {
            p++;
            s++;
            continue;
         }
      }
      if (starP != NSNotFound) {
         p = starP + 1;
         s = ++starS;
         continue;
      }
      return NO;
   }
   while (p < plen && [pattern characterAtIndex:p] == '*')
      p++;
   return p == plen;
}

@implementation NSComparisonPredicate

+ (BOOL)supportsSecureCoding {
   return YES;
}

- initWithLeftExpression:(NSExpression *)left
         rightExpression:(NSExpression *)right
                modifier:(NSComparisonPredicateModifier)modifier
                    type:(NSPredicateOperatorType)type
                 options:(NSUInteger)options {
   _left = [left retain];
   _right = [right retain];
   _modifier = modifier;
   _type = type;
   _options = options;
   _customSelector = NULL;
   return self;
}

- initWithLeftExpression:(NSExpression *)left
         rightExpression:(NSExpression *)right
          customSelector:(SEL)selector {
   _left = [left retain];
   _right = [right retain];
   _modifier = NSDirectPredicateModifier;
   _type = NSCustomSelectorPredicateOperatorType;
   _options = 0;
   _customSelector = selector;
   return self;
}

- (void)dealloc {
   [_left release];
   [_right release];
   [super dealloc];
}

- (id)initWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      NSSet *exprClasses = [NSSet setWithObject:[NSExpression class]];
      _left = [[coder decodeObjectOfClasses:exprClasses forKey:@"NSLeftExpression"] retain];
      _right = [[coder decodeObjectOfClasses:exprClasses forKey:@"NSRightExpression"] retain];
      _modifier = (NSComparisonPredicateModifier)[coder decodeIntegerForKey:@"NSComparisonPredicateModifier"];
      _type = (NSPredicateOperatorType)[coder decodeIntegerForKey:@"NSPredicateOperatorType"];
      _options = (NSUInteger)[coder decodeIntegerForKey:@"NSComparisonPredicateOptions"];
      NSString *selName = [coder decodeObjectOfClass:[NSString class] forKey:@"NSCustomSelector"];
      _customSelector = (selName != nil) ? NSSelectorFromString(selName) : NULL;
   } else {
      _left = [[coder decodeObject] retain];
      _right = [[coder decodeObject] retain];
      [coder decodeValueOfObjCType:@encode(NSComparisonPredicateModifier) at:&_modifier];
      [coder decodeValueOfObjCType:@encode(NSPredicateOperatorType) at:&_type];
      [coder decodeValueOfObjCType:@encode(NSUInteger) at:&_options];
      NSString *selName = [coder decodeObject];
      _customSelector = (selName != nil) ? NSSelectorFromString(selName) : NULL;
   }
   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      [coder encodeObject:_left forKey:@"NSLeftExpression"];
      [coder encodeObject:_right forKey:@"NSRightExpression"];
      [coder encodeInteger:(NSInteger)_modifier forKey:@"NSComparisonPredicateModifier"];
      [coder encodeInteger:(NSInteger)_type forKey:@"NSPredicateOperatorType"];
      [coder encodeInteger:(NSInteger)_options forKey:@"NSComparisonPredicateOptions"];
      if (_customSelector != NULL) {
         [coder encodeObject:NSStringFromSelector(_customSelector) forKey:@"NSCustomSelector"];
      }
   } else {
      [coder encodeObject:_left];
      [coder encodeObject:_right];
      [coder encodeValueOfObjCType:@encode(NSComparisonPredicateModifier) at:&_modifier];
      [coder encodeValueOfObjCType:@encode(NSPredicateOperatorType) at:&_type];
      [coder encodeValueOfObjCType:@encode(NSUInteger) at:&_options];
      [coder encodeObject:(_customSelector != NULL) ? NSStringFromSelector(_customSelector) : nil];
   }
}

- (void)allowEvaluation {
   [_left allowEvaluation];
   [_right allowEvaluation];
}

- copyWithZone:(NSZone *)zone {
   return [self retain];
}

+ (NSPredicate *)predicateWithLeftExpression:(NSExpression *)left
                             rightExpression:(NSExpression *)right
                                    modifier:(NSComparisonPredicateModifier)modifier
                                        type:(NSPredicateOperatorType)type
                                     options:(NSUInteger)options {
   return [[[self alloc] initWithLeftExpression:left
                                rightExpression:right
                                       modifier:modifier
                                           type:type
                                        options:options] autorelease];
}

+ (NSPredicate *)predicateWithLeftExpression:(NSExpression *)left
                             rightExpression:(NSExpression *)right
                              customSelector:(SEL)selector {
   return [[[self alloc] initWithLeftExpression:left
                                rightExpression:right
                                 customSelector:selector] autorelease];
}

- (NSString *)predicateFormat {
   NSMutableString *result = [NSMutableString string];
   NSString *operator = nil;
   NSString *options;

   switch (_modifier) {
      case NSDirectPredicateModifier:
         break;

      case NSAllPredicateModifier:
         [result appendFormat:@"ALL "];
         break;

      case NSAnyPredicateModifier:
         [result appendFormat:@"ANY "];
         break;
   }

   if (_options & NSCaseInsensitivePredicateOption)
      if (_options & NSDiacriticInsensitivePredicateOption)
         options = @"[cd]";
      else
         options = @"[c]";
   else if (_options & NSDiacriticInsensitivePredicateOption)
      options = @"[d]";
   else
      options = @"";

   switch (_type) {
      case NSLessThanPredicateOperatorType:
         operator = @"<";
         break;

      case NSLessThanOrEqualToPredicateOperatorType:
         operator = @"<=";
         break;

      case NSGreaterThanPredicateOperatorType:
         operator = @">";
         break;

      case NSGreaterThanOrEqualToPredicateOperatorType:
         operator = @">=";
         break;

      case NSEqualToPredicateOperatorType:
         operator = @"==";
         break;

      case NSNotEqualToPredicateOperatorType:
         operator = @"!=";
         break;

      case NSMatchesPredicateOperatorType:
         operator = @"MATCHES";
         break;

      case NSLikePredicateOperatorType:
         operator = @"LIKE";
         break;

      case NSBeginsWithPredicateOperatorType:
         operator = @"BEGINSWITH";
         break;

      case NSEndsWithPredicateOperatorType:
         operator = @"ENDSWITH";
         break;

      case NSInPredicateOperatorType:
         operator = @"IN";
         break;

      case NSContainsPredicateOperatorType:
         operator = @"CONTAINS";
         break;

      case NSBetweenPredicateOperatorType:
         operator = @"BETWEEN";
         break;

      // FIX, not right
      case NSCustomSelectorPredicateOperatorType:
         operator = [NSString stringWithFormat:@"@selector(%s)", sel_getName(_customSelector)];
         break;
   }

   [result appendFormat:@"%@ %@%@ %@", _left, operator, options, _right];

   return result;
}

- (NSPredicate *)predicateWithSubstitutionVariables:(NSDictionary *)variables {
   NSExpression *left = [_left _expressionWithSubstitutionVariables:variables];
   NSExpression *right = [_right _expressionWithSubstitutionVariables:variables];

   if (_type != NSCustomSelectorPredicateOperatorType)
      return [NSComparisonPredicate predicateWithLeftExpression:left
                                                rightExpression:right
                                                       modifier:_modifier
                                                           type:_type
                                                        options:_options];
   else
      return [NSComparisonPredicate predicateWithLeftExpression:left
                                                rightExpression:right
                                                 customSelector:_customSelector];
}

- (NSExpression *)leftExpression {
   return _left;
}

- (NSExpression *)rightExpression {
   return _right;
}

- (NSPredicateOperatorType)predicateOperatorType {
   return _type;
}

- (NSComparisonPredicateModifier)comparisonPredicateModifier {
   return _modifier;
}

- (NSUInteger)options {
   return _options;
}

- (SEL)customSelector {
   return _customSelector;
}

- (BOOL)_evaluateValue:leftResult withObject:object context:(NSDictionary *)context {
   id rightResult = [_right expressionValueWithObject:object context:(NSMutableDictionary *)context];
   NSStringCompareOptions compareOptions = 0;

   BOOL selfIsNil = (leftResult == nil || [leftResult isEqual:[NSNull null]]);
   BOOL objectIsNil = (rightResult == nil || [rightResult isEqual:[NSNull null]]);

   if (selfIsNil || objectIsNil)
      return (selfIsNil == objectIsNil && _type == NSEqualToPredicateOperatorType);

   if (_options & NSCaseInsensitivePredicateOption)
      compareOptions |= NSCaseInsensitiveSearch;
   if (_options & NSDiacriticInsensitivePredicateOption)
      compareOptions |= NSDiacriticInsensitiveSearch;

   switch (_type) {
      case NSLessThanPredicateOperatorType:
         if ([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]])
            return ([leftResult compare:rightResult options:compareOptions] == NSOrderedAscending) ? YES : NO;
         return ([leftResult compare:rightResult] == NSOrderedAscending) ? YES : NO;

      case NSLessThanOrEqualToPredicateOperatorType: {
         NSComparisonResult check =
             ([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]])
                 ? [leftResult compare:rightResult options:compareOptions]
                 : [leftResult compare:rightResult];
         return (check == NSOrderedAscending || check == NSOrderedSame) ? YES : NO;
      }

      case NSGreaterThanPredicateOperatorType:
         if ([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]])
            return ([leftResult compare:rightResult options:compareOptions] == NSOrderedDescending) ? YES : NO;
         return ([leftResult compare:rightResult] == NSOrderedDescending) ? YES : NO;

      case NSGreaterThanOrEqualToPredicateOperatorType: {
         NSComparisonResult check =
             ([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]])
                 ? [leftResult compare:rightResult options:compareOptions]
                 : [leftResult compare:rightResult];
         return (check == NSOrderedDescending || check == NSOrderedSame) ? YES : NO;
      }

      case NSEqualToPredicateOperatorType:
         if ([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]])
            return ([leftResult compare:rightResult options:compareOptions] == NSOrderedSame) ? YES : NO;
         return [leftResult isEqual:rightResult];

      case NSNotEqualToPredicateOperatorType:
         if ([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]])
            return ([leftResult compare:rightResult options:compareOptions] != NSOrderedSame) ? YES : NO;
         return ![leftResult isEqual:rightResult];

      case NSMatchesPredicateOperatorType: {
         if (![leftResult isKindOfClass:[NSString class]] || ![rightResult isKindOfClass:[NSString class]])
            [NSException raise:NSInvalidArgumentException
                        format:@"MATCHES requires strings, got %@ and %@", [leftResult class], [rightResult class]];
         NSString *target = leftResult;
         NSString *pattern = rightResult;
         if (_options & NSDiacriticInsensitivePredicateOption) {
            target = [target stringByFoldingWithOptions:NSDiacriticInsensitiveSearch locale:nil];
            pattern = [pattern stringByFoldingWithOptions:NSDiacriticInsensitiveSearch locale:nil];
         }
         NSRegularExpressionOptions regexOptions = 0;
         if (_options & NSCaseInsensitivePredicateOption)
            regexOptions |= NSRegularExpressionCaseInsensitive;
         NSError *error = nil;
         NSRegularExpression *regex = [NSRegularExpression regularExpressionWithPattern:pattern
                                                                                options:regexOptions
                                                                                  error:&error];
         if (regex == nil)
            [NSException raise:NSInternalInconsistencyException
                        format:@"MATCHES invalid pattern %@: %@", rightResult, error];
         NSTextCheckingResult *match = [regex firstMatchInString:target
                                                         options:0
                                                           range:NSMakeRange(0, [target length])];
         if (match == nil)
            return NO;
         NSRange range = [match range];
         return (range.location == 0 && range.length == [target length]) ? YES : NO;
      }

      case NSLikePredicateOperatorType: {
         if (![leftResult isKindOfClass:[NSString class]] || ![rightResult isKindOfClass:[NSString class]])
            [NSException raise:NSInvalidArgumentException
                        format:@"LIKE requires strings, got %@ and %@", [leftResult class], [rightResult class]];
         NSString *target = leftResult;
         NSString *pattern = rightResult;
         if (compareOptions != 0) {
            target = [target stringByFoldingWithOptions:compareOptions locale:nil];
            pattern = [pattern stringByFoldingWithOptions:compareOptions locale:nil];
         }
         return edenLikeMatch(target, pattern) ? YES : NO;
      }

      case NSBeginsWithPredicateOperatorType: {
         if (![leftResult isKindOfClass:[NSString class]] || ![rightResult isKindOfClass:[NSString class]])
            [NSException raise:NSInvalidArgumentException
                        format:@"BEGINSWITH requires strings, got %@ and %@", [leftResult class], [rightResult class]];
         if ([rightResult length] == 0)
            return NO;
         NSRange found = [leftResult rangeOfString:rightResult options:(compareOptions | NSAnchoredSearch)];
         return (found.location == 0) ? YES : NO;
      }

      case NSEndsWithPredicateOperatorType: {
         if (![leftResult isKindOfClass:[NSString class]] || ![rightResult isKindOfClass:[NSString class]])
            [NSException raise:NSInvalidArgumentException
                        format:@"ENDSWITH requires strings, got %@ and %@", [leftResult class], [rightResult class]];
         if ([rightResult length] == 0)
            return NO;
         NSRange found = [leftResult rangeOfString:rightResult
                                           options:(compareOptions | NSAnchoredSearch | NSBackwardsSearch)];
         return (found.location != NSNotFound) ? YES : NO;
      }

      case NSInPredicateOperatorType:
         if ([rightResult isKindOfClass:[NSString class]]) {
            if (![leftResult isKindOfClass:[NSString class]])
               [NSException raise:NSInvalidArgumentException
                           format:@"IN with a string on the right requires a string on the left, got %@",
                                  [leftResult class]];
            return ([rightResult rangeOfString:leftResult options:compareOptions].location != NSNotFound) ? YES : NO;
         }
         if ([rightResult isKindOfClass:[NSArray class]] || [rightResult isKindOfClass:[NSSet class]])
            return [rightResult containsObject:leftResult];
         if ([rightResult isKindOfClass:[NSDictionary class]])
            return [[rightResult allValues] containsObject:leftResult];
         [NSException raise:NSInvalidArgumentException
                     format:@"IN operator requires a collection or string on the right, got %@", [rightResult class]];
         return NO;

      case NSContainsPredicateOperatorType: {
         if ([leftResult isKindOfClass:[NSString class]]) {
            if (![rightResult isKindOfClass:[NSString class]])
               [NSException raise:NSInvalidArgumentException
                           format:@"CONTAINS with a string on the left requires a string on the right, got %@",
                                  [rightResult class]];
            if ([rightResult length] == 0)
               return NO;
            return ([leftResult rangeOfString:rightResult options:compareOptions].location != NSNotFound) ? YES : NO;
         }
         if ([leftResult isKindOfClass:[NSArray class]] || [leftResult isKindOfClass:[NSSet class]])
            return [leftResult containsObject:rightResult];
         if ([leftResult isKindOfClass:[NSDictionary class]])
            return [[leftResult allValues] containsObject:rightResult];
         if ([leftResult isKindOfClass:[NSNull class]])
            return NO;
         [NSException raise:NSInvalidArgumentException
                     format:@"CONTAINS requires a string or collection on the left, got %@", [leftResult class]];
         return NO;
      }

      case NSCustomSelectorPredicateOperatorType: {
         BOOL (*function)(id, SEL, id) = (BOOL(*)(id, SEL, id))[leftResult methodForSelector:_customSelector];

         return function(leftResult, _customSelector, rightResult);
      }
      case NSBetweenPredicateOperatorType: {
         if (![rightResult isKindOfClass:[NSArray class]] || [rightResult count] < 2)
            return NO;
         id first = [rightResult objectAtIndex:0], last = [rightResult objectAtIndex:[rightResult count] - 1];
         return ([leftResult compare:first] != NSOrderedAscending &&
                 [leftResult compare:last] != NSOrderedDescending)
                    ? YES
                    : NO;
      }
      default:
         return NO;
   }
}

- (BOOL)evaluateWithObject:(id)object {
   return [self evaluateWithObject:object substitutionVariables:nil];
}

- (BOOL)evaluateWithObject:(id)object substitutionVariables:(NSDictionary *)bindings {
   NSDictionary *context = bindings ? bindings : [NSDictionary dictionary];
   NSMutableArray *values = [NSMutableArray array];
   NSComparisonPredicateModifier modifier = [self comparisonPredicateModifier];
   id leftValue = [[self leftExpression] expressionValueWithObject:object context:(NSMutableDictionary *)context];

   if (modifier == NSDirectPredicateModifier) {
      if (leftValue == nil)
         leftValue = [NSNull null];

      [values addObject:leftValue];
   } else {
      if ([[self leftExpression] expressionType] != NSKeyPathExpressionType ||
          !([leftValue isKindOfClass:[NSArray class]] || [leftValue isKindOfClass:[NSSet class]]))
         [NSException raise:NSInvalidArgumentException
                     format:@"The left hand side for an ALL or ANY operator must be either an NSArray or an NSSet"];
      [values addObjectsFromArray:leftValue];
   }

   BOOL result = (modifier == NSAllPredicateModifier);
   NSEnumerator *e = [values objectEnumerator];
   id value;
   while ((value = [e nextObject]) != nil) {
      BOOL eval = [self _evaluateValue:value withObject:(id)object context:context];

      if (eval == (modifier != NSAllPredicateModifier))
         return eval;
   }

   return result;
}

@end

/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSComparisonPredicate.h>
#import <Foundation/NSExpression.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSString.h>
#import <Foundation/NSRegularExpression.h>
#import <Foundation/NSTextCheckingResult.h>
#import "NSExpression_operator.h"
#include <stdlib.h>

static BOOL edenIsCombiningMark(unichar c) {
    return (c >= 0x0300 && c <= 0x036F) || (c >= 0x1AB0 && c <= 0x1AFF) ||
           (c >= 0x1DC0 && c <= 0x1DFF) || (c >= 0x20D0 && c <= 0x20FF) ||
           (c >= 0xFE20 && c <= 0xFE2F);
}

static NSString *foldDiacritics(NSString *string) {
    NSString *decomposed = [string decomposedStringWithCanonicalMapping];
    NSUInteger length = [decomposed length];
    unichar *buffer = malloc(length * sizeof(unichar));
    [decomposed getCharacters:buffer];
    NSUInteger kept = 0;
    for (NSUInteger i = 0; i < length; i++)
        if (!edenIsCombiningMark(buffer[i]))
            buffer[kept++] = buffer[i];
    NSString *result = [NSString stringWithCharacters:buffer length:kept];
    free(buffer);
    return [result precomposedStringWithCanonicalMapping];
}

static BOOL edenLikeMatch(NSString *string, NSString *pattern) {
    NSUInteger s = 0, p = 0, starP = NSNotFound, starS = 0;
    NSUInteger slen = [string length], plen = [pattern length];
    while (s < slen) {
        if (p < plen) {
            unichar pc = [pattern characterAtIndex:p];
            if (pc == '*') { starP = p++; starS = s; continue; }
            if (pc == '?') { p++; s++; continue; }
            if (pc == '\\' && p + 1 < plen) {
                if ([string characterAtIndex:s] == [pattern characterAtIndex:p + 1]) { p += 2; s++; continue; }
            } else if ([string characterAtIndex:s] == pc) { p++; s++; continue; }
        }
        if (starP != NSNotFound) { p = starP + 1; s = ++starS; continue; }
        return NO;
    }
    while (p < plen && [pattern characterAtIndex:p] == '*') p++;
    return p == plen;
}

@implementation NSComparisonPredicate

-initWithLeftExpression:(NSExpression *)left rightExpression:(NSExpression *)right modifier:(NSComparisonPredicateModifier)modifier type:(NSPredicateOperatorType)type options:(NSUInteger)options {
   _left=[left retain];
   _right=[right retain];
   _modifier=modifier;
   _type=type;
   _options=options;
   _customSelector=NULL;
   return self;
}

-initWithLeftExpression:(NSExpression *)left rightExpression:(NSExpression *)right customSelector:(SEL)selector {
   _left=[left retain];
   _right=[right retain];
   _modifier=NSDirectPredicateModifier;
   _type=NSCustomSelectorPredicateOperatorType;
   _options=0;
   _customSelector=selector;
   return self;
}

-(void)dealloc {
   [_left release];
   [_right release];
   [super dealloc];
}

-initWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
   return self;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

+(NSPredicate *)predicateWithLeftExpression:(NSExpression *)left rightExpression:(NSExpression *)right modifier:(NSComparisonPredicateModifier)modifier type:(NSPredicateOperatorType)type options:(NSUInteger)options {
   return [[[self alloc] initWithLeftExpression:left rightExpression:right modifier:modifier type:type options:options] autorelease];
}

+(NSPredicate *)predicateWithLeftExpression:(NSExpression *)left rightExpression:(NSExpression *)right customSelector:(SEL)selector {
   return [[[self alloc] initWithLeftExpression:left rightExpression:right customSelector:selector] autorelease];
}

-(NSString *)predicateFormat {
   NSMutableString *result=[NSMutableString string];
   NSString        *operator=nil;
   NSString        *options;
   
   switch(_modifier){
    case NSDirectPredicateModifier:
     break;

    case NSAllPredicateModifier:
     [result appendFormat:@"ALL "];
     break;

    case NSAnyPredicateModifier:
     [result appendFormat:@"ANY "];
     break;
   }
   
   if(_options&NSCaseInsensitivePredicateOption)
    if(_options&NSDiacriticInsensitivePredicateOption)
     options=@"[cd]";
    else
     options=@"[c]";
   else if(_options&NSDiacriticInsensitivePredicateOption)
    options=@"[d]";
   else
    options=@"";
       
   switch(_type){
   
    case NSLessThanPredicateOperatorType:
     operator=@"<";
     break;
     
    case NSLessThanOrEqualToPredicateOperatorType:
     operator=@"<=";
     break;
     
    case NSGreaterThanPredicateOperatorType:
     operator=@">";
     break;
     
    case NSGreaterThanOrEqualToPredicateOperatorType:
     operator=@">=";
     break;
     
    case NSEqualToPredicateOperatorType:
     operator=@"==";
     break;
     
    case NSNotEqualToPredicateOperatorType:
     operator=@"!=";
     break;
     
    case NSMatchesPredicateOperatorType:
     operator=@"MATCHES";
     break;
     
    case NSLikePredicateOperatorType:
     operator=@"LIKE";
     break;
     
    case NSBeginsWithPredicateOperatorType:
     operator=@"BEGINSWITH";
     break;
     
    case NSEndsWithPredicateOperatorType:
     operator=@"ENDSWITH";
     break;
     
    case NSInPredicateOperatorType:
     operator=@"IN";
     break;

    case NSContainsPredicateOperatorType:
     operator=@"CONTAINS";
     break;

    case NSBetweenPredicateOperatorType:
     operator=@"BETWEEN";
     break;
    
    // FIX, not right
    case NSCustomSelectorPredicateOperatorType:
     operator=[NSString stringWithFormat:@"@selector(%s)",sel_getName(_customSelector)];
     break;
     
   }
   
   [result appendFormat:@"%@ %@%@ %@",_left,operator,options,_right];
     
   return result;
}

-(NSPredicate *)predicateWithSubstitutionVariables:(NSDictionary *)variables {
   NSExpression *left=[_left _expressionWithSubstitutionVariables:variables];
   NSExpression *right=[_right _expressionWithSubstitutionVariables:variables];
   
   if(_type!=NSCustomSelectorPredicateOperatorType)
    return [NSComparisonPredicate predicateWithLeftExpression:left rightExpression:right modifier:_modifier type:_type options:_options];
   else
    return [NSComparisonPredicate predicateWithLeftExpression:left rightExpression:right customSelector:_customSelector];
}

-(NSExpression *)leftExpression {
   return _left;
}

-(NSExpression *)rightExpression {
   return _right;
}

-(NSPredicateOperatorType)predicateOperatorType {
   return _type;
}

-(NSComparisonPredicateModifier)comparisonPredicateModifier {
   return _modifier;
}

-(NSUInteger)options {
   return _options;
}

-(SEL)customSelector {
   return _customSelector;
}

-(BOOL)_evaluateValue:leftResult withObject:object context:(NSDictionary *)context {
   id rightResult=[_right expressionValueWithObject:object context:(NSMutableDictionary *)context];
   NSUInteger compareOptions=0;
   
   BOOL selfIsNil = (leftResult == nil || [leftResult isEqual:[NSNull null]]);
   BOOL objectIsNil = (rightResult == nil || [rightResult isEqual:[NSNull null]]);
	
   if (selfIsNil || objectIsNil)
    return (selfIsNil == objectIsNil && _type == NSEqualToPredicateOperatorType);

   if(!(_options & NSDiacriticInsensitivePredicateOption))
     compareOptions |= NSLiteralSearch;
   if(_options & NSCaseInsensitivePredicateOption)
     compareOptions |= NSCaseInsensitiveSearch;

   switch(_type){
   
    case NSLessThanPredicateOperatorType:
     return ([leftResult compare:rightResult]==NSOrderedAscending)?YES:NO;
     
    case NSLessThanOrEqualToPredicateOperatorType:{
      NSComparisonResult check=[leftResult compare:rightResult];
      
      return (check==NSOrderedAscending || check==NSOrderedSame)?YES:NO;
     }
     
    case NSGreaterThanPredicateOperatorType:
     return ([leftResult compare:rightResult]==NSOrderedDescending)?YES:NO;
     
    case NSGreaterThanOrEqualToPredicateOperatorType:{
      NSComparisonResult check=[leftResult compare:rightResult];
      
      return (check==NSOrderedDescending || check==NSOrderedSame)?YES:NO;
     }
     
    case NSEqualToPredicateOperatorType:
     if([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]]) {
      if(_options & NSDiacriticInsensitivePredicateOption)
       return [foldDiacritics(leftResult) isEqualToString:foldDiacritics(rightResult)] ||
              ([leftResult compare:rightResult options:compareOptions]==NSOrderedSame)?YES:NO;
      return ([leftResult compare:rightResult options:compareOptions]==NSOrderedSame)?YES:NO;
     }
     return [leftResult isEqual:rightResult];
     
    case NSNotEqualToPredicateOperatorType:
     if([leftResult isKindOfClass:[NSString class]] && [rightResult isKindOfClass:[NSString class]]) {
      if(_options & NSDiacriticInsensitivePredicateOption)
       return !([foldDiacritics(leftResult) isEqualToString:foldDiacritics(rightResult)] ||
              ([leftResult compare:rightResult options:compareOptions]==NSOrderedSame))?YES:NO;
      return ([leftResult compare:rightResult options:compareOptions]!=NSOrderedSame)?YES:NO;
     }
     return ![leftResult isEqual:rightResult];
     
    case NSMatchesPredicateOperatorType: {
     if(![leftResult isKindOfClass:[NSString class]] || ![rightResult isKindOfClass:[NSString class]])
      [NSException raise:NSInvalidArgumentException format:@"MATCHES requires strings, got %@ and %@", [leftResult class], [rightResult class]];
     NSRegularExpressionOptions regexOptions=0;
     if(_options & NSCaseInsensitivePredicateOption)
      regexOptions|=NSRegularExpressionCaseInsensitive;
     NSError *error=nil;
     NSRegularExpression *regex=[NSRegularExpression regularExpressionWithPattern:rightResult options:regexOptions error:&error];
     if(regex==nil)
      [NSException raise:NSInternalInconsistencyException format:@"MATCHES invalid pattern %@: %@", rightResult, error];
     NSTextCheckingResult *match=[regex firstMatchInString:leftResult options:0 range:NSMakeRange(0,[leftResult length])];
     if(match==nil)
      return NO;
     NSRange range=[match range];
     return (range.location==0 && range.length==[leftResult length])?YES:NO;
    }
     
    case NSLikePredicateOperatorType: {
     if(![leftResult isKindOfClass:[NSString class]] || ![rightResult isKindOfClass:[NSString class]])
      [NSException raise:NSInvalidArgumentException format:@"LIKE requires strings, got %@ and %@", [leftResult class], [rightResult class]];
     if(_options & NSCaseInsensitivePredicateOption)
      return edenLikeMatch([leftResult lowercaseString], [rightResult lowercaseString])?YES:NO;
     return edenLikeMatch(leftResult, rightResult)?YES:NO;
    }
     
    case NSBeginsWithPredicateOperatorType:{
      NSRange range = NSMakeRange(0,[rightResult length]);
      return ([leftResult compare:rightResult options:compareOptions range:range]==NSOrderedSame)?YES:NO;
     }
     
    case NSEndsWithPredicateOperatorType:{
      NSRange range = NSMakeRange([leftResult length] - [rightResult length],[rightResult length]);
      
      return ([leftResult compare:rightResult options:compareOptions range:range]==NSOrderedSame)?YES:NO;
     }
     
    case NSInPredicateOperatorType:
     if ([rightResult isKindOfClass:[NSString class]]){
      if(![leftResult isKindOfClass:[NSString class]])
       [NSException raise:NSInvalidArgumentException format:@"IN with a string on the right requires a string on the left, got %@", [leftResult class]];
      return ([rightResult rangeOfString:leftResult options:compareOptions].location!=NSNotFound)?YES:NO;
     }
     if ([rightResult isKindOfClass:[NSArray class]] || [rightResult isKindOfClass:[NSSet class]])
      return [rightResult containsObject:leftResult];
     if ([rightResult isKindOfClass:[NSDictionary class]])
      return [[rightResult allValues] containsObject:leftResult];
     [NSException raise:NSInvalidArgumentException format:@"IN operator requires a collection or string on the right, got %@", [rightResult class]];
     return NO;
     
    case NSContainsPredicateOperatorType: {
     if ([leftResult isKindOfClass:[NSString class]]) {
      if (![rightResult isKindOfClass:[NSString class]])
       [NSException raise:NSInvalidArgumentException format:@"CONTAINS with a string on the left requires a string on the right, got %@", [rightResult class]];
      if ([rightResult length] == 0)
       return NO;
      NSString *haystack = leftResult, *needle = rightResult;
      if (_options & NSDiacriticInsensitivePredicateOption) {
       haystack = foldDiacritics(haystack);
       needle = foldDiacritics(needle);
      }
      if ([haystack rangeOfString:needle options:compareOptions].location != NSNotFound)
       return YES;
      if (!(_options & NSDiacriticInsensitivePredicateOption))
       return ([[haystack precomposedStringWithCanonicalMapping]
                rangeOfString:[needle precomposedStringWithCanonicalMapping]
                options:compareOptions].location != NSNotFound) ? YES : NO;
      return NO;
     }
     if ([leftResult isKindOfClass:[NSArray class]] || [leftResult isKindOfClass:[NSSet class]])
      return [leftResult containsObject:rightResult];
     if ([leftResult isKindOfClass:[NSDictionary class]])
      return [[leftResult allValues] containsObject:rightResult];
     if ([leftResult isKindOfClass:[NSNull class]])
      return NO;
     [NSException raise:NSInvalidArgumentException format:@"CONTAINS requires a string or collection on the left, got %@", [leftResult class]];
     return NO;
    }

    case NSCustomSelectorPredicateOperatorType:{
      BOOL (*function)(id,SEL,id)=(BOOL (*)(id,SEL,id))[leftResult methodForSelector:_customSelector];
      
      return function(leftResult,_customSelector,rightResult);
     }
    case NSBetweenPredicateOperatorType:{
      if(![rightResult isKindOfClass:[NSArray class]] || [rightResult count]<2)
       return NO;
      id first=[rightResult objectAtIndex:0], last=[rightResult objectAtIndex:[rightResult count]-1];
      return ([leftResult compare:first]!=NSOrderedAscending &&
              [leftResult compare:last]!=NSOrderedDescending)?YES:NO;
     }
    default:
     return NO;
   }
}

-(BOOL)evaluateWithObject:(id)object{
   return [self evaluateWithObject:object substitutionVariables:nil];
}

-(BOOL)evaluateWithObject:(id)object substitutionVariables:(NSDictionary *)bindings{
   NSDictionary *context = bindings ? bindings : [NSDictionary dictionary];
   NSMutableArray *values = [NSMutableArray array];
   NSComparisonPredicateModifier modifier = [self comparisonPredicateModifier];
   id leftValue = [[self leftExpression] expressionValueWithObject:object context:(NSMutableDictionary *)context];
	
   if(modifier==NSDirectPredicateModifier){
/* It is possible for an expression to return nil (constant or keypath for example), comparisons consider
   NSNull and nil equal (right?), so we just use NSNull here since you can use nil in an array */
   
    if(leftValue==nil)
     leftValue=[NSNull null];
     
    [values addObject:leftValue];
   }
   else{		
    if ([[self leftExpression] expressionType] != NSKeyPathExpressionType || !([leftValue isKindOfClass:[NSArray class]] || [leftValue isKindOfClass:[NSSet class]]))
     [NSException raise:NSInvalidArgumentException format:@"The left hand side for an ALL or ANY operator must be either an NSArray or an NSSet"];
    [values addObjectsFromArray:leftValue];
   }
	
   BOOL result = (modifier == NSAllPredicateModifier);
   NSEnumerator *e = [values objectEnumerator];
   id value;
   while ((value = [e nextObject])!=nil) {
    BOOL eval = [self _evaluateValue:value withObject:(id)object context:context];
    
    if (eval == (modifier != NSAllPredicateModifier))
     return eval;		
   }

   return result;
}


@end

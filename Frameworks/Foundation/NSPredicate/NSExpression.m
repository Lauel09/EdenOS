/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSExpression.h>
#import <Foundation/NSException.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSKeyValueCoding.h>
#import <Foundation/NSDictionary.h>
#import "NSExpression_constant.h"
#import "NSExpression_self.h"
#import "NSExpression_function.h"
#import "NSExpression_variable.h"
#import "NSExpression_keypath.h"
#import "NSExpression_operator.h"
#import "NSExpression_array.h"
#import <Foundation/NSPredicate.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSMutableSet.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNull.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSInvocation.h>
#import <Foundation/NSMethodSignature.h>
#import <string.h>
#import <stdlib.h>

/* ---- Remaining expression kinds (SDK NSExpression.h; host-pinned by
   F155 pred3-expr2). Types: aggregate 14, union 5, intersect 6, minus 7,
   anyKey 15, block 19, conditional 20, target-function 4. ---- */

#import <Foundation/NSCoder.h>

@interface EdenAggExpression : NSExpression { NSArray *_children; }
- initWithChildren:(NSArray *)children;
@end
@implementation EdenAggExpression
+ (BOOL)supportsSecureCoding { return YES; }
- initWithChildren:(NSArray *)children {
   [super initWithExpressionType:NSAggregateExpressionType];
   _children = [children retain];
   return self;
}
- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil) return nil;
   _type = NSAggregateExpressionType;
   NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSExpression class], nil];
   _children = [[coder decodeObjectOfClasses:classes forKey:@"NSChildren"] retain];
   return self;
}
- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   [coder encodeObject:_children forKey:@"NSChildren"];
}
- (void)allowEvaluation {
   for (NSExpression *e in _children) [e allowEvaluation];
}
- (void)dealloc { [_children release]; [super dealloc]; }
- expressionValueWithObject:object context:(NSMutableDictionary *)context {
   NSMutableArray *values = [NSMutableArray array];
   for (NSExpression *e in _children) {
      id v = [e expressionValueWithObject:object context:context];
      [values addObject:v ? v : (id)[NSNull null]];
   }
   return values;
}
- (NSString *)description {
   NSMutableString *r = [NSMutableString stringWithString:@"{"];
   BOOL first = YES;
   for (NSExpression *e in _children) {
      if (!first) [r appendString:@", "];
      first = NO;
      [r appendString:[e description]];
   }
   [r appendString:@"}"];
   return r;
}
- (NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
   NSMutableArray *a = [NSMutableArray array];
   for (NSExpression *e in _children) [a addObject:[e _expressionWithSubstitutionVariables:variables]];
   return [[[EdenAggExpression allocWithZone:NULL] initWithChildren:a] autorelease];
}
@end

@interface EdenSetExpression : NSExpression { NSExpression *_left; NSExpression *_right; }
- initWithLeft:(NSExpression *)left right:(NSExpression *)right type:(NSExpressionType)type;
@end
@implementation EdenSetExpression
+ (BOOL)supportsSecureCoding { return YES; }
- initWithLeft:(NSExpression *)left right:(NSExpression *)right type:(NSExpressionType)type {
   [super initWithExpressionType:type];
   _left = [left retain]; _right = [right retain];
   return self;
}
- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil) return nil;
   _left = [[coder decodeObjectOfClass:[NSExpression class] forKey:@"NSLeft"] retain];
   _right = [[coder decodeObjectOfClass:[NSExpression class] forKey:@"NSRight"] retain];
   return self;
}
- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   [coder encodeObject:_left forKey:@"NSLeft"];
   [coder encodeObject:_right forKey:@"NSRight"];
}
- (void)allowEvaluation {
   [_left allowEvaluation];
   [_right allowEvaluation];
}
- (void)dealloc { [_left release]; [_right release]; [super dealloc]; }
static NSMutableSet *edenSetOf(id v) {
   if ([v isKindOfClass:[NSMutableSet class]]) return [NSMutableSet setWithSet:v];
   if ([v isKindOfClass:[NSSet class]]) return [NSMutableSet setWithSet:v];
   if ([v isKindOfClass:[NSArray class]]) return [NSMutableSet setWithArray:v];
   return [NSMutableSet set];
}
- expressionValueWithObject:object context:(NSMutableDictionary *)context {
   NSMutableSet *l = edenSetOf([_left expressionValueWithObject:object context:context]);
   NSMutableSet *r = edenSetOf([_right expressionValueWithObject:object context:context]);
   if (_type == NSUnionSetExpressionType) [l unionSet:r];
   else if (_type == NSIntersectSetExpressionType) [l intersectSet:r];
   else [l minusSet:r];
   return [NSSet setWithSet:l];
}
- (NSString *)description {
   const char *op = (_type == NSUnionSetExpressionType) ? "UNION"
                  : (_type == NSIntersectSetExpressionType) ? "INTERSECT" : "MINUS";
   return [NSString stringWithFormat:@"%@ %s %@", _left, op, _right];
}
- (NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
   return [[[EdenSetExpression allocWithZone:NULL]
      initWithLeft:[_left _expressionWithSubstitutionVariables:variables]
             right:[_right _expressionWithSubstitutionVariables:variables] type:_type] autorelease];
}
@end

@interface EdenAnyKeyExpression : NSExpression
@end
@implementation EdenAnyKeyExpression
+ (BOOL)supportsSecureCoding { return YES; }
- init { return [super initWithExpressionType:NSAnyKeyExpressionType]; }
- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil) return nil;
   _type = NSAnyKeyExpressionType;
   return self;
}
- expressionValueWithObject:object context:(NSMutableDictionary *)context {
   [NSException raise:NSInvalidArgumentException
               format:@"Cannot evaluate an ANYKEY predicate in memory.  This predicate is for Spotlight use only."];
   return nil;
}
- (NSString *)description { return @"ANYKEY"; }
@end

@interface EdenConditionalExpression : NSExpression { NSPredicate *_predicate; NSExpression *_trueE; NSExpression *_falseE; }
- initWithPredicate:(NSPredicate *)p trueExpression:(NSExpression *)t falseExpression:(NSExpression *)f;
@end
@implementation EdenConditionalExpression
+ (BOOL)supportsSecureCoding { return YES; }
- initWithPredicate:(NSPredicate *)p trueExpression:(NSExpression *)t falseExpression:(NSExpression *)f {
   [super initWithExpressionType:NSConditionalExpressionType];
   _predicate = [p retain]; _trueE = [t retain]; _falseE = [f retain];
   return self;
}
- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil) return nil;
   _type = NSConditionalExpressionType;
   _predicate = [[coder decodeObjectOfClass:[NSPredicate class] forKey:@"NSPredicate"] retain];
   _trueE = [[coder decodeObjectOfClass:[NSExpression class] forKey:@"NSTrueExpression"] retain];
   _falseE = [[coder decodeObjectOfClass:[NSExpression class] forKey:@"NSFalseExpression"] retain];
   return self;
}
- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   [coder encodeObject:_predicate forKey:@"NSPredicate"];
   [coder encodeObject:_trueE forKey:@"NSTrueExpression"];
   [coder encodeObject:_falseE forKey:@"NSFalseExpression"];
}
- (void)allowEvaluation {
   [_predicate allowEvaluation];
   [_trueE allowEvaluation];
   [_falseE allowEvaluation];
}
- (void)dealloc { [_predicate release]; [_trueE release]; [_falseE release]; [super dealloc]; }
- (NSPredicate *)predicate { return _predicate; }
- (NSExpression *)trueExpression { return _trueE; }
- (NSExpression *)falseExpression { return _falseE; }
- expressionValueWithObject:object context:(NSMutableDictionary *)context {
   BOOL cond = [_predicate evaluateWithObject:object substitutionVariables:context];
   NSExpression *e = cond ? _trueE : _falseE;
   return [e expressionValueWithObject:object context:context];
}
- (NSString *)description {
   return [NSString stringWithFormat:@"TERNARY(%@, %@, %@)",
           [_predicate predicateFormat], [_trueE description], [_falseE description]];
}
- (NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
   return [[[EdenConditionalExpression allocWithZone:NULL]
      initWithPredicate:[_predicate predicateWithSubstitutionVariables:variables]
         trueExpression:[_trueE _expressionWithSubstitutionVariables:variables]
        falseExpression:[_falseE _expressionWithSubstitutionVariables:variables]] autorelease];
}
@end

@interface EdenBlockExpression : NSExpression {
   id (^_block)(id, NSArray *, NSMutableDictionary *);
   NSArray *_args;
}
- initWithBlock:(id (^)(id, NSArray *, NSMutableDictionary *))block arguments:(NSArray *)args;
@end
@implementation EdenBlockExpression
- initWithBlock:(id (^)(id, NSArray *, NSMutableDictionary *))block arguments:(NSArray *)args {
   [super initWithExpressionType:NSBlockExpressionType];
   _block = [block copy]; _args = [args retain];
   return self;
}
- (void)encodeWithCoder:(NSCoder *)coder {
   (void)coder;
   [NSException raise:NSInvalidArgumentException
               format:@"EdenBlockExpression cannot be encoded or decoded"];
}
- (void)dealloc { [_block release]; [_args release]; [super dealloc]; }
- (NSArray *)arguments { return _args; }
- expressionValueWithObject:object context:(NSMutableDictionary *)context {
   NSMutableArray *values = [NSMutableArray array];
   for (NSExpression *e in _args) {
      id v = [e expressionValueWithObject:object context:context];
      [values addObject:v ? v : (id)[NSNull null]];
   }
   return _block(object, values, context ? context : [NSMutableDictionary dictionary]);
}
- (NSString *)description { return @"BLOCK"; }
@end

@interface EdenTargetFunctionExpression : NSExpression {
   NSExpression *_operand; NSString *_selectorName; NSArray *_args;
}
- initWithOperand:(NSExpression *)operand selectorName:(NSString *)name arguments:(NSArray *)args;
@end
@implementation EdenTargetFunctionExpression
+ (BOOL)supportsSecureCoding { return YES; }
- initWithOperand:(NSExpression *)operand selectorName:(NSString *)name arguments:(NSArray *)args {
   [super initWithExpressionType:NSFunctionExpressionType];
   _operand = [operand retain]; _selectorName = [name copy]; _args = [args retain];
   return self;
}
- (id)initWithCoder:(NSCoder *)coder {
   self = [super initWithCoder:coder];
   if (self == nil) return nil;
   _type = NSFunctionExpressionType;
   _operand = [[coder decodeObjectOfClass:[NSExpression class] forKey:@"NSOperand"] retain];
   _selectorName = [[coder decodeObjectOfClass:[NSString class] forKey:@"NSSelectorName"] copy];
   NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSExpression class], nil];
   _args = [[coder decodeObjectOfClasses:classes forKey:@"NSArguments"] retain];
   return self;
}
- (void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   [coder encodeObject:_operand forKey:@"NSOperand"];
   [coder encodeObject:_selectorName forKey:@"NSSelectorName"];
   [coder encodeObject:_args forKey:@"NSArguments"];
}
- (void)allowEvaluation {
   [_operand allowEvaluation];
   for (NSExpression *e in _args) [e allowEvaluation];
}
- (void)dealloc { [_operand release]; [_selectorName release]; [_args release]; [super dealloc]; }
- (NSExpression *)operand { return _operand; }
- (NSArray *)arguments { return _args; }
- expressionValueWithObject:object context:(NSMutableDictionary *)context {
   id target = [_operand expressionValueWithObject:object context:context];
   SEL sel = sel_getUid([_selectorName UTF8String]);
   NSMutableArray *values = [NSMutableArray array];
   for (NSExpression *e in _args) {
      id v = [e expressionValueWithObject:object context:context];
      [values addObject:v ? v : (id)[NSNull null]];
   }
   if ([_args count] == 0)
      return [target performSelector:sel];
   if ([_args count] == 1)
      return [target performSelector:sel withObject:[values objectAtIndex:0]];
   if ([_args count] == 2)
      return [target performSelector:sel withObject:[values objectAtIndex:0]
                                   withObject:[values objectAtIndex:1]];
   NSMethodSignature *sig = [target methodSignatureForSelector:sel];
   NSInvocation *inv = [NSInvocation invocationWithMethodSignature:sig];
   [inv setTarget:target]; [inv setSelector:sel];
   NSUInteger i;
   for (i = 0; i < [values count]; i++) {
      id arg = [values objectAtIndex:i];
      [inv setArgument:&arg atIndex:2 + i];
   }
   [inv invoke];
   id result = nil;
   const char *rt = [sig methodReturnType];
   if (rt[0] == '@' || rt[0] == '#') [inv getReturnValue:&result];
   return result;
}
- (NSString *)description {
   return [NSString stringWithFormat:@"FUNCTION(%@, \"%@\")", [_operand description], _selectorName];
}
- (NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
   NSMutableArray *a = [NSMutableArray array];
   for (NSExpression *e in _args) [a addObject:[e _expressionWithSubstitutionVariables:variables]];
   return [[[EdenTargetFunctionExpression allocWithZone:NULL]
      initWithOperand:[_operand _expressionWithSubstitutionVariables:variables]
       selectorName:_selectorName arguments:a] autorelease];
}
@end

/* expressionWithFormat: "%@", "$var", keypaths, quoted strings, numbers,
   + - * / ** and parentheses. Host-pinned by F155 pred3-expr2. */
typedef struct {
   NSString *source;
   NSUInteger pos, len;
   NSArray *arrayArgs;
   va_list *listArgs;
   NSUInteger nextArg;
   BOOL failed;
} EdenExprScanner;

static void edenExprSkip(EdenExprScanner *sc) {
   while (sc->pos < sc->len) {
      unichar c = [sc->source characterAtIndex:sc->pos];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') sc->pos++;
      else break;
   }
}
static unichar edenExprPeek(EdenExprScanner *sc) {
   return sc->pos < sc->len ? [sc->source characterAtIndex:sc->pos] : 0;
}
static NSExpression *edenExprParse(EdenExprScanner *sc);
static NSExpression *edenExprPrimary(EdenExprScanner *sc) {
   edenExprSkip(sc);
   unichar c = edenExprPeek(sc);
   if (c == '(') {
      sc->pos++;
      NSExpression *e = edenExprParse(sc);
      edenExprSkip(sc);
      if (edenExprPeek(sc) == ')') sc->pos++; else sc->failed = YES;
      return e;
   }
   if (c == '%') {
      sc->pos++;
      if (edenExprPeek(sc) == '@') sc->pos++;
      id arg = nil;
      if (sc->arrayArgs != nil) {
         if (sc->nextArg < [sc->arrayArgs count]) arg = [sc->arrayArgs objectAtIndex:sc->nextArg];
      } else if (sc->listArgs != NULL) {
         arg = va_arg(*sc->listArgs, id);
      }
      sc->nextArg++;
      return [NSExpression expressionForConstantValue:arg];
   }
   if (c == '{') {
      sc->pos++;
      NSMutableArray *items = [NSMutableArray array];
      edenExprSkip(sc);
      if (edenExprPeek(sc) == '}') { sc->pos++; return [NSExpression_array expressionForArray:items]; }
      for (;;) {
         [items addObject:edenExprParse(sc)];
         edenExprSkip(sc);
         if (edenExprPeek(sc) == ',') { sc->pos++; continue; }
         if (edenExprPeek(sc) == '}') sc->pos++;
         break;
      }
      return [NSExpression_array expressionForArray:items];
   }
   if (c == '"' || c == '\'') {
      unichar quote = c; sc->pos++;
      NSMutableString *str = [NSMutableString string];
      while (sc->pos < sc->len) {
         unichar ch = [sc->source characterAtIndex:sc->pos++];
         if (ch == quote) break;
         if (ch == '\\' && sc->pos < sc->len) {
            unichar esc = [sc->source characterAtIndex:sc->pos++];
            [str appendFormat:@"%C", esc == 'n' ? (unichar)'\n' : esc == 't' ? (unichar)'\t' : esc];
         } else [str appendFormat:@"%C", ch];
      }
      return [NSExpression expressionForConstantValue:str];
   }
   if (c == '$') {
      sc->pos++;
      NSUInteger start = sc->pos;
      while (sc->pos < sc->len) {
         unichar ch = [sc->source characterAtIndex:sc->pos];
         if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
             (ch >= '0' && ch <= '9') || ch == '_') sc->pos++;
         else break;
      }
      NSString *name = [sc->source substringWithRange:NSMakeRange(start, sc->pos - start)];
      return [NSExpression expressionForVariable:name];
   }
   if ((c >= '0' && c <= '9') || c == '.') {
      NSUInteger start = sc->pos;
      BOOL isDouble = NO;
      while (sc->pos < sc->len) {
         unichar ch = [sc->source characterAtIndex:sc->pos];
         if (ch >= '0' && ch <= '9') sc->pos++;
         else if (ch == '.') { isDouble = YES; sc->pos++; }
         else if (ch == 'e' || ch == 'E') {
            isDouble = YES; sc->pos++;
            unichar s = edenExprPeek(sc);
            if (s == '+' || s == '-') sc->pos++;
         } else break;
      }
      NSString *text = [sc->source substringWithRange:NSMakeRange(start, sc->pos - start)];
      if (isDouble) return [NSExpression expressionForConstantValue:[NSNumber numberWithDouble:[text doubleValue]]];
      return [NSExpression expressionForConstantValue:[NSNumber numberWithLongLong:[text longLongValue]]];
   }
   if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '@') {
      NSUInteger start = sc->pos;
      while (sc->pos < sc->len) {
         unichar ch = [sc->source characterAtIndex:sc->pos];
         if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
             (ch >= '0' && ch <= '9') || ch == '_' || ch == '.' || ch == '@') sc->pos++;
         else break;
      }
      NSString *name = [sc->source substringWithRange:NSMakeRange(start, sc->pos - start)];
      if ([name isEqualToString:@"SELF"]) return [NSExpression expressionForEvaluatedObject];
      return [NSExpression expressionForKeyPath:name];
   }
   sc->failed = YES;
   return [NSExpression expressionForConstantValue:nil];
}
static NSExpression *edenExprUnary(EdenExprScanner *sc) {
   edenExprSkip(sc);
   if (edenExprPeek(sc) == '-') {
      sc->pos++;
      NSExpression *inner = edenExprUnary(sc);
      return [NSExpression_operator expressionForOperator:NSExpressionOperatorNegate
                                                arguments:[NSArray arrayWithObject:inner]];
   }
   if (edenExprPeek(sc) == '+') sc->pos++;
   return edenExprPrimary(sc);
}
static NSExpression *edenExprBinary(EdenExprScanner *sc, NSExpression *left, NSExpression *right, NSExpressionOperator op) {
   /* Host-pinned (F155 fmtExpr1): parsed arithmetic is a function expression. */
   NSString *name = nil;
   switch (op) {
      case NSExpressionOperatorAdd: name = @"add:to:"; break;
      case NSExpressionOperatorSubtract: name = @"from:subtract:"; break;
      case NSExpressionOperatorMultiply: name = @"multiply:by:"; break;
      case NSExpressionOperatorDivide: name = @"divide:by:"; break;
      case NSExpressionOperatorExp: name = @"raise:toPower:"; break;
      default: break;
   }
   if (name != nil)
      return [NSExpression expressionForFunction:name arguments:[NSArray arrayWithObjects:left, right, nil]];
   return [NSExpression_operator expressionForOperator:op arguments:[NSArray arrayWithObjects:left, right, nil]];
}
static NSExpression *edenExprPower(EdenExprScanner *sc) {
   NSExpression *left = edenExprUnary(sc);
   edenExprSkip(sc);
   if (edenExprPeek(sc) == '*' && sc->pos + 1 < sc->len &&
       [sc->source characterAtIndex:sc->pos + 1] == '*') {
      sc->pos += 2;
      return edenExprBinary(sc, left, edenExprUnary(sc), NSExpressionOperatorExp);
   }
   return left;
}
static NSExpression *edenExprTerm(EdenExprScanner *sc) {
   NSExpression *left = edenExprPower(sc);
   for (;;) {
      edenExprSkip(sc);
      unichar c = edenExprPeek(sc);
      if (c == '*' && !(sc->pos + 1 < sc->len && [sc->source characterAtIndex:sc->pos + 1] == '*')) {
         sc->pos++; left = edenExprBinary(sc, left, edenExprPower(sc), NSExpressionOperatorMultiply);
      } else if (c == '/') {
         sc->pos++; left = edenExprBinary(sc, left, edenExprPower(sc), NSExpressionOperatorDivide);
      } else if (c == '%') {
         sc->pos++;
         NSExpression *r = edenExprPower(sc);
         left = [NSExpression expressionForFunction:@"modulus:by:" arguments:[NSArray arrayWithObjects:left, r, nil]];
      } else break;
   }
   return left;
}
static NSExpression *edenExprParse(EdenExprScanner *sc) {
   NSExpression *left = edenExprTerm(sc);
   for (;;) {
      edenExprSkip(sc);
      unichar c = edenExprPeek(sc);
      if (c == '+') { sc->pos++; left = edenExprBinary(sc, left, edenExprTerm(sc), NSExpressionOperatorAdd); }
      else if (c == '-') { sc->pos++; left = edenExprBinary(sc, left, edenExprTerm(sc), NSExpressionOperatorSubtract); }
      else break;
   }
   return left;
}

@implementation NSExpression

+ (BOOL)supportsSecureCoding {
   return YES;
}

- initWithExpressionType:(NSExpressionType)type {
   _type = type;
   return self;
}

- (id)initWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      _type = (NSExpressionType)[coder decodeIntegerForKey:@"NSExpressionType"];
   } else {
      [coder decodeValueOfObjCType:@encode(NSExpressionType) at:&_type];
   }
   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      [coder encodeInteger:(NSInteger)_type forKey:@"NSExpressionType"];
   } else {
      [coder encodeValueOfObjCType:@encode(NSExpressionType) at:&_type];
   }
}

- (void)allowEvaluation {
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

+(NSExpression *)expressionForConstantValue:value {
   return [[[NSExpression_constant allocWithZone:NULL] initWithValue:value] autorelease];
}

+(NSExpression *)expressionForEvaluatedObject {
   return [[[NSExpression_self allocWithZone:NULL] init] autorelease];
}

+(NSExpression *)expressionForVariable:(NSString *)string {
   return [[[NSExpression_variable allocWithZone:NULL] initWithVariable:string] autorelease];
}

+(NSExpression *)expressionForKeyPath:(NSString *)keyPath {
   return [[[NSExpression_keypath allocWithZone:NULL] initWithKeyPath:keyPath] autorelease];
}

+(NSExpression *)expressionForFunction:(NSString *)name arguments:(NSArray *)arguments {
   /* SDK NSExpression.h predefined function selectors; host throws at once on a bad name. */
   static NSString *supported[] = {
      @"sum:", @"count:", @"min:", @"max:", @"average:", @"median:", @"mode:", @"stddev:",
      @"add:to:", @"from:subtract:", @"multiply:by:", @"divide:by:", @"modulus:by:",
      @"sqrt:", @"log:", @"ln:", @"raise:toPower:", @"exp:", @"floor:", @"ceiling:",
      @"abs:", @"trunc:", @"uppercase:", @"lowercase:", @"canonical:", @"random", @"randomn:",
      @"now", @"bitwiseAnd:with:", @"bitwiseOr:with:", @"bitwiseXor:with:",
      @"leftshift:by:", @"rightshift:by:", @"onesComplement:", @"noindex:",
      @"distanceToLocation:fromLocation:", @"length:", @"castObject:toType:",
      @"objectFrom:withIndex:", nil};
   NSUInteger i;
   for (i = 0; supported[i] != nil; i++)
      if ([name isEqualToString:supported[i]])
         return [[[NSExpression_function allocWithZone:NULL] initWithName:name arguments:arguments] autorelease];
   [NSException raise:NSInternalInconsistencyException format:@"%@ is not a supported method.", name];
   return nil;
}

+(NSExpression *)expressionForKeyPathLeft:(NSExpression *)left right:(NSExpression *)right {
   return nil;
}

+(NSExpression *)expressionForFunction:(NSExpression *)target selectorName:(NSString *)name arguments:(NSArray *)parameters {
   return [[[EdenTargetFunctionExpression allocWithZone:NULL] initWithOperand:target selectorName:name arguments:parameters] autorelease];
}

+(NSExpression *)expressionForAggregate:(NSArray *)subexpressions {
   return [[[EdenAggExpression allocWithZone:NULL] initWithChildren:subexpressions] autorelease];
}

+(NSExpression *)expressionForUnionSet:(NSExpression *)left with:(NSExpression *)right {
   return [[[EdenSetExpression allocWithZone:NULL] initWithLeft:left right:right type:NSUnionSetExpressionType] autorelease];
}

+(NSExpression *)expressionForIntersectSet:(NSExpression *)left with:(NSExpression *)right {
   return [[[EdenSetExpression allocWithZone:NULL] initWithLeft:left right:right type:NSIntersectSetExpressionType] autorelease];
}

+(NSExpression *)expressionForMinusSet:(NSExpression *)left with:(NSExpression *)right {
   return [[[EdenSetExpression allocWithZone:NULL] initWithLeft:left right:right type:NSMinusSetExpressionType] autorelease];
}

+(NSExpression *)expressionForAnyKey {
   return [[[EdenAnyKeyExpression allocWithZone:NULL] init] autorelease];
}

+(NSExpression *)expressionForBlock:(id (^)(id, NSArray *, NSMutableDictionary *))block arguments:(NSArray *)arguments {
   return [[[EdenBlockExpression allocWithZone:NULL] initWithBlock:block arguments:arguments] autorelease];
}

+(NSExpression *)expressionForConditional:(NSPredicate *)predicate trueExpression:(NSExpression *)trueExpression falseExpression:(NSExpression *)falseExpression {
   return [[[EdenConditionalExpression allocWithZone:NULL] initWithPredicate:predicate trueExpression:trueExpression falseExpression:falseExpression] autorelease];
}

+(NSExpression *)_edenExpressionWithFormat:(NSString *)format arrayArgs:(NSArray *)arrayArgs listArgs:(va_list *)listArgs {
   EdenExprScanner sc;
   memset(&sc, 0, sizeof(sc));
   sc.source = format; sc.len = [format length]; sc.arrayArgs = arrayArgs; sc.listArgs = listArgs;
   NSExpression *result = edenExprParse(&sc);
   edenExprSkip(&sc);
   if (sc.failed || sc.pos < sc.len)
      [NSException raise:NSInvalidArgumentException format:@"Unable to parse the format string \"%@\"", format];
   return result;
}

+(NSExpression *)expressionWithFormat:(NSString *)expressionFormat argumentArray:(NSArray *)arguments {
   return [self _edenExpressionWithFormat:expressionFormat arrayArgs:arguments listArgs:NULL];
}

+(NSExpression *)expressionWithFormat:(NSString *)expressionFormat arguments:(va_list)argList {
   va_list copyList;
   va_copy(copyList, argList);
   NSExpression *result = [self _edenExpressionWithFormat:expressionFormat arrayArgs:nil listArgs:&copyList];
   va_end(copyList);
   return result;
}

+(NSExpression *)expressionWithFormat:(NSString *)expressionFormat, ... {
   va_list args;
   va_start(args, expressionFormat);
   NSExpression *result = [self _edenExpressionWithFormat:expressionFormat arrayArgs:nil listArgs:&args];
   va_end(args);
   return result;
}

-(NSExpressionType)expressionType {
   return _type;
}

-constantValue {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSConstantValueExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-(NSString *)variable {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSVariableExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-(NSString *)keyPath {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSKeyPathExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-(NSString *)function {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSFunctionExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-(NSArray *)arguments {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSFunctionExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-(NSExpression *)operand {
   NSUnimplementedMethod();
   return nil;
}

-(NSPredicate *)predicate {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSConditionalExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-(NSExpression *)trueExpression {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSConditionalExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-(NSExpression *)falseExpression {
   [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] is not of NSConditionalExpressionType",object_getClass(self),sel_getName(_cmd)];
   return nil;
}

-expressionValueWithObject:object context:(NSMutableDictionary *)context {
    NSUnimplementedMethod();
    return nil;
}

-(NSExpression *)_expressionWithSubstitutionVariables:(NSDictionary *)variables {
   return self;
}

@end

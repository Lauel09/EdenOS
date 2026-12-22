/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSCompoundPredicate.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>

@implementation NSCompoundPredicate

+ (BOOL)supportsSecureCoding {
   return YES;
}

- initWithType:(NSCompoundPredicateType)type subpredicates:(NSArray *)predicates {
   _type = type;
   _predicates = [predicates retain];
   return self;
}

- (id)initWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      _type = (NSCompoundPredicateType)[coder decodeIntegerForKey:@"NSCompoundPredicateType"];
      NSSet *classes = [NSSet setWithObjects:[NSArray class], [NSPredicate class], nil];
      _predicates = [[coder decodeObjectOfClasses:classes forKey:@"NSSubpredicates"] copy];
   } else {
      [coder decodeValueOfObjCType:@encode(NSCompoundPredicateType) at:&_type];
      _predicates = [[coder decodeObject] retain];
   }
   return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
   if ([coder allowsKeyedCoding]) {
      [coder encodeInteger:(NSInteger)_type forKey:@"NSCompoundPredicateType"];
      [coder encodeObject:_predicates forKey:@"NSSubpredicates"];
   } else {
      [coder encodeValueOfObjCType:@encode(NSCompoundPredicateType) at:&_type];
      [coder encodeObject:_predicates];
   }
}

- (void)allowEvaluation {
   for (NSPredicate *sub in _predicates) {
      [sub allowEvaluation];
   }
}

- (void)dealloc {
   [_predicates release];
   [super dealloc];
}

+(NSPredicate *)notPredicateWithSubpredicate:(NSPredicate *)predicate {
   return [[[self alloc] initWithType:NSNotPredicateType subpredicates:[NSArray arrayWithObject:predicate]] autorelease];
}


+(NSPredicate *)andPredicateWithSubpredicates:(NSArray *)predicates {
   return [[[self alloc] initWithType:NSAndPredicateType subpredicates:predicates] autorelease];
}

+(NSPredicate *)orPredicateWithSubpredicates:(NSArray *)predicates {
   return [[[self alloc] initWithType:NSOrPredicateType subpredicates:predicates] autorelease];
}

-(NSString *)predicateFormat {
   NSMutableString *result=[NSMutableString string];
   NSMutableArray  *args=[NSMutableArray array];
   NSInteger              i,count=[_predicates count];
   
   for(i=0;i<count;i++){
    NSPredicate *check=[_predicates objectAtIndex:i];
    NSString    *precedence=[check predicateFormat];
    
    if([check isKindOfClass:[NSCompoundPredicate class]])
     if([(NSCompoundPredicate *)check compoundPredicateType]!=_type)
      precedence=[NSString stringWithFormat:@"(%@)",precedence];
     
    [args addObject:precedence];
   }
   
   switch(_type){
    case NSNotPredicateType:
     [result appendFormat:@"NOT %@",[args objectAtIndex:0]];
     break;
     
    case NSAndPredicateType:
     [result appendFormat:@"%@ AND %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;

    case NSOrPredicateType:
     [result appendFormat:@"%@ OR %@",[args objectAtIndex:0],[args objectAtIndex:1]];
     break;
    }
   
   return result;
}

-(NSCompoundPredicateType)compoundPredicateType {
   return _type;
}

-(NSArray *)subpredicates {
   return _predicates;
}

-(BOOL)evaluateWithObject:object {
   return [self evaluateWithObject:object substitutionVariables:nil];
}

-(BOOL)evaluateWithObject:object substitutionVariables:(NSDictionary *)bindings {
   BOOL result=NO;
   NSInteger  i,count=[_predicates count];
   
   for(i=0;i<count;i++){
    NSPredicate *predicate=[_predicates objectAtIndex:i];
    
    switch(_type){
     case NSNotPredicateType:
      return ![predicate evaluateWithObject:object substitutionVariables:bindings];

     case NSAndPredicateType:
      if(i==0)
       result=[predicate evaluateWithObject:object substitutionVariables:bindings];
      else
       result=result && [predicate evaluateWithObject:object substitutionVariables:bindings];
      break;
      
     case NSOrPredicateType:
      if([predicate evaluateWithObject:object substitutionVariables:bindings])
       return YES;
      break;
    }
   }
   
   return result;
}

-(NSPredicate *)predicateWithSubstitutionVariables:(NSDictionary *)variables {
   NSMutableArray *subs=[NSMutableArray array];
   NSInteger  i,count=[_predicates count];
   for(i=0;i<count;i++)
    [subs addObject:[[_predicates objectAtIndex:i] predicateWithSubstitutionVariables:variables]];
   switch(_type){
    case NSNotPredicateType: return [NSCompoundPredicate notPredicateWithSubpredicate:[subs objectAtIndex:0]];
    case NSAndPredicateType: return [NSCompoundPredicate andPredicateWithSubpredicates:subs];
    case NSOrPredicateType: return [NSCompoundPredicate orPredicateWithSubpredicates:subs];
   }
   return self;
}

@end

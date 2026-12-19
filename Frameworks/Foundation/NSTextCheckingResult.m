#import <Foundation/NSTextCheckingResult.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSException.h>
#import <Foundation/NSNumber.h>
#include <stdlib.h>
#include <string.h>

@implementation NSTextCheckingResult

-initWithResultType:(NSTextCheckingType)resultType range:(NSRange)range properties:(NSDictionary *)properties {
   _resultType=resultType;
   _range=range;
   _ranges=NULL;
   _rangeCount=0;
   _properties=[properties copy];
   return self;
}

-initWithResultType:(NSTextCheckingType)resultType range:(NSRange)range ranges:(NSRange *)ranges count:(NSUInteger)count properties:(NSDictionary *)properties {
   self=[self initWithResultType:resultType range:range properties:properties];
   if(self!=nil && ranges!=NULL && count>0){
      _ranges=(NSRange *)malloc(sizeof(NSRange)*count);
      if(_ranges!=NULL){
         memcpy(_ranges,ranges,sizeof(NSRange)*count);
         _rangeCount=count;
      }
   }
   return self;
}

-initWithResultType:(NSTextCheckingType)resultType range:(NSRange)range property:property name:(NSString *)name {
   NSDictionary *properties=[NSDictionary dictionaryWithObject:property forKey:name];

   return [self initWithResultType:resultType range:range properties:properties];
}

-(void)dealloc {
   if(_ranges!=NULL)
      free(_ranges);
   [_properties release];
   [super dealloc];
}

-(NSUInteger)numberOfRanges {
   return _rangeCount>0?_rangeCount:1;
}

-(NSRange)rangeAtIndex:(NSUInteger)idx {
   if(idx==0)
      return _range;
   if(idx>=_rangeCount)
      [NSException raise:NSInvalidArgumentException format:
          @"*** -[%@ rangeAtIndex:]: index %lu out of bounds (%lu)",
          [self class], (unsigned long)idx, (unsigned long)(_rangeCount>0?_rangeCount:1)];
   return _ranges[idx];
}

+(NSTextCheckingResult *)addressCheckingResultWithRange:(NSRange)range components:(NSDictionary *)components {
   NSDictionary *props = components ? [NSDictionary dictionaryWithObject:components forKey:@"addressComponents"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeAddress range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)correctionCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacement {
   NSDictionary *props = replacement ? [NSDictionary dictionaryWithObject:replacement forKey:@"replacementString"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeCorrection range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)dashCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacement {
   NSDictionary *props = replacement ? [NSDictionary dictionaryWithObject:replacement forKey:@"replacementString"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeDash range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)dateCheckingResultWithRange:(NSRange)range date:(NSDate *)date {
   NSDictionary *props = date ? [NSDictionary dictionaryWithObject:date forKey:@"date"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeDate range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)dateCheckingResultWithRange:(NSRange)range date:(NSDate *)date timeZone:(NSTimeZone *)timeZone duration:(NSTimeInterval)duration {
   NSMutableDictionary *props = [NSMutableDictionary dictionary];
   if (date) [props setObject:date forKey:@"date"];
   if (timeZone) [props setObject:timeZone forKey:@"timeZone"];
   [props setObject:[NSNumber numberWithDouble:duration] forKey:@"duration"];
   return [[[self alloc] initWithResultType:NSTextCheckingTypeDate range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)grammarCheckingResultWithRange:(NSRange)range details:(NSArray *)details {
   NSDictionary *props = details ? [NSDictionary dictionaryWithObject:details forKey:@"grammarDetails"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeGrammar range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)linkCheckingResultWithRange:(NSRange)range URL:(NSURL *)url {
   NSDictionary *props = url ? [NSDictionary dictionaryWithObject:url forKey:@"URL"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeLink range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)orthographyCheckingResultWithRange:(NSRange)range orthography:(NSOrthography *)orthography {
   NSDictionary *props = orthography ? [NSDictionary dictionaryWithObject:orthography forKey:@"orthography"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeOrthography range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)quoteCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacement {
   NSDictionary *props = replacement ? [NSDictionary dictionaryWithObject:replacement forKey:@"replacementString"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeQuote range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)replacementCheckingResultWithRange:(NSRange)range replacementString:(NSString *)replacement {
   NSDictionary *props = replacement ? [NSDictionary dictionaryWithObject:replacement forKey:@"replacementString"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypeReplacement range:range properties:props] autorelease];
}

+(NSTextCheckingResult *)spellCheckingResultWithRange:(NSRange)range {
   return [[[self alloc] initWithResultType:NSTextCheckingTypeSpelling range:range properties:nil] autorelease];
}

+(NSTextCheckingResult *)phoneNumberCheckingResultWithRange:(NSRange)range phoneNumber:(NSString *)phoneNumber {
   NSDictionary *props = phoneNumber ? [NSDictionary dictionaryWithObject:phoneNumber forKey:@"phoneNumber"] : nil;
   return [[[self alloc] initWithResultType:NSTextCheckingTypePhoneNumber range:range properties:props] autorelease];
}

-(NSDictionary *)addressComponents {
   return [_properties objectForKey:@"addressComponents"];
}

-(NSDate *)date {
   return [_properties objectForKey:@"date"];
}

-(NSTimeInterval)duration {
   NSNumber *n = [_properties objectForKey:@"duration"];
   return n ? [n doubleValue] : 0.0;
}

-(NSArray *)grammarDetails {
   return [_properties objectForKey:@"grammarDetails"];
}

-(NSOrthography *)orthography {
   return [_properties objectForKey:@"orthography"];
}

-(NSString *)phoneNumber {
   return [_properties objectForKey:@"phoneNumber"];
}

-(NSRange)range {
    return _range;
}

-(NSString *)replacementString {
   return [_properties objectForKey:@"replacementString"];
}

-(NSTextCheckingType)resultType {
    return _resultType;
}

-(NSTimeZone *)timeZone {
   return [_properties objectForKey:@"timeZone"];
}

-(NSURL *)URL {
   return [_properties objectForKey:@"URL"];
}

@end

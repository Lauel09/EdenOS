/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSIndexSet.h>
#import <Foundation/NSMutableIndexSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSKeyValueCoding.h>
#import <Foundation/NSCoder.h> 
#import <Foundation/NSKeyedUnarchiver.h> 
#import <Foundation/NSNumber.h>

@implementation NSIndexSet

+indexSetWithIndexesInRange:(NSRange)range {
   return [[[self allocWithZone:NULL] initWithIndexesInRange:range] autorelease];
}

+indexSetWithIndex:(NSUInteger)index {
   return [[[self allocWithZone:NULL] initWithIndex:index] autorelease];
}

+indexSet {
   return [[[self allocWithZone:NULL] init] autorelease];
}

-initWithIndexSet:(NSIndexSet *)other {
   NSInteger i;
   
   _length=other->_length;
   _ranges=NSZoneMalloc([self zone],sizeof(NSRange)*((_length==0)?1:_length));
   for(i=0;i<_length;i++)
    _ranges[i]=other->_ranges[i];
   
   return self;
}

-initWithIndexesInRange:(NSRange)range {
   _length=(range.length==0)?0:1;
   _ranges=NSZoneMalloc([self zone],sizeof(NSRange));
   _ranges[0]=range;
   return self;
}

-initWithIndex:(NSUInteger)index {
   return [self initWithIndexesInRange:NSMakeRange(index,1)];
}

-init {
   return [self initWithIndexesInRange:NSMakeRange(0,0)];
}

-(void)dealloc {
   NSZoneFree([self zone],_ranges);
   [super dealloc];
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}

-mutableCopyWithZone:(NSZone *)zone {
   return [[NSMutableIndexSet allocWithZone:zone] initWithIndexSet:self];
}

-(BOOL)isEqualToIndexSet:(NSIndexSet *)other {
   NSInteger i;
   
   if(_length!=other->_length)
    return NO;
    
   for(i=0;i<_length;i++)
    if(!NSEqualRanges(_ranges[i],other->_ranges[i]))
     return NO;

   return YES;
}

-(NSUInteger)count {
   NSUInteger result=0;
   NSInteger i;
   
   for(i=0;i<_length;i++)
    result+=_ranges[i].length;
   
   return result;
}

-(NSUInteger)firstIndex {
   if(_length>0)
    return _ranges[0].location;
    
   return NSNotFound; 
}

-(NSUInteger)lastIndex {
   if(_length>0)
    return NSMaxRange(_ranges[_length-1])-1;
    
   return NSNotFound; 
}

// these two functions are the lynchpin of performance, should be improved for large sets
static NSUInteger positionOfRangeGreaterThanOrEqualToLocation(NSRange *ranges,NSUInteger length,NSUInteger location){
   NSUInteger i;
   
   for(i=0;i<length;i++)
    if(location<NSMaxRange(ranges[i]))
     return i;
     
   return NSNotFound;
}

static NSUInteger positionOfRangeLessThanOrEqualToLocation(NSRange *ranges,NSUInteger length,NSUInteger location){
   NSInteger i=length;
   
   while(--i>=0)
    if(ranges[i].location<=location)
     return i;
         
   return NSNotFound;
}

-(NSUInteger)getIndexes:(NSUInteger *)buffer maxCount:(NSUInteger)capacity inIndexRange:(NSRange *)rangePtr {
   NSRange  range;
   NSUInteger first;
   NSUInteger result=0;
   NSUInteger location=0;
   
   if(rangePtr!=NULL)
    range=*rangePtr;
   else {
    range.location=_ranges[0].location;
    range.length=NSMaxRange(_ranges[_length-1])-range.location;
   }
   
   first=positionOfRangeGreaterThanOrEqualToLocation(_ranges,_length,range.location);

   NSUInteger rangeMax=NSMaxRange(range);
   for(;first<_length && result<capacity;first++){
    NSUInteger max=NSMaxRange(_ranges[first]);
    if(max>rangeMax)
     max=rangeMax;
    
    location=_ranges[first].location;
    if(location<range.location)
     location=range.location;
    for(;location<max && result<capacity;location++)
     buffer[result++]=location;
   }
   
   if(rangePtr!=NULL){
    NSUInteger max=NSMaxRange(*rangePtr);
    
    if(location<range.location)
     location=range.location;
    if(location>max)
     location=max;
    rangePtr->location=location;
    rangePtr->length=max-rangePtr->location;
   }
   
   return result;
}

-(BOOL)containsIndexesInRange:(NSRange)range {
   NSInteger first=positionOfRangeLessThanOrEqualToLocation(_ranges,_length,range.location);

   if(first==NSNotFound)
    return NO;
   
   for(;first<_length && _ranges[first].location<NSMaxRange(range);first++)
    if(NSMaxRange(range)<=NSMaxRange(_ranges[first]))
     return YES;
   
   return NO;
}

-(BOOL)containsIndexes:(NSIndexSet *)other {
   NSInteger i;
   
   for(i=0;i<other->_length;i++)
    if(![self containsIndexesInRange:other->_ranges[i]])
     return NO;
     
   return YES;
}

-(BOOL)containsIndex:(NSUInteger)index {
   return [self containsIndexesInRange:NSMakeRange(index,1)];
}

-(NSUInteger)indexGreaterThanIndex:(NSUInteger)index {
   NSUInteger first=positionOfRangeGreaterThanOrEqualToLocation(_ranges,_length,index);

   if(first==NSNotFound)
    return NSNotFound;
   
   if(index<_ranges[first].location)
    return _ranges[first].location;
    
   if(index+1<NSMaxRange(_ranges[first]))
    return index+1;
    
   first++;
   if(first<_length)
    return _ranges[first].location;
    
   return NSNotFound;
}

-(NSUInteger)indexGreaterThanOrEqualToIndex:(NSUInteger)index {
   NSUInteger first=positionOfRangeGreaterThanOrEqualToLocation(_ranges,_length,index);
   
   if(first==NSNotFound)
    return NSNotFound;
   
   if(index<_ranges[first].location)
    return _ranges[first].location;

   if(index<NSMaxRange(_ranges[first]))
    return index;
    
   first++;
   if(first<_length)
    return _ranges[first].location;
    
   return NSNotFound;
}

-(NSUInteger)indexLessThanIndex:(NSUInteger)index {
   NSInteger first=positionOfRangeLessThanOrEqualToLocation(_ranges,_length,index);
   
   if(index==0)
    return NSNotFound;
    
   if(first==NSNotFound)
    return NSNotFound;
   
   if(NSLocationInRange(index-1,_ranges[first]))
    return index-1;

   if(index==_ranges[first].location)
    first--;
   
   if(first>=0)
    return NSMaxRange(_ranges[first])-1;
   
   return NSNotFound;
}

-(NSUInteger)indexLessThanOrEqualToIndex:(NSUInteger)index {
   NSInteger first=positionOfRangeLessThanOrEqualToLocation(_ranges,_length,index);
       
   if(first==NSNotFound)
    return NSNotFound;

   if(NSLocationInRange(index,_ranges[first]))
    return index;

   return NSMaxRange(_ranges[first])-1;
}

-(BOOL)intersectsIndexesInRange:(NSRange)range {
   NSUInteger first=positionOfRangeGreaterThanOrEqualToLocation(_ranges,_length,range.location);
   
   if(first==NSNotFound)
    return NO;
   
   return (_ranges[first].location<NSMaxRange(range))?YES:NO;
}

static NSUInteger saturatedMaxRange(NSRange range) {
   NSUInteger max = range.location + range.length;
   if (max < range.location)
    return NSNotFound;
   return max;
}

-(NSUInteger)countOfIndexesInRange:(NSRange)range {
   NSUInteger result = 0;
   NSUInteger max = saturatedMaxRange(range);
   NSInteger i;

   for (i = 0; i < _length; i++) {
    NSUInteger low = _ranges[i].location;
    NSUInteger high = saturatedMaxRange(_ranges[i]);

    if (low < range.location)
     low = range.location;
    if (high > max)
     high = max;
    if (high > low)
     result += high - low;
   }
   return result;
}

-(void)enumerateIndexesInRange:(NSRange)range options:(NSEnumerationOptions)options usingBlock:(void (^)(NSUInteger idx, BOOL *stop))block {
   BOOL reverse = (options & NSEnumerationReverse) != 0;
   NSUInteger max = saturatedMaxRange(range);
   NSInteger i;

   if (reverse) {
    for (i = _length - 1; i >= 0; i--) {
     NSUInteger low = _ranges[i].location;
     NSUInteger high = saturatedMaxRange(_ranges[i]);
     BOOL stop = NO;

     if (low < range.location)
      low = range.location;
     if (high > max)
      high = max;
     while (high > low && !stop) {
      high--;
      block(high, &stop);
     }
     if (stop)
      return;
    }
   }
   else {
    for (i = 0; i < _length; i++) {
     NSUInteger low = _ranges[i].location;
     NSUInteger high = saturatedMaxRange(_ranges[i]);
     BOOL stop = NO;

     if (low < range.location)
      low = range.location;
     if (high > max)
      high = max;
     while (low < high && !stop) {
      block(low, &stop);
      low++;
     }
     if (stop)
      return;
    }
   }
}

-(void)enumerateIndexesUsingBlock:(void (^)(NSUInteger idx, BOOL *stop))block {
   [self enumerateIndexesInRange:NSMakeRange(0, NSNotFound) options:0 usingBlock:block];
}

-(void)enumerateIndexesWithOptions:(NSEnumerationOptions)options usingBlock:(void (^)(NSUInteger idx, BOOL *stop))block {
   [self enumerateIndexesInRange:NSMakeRange(0, NSNotFound) options:options usingBlock:block];
}

-(void)enumerateRangesInRange:(NSRange)range options:(NSEnumerationOptions)options usingBlock:(void (^)(NSRange range, BOOL *stop))block {
   BOOL reverse = (options & NSEnumerationReverse) != 0;
   NSUInteger max = saturatedMaxRange(range);
   NSInteger i;

   for (i = reverse ? _length - 1 : 0; reverse ? i >= 0 : i < _length; i += reverse ? -1 : 1) {
    NSUInteger low = _ranges[i].location;
    NSUInteger high = saturatedMaxRange(_ranges[i]);
    BOOL stop = NO;

    if (low < range.location)
     low = range.location;
    if (high > max)
     high = max;
    if (low < high)
     block(NSMakeRange(low, high - low), &stop);
    if (stop)
     return;
   }
}

-(void)enumerateRangesUsingBlock:(void (^)(NSRange range, BOOL *stop))block {
   [self enumerateRangesInRange:NSMakeRange(0, NSNotFound) options:0 usingBlock:block];
}

-(void)enumerateRangesWithOptions:(NSEnumerationOptions)options usingBlock:(void (^)(NSRange range, BOOL *stop))block {
   [self enumerateRangesInRange:NSMakeRange(0, NSNotFound) options:options usingBlock:block];
}

-(NSUInteger)indexInRange:(NSRange)range options:(NSEnumerationOptions)options passingTest:(BOOL (^)(NSUInteger idx, BOOL *stop))predicate {
   __block NSUInteger result = NSNotFound;

   [self enumerateIndexesInRange:range options:options usingBlock:^(NSUInteger idx, BOOL *stop) {
    if (predicate(idx, stop)) {
     result = idx;
     *stop = YES;
    }
   }];
   return result;
}

-(NSUInteger)indexPassingTest:(BOOL (^)(NSUInteger idx, BOOL *stop))predicate {
   return [self indexInRange:NSMakeRange(0, NSNotFound) options:0 passingTest:predicate];
}

-(NSUInteger)indexWithOptions:(NSEnumerationOptions)options passingTest:(BOOL (^)(NSUInteger idx, BOOL *stop))predicate {
   return [self indexInRange:NSMakeRange(0, NSNotFound) options:options passingTest:predicate];
}

-(NSIndexSet *)indexesInRange:(NSRange)range options:(NSEnumerationOptions)options passingTest:(BOOL (^)(NSUInteger idx, BOOL *stop))predicate {
   NSMutableIndexSet *result = [NSMutableIndexSet indexSet];

   [self enumerateIndexesInRange:range options:options usingBlock:^(NSUInteger idx, BOOL *stop) {
    if (predicate(idx, stop))
     [result addIndex:idx];
   }];
   return [[result copy] autorelease];
}

-(NSIndexSet *)indexesPassingTest:(BOOL (^)(NSUInteger idx, BOOL *stop))predicate {
   return [self indexesInRange:NSMakeRange(0, NSNotFound) options:0 passingTest:predicate];
}

-(NSIndexSet *)indexesWithOptions:(NSEnumerationOptions)options passingTest:(BOOL (^)(NSUInteger idx, BOOL *stop))predicate {
   return [self indexesInRange:NSMakeRange(0, NSNotFound) options:options passingTest:predicate];
}

-(NSString *)description {
   NSMutableString *result=[NSMutableString string];
   NSInteger i;
   
   [result appendString:[super description]];
   if(_length==0){
    [result appendString:@"(no indexes)"];
    return result;
   }
   [result appendFormat:@"[number of indexes: %d (in %d ranges), indexes: (",[self count],_length];
   for(i=0;i<_length;i++){
    NSUInteger max=NSMaxRange(_ranges[i]);
    if(max==_ranges[i].location+1)
     [result appendFormat:@"%d",_ranges[i].location];
    else
     [result appendFormat:@"%d-%d",_ranges[i].location,max-1];
    [result appendString:(i+1<_length)?@" ":@""];
   }
   [result appendString:@")]"];
   return result;
}

-(void)encodeWithCoder:(NSCoder *)coder {
	//Structure of this method is based on what I saw in NSSortDescriptor r662
	if ([coder allowsKeyedCoding]) {
		[coder encodeObject:[NSNumber numberWithInt:_length] forKey:@"length"];
		[coder encodeBytes:(uint8_t *)_ranges length:_length * sizeof(NSRange) forKey:@"ranges"];
	}
	else {
		[coder encodeValueOfObjCType:@encode(NSUInteger) at:&_length];
		[coder encodeBytes:(uint8_t *)_ranges length:_length * sizeof(NSRange)];
	}
}

-(id)initWithCoder:(NSCoder *)coder {
	//Structure of this method is based on what I saw in NSSortDescriptor r662
	if ([coder allowsKeyedCoding]) {
		NSKeyedUnarchiver *keyed = (NSKeyedUnarchiver *)coder;
		_length = [[keyed decodeObjectForKey:@"length"] intValue];
		NSUInteger length;
		int i;
		const uint8_t *rangebytes = [keyed decodeBytesForKey:@"ranges" returnedLength:&length];
		NSRange *ranges = (NSRange *)rangebytes;
		_ranges = NSZoneMalloc([self zone],sizeof(NSRange)*((_length==0)?1:_length));
		for(i=0; i<_length; i++)
			_ranges[i] = ranges[i];		
	}
	else {
		[coder decodeValueOfObjCType:@encode(NSUInteger) at:&_length];
		NSUInteger length;
		int i;
		const uint8_t *rangebytes = [coder decodeBytesWithReturnedLength:&length];
		NSRange *ranges = (NSRange *)rangebytes;
		_ranges = NSZoneMalloc([self zone],sizeof(NSRange)*((_length==0)?1:_length));
		for(i=0; i<_length; i++)
			_ranges[i] = ranges[i];		
	}
	return self;
}

@end

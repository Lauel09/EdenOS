/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#include <sys/param.h>
#include <stdlib.h>

#import <Foundation/NSArray.h>
#import <Foundation/NSOrderedSet.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSString.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSData.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSAutoreleasePool-private.h>
#import <Foundation/NSPropertyListReader.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSPredicate.h>
#import <Foundation/NSIndexSet.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSRaiseException.h>
#import <Foundation/NSError.h>
#import <Foundation/FoundationErrors.h>
#import <Foundation/NSOrderedCollectionDifference.h>
#import <Foundation/NSOrderedCollectionChange.h>
#import <Foundation/NSFileManager.h>

#import "NSArray_placeholder.h"
#import "NSArray_concrete.h"
#import "NSEnumerator_array.h"
#import "NSEnumerator_arrayReverse.h"
#import "../NSPropertyList/NSPropertyListWriter_vintage.h"

@interface NSKeyedArchiver (PrivateToContainers)
- (void)encodeArray:(NSArray *)array forKey:(NSString *)key;
@end

/* Myers difference following the algorithm published in Swift's
   stdlib/public/core/Diffing.swift (Apache-2.0 with Runtime Library
   Exception): forward descent with a strict V[k-1] < V[k+1] tie-break,
   x over the argument (old, removals) and y over the receiver (new,
   insertions), then Swift's backtracking. Host-pinned in out/F134. */
static void F134Diff(id *old, NSUInteger n, id *new, NSUInteger m,
                     BOOL (^equivalent)(id, id),
                     BOOL *matchedOld, BOOL *matchedNew)
{
    NSUInteger maxd = n + m;
    NSInteger off = (NSInteger)maxd;
    NSInteger vlen = 2 * (NSInteger)maxd + 3;
    NSInteger *v = calloc((size_t)vlen, sizeof(NSInteger));
    NSInteger **trace = calloc(maxd + 1, sizeof(NSInteger *));
    NSUInteger found = 0;
    BOOL done = NO;

    for (NSUInteger d = 0; d <= maxd && !done; d++) {
        NSInteger base = -(NSInteger)d - 1;
        NSInteger slen = 2 * (NSInteger)d + 3;
        NSInteger *slice = calloc((size_t)slen, sizeof(NSInteger));
        trace[d] = slice;
        if (d > 0)
            for (NSInteger k = -(NSInteger)(d - 1); k <= (NSInteger)(d - 1); k++)
                slice[k - base] = v[k + off];
        for (NSInteger k = -(NSInteger)d; k <= (NSInteger)d; k += 2) {
            NSInteger x;
            if (k == -(NSInteger)d || (k != (NSInteger)d && v[k - 1 + off] < v[k + 1 + off]))
                x = v[k + 1 + off];
            else
                x = v[k - 1 + off] + 1;
            NSInteger y = x - k;
            while (x < (NSInteger)n && y < (NSInteger)m && equivalent(old[x], new[y])) {
                x++; y++;
            }
            v[k + off] = x;
            if (x >= (NSInteger)n && y >= (NSInteger)m) {
                found = d;
                done = YES;
                break;
            }
        }
    }

    NSInteger x = (NSInteger)n, y = (NSInteger)m;
    for (NSInteger d = (NSInteger)found; d > 0; d--) {
        NSInteger *vv = trace[d];
        NSInteger base = -d - 1;
        NSInteger k = x - y;
        NSInteger pk;
        if (k == -d || (k != d && vv[k - 1 - base] < vv[k + 1 - base]))
            pk = k + 1;
        else
            pk = k - 1;
        NSInteger px = vv[pk - base];
        NSInteger py = px - pk;
        while (x > px && y > py) {
            x--; y--;
            matchedOld[x] = YES;
            matchedNew[y] = YES;
        }
        x = px;
        y = py;
    }
    while (x > 0 && y > 0) {
        x--; y--;
        matchedOld[x] = YES;
        matchedNew[y] = YES;
    }
    for (NSUInteger d = 0; d <= found; d++) free(trace[d]);
    free(trace);
    free(v);
}


@implementation NSArray 

+allocWithZone:(NSZone *)zone {
   if(self==objc_lookUpClass("NSArray"))
    return NSAllocateObject([NSArray_placeholder class],0,NULL);

   return NSAllocateObject(self,0,zone);
}

-initWithArray:(NSArray *)array {
   NSUInteger count=[array count];
   id      *objects=__builtin_alloca(sizeof(id)*count);

   [array getObjects:objects];

   return [self initWithObjects:objects count:count];
}

-initWithArray:(NSArray *)array copyItems:(BOOL)copyItems {
   if (copyItems == NO) {
      return [self initWithArray:array];
   }

   const NSUInteger count=[array count];
   id *oldObjects = __builtin_alloca(sizeof(id)*count);
   id *newObjects = __builtin_alloca(sizeof(id)*count);

   [array getObjects:oldObjects];

   NSUInteger i;
   for (i = 0; i < count; i++) {
      newObjects[i] = [oldObjects[i] copyWithZone:NULL];
   }
   
   self = [self initWithObjects:newObjects count:count];
   
   for (i = 0; i < count; i++) {
      [newObjects[i] release];
   }
   return self;
}

-initWithContentsOfFile:(NSString *)path {
    NSData *data=[NSData dataWithContentsOfFile:path];
    id contents=nil;
    if(data!=nil)
     contents=[NSPropertyListSerialization propertyListWithData:data options:0 format:NULL error:NULL];

    if(![contents isKindOfClass:[NSArray class]]) { 
        [self dealloc]; 
        return nil; 
    } 

    return [self initWithArray: contents]; 
}

-initWithContentsOfURL:(NSURL *)url {
   if(![url isFileURL]){
    [self dealloc];
    return nil;
   }
   return [self initWithContentsOfFile:[url path]];
}

-(instancetype)initWithContentsOfURL:(NSURL *)url error:(NSError **)error {
   if(![url isFileURL]){
    if(error!=NULL)
     *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnknownError userInfo:nil];
    [self dealloc];
    return nil;
   }
   NSString *path=[url path];
   NSData *data=[NSData dataWithContentsOfFile:path];
   if(data==nil){
    if(error!=NULL){
     BOOL exists=[[NSFileManager defaultManager] fileExistsAtPath:path];
     *error=[NSError errorWithDomain:NSCocoaErrorDomain
                               code:(exists?NSFileReadUnknownError:NSFileReadNoSuchFileError)
                           userInfo:nil];
    }
    [self dealloc];
    return nil;
   }
   id contents=[NSPropertyListSerialization propertyListWithData:data options:0 format:NULL error:NULL];
   if(![contents isKindOfClass:[NSArray class]]){
    if(error!=NULL)
     *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadCorruptFileError userInfo:nil];
    [self dealloc];
    return nil;
   }
   return [self initWithArray:contents];
}

-initWithObjects:(id *)objects count:(NSUInteger)count {
   //NSInvalidAbstractInvocation();
   return nil;
}


-initWithObjects:object,... {
   va_list  arguments;
   NSUInteger i,count;
   id      *objects;

   va_start(arguments,object);
   count=1;
   while(va_arg(arguments,id)!=nil)
    count++;
   va_end(arguments);

   objects=__builtin_alloca(sizeof(id)*count);

   va_start(arguments,object);
   objects[0]=object;
   for(i=1;i<count;i++)
    objects[i]=va_arg(arguments,id);
   va_end(arguments);

   return [self initWithObjects:objects count:count];
}

-copyWithZone:(NSZone *)zone {
   return [self retain];
}


-mutableCopyWithZone:(NSZone *)zone {
   return [[NSMutableArray allocWithZone:zone] initWithArray:self];
}


-(Class)classForCoder {
   return objc_lookUpClass("NSArray");
}

+ (BOOL)supportsSecureCoding {
   return YES;
}

-initWithCoder:(NSCoder *)coder {
   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    NSArray           *array=[keyed decodeObjectForKey:@"NS.objects"];
    
    return [self initWithArray:array];
   }
   else {
    unsigned i,count;
    id      *objects;

    [coder decodeValueOfObjCType:@encode(int) at:&count];

    objects=__builtin_alloca(count*sizeof(id));

    for(i=0;i<count;i++)
     objects[i]=[coder decodeObject];

    return [self initWithObjects:objects count:count];
   }
}


-(void)encodeWithCoder:(NSCoder *)coder {
  if([coder isKindOfClass:[NSKeyedArchiver class]]){
    NSKeyedArchiver *keyed=(NSKeyedArchiver *)coder;
    
    [keyed encodeArray:self forKey:@"NS.objects"];
  }
  else {
    int i,count=[self count];

    [coder encodeValueOfObjCType:@encode(int) at:&count];
    for(i=0;i<count;i++)
     [coder encodeObject:[self objectAtIndex:i]];
  }
}

+array {
   return [[[self allocWithZone:NULL] init] autorelease];
}


+arrayWithContentsOfFile:(NSString *)path {
   return [[[self allocWithZone:NULL] initWithContentsOfFile:path] autorelease];
}

+arrayWithContentsOfURL:(NSURL *)url {
   return [[[self allocWithZone:NULL] initWithContentsOfURL:url] autorelease];
}

+arrayWithContentsOfURL:(NSURL *)url error:(NSError **)error {
   return [[[self allocWithZone:NULL] initWithContentsOfURL:url error:error] autorelease];
}

+arrayWithObject:object {
   return [[[self allocWithZone:NULL]
      initWithObjects:&object count:1] autorelease];
}


+arrayWithObjects:object,... {
   NSUInteger i,count=0; 
   id        *objects=NULL;
   
   if(object!=nil){
    va_list  arguments;

    va_start(arguments,object);
    count=1; // include object
    while(va_arg(arguments,id)!=nil)
     count++;
    va_end(arguments);

    objects=__builtin_alloca(sizeof(id)*count);

    va_start(arguments,object);
    objects[0]=object;
    for(i=1;i<count;i++)
     objects[i]=va_arg(arguments,id);
    va_end(arguments);
   }
   
   return [[[self allocWithZone:NULL] initWithObjects:objects count:count] autorelease];
}


+arrayWithArray:(NSArray *)array {
   return [[[self allocWithZone:NULL] initWithArray:array] autorelease];
}


+arrayWithObjects:(id *)objects count:(NSUInteger)count {
   return [[[self allocWithZone:NULL] initWithObjects:objects count:count] autorelease];
}


-(NSUInteger)count {
   //NSInvalidAbstractInvocation();
   return 0;
}


-objectAtIndex:(NSUInteger)index {
   //NSInvalidAbstractInvocation();
   return nil;
}

-objectAtIndexedSubscript:(NSUInteger)index {
   return [self objectAtIndex:index];
}

-(void)getObjects:(id *)objects {
   NSUInteger i,count=[self count];

   for(i=0;i<count;i++)
    objects[i]=[self objectAtIndex:i];
}


-(void)getObjects:(id *)objects range:(NSRange)range {
   NSUInteger i,count=[self count],loc=range.location;

   if(NSMaxRange(range)>count)
    NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond count %d",
     NSStringFromRange(range),[self count]);

   for(i=0;i<range.length;i++)
    objects[i]=[self objectAtIndex:loc+i];
}

-(NSArray *)subarrayWithRange:(NSRange)range {
   if(NSMaxRange(range)>[self count])
    NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond count %d",
     NSStringFromRange(range),[self count]);

   return NSAutorelease(NSArray_concreteWithArrayRange(self,range));
}

-(NSUInteger)hash {
   return [self count];
}

-(BOOL)isEqual:array {
   if(self==array)
    return YES;

   if(![array isKindOfClass:objc_lookUpClass("NSArray")])
    return NO;

   return [self isEqualToArray:array];
}


-(BOOL)isEqualToArray:(NSArray *)array {
   NSInteger i,count;

   if(self==array)
    return YES;

   count=[self count];
   if(count!=[array count])
    return NO;

   for(i=0;i<count;i++)
    if(![[self objectAtIndex:i] isEqual:[array objectAtIndex:i]])
     return NO;

   return YES;
}

-(NSUInteger)indexOfObject:object {
   NSInteger i,count=[self count];

   for(i=0;i<count;i++)
    if([[self objectAtIndex:i] isEqual:object])
     return i;

   return NSNotFound;
}


-(NSUInteger)indexOfObject:object inRange:(NSRange)range {
	NSInteger i,count=[self count],loc=range.location;

    if(NSMaxRange(range)>count)
        NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond count %d",NSStringFromRange(range),[self count]);

    for(i=0;i<range.length;i++)
        if([[self objectAtIndex:loc+i] isEqual:object])
            return loc+i;
    
    return NSNotFound;
}


-(NSUInteger)indexOfObjectIdenticalTo:object {
   NSInteger i,count=[self count];

   for(i=0;i<count;i++)
    if([self objectAtIndex:i]==object)
     return i;

   return NSNotFound;
}


-(NSUInteger)indexOfObjectIdenticalTo:object inRange:(NSRange)range {
    NSInteger i,count=[self count],loc=range.location;
    
    if(NSMaxRange(range)>count)
        NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond count %d",NSStringFromRange(range),[self count]);
    
    for(i=0;i<range.length;i++)
        if([self objectAtIndex:loc+i]==object)
            return loc+i;
    
    return NSNotFound;
}

-(NSUInteger)indexOfObject:(id)object inSortedRange:(NSRange)range options:(NSBinarySearchingOptions)opts usingComparator:(NSComparator)comparator {
    /* Binary search (SDK: NSArray.h NSBinarySearchingOptions 1<<8/1<<9/1<<10).
       Lower bound = first element not less than object; upper bound = first
       element greater than object. */
    NSInteger lo=range.location, hi=NSMaxRange(range), count=[self count], i;
    if(NSMaxRange(range)>count)
        NSRaiseException(NSRangeException,self,_cmd,@"range %@ beyond count %d",NSStringFromRange(range),count);
    NSInteger lower=lo;
    {
        NSInteger l=lo, h=hi;
        while(l<h){ NSInteger m=l+(h-l)/2; if(comparator([self objectAtIndex:m],object)<0) l=m+1; else h=m; }
        lower=l;
    }
    NSInteger upper=lo;
    {
        NSInteger l=lo, h=hi;
        while(l<h){ NSInteger m=l+(h-l)/2; if(comparator([self objectAtIndex:m],object)<=0) l=m+1; else h=m; }
        upper=l;
    }
    (void)i;
    if(lower<upper) {
        if(opts&NSBinarySearchingLastEqual) return upper-1;
        return lower; /* first-equal or default */
    }
    if(opts&NSBinarySearchingInsertionIndex) return lower;
    return NSNotFound;
}

-(NSEnumerator *)objectEnumerator {
   return NSAutorelease(NSEnumerator_arrayNew(self));
}


-(NSEnumerator *)reverseObjectEnumerator {
   return NSAutorelease(NSEnumerator_arrayReverseNew(self));
}


-(NSArray *)arrayByAddingObject:object {
   return NSAutorelease(NSArray_concreteWithArrayAndObject(self,object));
}


-(NSArray *)arrayByAddingObjectsFromArray:(NSArray *)array {
   return NSAutorelease(NSArray_concreteWithArrayAndArray(self,array));
}

-(NSString *)componentsJoinedByString:(NSString *)separator {
   NSMutableString *string=[NSMutableString stringWithCapacity:256];
   NSInteger i,count=[self count];

   for(i=0;i<count;i++){
    [string appendString:[[self objectAtIndex:i] description]];
    if(i+1<count)
     [string appendString:separator];
   }
   return string;
}


-(BOOL)containsObject:object {
   return ([self indexOfObject:object]!=NSNotFound)?YES:NO;
}


-firstObjectCommonWithArray:(NSArray *)array {
   if ([array count]) { 
    NSInteger i,count=[self count];

    for(i=0;i<count;i++){
     id object=[self objectAtIndex:i];

     if([array indexOfObject:object]!=NSNotFound)
      return object;
    }
   }
   return nil;
}

-lastObject {
   NSInteger count=[self count];

   if(count==0)
    return nil;

   return [self objectAtIndex:count-1];
}

-firstObject {
    NSInteger count=[self count];
    
    if(count==0)
        return nil;
    
    return [self objectAtIndex:0];
}

-(NSArray *)sortedArrayUsingSelector:(SEL)selector {
   NSMutableArray *array=[NSMutableArray arrayWithArray:self];

   [array sortUsingSelector:selector];

   return array;
}

-(NSArray *)sortedArrayUsingFunction:(NSComparisonResult (*)(id, id, void *))function
   context:(void *)context {
   NSMutableArray *array=[NSMutableArray arrayWithArray:self];

   [array sortUsingFunction:function context:context];

   return array;
}

-(NSArray *)sortedArrayUsingFunction:(NSComparisonResult (*)(id, id, void *))function
   context:(void *)context hint:(NSData *)hint {
   return [self sortedArrayUsingFunction:function context:context];
}

-(NSArray *)pathsMatchingExtensions:(NSArray *)filterTypes {
   NSMutableArray *result=[NSMutableArray array];
   NSEnumerator *state=[self objectEnumerator];
   NSString *path;

   while((path=[state nextObject])!=nil){
    NSString *extension=[path pathExtension];

    if([extension length]>0 && [filterTypes containsObject:extension])
     [result addObject:path];
   }
   return result;
}

static void F113MergeSort(id *objects, id *buffer, NSUInteger low, NSUInteger high,
   NSComparator comparator) {
   NSUInteger middle, left, right, out;

   if (high - low < 2)
    return;

   middle = low + (high - low) / 2;
   F113MergeSort(objects, buffer, low, middle, comparator);
   F113MergeSort(objects, buffer, middle, high, comparator);

   left = low;
   right = middle;
   out = low;
   while (left < middle && right < high) {
    if (comparator(objects[right], objects[left]) == NSOrderedAscending)
     buffer[out++] = objects[right++];
    else
     buffer[out++] = objects[left++];
   }
   while (left < middle)
    buffer[out++] = objects[left++];
   while (right < high)
    buffer[out++] = objects[right++];
   for (out = low; out < high; out++)
    objects[out] = buffer[out];
}

-(void)enumerateObjectsUsingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block {
   [self enumerateObjectsWithOptions:0 usingBlock:block];
}

-(void)enumerateObjectsWithOptions:(NSEnumerationOptions)options usingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block {
   NSUInteger i, count = [self count];
   BOOL stop = NO;

   if (options & NSEnumerationReverse) {
    i = count;
    while (i > 0 && !stop) {
     i--;
     block([self objectAtIndex:i], i, &stop);
    }
   } else {
    for (i = 0; i < count && !stop; i++)
     block([self objectAtIndex:i], i, &stop);
   }
}

-(void)enumerateObjectsAtIndexes:(NSIndexSet *)indexes options:(NSEnumerationOptions)options usingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block {
   NSUInteger capacity = [indexes count];
   BOOL stop = NO;

   if (capacity > 0) {
    NSUInteger buffer[capacity];
    NSUInteger i, count = [indexes getIndexes:buffer maxCount:capacity inIndexRange:NULL];

    if (options & NSEnumerationReverse) {
     i = count;
     while (i > 0 && !stop) {
      i--;
      block([self objectAtIndex:buffer[i]], buffer[i], &stop);
     }
    } else {
     for (i = 0; i < count && !stop; i++)
      block([self objectAtIndex:buffer[i]], buffer[i], &stop);
    }
   }
}

-(NSUInteger)indexOfObjectPassingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
   return [self indexOfObjectWithOptions:0 passingTest:predicate];
}

-(NSUInteger)indexOfObjectWithOptions:(NSEnumerationOptions)options passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
   __block NSUInteger result = NSNotFound;

   [self enumerateObjectsWithOptions:options usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
    if (predicate(obj, idx, stop)) {
     result = idx;
     *stop = YES;
    }
   }];
   return result;
}

-(NSUInteger)indexOfObjectAtIndexes:(NSIndexSet *)indexes options:(NSEnumerationOptions)options passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
   __block NSUInteger result = NSNotFound;

   [self enumerateObjectsAtIndexes:indexes options:options usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
    if (predicate(obj, idx, stop)) {
     result = idx;
     *stop = YES;
    }
   }];
   return result;
}

-(NSIndexSet *)indexesOfObjectsPassingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
   return [self indexesOfObjectsWithOptions:0 passingTest:predicate];
}

-(NSIndexSet *)indexesOfObjectsWithOptions:(NSEnumerationOptions)options passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
   NSMutableIndexSet *result = [NSMutableIndexSet indexSet];

   [self enumerateObjectsWithOptions:options usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
    if (predicate(obj, idx, stop))
     [result addIndex:idx];
   }];
   return result;
}

-(NSIndexSet *)indexesOfObjectsAtIndexes:(NSIndexSet *)indexes options:(NSEnumerationOptions)options passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate {
   NSMutableIndexSet *result = [NSMutableIndexSet indexSet];

   [self enumerateObjectsAtIndexes:indexes options:options usingBlock:^(id obj, NSUInteger idx, BOOL *stop) {
    if (predicate(obj, idx, stop))
     [result addIndex:idx];
   }];
   return result;
}

-(NSArray *)sortedArrayUsingComparator:(NSComparator)comparator {
   return [self sortedArrayWithOptions:0 usingComparator:comparator];
}

-(NSArray *)sortedArrayWithOptions:(NSSortOptions)options usingComparator:(NSComparator)comparator {
   NSUInteger count = [self count];
   id *objects = __builtin_alloca(sizeof(id) * (count ? count : 1));
   id *buffer = __builtin_alloca(sizeof(id) * (count ? count : 1));

   [self getObjects:objects];
   F113MergeSort(objects, buffer, 0, count, comparator);
   return [NSArray arrayWithObjects:objects count:count];
}

-(BOOL)writeToFile:(NSString *)path atomically:(BOOL)atomically {
   return [NSPropertyListWriter_vintage writePropertyList:self toFile:path atomically:atomically];
}

-(BOOL)writeToURL:(NSURL *)aURL atomically:(BOOL)atomically {
	if ([aURL isFileURL]) {
		return [self writeToFile:[aURL path] atomically:atomically];
	}
	else {
		return NO;
	}
}

-(BOOL)writeToURL:(NSURL *)aURL error:(NSError **)error {
	BOOL result;
	if ([aURL isFileURL])
		result=[self writeToFile:[aURL path] atomically:YES];
	else
		result=NO;
	if(!result && error!=NULL){
		NSInteger code;
		if(![aURL isFileURL])
			code=NSFileWriteUnsupportedSchemeError;
		else if(![[NSFileManager defaultManager] fileExistsAtPath:[[aURL path] stringByDeletingLastPathComponent]])
			code=NSFileNoSuchFileError;
		else
			code=NSFileWriteUnknownError;
		*error=[NSError errorWithDomain:NSCocoaErrorDomain code:code userInfo:nil];
	}
	return result;
}


-(void)makeObjectsPerformSelector:(SEL)selector {
	NSInteger i, count = [self count];
	
	for (i = 0; i < count; i++)
		[[self objectAtIndex:i] performSelector:selector];
}


-(void)makeObjectsPerformSelector:(SEL)selector withObject:object {
	NSInteger i, count = [self count];
	
	for (i = 0; i < count; i++)
		[[self objectAtIndex:i] performSelector:selector withObject:object];
}

-(NSString *)description {
   return [NSPropertyListWriter_vintage stringWithPropertyList:self];
}

-(NSString *)descriptionWithLocale:(NSDictionary *)locale {
   // Host ignores the locale (elements use -description).
   // Host probe: out/F98 explore4.
   return [self description];
}

-(NSString *)descriptionWithLocale:(NSDictionary *)locale indent:(NSUInteger)indent {
   return [NSPropertyListWriter_vintage stringWithPropertyList:self indent:(NSInteger)indent];
}

-(NSArray *)filteredArrayUsingPredicate:(NSPredicate *)predicate {
   NSInteger             i,count=[self count];
   NSMutableArray *result=[NSMutableArray arrayWithCapacity:count];
   
   for(i=0;i<count;i++){
    id check=[self objectAtIndex:i];
    
    if([predicate evaluateWithObject:check])
     [result addObject:check];
   }
    
   return result;
}

-(NSArray *)sortedArrayUsingDescriptors:(NSArray *)descriptors {
   NSMutableArray *result=[NSMutableArray arrayWithArray:self];
   
   [result sortUsingDescriptors:descriptors];
   
   return result;
}

#if 0
// untested
-(NSArray *)objectsAtIndexes:(NSIndexSet *)indexes {
   NSUInteger i,count=[indexes count];
   NSUInteger buffer[count];
   id       objects[count];

   count=[indexes getIndexes:buffer maxCount:count inIndexRange:NULL];
//  getObjects:range: would make more sense
   for(i=0;i<count;i++)
    objects[i]=[self objectAtIndex:buffer[i]];
   
   return [NSArray arrayWithObjects:objects count:count];
}
#endif

-(NSArray *)objectsAtIndexes:(NSIndexSet*)indexes
{
	NSUInteger idx=[indexes firstIndex];
	id ret=[NSMutableArray array];
	while(idx!=NSNotFound)
	{
		[ret addObject:[self objectAtIndex:idx]];
		idx=[indexes indexGreaterThanIndex:idx];
	}
	return ret;
}

-(NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state objects:(id *)stackbuf count:(NSUInteger)length;
{
	NSInteger numObjects=MIN([self count] - state->extra[0], length);
	NSInteger i=state->extra[0];
	NSInteger j=0;
	state->itemsPtr=stackbuf;

	for(j=0; j<numObjects; j++, i++)
	{
		state->itemsPtr[j]=[self objectAtIndex:i];
	}

	state->extra[0]+=numObjects;
	
	state->mutationsPtr=(unsigned long *)self;

	return numObjects;
}

-(NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other {
   return [self differenceFromArray:other withOptions:0];
}

-(NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other
                                          withOptions:(NSOrderedCollectionDifferenceCalculationOptions)options {
   return [self differenceFromArray:other withOptions:options usingEquivalenceTest:nil];
}

-(NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other
                                          withOptions:(NSOrderedCollectionDifferenceCalculationOptions)options
                                 usingEquivalenceTest:(BOOL (^)(id, id))block {
   NSUInteger n=[self count], m=[other count];
   id *a=malloc(sizeof(id)*(n?n:1));
   id *b=malloc(sizeof(id)*(m?m:1));
   BOOL *matchedA=calloc(n?n:1,sizeof(BOOL));
   BOOL *matchedB=calloc(m?m:1,sizeof(BOOL));
   NSUInteger *assocA=malloc(sizeof(NSUInteger)*(n?n:1));
   NSUInteger *assocB=malloc(sizeof(NSUInteger)*(m?m:1));
   NSUInteger i, j;

   [self getObjects:a];
   [other getObjects:b];
   for(i=0;i<n;i++) assocA[i]=NSNotFound;
   for(j=0;j<m;j++) assocB[j]=NSNotFound;

   BOOL (^equivalent)(id, id);
   if(block!=nil)
    equivalent=block;
   else
    equivalent=^BOOL(id oldObject, id newObject){ return [oldObject isEqual:newObject]; };

   F134Diff(b, m, a, n, equivalent, matchedB, matchedA);

   if(options & NSOrderedCollectionDifferenceCalculationInferMoves){
    for(j=0;j<m;j++){
     NSUInteger i2, removalCount=0, insertionCount=0, insertion=NSNotFound;
     if(matchedB[j]) continue;
     for(i2=0;i2<m;i2++)
      if(!matchedB[i2] && [b[j] isEqual:b[i2]]) removalCount++;
     if(removalCount!=1) continue;
     for(i2=0;i2<n;i2++){
      if(matchedA[i2]) continue;
      if(equivalent(b[j], a[i2])){ insertionCount++; insertion=i2; }
     }
     if(insertionCount==1){
      assocB[j]=insertion;
      assocA[insertion]=j;
     }
    }
   }

   NSMutableArray *changes=[NSMutableArray array];
   for(j=0;j<m;j++){
    if(matchedB[j]) continue;
    id object=(options & NSOrderedCollectionDifferenceCalculationOmitRemovedObjects)?nil:b[j];
    [changes addObject:[NSOrderedCollectionChange changeWithObject:object
                                                              type:NSCollectionChangeRemove
                                                             index:j
                                                   associatedIndex:assocB[j]]];
   }
   for(i=0;i<n;i++){
    if(matchedA[i]) continue;
    id object=(options & NSOrderedCollectionDifferenceCalculationOmitInsertedObjects)?nil:a[i];
    [changes addObject:[NSOrderedCollectionChange changeWithObject:object
                                                              type:NSCollectionChangeInsert
                                                             index:i
                                                   associatedIndex:assocA[i]]];
   }

   free(a); free(b); free(matchedA); free(matchedB); free(assocA); free(assocB);
   return [[[NSOrderedCollectionDifference alloc] initWithInsertIndexes:nil
                                                       insertedObjects:nil
                                                         removeIndexes:nil
                                                        removedObjects:nil
                                                    additionalChanges:changes] autorelease];
}

-(NSArray *)arrayByApplyingDifference:(NSOrderedCollectionDifference *)difference {
   NSMutableArray *result=[[self mutableCopy] autorelease];
   NSArray *removals=[difference removals];
   NSArray *insertions=[difference insertions];
   NSUInteger count=[removals count];
   NSMutableIndexSet *removalIndexes=[NSMutableIndexSet indexSet];

   for(NSUInteger i=0;i<count;i++){
    NSUInteger index=[[removals objectAtIndex:i] index];
    if(index>=[result count])
     return nil;
    [removalIndexes addIndex:index];
   }
   [result removeObjectsAtIndexes:removalIndexes];
   for(NSOrderedCollectionChange *change in insertions){
    NSUInteger index=[change index];
    if(index>[result count])
     return nil;
    [result insertObject:[change object] atIndex:index];
   }
   return [NSArray arrayWithArray:result];
}

@end

void objc_enumerationMutation(id collection)
{
	[NSException raise:NSInternalInconsistencyException format:@"Collection %p of class %@ was mutated during enumeration. Break on objc_enumerationMutation to debug.", collection, [collection className]];
}

#import <Foundation/NSCFTypeID.h>

@implementation NSArray (CFTypeID)

- (unsigned) _cfTypeID
{
   return kNSCFTypeArray;
}

@end

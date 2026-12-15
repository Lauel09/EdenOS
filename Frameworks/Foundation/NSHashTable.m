/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSHashTable.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSString.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <objc/runtime.h>
#import <stdlib.h>
#import <string.h>

typedef struct NSHashBucket {
   struct NSHashBucket *next;
   void *key;
} NSHashBucket;

NSHashTableCallBacks _NSHashTableFixCallbacks(NSHashTableCallBacks callBacks);

NSHashTable *NSCreateHashTable(NSHashTableCallBacks callBacks,
 NSUInteger capacity) {
   return NSCreateHashTableWithZone(callBacks,capacity,NULL);
}

NSHashTable *NSCreateHashTableWithZone(NSHashTableCallBacks callBacks,
 NSUInteger capacity,NSZone *zone) {
   NSHashTable *table;

   if(zone==NULL)
    zone=NSDefaultMallocZone();

   table=[NSHashTable allocWithZone:zone];

   table->callBacks=NSZoneMalloc(zone,sizeof(NSHashTableCallBacks));
   *(table->callBacks)=_NSHashTableFixCallbacks(callBacks);

   table->count=0;
   table->nBuckets=(capacity<4)?4:capacity;
   table->buckets=NSZoneCalloc(zone,table->nBuckets,sizeof(NSHashBucket *));

   return table;
}

NSHashTable *NSCopyHashTableWithZone(NSHashTable *table,NSZone *zone) {
   NSHashTable *newTable=NSCreateHashTableWithZone(*(table->callBacks),
      table->count,zone);
   NSHashEnumerator state=NSEnumerateHashTable(table);
   void *entry;

   while((entry=NSNextHashEnumeratorItem(&state))!=NULL)
    NSHashInsert(newTable,entry);

   return newTable;
}

void NSFreeHashTable(NSHashTable *table) {
   NSZone *zone=NSZoneFromPointer(table);
   NSUInteger i;
   NSHashBucket *j,*next;

   for(i=0;i<table->nBuckets;i++){
    for(j=table->buckets[i];j!=NULL;j=next){
     table->callBacks->release(table,j->key);
     next=j->next;
     NSZoneFree(zone,j);
    }
   }
   NSZoneFree(zone,table->buckets);
   NSZoneFree(zone,table->callBacks);
   NSDeallocateObject(table);
}

void NSResetHashTable(NSHashTable *table) {
   NSZone *zone=NSZoneFromPointer(table);
   NSUInteger i;
   NSHashBucket *j,*next;

   for(i=0;i<table->nBuckets;i++){
    for(j=table->buckets[i];j!=NULL;j=next){
     table->callBacks->release(table,j->key);
     next=j->next;
     NSZoneFree(zone,j);
    }
    table->buckets[i]=NULL;
   }
   table->count=0;
}

BOOL NSCompareHashTables(NSHashTable *table1,NSHashTable *table2) {
   NSUInteger i;
   NSHashBucket *j;

   if(table1->count!=table2->count)
    return NO;

   for(i=0;i<table1->nBuckets;i++)
    for(j=table1->buckets[i];j!=NULL;j=j->next)
     if(NSHashGet(table2,j->key)!=j->key)
      return NO;

   return YES;
}

NSUInteger NSCountHashTable(NSHashTable *table) {
   return table->count;
}

void *NSHashGet(NSHashTable *table,const void *pointer) {
   NSUInteger i=table->callBacks->hash(table,pointer)%table->nBuckets;
   NSHashBucket *j;

   for(j=table->buckets[i];j!=NULL;j=j->next)
    if(table->callBacks->isEqual(table,j->key,pointer))
     return j->key;

   return NULL;
}

NSArray *NSAllHashTableObjects(NSHashTable *table) {
   NSMutableArray *array;
   NSUInteger i;
   NSHashBucket *j;

   array=[[[NSMutableArray allocWithZone:NULL] initWithCapacity:table->count] autorelease];

   for(i=0;i<table->nBuckets;i++)
    for(j=table->buckets[i];j!=NULL;j=j->next)
     [array addObject:j->key];

   return array;
}

NSHashEnumerator NSEnumerateHashTable(NSHashTable *table) {
   NSHashEnumerator state;

   state.table=table;
   for(state.i=0;state.i<table->nBuckets;state.i++)
    if(table->buckets[state.i]!=NULL)
     break;
   state.j=(state.i<table->nBuckets)?table->buckets[state.i]:NULL;

   return state;
}

void *NSNextHashEnumeratorItem(NSHashEnumerator *state) {
   void *key;

   if(state->j==NULL)
    return NULL;

   key=state->j->key;

   if((state->j=state->j->next)!=NULL)
    return key;

   for(state->i++;state->i<state->table->nBuckets;state->i++)
    if((state->j=state->table->buckets[state->i])!=NULL)
     return key;

   state->j=NULL;

   return key;
}

void NSHashInsert(NSHashTable *table,const void *pointer) {
   NSZone *zone;
   NSUInteger hash=table->callBacks->hash(table,pointer);
   NSUInteger i=hash%table->nBuckets;
   NSHashBucket *j;

   for(j=table->buckets[i];j!=NULL;j=j->next)
    if(table->callBacks->isEqual(table,j->key,pointer)){
     void *old=j->key;
     table->callBacks->retain(table,pointer);
     j->key=(void *)pointer;
     table->callBacks->release(table,old);
     return;
    }

   zone=NSZoneFromPointer(table);

   if(table->count>=table->nBuckets){
    NSUInteger nBuckets=table->nBuckets;
    NSHashBucket **buckets=table->buckets,*next;

    table->nBuckets=nBuckets*2;
    table->buckets=NSZoneCalloc(zone,table->nBuckets,sizeof(NSHashBucket *));
    for(i=0;i<nBuckets;i++)
     for(j=buckets[i];j!=NULL;j=next){
      NSUInteger newi=table->callBacks->hash(table,j->key)%table->nBuckets;
      next=j->next;
      j->next=table->buckets[newi];
      table->buckets[newi]=j;
     }
    NSZoneFree(zone,buckets);
    i=hash%table->nBuckets;
   }

   table->callBacks->retain(table,pointer);
   j=NSZoneMalloc(zone,sizeof(NSHashBucket));
   j->key=(void *)pointer;
   j->next=table->buckets[i];
   table->buckets[i]=j;
   table->count++;
}

void NSHashInsertKnownAbsent(NSHashTable *table,const void *pointer) {
   if(NSHashGet(table,pointer)!=NULL){
    // FIX
    // [NSException raise:NSInvalidArgumentException format:@"NSHashGet
    //   returned non-nil in NSHashInsertKnownAbsent"];
   }
   NSHashInsert(table,pointer);
}

void *NSHashInsertIfAbsent(NSHashTable *table,const void *pointer) {
   void *old=NSHashGet(table,pointer);

   if(old!=NULL)
    return old;
   NSHashInsert(table,pointer);
   return NULL;
}

void NSHashRemove(NSHashTable *table,const void *pointer) {
   NSUInteger i=table->callBacks->hash(table,pointer)%table->nBuckets;
   NSHashBucket *j=table->buckets[i],*prev=j;

   for(;j!=NULL;j=j->next){
    if(table->callBacks->isEqual(table,j->key,pointer)){
     if(prev==j)
      table->buckets[i]=j->next;
     else
      prev->next=j->next;
     table->callBacks->release(table,j->key);
     NSZoneFree(NSZoneFromPointer(j),j);
     table->count--;
     return;
    }
    prev=j;
   }
}

NSString *NSStringFromHashTable(NSHashTable *table) {
   NSMutableString *string=[NSMutableString string];
   NSString *fmt=@"%p";
   NSUInteger i;
   NSHashBucket *j;

   for(i=0;i<table->nBuckets;i++){
    for(j=table->buckets[i];j!=NULL;j=j->next){
     NSString *desc;

     if((desc=table->callBacks->describe(table,j->key))!=nil)
      [string appendString:desc];
     else
      [string appendFormat:fmt,j->key];
    }
   }

   return string;
}

static NSUInteger _NSHashPointerHash(NSHashTable *table,const void *object){
   return (NSUInteger)object>>5;
}

static NSUInteger _NSHashObjectHash(NSHashTable *table,const void *object){
   return [(id)object hash];
}

static BOOL _NSHashPointerIsEqual(NSHashTable *table,const void *object1,
  const void *object2){
   return (object1==object2)?YES:NO;
}

static BOOL _NSHashObjectIsEqual(NSHashTable *table,const void *object1,
  const void *object2){
   return [(id)object1 isEqual:(id)object2];
}

static void _NSHashEmptyRetain(NSHashTable *table,const void *object){
}

static void _NSHashObjectRetain(NSHashTable *table,const void *object){
   [(id)object retain];
}

static void _NSHashEmptyRelease(NSHashTable *table,void *object){
}

static void _NSHashObjectRelease(NSHashTable *table,void *object){
   [(id)object release];
}

static void _NSHashPointerRelease(NSHashTable *table,void *object){
   NSZoneFree(NSZoneFromPointer(object),object);
}

static NSString *_NSHashEmptyDescribe(NSHashTable *table,const void *object){
   return nil;
}

static NSString *_NSHashObjectDescribe(NSHashTable *table,const void *object){
   return [(id)object description];
}

static NSUInteger _NSHashPointerToStructHash(NSHashTable *table,const void *object){
   const struct { NSInteger i; } *ptr=object;
   return (NSUInteger)ptr->i;
}

static BOOL _NSHashPointerToStructIsEqual(NSHashTable *table,const void *object1,
  const void *object2){
   const struct { NSInteger i; } *ptr1=object1,*ptr2=object2;
   return (ptr1->i==ptr2->i)?YES:NO;
}

const NSHashTableCallBacks NSIntHashCallBacks={
 NULL, NULL, NULL, NULL, NULL
};

const NSHashTableCallBacks NSNonOwnedPointerHashCallBacks={
 NULL, NULL, NULL, NULL, NULL
};

const NSHashTableCallBacks NSNonRetainedObjectHashCallBacks={
 _NSHashObjectHash, _NSHashObjectIsEqual, NULL, NULL, _NSHashObjectDescribe
};

const NSHashTableCallBacks NSObjectHashCallBacks={
 _NSHashObjectHash, _NSHashObjectIsEqual, _NSHashObjectRetain, _NSHashObjectRelease, _NSHashObjectDescribe
};

const NSHashTableCallBacks NSOwnedObjectIdentityHashCallBacks={
 _NSHashPointerHash, _NSHashPointerIsEqual, _NSHashObjectRetain, _NSHashObjectRelease, _NSHashObjectDescribe
};

const NSHashTableCallBacks NSOwnedPointerHashCallBacks={
 NULL, NULL, NULL, _NSHashPointerRelease, NULL
};

const NSHashTableCallBacks NSPointerToStructHashCallBacks={
 _NSHashPointerToStructHash, _NSHashPointerToStructIsEqual, NULL, _NSHashPointerRelease, NULL
};

NSHashTableCallBacks _NSHashTableFixCallbacks(NSHashTableCallBacks callBacks){
   if(callBacks.hash==NULL)
    callBacks.hash=_NSHashPointerHash;
   if(callBacks.isEqual==NULL)
    callBacks.isEqual=_NSHashPointerIsEqual;
   if(callBacks.retain==NULL)
    callBacks.retain=_NSHashEmptyRetain;
   if(callBacks.release==NULL)
    callBacks.release=_NSHashEmptyRelease;
   if(callBacks.describe==NULL)
    callBacks.describe=_NSHashEmptyDescribe;

   return callBacks;
}

@interface NSPointerFunctions (F131Options)
- (NSPointerFunctionsOptions)f131_options;
@end

@interface NSHashTable (F131Private)
- (BOOL)f131_isWeak;
- (NSUInteger)f131_indexForKey:(const void *)key found:(BOOL *)found;
- (void)f131_growIfNeeded;
- (void)f131_insert:(void *)key;
- (void)f131_deleteAt:(NSUInteger)index;
- (void *)f131_load:(NSUInteger)index;
- (void)f131_store:(void *)key at:(NSUInteger)index;
- (void)f131_clear:(NSUInteger)index;
@end

@implementation NSHashTable

- (id)init {
    return [self initWithOptions:NSHashTableStrongMemory capacity:0];
}

- (instancetype)initWithOptions:(NSPointerFunctionsOptions)opts
    capacity:(NSUInteger)initialCapacity {
    NSPointerFunctions *pf = [[NSPointerFunctions alloc] initWithOptions:opts];
    self = [self initWithPointerFunctions:pf capacity:initialCapacity];
    [pf release];
    return self;
}

- (instancetype)initWithPointerFunctions:(NSPointerFunctions *)pf
    capacity:(NSUInteger)initialCapacity {
    self = [super init];
    if (self != nil) {
        functions = [pf copy];
        options = [functions f131_options];
        capacity = initialCapacity < 4 ? 8 : initialCapacity * 2;
        keys = calloc(capacity, sizeof(void *));
        count = 0;
    }
    return self;
}

+ (NSHashTable *)hashTableWithOptions:(NSPointerFunctionsOptions)opts {
    return [[[self alloc] initWithOptions:opts capacity:0] autorelease];
}

+ (id)hashTableWithWeakObjects {
    return [self hashTableWithOptions:NSHashTableWeakMemory];
}

+ (NSHashTable *)weakObjectsHashTable {
    return [self hashTableWithOptions:NSHashTableWeakMemory];
}

- (NSPointerFunctions *)pointerFunctions {
    return [[functions copy] autorelease];
}

- (NSUInteger)count {
    return count;
}

- (BOOL)f131_isWeak {
    return [functions usesWeakReadAndWriteBarriers];
}

- (void *)f131_load:(NSUInteger)index {
    if ([self f131_isWeak])
        return objc_loadWeak((id *)&keys[index]);
    return keys[index];
}

- (void)f131_store:(void *)key at:(NSUInteger)index {
    if ([self f131_isWeak]) {
        objc_storeWeak((id *)&keys[index], (id)key);
        return;
    }
    void *(*acquire)(const void *, NSUInteger (*)(const void *), BOOL) =
        [functions acquireFunction];
    BOOL shouldCopy = (options & NSPointerFunctionsCopyIn) != 0;
    keys[index] = acquire != NULL
        ? acquire(key, [functions sizeFunction], shouldCopy) : key;
}

- (void)f131_clear:(NSUInteger)index {
    if ([self f131_isWeak]) {
        objc_storeWeak((id *)&keys[index], nil);
        return;
    }
    void (*relinquish)(const void *, NSUInteger (*)(const void *)) =
        [functions relinquishFunction];
    if (relinquish != NULL && keys[index] != NULL)
        relinquish(keys[index], [functions sizeFunction]);
    keys[index] = NULL;
}

- (NSUInteger)f131_indexForKey:(const void *)key found:(BOOL *)found {
    *found = NO;
    if (capacity == 0)
        return 0;
    NSUInteger (*hash)(const void *, NSUInteger (*)(const void *)) =
        [functions hashFunction];
    BOOL (*isEqual)(const void *, const void *, NSUInteger (*)(const void *)) =
        [functions isEqualFunction];
    NSUInteger (*size)(const void *) = [functions sizeFunction];
    NSUInteger start = (hash != NULL ? hash(key, size) : (NSUInteger)key) % capacity;
    for (NSUInteger n = 0; n < capacity; n++) {
        NSUInteger i = (start + n) % capacity;
        void *stored = [self f131_load:i];
        if (stored == NULL)
            return i;
        if (isEqual != NULL ? isEqual(stored, key, size) : stored == key) {
            *found = YES;
            return i;
        }
    }
    return start;
}

- (void)f131_growIfNeeded {
    if (capacity != 0 && count + 1 <= capacity - capacity / 4)
        return;
    NSUInteger newCapacity = capacity == 0 ? 8 : capacity * 2;
    void **old = keys;
    NSUInteger oldCapacity = capacity;
    keys = calloc(newCapacity, sizeof(void *));
    capacity = newCapacity;
    BOOL weak = [self f131_isWeak];
    for (NSUInteger i = 0; i < oldCapacity; i++) {
        void *key = weak ? objc_loadWeak((id *)&old[i]) : old[i];
        if (key == NULL)
            continue;
        BOOL found;
        NSUInteger index = [self f131_indexForKey:key found:&found];
        if (weak) {
            objc_storeWeak((id *)&keys[index], (id)key);
            objc_storeWeak((id *)&old[i], nil);
        } else {
            keys[index] = key;
        }
    }
    free(old);
}

- (void)f131_insert:(void *)key {
    [self f131_growIfNeeded];
    BOOL found;
    NSUInteger index = [self f131_indexForKey:key found:&found];
    if (found)
        return;
    [self f131_store:key at:index];
    count++;
}

- (void)f131_deleteAt:(NSUInteger)index {
    [self f131_clear:index];
    count--;
    BOOL weak = [self f131_isWeak];
    NSUInteger (*hash)(const void *, NSUInteger (*)(const void *)) =
        [functions hashFunction];
    NSUInteger i = index;
    NSUInteger j = index;
    for (;;) {
        j = (j + 1) % capacity;
        void *key = weak ? objc_loadWeak((id *)&keys[j]) : keys[j];
        if (key == NULL)
            break;
        NSUInteger home = (hash != NULL ? hash(key, [functions sizeFunction])
                                       : (NSUInteger)key) % capacity;
        BOOL move = j > i ? (home <= i || home > j) : (home <= i && home > j);
        if (!move)
            continue;
        if (weak) {
            objc_storeWeak((id *)&keys[i], (id)key);
            objc_storeWeak((id *)&keys[j], nil);
        } else {
            keys[i] = keys[j];
            keys[j] = NULL;
        }
        i = j;
    }
}

- (id)member:(id)object {
    if (object == nil || capacity == 0)
        return nil;
    BOOL found;
    NSUInteger index = [self f131_indexForKey:object found:&found];
    return found ? (id)[self f131_load:index] : nil;
}

- (BOOL)containsObject:(id)anObject {
    return [self member:anObject] != nil;
}

- (void)addObject:(id)object {
    if (object == nil)
        return;
    BOOL found;
    if (capacity != 0)
        [self f131_indexForKey:object found:&found];
    else
        found = NO;
    if (found)
        return;
    [self f131_insert:object];
}

- (void)removeObject:(id)object {
    if (object == nil || capacity == 0)
        return;
    BOOL found;
    NSUInteger index = [self f131_indexForKey:object found:&found];
    if (found)
        [self f131_deleteAt:index];
}

- (void)removeAllObjects {
    for (NSUInteger i = 0; i < capacity; i++) {
        if ([self f131_load:i] != NULL)
            [self f131_clear:i];
    }
    count = 0;
}

- (NSArray *)allObjects {
    NSMutableArray *array = [NSMutableArray arrayWithCapacity:count];
    for (NSUInteger i = 0; i < capacity; i++) {
        void *key = [self f131_load:i];
        if (key != NULL)
            [array addObject:(id)key];
    }
    return array;
}

- (id)anyObject {
    for (NSUInteger i = 0; i < capacity; i++) {
        void *key = [self f131_load:i];
        if (key != NULL)
            return (id)key;
    }
    return nil;
}

- (NSEnumerator *)objectEnumerator {
    return [[self allObjects] objectEnumerator];
}

- (NSSet *)setRepresentation {
    return [NSSet setWithArray:[self allObjects]];
}

- (BOOL)intersectsHashTable:(NSHashTable *)other {
    for (id object in [other allObjects])
        if ([self containsObject:object])
            return YES;
    return NO;
}

- (BOOL)isEqualToHashTable:(NSHashTable *)other {
    if (count != [other count])
        return NO;
    for (id object in [other allObjects])
        if (![self containsObject:object])
            return NO;
    return YES;
}

- (BOOL)isSubsetOfHashTable:(NSHashTable *)other {
    for (id object in [self allObjects])
        if (![other containsObject:object])
            return NO;
    return YES;
}

- (void)intersectHashTable:(NSHashTable *)other {
    for (id object in [self allObjects])
        if (![other containsObject:object])
            [self removeObject:object];
}

- (void)unionHashTable:(NSHashTable *)other {
    for (id object in [other allObjects])
        [self addObject:object];
}

- (void)minusHashTable:(NSHashTable *)other {
    for (id object in [other allObjects])
        [self removeObject:object];
}

- (NSUInteger)countByEnumeratingWithState:(NSFastEnumerationState *)state
    objects:(id *)stackbuf count:(NSUInteger)length {
    if (state->state == 0)
        state->mutationsPtr = (unsigned long *)&count;
    NSUInteger i = state->state;
    NSUInteger filled = 0;
    while (i < capacity && filled < length) {
        void *key = [self f131_load:i];
        if (key != NULL)
            stackbuf[filled++] = (id)key;
        i++;
    }
    state->state = i;
    state->itemsPtr = stackbuf;
    return filled;
}

- (id)copyWithZone:(NSZone *)zone {
    if (functions == nil)
        return NSCopyHashTableWithZone(self, zone);
    NSHashTable *copy = [[NSHashTable allocWithZone:zone]
        initWithPointerFunctions:functions capacity:count];
    for (id object in [self allObjects])
        [copy addObject:object];
    return copy;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder isKindOfClass:[NSKeyedArchiver class]]) {
        [(NSKeyedArchiver *)coder encodeArray:[self allObjects] forKey:@"NS.objects"];
    } else {
        unsigned n = (unsigned)count;
        [coder encodeValueOfObjCType:@encode(unsigned) at:&n];
        for (id object in [self allObjects])
            [coder encodeObject:object];
    }
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [self initWithOptions:NSHashTableStrongMemory capacity:0];
    if (self != nil) {
        if ([coder allowsKeyedCoding]) {
            NSArray *array = [(NSKeyedUnarchiver *)coder decodeObjectForKey:@"NS.objects"];
            for (id object in array)
                [self addObject:object];
        } else {
            unsigned n = 0;
            [coder decodeValueOfObjCType:@encode(unsigned) at:&n];
            for (unsigned i = 0; i < n; i++)
                [self addObject:[coder decodeObject]];
        }
    }
    return self;
}

- (void)dealloc {
    if (functions != nil) {
        for (NSUInteger i = 0; i < capacity; i++)
            if ([self f131_load:i] != NULL)
                [self f131_clear:i];
        free(keys);
        [functions release];
    } else {
        NSZone *zone = NSZoneFromPointer(self);
        NSResetHashTable(self);
        if (buckets != NULL)
            NSZoneFree(zone, buckets);
        if (callBacks != NULL)
            NSZoneFree(zone, callBacks);
    }
    [super dealloc];
}

@end

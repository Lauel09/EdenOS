/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSString.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSPort.h>
#import <Foundation/NSTimer.h>
#import <Foundation/NSNotificationQueue-Private.h>
#import <Foundation/NSThread-Private.h>
#import <Foundation/NSDelayedPerform.h>
#import <Foundation/NSOrderedPerform.h>

#import <Foundation/NSRunLoopState.h>
#import <Foundation/NSRunLoop-InputSource.h>
#import <Foundation/NSPlatform.h>
#import <Foundation/NSSelectInputSource.h>
#import <Foundation/NSRaise.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/runtime.h>
#include <Block.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

@interface NSTimer (EdenCFBridgePrivate)
- (CFRunLoopTimerRef)_cfRunLoopTimer;
@end

@interface NSPort (EdenMachPortBridgePrivate)
- (uint32_t)machPort;
- (void)_deliverMachMessage:(void *)msg size:(CFIndex)size;
@end

typedef struct _NSRunLoopPortEntry {
   NSPort *port;
   NSString *mode;
   CFMachPortRef cfMachPort;
   CFRunLoopSourceRef source;
   struct _NSRunLoopPortEntry *next;
} _NSRunLoopPortEntry;

static pthread_mutex_t sRunLoopBridgeLock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableDictionaryRef sNSRunLoopToCF = NULL;
static CFMutableDictionaryRef sNSRunLoopPorts = NULL;
static CFMutableDictionaryRef sNSRunLoopOrderedSources = NULL;

static inline CFStringRef _nsRunLoopCFMode(NSString *mode) {
   if (!mode || [mode isEqualToString:NSDefaultRunLoopMode]) {
      return kCFRunLoopDefaultMode;
   }
   if ([mode isEqualToString:NSRunLoopCommonModes]) {
      return kCFRunLoopCommonModes;
   }
   return (CFStringRef)mode;
}

static void _nsRunLoopBindCF(NSRunLoop *nsRL, CFRunLoopRef cfRL) {
   if (!nsRL || !cfRL) return;
   pthread_mutex_lock(&sRunLoopBridgeLock);
   if (!sNSRunLoopToCF) {
      sNSRunLoopToCF = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, &kCFTypeDictionaryValueCallBacks);
   }
   CFDictionarySetValue(sNSRunLoopToCF, (const void *)nsRL, cfRL);
   pthread_mutex_unlock(&sRunLoopBridgeLock);
}

static CFRunLoopRef _nsRunLoopLookupCF(NSRunLoop *nsRL) {
   CFRunLoopRef cfRL = NULL;
   pthread_mutex_lock(&sRunLoopBridgeLock);
   if (sNSRunLoopToCF) {
      cfRL = (CFRunLoopRef)CFDictionaryGetValue(sNSRunLoopToCF, (const void *)nsRL);
   }
   pthread_mutex_unlock(&sRunLoopBridgeLock);
   if (!cfRL) {
      cfRL = CFRunLoopGetCurrent();
      _nsRunLoopBindCF(nsRL, cfRL);
   }
   return cfRL;
}

static void _nsRunLoopMachPortCallback(CFMachPortRef cfmp, void *msg, CFIndex size, void *info) {
   (void)cfmp;
   NSPort *port = (NSPort *)info;
   if (port && [port respondsToSelector:@selector(_deliverMachMessage:size:)]) {
      [port _deliverMachMessage:msg size:size];
   }
}

@interface NSRunLoop (EdenOrderedPerformPrivate)
-(BOOL)_orderedPerforms;
@end

static void _nsRunLoopOrderedPerformCallback(void *info) {
   NSRunLoop *rl = (NSRunLoop *)info;
   if (rl != nil) {
      [rl _orderedPerforms];
   }
}

static CFRunLoopSourceRef _nsRunLoopEnsureOrderedSource(NSRunLoop *nsRL) {
   if (!nsRL) return NULL;
   CFRunLoopSourceRef src = NULL;
   pthread_mutex_lock(&sRunLoopBridgeLock);
   if (!sNSRunLoopOrderedSources) {
      sNSRunLoopOrderedSources = CFDictionaryCreateMutable(
          kCFAllocatorDefault, 0, NULL, &kCFTypeDictionaryValueCallBacks);
   }
   src = (CFRunLoopSourceRef)CFDictionaryGetValue(sNSRunLoopOrderedSources, (const void *)nsRL);
   if (!src) {
      CFRunLoopSourceContext ctx;
      memset(&ctx, 0, sizeof(ctx));
      ctx.version = 0;
      ctx.info = (void *)nsRL;
      ctx.perform = _nsRunLoopOrderedPerformCallback;
      src = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &ctx);
      if (src) {
         CFDictionarySetValue(sNSRunLoopOrderedSources, (const void *)nsRL, src);
         CFRelease(src);
      }
   }
   if (src) CFRetain(src);
   pthread_mutex_unlock(&sRunLoopBridgeLock);
   return src;
}

@implementation NSRunLoop

+(NSRunLoop *)currentRunLoop {
   NSRunLoop *rl = NSThreadSharedInstance(@"NSRunLoop");
   _nsRunLoopBindCF(rl, CFRunLoopGetCurrent());
   return rl;
}

+(NSRunLoop *)mainRunLoop {
   NSRunLoop *rl = [[NSThread mainThread] sharedObjectForClassName:@"NSRunLoop"];
   _nsRunLoopBindCF(rl, CFRunLoopGetMain());
   return rl;
}

-init {
   NSInputSource *parentDeath;

   _modes=NSCreateMapTableWithZone(NSObjectMapKeyCallBacks,NSObjectMapValueCallBacks,0,[self zone]);
   _commonModes=[[NSMutableArray alloc] init];
   [_commonModes addObject:NSDefaultRunLoopMode];
   _continue=[[NSMutableArray alloc] init];
   _orderedPerforms=[NSMutableArray new];

   _nsRunLoopBindCF(self, CFRunLoopGetCurrent());

   if((parentDeath=[[NSPlatform currentPlatform] parentDeathInputSource])!=nil)
    [self addInputSource:parentDeath forMode:NSDefaultRunLoopMode];

   return self;
}

-(void)dealloc {
   CFRunLoopRef cfRL = NULL;
   _NSRunLoopPortEntry *entries = NULL;
   CFRunLoopSourceRef orderedSrc = NULL;
   pthread_mutex_lock(&sRunLoopBridgeLock);
   if (sNSRunLoopToCF) {
      cfRL = (CFRunLoopRef)CFDictionaryGetValue(sNSRunLoopToCF, (const void *)self);
      if (cfRL) CFRetain(cfRL);
      CFDictionaryRemoveValue(sNSRunLoopToCF, (const void *)self);
   }
   if (sNSRunLoopPorts) {
      entries = (_NSRunLoopPortEntry *)CFDictionaryGetValue(sNSRunLoopPorts, (const void *)self);
      CFDictionaryRemoveValue(sNSRunLoopPorts, (const void *)self);
   }
   if (sNSRunLoopOrderedSources) {
      orderedSrc = (CFRunLoopSourceRef)CFDictionaryGetValue(sNSRunLoopOrderedSources, (const void *)self);
      if (orderedSrc) CFRetain(orderedSrc);
      CFDictionaryRemoveValue(sNSRunLoopOrderedSources, (const void *)self);
   }
   pthread_mutex_unlock(&sRunLoopBridgeLock);

   if (orderedSrc) {
      CFRunLoopSourceInvalidate(orderedSrc);
      CFRelease(orderedSrc);
   }
   while (entries) {
      _NSRunLoopPortEntry *next = entries->next;
      if (cfRL && entries->source) {
         CFRunLoopRemoveSource(cfRL, entries->source, _nsRunLoopCFMode(entries->mode));
      }
      if (entries->source) CFRelease(entries->source);
      if (entries->cfMachPort) CFRelease(entries->cfMachPort);
      [entries->port release];
      [entries->mode release];
      free(entries);
      entries = next;
   }
   if (cfRL) CFRelease(cfRL);

   NSFreeMapTable(_modes);
   [_currentMode release];
   [_commonModes release];
   [_continue release];
   [_orderedPerforms release];
   [super dealloc];
}

-(NSRunLoopState *)stateForMode:(NSString *)mode {
   NSRunLoopState *state=NSMapGet(_modes,mode);

   if(state==nil){
    state=[[NSRunLoopState new] autorelease];
    NSMapInsert(_modes,mode,state);
   }

   return state;
}

-(NSArray *)statesForMode:(NSString *)mode {
   NSMutableArray *result=[NSMutableArray array];

   if([mode isEqualToString:NSRunLoopCommonModes]){
    for(NSString *common in _commonModes)
     [result addObject:[self stateForMode:common]];
   }
   else {
    [result addObject:[self stateForMode:mode]];
   }

   return result;
}


-(BOOL)_orderedPerforms {
  BOOL didPerform=NO;
  id performs=nil;

  @synchronized(_orderedPerforms)
  {
    performs=[_orderedPerforms copy];
  }
  int count=[performs count];

  while(--count>=0){
    BOOL tryPerform=NO;
    NSOrderedPerform *check=[performs objectAtIndex:count];

    @synchronized(_orderedPerforms)
    {
      int prevCount = [_orderedPerforms count];
      [_orderedPerforms removeObjectIdenticalTo:check];
      if([_orderedPerforms count] < prevCount){
        tryPerform=YES;
      }
    }

    if(tryPerform){
      NSString *activeMode = _currentMode != nil ? _currentMode : [self currentMode];
      if(activeMode == nil || [activeMode isEqualToString:(NSString *)kCFRunLoopDefaultMode])
        activeMode = NSDefaultRunLoopMode;
      if([check fireInMode:activeMode]){
        didPerform=YES;
      }
      else{
        @synchronized(_orderedPerforms)
        {
          [_orderedPerforms insertObject:check atIndex:[_orderedPerforms count]];
        }
      }
    }
  }
  [performs release];
  return didPerform;
}

-(NSString *)currentMode {
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   if (cfRL) {
      CFStringRef cfMode = CFRunLoopCopyCurrentMode(cfRL);
      if (cfMode) {
         return [(NSString *)cfMode autorelease];
      }
   }
   return _currentMode;
}

- (CFRunLoopRef)getCFRunLoop {
   return _nsRunLoopLookupCF(self);
}

-(void)_wakeUp {
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   if (cfRL) CFRunLoopWakeUp(cfRL);
   [[self stateForMode:(_currentMode!=nil?_currentMode:NSDefaultRunLoopMode)] wakeUp];
}


- (NSDate *)limitDateForMode:(NSString *)mode
{
    CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
    CFStringRef cfMode = _nsRunLoopCFMode(mode);

    NSString *prevMode = _currentMode;
    _currentMode = [mode retain];

    [self _orderedPerforms];
    [[NSNotificationQueue defaultQueue] asapProcessMode:mode];

    /* Poll CFRunLoop non-blockingly for immediate timers/blocks/sources/GCD main queue. */
    CFRunLoopRunSpecific(cfRL, cfMode, 0.0, true);

    CFAbsoluteTime nextFire = CFRunLoopGetNextTimerFireDate(cfRL, cfMode);
    NSDate *result = nil;
    if (nextFire > 0.0) {
       result = [NSDate dateWithTimeIntervalSinceReferenceDate:(NSTimeInterval)nextFire];
    } else {
       NSRunLoopState *state = [self stateForMode:mode];
       result = [state limitDateForMode:mode];
       if (!result) result = [NSDate distantFuture];
    }

    [_currentMode release];
    _currentMode = prevMode;
    return result;
}


-(void)acceptInputForMode:(NSString *)mode beforeDate:(NSDate *)date {
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   CFStringRef cfMode = _nsRunLoopCFMode(mode);
   CFTimeInterval seconds = date ? (CFTimeInterval)[date timeIntervalSinceNow] : 0.0;
   if (seconds < 0.0) seconds = 0.0;

   NSString *prevMode = _currentMode;
   _currentMode = [mode retain];

   if ([[NSNotificationQueue defaultQueue] hasIdleNotificationsInMode:mode]) {
      [[NSNotificationQueue defaultQueue] idleProcessMode:mode];
   }
   CFRunLoopRunSpecific(cfRL, cfMode, seconds, true);

   [_currentMode release];
   _currentMode = prevMode;
}

-(void)invalidateTimerWithDelayedPerform:(NSDelayedPerform *)delayed {
   NSMapEnumerator state=NSEnumerateMapTable(_modes);
   NSString       *mode;
   NSRunLoopState *modeState;

   while(NSNextMapEnumeratorPair(&state,(void **)&mode,(void **)&modeState))
    [modeState invalidateTimerWithDelayedPerform:delayed];
}

@class NSSelectInputSource, NSSocket;

-(BOOL)_runMode:(NSString *)mode beforeDate:(NSDate *)date {
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   CFStringRef cfMode = _nsRunLoopCFMode(mode);

   NSAutoreleasePool *pool = [NSAutoreleasePool new];
   BOOL didOrdered = [self _orderedPerforms];
   [[NSNotificationQueue defaultQueue] asapProcessMode:mode];
   if ([[NSNotificationQueue defaultQueue] hasIdleNotificationsInMode:mode]) {
      [[NSNotificationQueue defaultQueue] idleProcessMode:mode];
   }

   /* Poll any legacy Cocotron NSInputSource non-blockingly before entering CFRunLoopRunSpecific. */
   NSRunLoopState *state = NSMapGet(_modes, mode);
   BOOL didLegacy = NO;
   if (state) {
      didLegacy = [state pollInputForMode:mode];
   }

   CFTimeInterval seconds = date ? (CFTimeInterval)[date timeIntervalSinceNow] : 0.0;
   if (seconds < 0.0 || didOrdered || didLegacy) {
      seconds = 0.0;
   }

   SInt32 res = CFRunLoopRunSpecific(cfRL, cfMode, seconds, true);
   [pool release];

   if (didOrdered || didLegacy) return YES;
   return (res != kCFRunLoopRunFinished);
}

-(BOOL)runMode:(NSString *)mode beforeDate:(NSDate *)date {
   NSString *prevMode = _currentMode;
   _currentMode = [mode retain];
   BOOL result = [self _runMode:mode beforeDate:date];
   [_currentMode release];
   _currentMode = prevMode;
   return result;
}

-(void)runUntilDate:(NSDate *)date {
   while([self runMode:NSDefaultRunLoopMode beforeDate:date])
    if([date timeIntervalSinceNow]<=0)
     break;
}

-(void)run {
   NSAutoreleasePool *pool=[NSAutoreleasePool new];
   NSDate            *future=[NSDate distantFuture];

   while([self runMode:NSDefaultRunLoopMode beforeDate:future])
    ;

   [pool release];
}

-(void)addPort:(NSPort *)port forMode:(NSString *)mode {
   if (!port || !mode) return;
   if (![port respondsToSelector:@selector(machPort)]) return;
   mach_port_t mp = (mach_port_t)[port machPort];
   if (mp == MACH_PORT_NULL) return;

   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   CFStringRef cfMode = _nsRunLoopCFMode(mode);

   CFMachPortContext ctx = {0, (void *)port, NULL, NULL, NULL};
   Boolean shouldFreeInfo = false;
   CFMachPortRef cfmp = CFMachPortCreateWithPort(kCFAllocatorDefault, mp, _nsRunLoopMachPortCallback, &ctx, &shouldFreeInfo);
   if (!cfmp) return;
   CFRunLoopSourceRef rls = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, cfmp, 0);
   if (!rls) {
      CFRelease(cfmp);
      return;
   }

   CFRunLoopAddSource(cfRL, rls, cfMode);

   _NSRunLoopPortEntry *entry = (_NSRunLoopPortEntry *)malloc(sizeof(_NSRunLoopPortEntry));
   entry->port = [port retain];
   entry->mode = [mode copy];
   entry->cfMachPort = cfmp;
   entry->source = rls;

   pthread_mutex_lock(&sRunLoopBridgeLock);
   if (!sNSRunLoopPorts) {
      sNSRunLoopPorts = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, NULL);
   }
   entry->next = (_NSRunLoopPortEntry *)CFDictionaryGetValue(sNSRunLoopPorts, (const void *)self);
   CFDictionarySetValue(sNSRunLoopPorts, (const void *)self, entry);
   pthread_mutex_unlock(&sRunLoopBridgeLock);
}

-(void)removePort:(NSPort *)port forMode:(NSString *)mode {
   if (!port || !mode) return;
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   CFStringRef cfMode = _nsRunLoopCFMode(mode);

   _NSRunLoopPortEntry *found = NULL;
   pthread_mutex_lock(&sRunLoopBridgeLock);
   if (sNSRunLoopPorts) {
      _NSRunLoopPortEntry *head = (_NSRunLoopPortEntry *)CFDictionaryGetValue(sNSRunLoopPorts, (const void *)self);
      _NSRunLoopPortEntry *prev = NULL;
      _NSRunLoopPortEntry *cur = head;
      while (cur) {
         if (cur->port == port && [cur->mode isEqualToString:mode]) {
            if (prev) prev->next = cur->next;
            else if (cur->next) CFDictionarySetValue(sNSRunLoopPorts, (const void *)self, cur->next);
            else CFDictionaryRemoveValue(sNSRunLoopPorts, (const void *)self);
            found = cur;
            break;
         }
         prev = cur;
         cur = cur->next;
      }
   }
   pthread_mutex_unlock(&sRunLoopBridgeLock);

   if (found) {
      if (cfRL && found->source) {
         CFRunLoopRemoveSource(cfRL, found->source, cfMode);
      }
      if (found->source) CFRelease(found->source);
      if (found->cfMachPort) CFRelease(found->cfMachPort);
      [found->port release];
      [found->mode release];
      free(found);
   }
}

-(void)addInputSource:(NSInputSource *)source forMode:(NSString *)mode {
   NSArray *modeStates=[self statesForMode:mode];

   for(NSRunLoopState *state in modeStates)
    [state addInputSource:source];

}

-(void)removeInputSource:(NSInputSource *)source forMode:(NSString *)mode {
   NSArray *modeStates=[self statesForMode:mode];

   for(NSRunLoopState *state in modeStates)
    [state removeInputSource:source];
}

-(void)addTimer:(NSTimer *)timer forMode:(NSString *)mode {
   if (!timer || !mode) return;
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   CFStringRef cfMode = _nsRunLoopCFMode(mode);

   Class cfTimerClass = objc_lookUpClass("__NSCFTimer");
   if (cfTimerClass && [timer isKindOfClass:cfTimerClass]) {
      CFRunLoopAddTimer(cfRL, (CFRunLoopTimerRef)timer, cfMode);
   } else if ([timer respondsToSelector:@selector(_cfRunLoopTimer)]) {
      CFRunLoopTimerRef cfTimer = [timer _cfRunLoopTimer];
      if (cfTimer) {
         CFRunLoopAddTimer(cfRL, cfTimer, cfMode);
      }
      /* Keep delayed-perform timers discoverable by invalidateTimerWithDelayedPerform:. */
      if ([[timer userInfo] isKindOfClass:[NSDelayedPerform class]]) {
         NSArray *modeStates = [self statesForMode:mode];
         for (NSRunLoopState *state in modeStates)
            [state addTimer:timer];
      }
   }
}

-(NSArray *)resolveCommonModes:(NSArray *)modes {
   NSMutableArray *result=[NSMutableArray array];

   for(NSString *check in modes)
    if([check isEqualToString:NSRunLoopCommonModes])
     [result addObjectsFromArray:_commonModes];
    else
     [result addObject:check];

   return result;
}

-(void)performSelector:(SEL)selector target:target argument:argument order:(NSUInteger)order modes:(NSArray *)modes {
   NSOrderedPerform *perform=[NSOrderedPerform orderedPerformWithSelector:selector target:target argument:argument order:order modes:[self resolveCommonModes:modes]];
	@synchronized(_orderedPerforms)
	{
		NSInteger count=[_orderedPerforms count];

		while(--count>=0){
			NSOrderedPerform *check=[_orderedPerforms objectAtIndex:count];
			NSUInteger          checkOrder=[check order];

			if(checkOrder>order)
				break;
		}
		[_orderedPerforms insertObject:perform atIndex:count+1];
	}
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   if (cfRL != NULL) {
      CFRunLoopSourceRef src = _nsRunLoopEnsureOrderedSource(self);
      if (src != NULL) {
         if (modes && [modes count] > 0) {
            for (NSString *m in modes) {
               CFStringRef cfMode = _nsRunLoopCFMode(m);
               if (!CFRunLoopContainsSource(cfRL, src, cfMode)) {
                  CFRunLoopAddSource(cfRL, src, cfMode);
               }
            }
         } else {
            if (!CFRunLoopContainsSource(cfRL, src, kCFRunLoopDefaultMode)) {
               CFRunLoopAddSource(cfRL, src, kCFRunLoopDefaultMode);
            }
         }
         CFRunLoopSourceSignal(src);
         CFRelease(src);
      }
   }
   [self _wakeUp];
}

-(void)performBlock:(void (^)(void))block inModes:(NSArray *)modes {
   if (!block) return;
   CFRunLoopRef cfRL = _nsRunLoopLookupCF(self);
   if (!modes || [modes count] == 0) {
      CFRunLoopPerformBlock(cfRL, kCFRunLoopDefaultMode, block);
   } else if ([modes count] == 1) {
      CFRunLoopPerformBlock(cfRL, _nsRunLoopCFMode([modes objectAtIndex:0]), block);
   } else {
      NSMutableArray *cfModes = [NSMutableArray arrayWithCapacity:[modes count]];
      for (NSString *m in modes) {
         [cfModes addObject:(id)_nsRunLoopCFMode(m)];
      }
      CFRunLoopPerformBlock(cfRL, (CFArrayRef)cfModes, block);
   }
   CFRunLoopWakeUp(cfRL);
}

-(void)performBlock:(void (^)(void))block {
   [self performBlock:block inModes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
}

-(void)cancelPerformSelector:(SEL)selector target:target argument:argument {
	@synchronized(_orderedPerforms)
	{
		NSInteger count=[_orderedPerforms count];

		while(--count>=0){
			NSOrderedPerform *check=[_orderedPerforms objectAtIndex:count];

			if([check selector]==selector && [check target]==target && [check argument]==argument)
				[_orderedPerforms removeObjectAtIndex:count];
		}
	}
}

-(void)cancelPerformSelectorsWithTarget:target {
	@synchronized(_orderedPerforms)
	{
		NSInteger count=[_orderedPerforms count];

		while(--count>=0){
			NSOrderedPerform *check=[_orderedPerforms objectAtIndex:count];

			if([check target]==target)
				[_orderedPerforms removeObjectAtIndex:count];
		}
	}
}


@end

@implementation NSObject(NSDelayedPerform)

+(void)cancelPreviousPerformRequestsWithTarget:target
       selector:(SEL)selector object:argument {
   NSDelayedPerform *delayed=[NSDelayedPerform delayedPerformWithObject:target selector:selector argument:argument];

   [[NSRunLoop currentRunLoop] invalidateTimerWithDelayedPerform:delayed];
}

+(void)cancelPreviousPerformRequestsWithTarget:target {
   NSDelayedPerform *delayed=[NSDelayedPerform delayedPerformWithObject:target selector:NULL argument:nil];

   [[NSRunLoop currentRunLoop] invalidateTimerWithDelayedPerform:delayed];
}

+(void)_delayedPerform:(NSTimer *)timer {
   NSDelayedPerform *delayed=[timer userInfo];

   [delayed perform];
}

+(void)object:object performSelector:(SEL)selector withObject:argument afterDelay:(NSTimeInterval)delay inModes:(NSArray *)modes {
   NSDelayedPerform *delayed=[NSDelayedPerform delayedPerformWithObject:object selector:selector argument:argument];
   NSTimer          *timer=[NSTimer timerWithTimeInterval:delay target:[NSObject class] selector:@selector(_delayedPerform:) userInfo:delayed repeats:NO];
   NSInteger         i,count=[modes count];

   for(i=0;i<count;i++)
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:[modes objectAtIndex:i]];
}

-(void)performSelector:(SEL)selector withObject:object afterDelay:(NSTimeInterval)delay {
   [[self class] object:self performSelector:selector withObject:object afterDelay:delay inModes:[NSArray arrayWithObject:NSDefaultRunLoopMode]];
}

-(void)performSelector:(SEL)selector withObject:object afterDelay:(NSTimeInterval)delay inModes:(NSArray *)modes {
   [[self class] object:self performSelector:selector withObject:object afterDelay:delay inModes:modes];
}

@end

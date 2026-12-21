/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSTimer_concrete.h>
#import <Foundation/NSString.h>
#import <CoreFoundation/CFRunLoop.h>
#import <CoreFoundation/CFDictionary.h>
#include <pthread.h>
#include <stdlib.h>

static pthread_mutex_t sTimerBridgeLock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableDictionaryRef sTimerToCF = NULL;
static CFMutableDictionaryRef sTimerTolerance = NULL;

static void _nsTimerBridgeCallback(CFRunLoopTimerRef cfTimer, void *info) {
   NSTimer *timer = (NSTimer *)info;
   if (!timer) return;
   [timer retain];
   if ([timer isValid]) {
      [timer fire];
   }
   if (![timer isValid]) {
      CFRunLoopTimerInvalidate(cfTimer);
   }
   [timer release];
}

static const void *_nsTimerRetain(const void *info) {
   return (const void *)[(id)info retain];
}

static void _nsTimerRelease(const void *info) {
   [(id)info release];
}

@implementation NSTimer_concrete

-initWithFireDate:(NSDate *)date interval:(NSTimeInterval)interval repeats:(BOOL)repeats {
   _timeInterval=interval;
   _fireDate=[date copy];

   _isValid=YES;
   _repeats=repeats;

   return self;
}

-initWithTimeInterval:(NSTimeInterval)interval repeats:(BOOL)repeats {

   _timeInterval=interval;
   _fireDate=[[[NSDate date] addTimeInterval:_timeInterval] retain];

   _isValid=YES;
   _repeats=repeats;

   return self;
}

-(CFRunLoopTimerRef)_cfRunLoopTimer {
   pthread_mutex_lock(&sTimerBridgeLock);
   if (!sTimerToCF) {
      sTimerToCF = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, &kCFTypeDictionaryValueCallBacks);
   }
   CFRunLoopTimerRef cfTimer = (CFRunLoopTimerRef)CFDictionaryGetValue(sTimerToCF, (const void *)self);
   if (!cfTimer && _isValid) {
      CFRunLoopTimerContext ctx = {0, (void *)self, _nsTimerRetain, _nsTimerRelease, NULL};
      CFAbsoluteTime fireAt = _fireDate ? (CFAbsoluteTime)[_fireDate timeIntervalSinceReferenceDate] : CFAbsoluteTimeGetCurrent();
      CFTimeInterval interval = _repeats ? (_timeInterval > 0.0 ? _timeInterval : 0.0001) : 0.0;
      cfTimer = CFRunLoopTimerCreate(kCFAllocatorDefault, fireAt, interval, 0, 0, _nsTimerBridgeCallback, &ctx);
      if (cfTimer) {
         if (sTimerTolerance) {
            const void *tolPtr = CFDictionaryGetValue(sTimerTolerance, (const void *)self);
            if (tolPtr) {
               CFRunLoopTimerSetTolerance(cfTimer, *(const double *)tolPtr);
            }
         }
         CFDictionarySetValue(sTimerToCF, (const void *)self, cfTimer);
         CFRelease(cfTimer);
      }
   }
   pthread_mutex_unlock(&sTimerBridgeLock);
   return cfTimer;
}

-(void)_invalidateCFTimer {
   CFRunLoopTimerRef cfTimer = NULL;
   pthread_mutex_lock(&sTimerBridgeLock);
   if (sTimerToCF) {
      cfTimer = (CFRunLoopTimerRef)CFDictionaryGetValue(sTimerToCF, (const void *)self);
      if (cfTimer) {
         CFRetain(cfTimer);
         CFDictionaryRemoveValue(sTimerToCF, (const void *)self);
      }
   }
   pthread_mutex_unlock(&sTimerBridgeLock);
   if (cfTimer) {
      CFRunLoopTimerInvalidate(cfTimer);
      CFRelease(cfTimer);
   }
}

-(void)dealloc {
   [self _invalidateCFTimer];
   pthread_mutex_lock(&sTimerBridgeLock);
   if (sTimerTolerance) {
      double *tolPtr = (double *)CFDictionaryGetValue(sTimerTolerance, (const void *)self);
      if (tolPtr) {
         CFDictionaryRemoveValue(sTimerTolerance, (const void *)self);
         free(tolPtr);
      }
   }
   pthread_mutex_unlock(&sTimerBridgeLock);
   [_fireDate release];
   NSDeallocateObject(self);
   return;
   [super dealloc];
}


-(void)fire {
   if(!_repeats)
    [self invalidate];
   else if(_isValid) {
    NSDate *lastFire=_fireDate;
    _fireDate=[[[NSDate date] addTimeInterval:_timeInterval] retain];
    [lastFire release];
   }
}


-(NSDate *)fireDate {
   return _fireDate;
}

-(NSTimeInterval)timeInterval {
   return _repeats ? _timeInterval : 0;
}

-(NSTimeInterval)tolerance {
   double result = 0.0;
   pthread_mutex_lock(&sTimerBridgeLock);
   if (sTimerTolerance) {
      const double *tolPtr = (const double *)CFDictionaryGetValue(sTimerTolerance, (const void *)self);
      if (tolPtr) result = *tolPtr;
   }
   pthread_mutex_unlock(&sTimerBridgeLock);
   return result;
}

-(void)setTolerance:(NSTimeInterval)tolerance {
   if (tolerance < 0.0) tolerance = 0.0;
   CFRunLoopTimerRef cfTimer = NULL;
   pthread_mutex_lock(&sTimerBridgeLock);
   if (!sTimerTolerance) {
      sTimerTolerance = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, NULL);
   }
   double *tolPtr = (double *)CFDictionaryGetValue(sTimerTolerance, (const void *)self);
   if (!tolPtr) {
      tolPtr = (double *)malloc(sizeof(double));
      CFDictionarySetValue(sTimerTolerance, (const void *)self, tolPtr);
   }
   *tolPtr = tolerance;
   if (sTimerToCF) {
      cfTimer = (CFRunLoopTimerRef)CFDictionaryGetValue(sTimerToCF, (const void *)self);
      if (cfTimer) CFRetain(cfTimer);
   }
   pthread_mutex_unlock(&sTimerBridgeLock);
   if (cfTimer) {
      CFRunLoopTimerSetTolerance(cfTimer, tolerance);
      CFRelease(cfTimer);
   }
}

-userInfo {
   return nil;
}

-(void)setFireDate:(NSDate *)date {
   date=[date copy];
   [_fireDate release];
   _fireDate=date;
   CFRunLoopTimerRef cfTimer = NULL;
   pthread_mutex_lock(&sTimerBridgeLock);
   if (sTimerToCF) {
      cfTimer = (CFRunLoopTimerRef)CFDictionaryGetValue(sTimerToCF, (const void *)self);
      if (cfTimer) CFRetain(cfTimer);
   }
   pthread_mutex_unlock(&sTimerBridgeLock);
   if (cfTimer) {
      CFRunLoopTimerSetNextFireDate(cfTimer, (CFAbsoluteTime)[_fireDate timeIntervalSinceReferenceDate]);
      CFRelease(cfTimer);
   }
}

-(BOOL)isValid {
   return _isValid;
}

@end

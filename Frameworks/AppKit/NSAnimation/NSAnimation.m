/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <AppKit/NSAnimation.h>
#import <Foundation/NSString.h>
#import <AppKit/NSRaise.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSTimer.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSDictionary.h>

NSString * const NSAnimationProgressMarkNotification=@"NSAnimationProgressMarkNotification";

NSString *NSAnimationTriggerOrderIn=@"NSAnimationTriggerOrderIn";
NSString *NSAnimationTriggerOrderOut=@"NSAnimationTriggerOrderOut";

extern NSString *NSAnimationRunLoopMode;
NSString *NSAnimationRunLoopMode=@"NSAnimationRunLoopMode";

static NSMutableArray *sAnimationConditions = nil;

static void NSAnimationCheckConditions(NSAnimation *trigger, NSAnimationProgress progress) {
   if(sAnimationConditions==nil)
      return;
   NSArray *snapshot=[NSArray arrayWithArray:sAnimationConditions];
   for(NSDictionary *condition in snapshot){
      NSAnimation *watched=[[condition objectForKey:@"trigger"] nonretainedObjectValue];
      if(watched!=trigger)
         continue;
      NSAnimationProgress threshold=[[condition objectForKey:@"progress"] floatValue];
      if(progress<threshold)
         continue;
      NSAnimation *target=[[condition objectForKey:@"target"] nonretainedObjectValue];
      NSString *kind=[condition objectForKey:@"kind"];
      [sAnimationConditions removeObjectIdenticalTo:condition];
      if(target==nil)
         continue;
      if([kind isEqualToString:@"start"])
         [target startAnimation];
      else
         [target stopAnimation];
   }
}

@implementation NSAnimation

-(id)initWithDuration:(NSTimeInterval)duration animationCurve:(NSAnimationCurve)curve {
   _duration=duration;
   _curve=curve;
   _frameRate=10;
   _blockingMode=NSAnimationBlocking;
   _delegate=nil;
   _progressMarks=[NSMutableArray new];
   _currentValue=0;
   _runLoopModes=nil; // nil== default, modal and event tracking
   return self;
}

-(void)dealloc {
   if(sAnimationConditions!=nil){
      NSArray *snapshot=[NSArray arrayWithArray:sAnimationConditions];
      for(NSDictionary *condition in snapshot){
         NSAnimation *watched=[[condition objectForKey:@"trigger"] nonretainedObjectValue];
         NSAnimation *target=[[condition objectForKey:@"target"] nonretainedObjectValue];
         if(watched==self || target==self)
            [sAnimationConditions removeObjectIdenticalTo:condition];
      }
   }
   [_progressMarks release];
   [_runLoopModes release];
   [super dealloc];
}

-(id)copyWithZone:(NSZone *)zone {
   NSAnimation *result=NSCopyObject(self,0,zone);

   result->_currentValue=0;
   result->_currentProgress=0;
   result->_progressMarks=[_progressMarks mutableCopy];
   result->_runLoopModes=[_runLoopModes copy];
   result->_isAnimating=NO;
   result->_timer=nil;

   return result;
}

-(NSTimeInterval)duration {
   return _duration;
}

-(NSAnimationCurve)animationCurve {
   return _curve;
}

-(float)frameRate {
   return _frameRate;
}

-(NSAnimationBlockingMode)animationBlockingMode {
   return _blockingMode;
}

-(id)delegate {
   return _delegate;
}

-(NSArray *)progressMarks {
   return _progressMarks;
}

-(void)setDuration:(NSTimeInterval)interval {
   _duration=interval;
}

-(void)setAnimationCurve:(NSAnimationCurve)curve {
   _curve=curve;
}

-(void)setFrameRate:(float)fps {
   _frameRate=fps;
}

-(void)setAnimationBlockingMode:(NSAnimationBlockingMode)mode {
   _blockingMode=mode;
}

-(void)setDelegate:delegate {
   _delegate=delegate;
}

-(void)setProgressMarks:(NSArray *)marks {
   NSMutableArray *mcopy=[marks mutableCopy];
   [_progressMarks release];
   _progressMarks=mcopy;
}

-(void)addProgressMark:(NSAnimationProgress)mark {
   if(mark<0)
    mark=0;
   else if(mark>1)
    mark=1;

   NSNumber *value=[NSNumber numberWithFloat:mark];
   if([_progressMarks indexOfObject:value]==NSNotFound)
    [_progressMarks addObject:value];
   [_progressMarks sortUsingSelector:@selector(compare:)];
}

-(void)removeProgressMark:(NSAnimationProgress)mark {
   NSNumber *value=[NSNumber numberWithFloat:mark];
   [_progressMarks removeObject:value];
}

-(NSAnimationProgress)currentProgress {
   return _currentProgress;
}

-(float)currentValue {
   return _currentValue;
}

-(BOOL)isAnimating {
   return _isAnimating;
}

-(NSArray *)runLoopModesForAnimating {
   return _runLoopModes;
}

-(void)setCurrentProgress:(NSAnimationProgress)progress {
   if(progress<0.0)
      progress=0.0;
   else if(progress>1.0)
      progress=1.0;
   float oldProgress=_currentProgress;
   _currentProgress=progress;
   if([_delegate respondsToSelector:@selector(animation:valueForProgress:)])
      _currentValue=[_delegate animation:self valueForProgress:progress];
   else {
      float value=progress;
      switch(_curve){
       case NSAnimationEaseIn:
        value=progress*progress;
        break;
       case NSAnimationEaseOut:
        value=1.0-(1.0-progress)*(1.0-progress);
        break;
       case NSAnimationEaseInOut:
        value=(progress<0.5) ? 2.0*progress*progress : 1.0-2.0*(1.0-progress)*(1.0-progress);
        break;
       default:
        break;
      }
      _currentValue=value;
   }
   for(NSNumber *mark in [NSArray arrayWithArray:_progressMarks]){
      float value=[mark floatValue];
      if(oldProgress<value && progress>=value &&
         [_delegate respondsToSelector:@selector(animation:didReachProgressMark:)])
         [_delegate animation:self didReachProgressMark:value];
   }
   NSAnimationCheckConditions(self,progress);
}

-(void)clearStartAnimation {
   if(sAnimationConditions==nil)
      return;
   for(NSDictionary *condition in [NSArray arrayWithArray:sAnimationConditions]){
      if([[condition objectForKey:@"target"] nonretainedObjectValue]==self &&
         [[condition objectForKey:@"kind"] isEqualToString:@"start"])
         [sAnimationConditions removeObjectIdenticalTo:condition];
   }
}

-(void)clearStopAnimation {
   if(sAnimationConditions==nil)
      return;
   for(NSDictionary *condition in [NSArray arrayWithArray:sAnimationConditions]){
      if([[condition objectForKey:@"target"] nonretainedObjectValue]==self &&
         [[condition objectForKey:@"kind"] isEqualToString:@"stop"])
         [sAnimationConditions removeObjectIdenticalTo:condition];
   }
}

-(void)_setCurrentProgressAndEndIfNeeded:(NSAnimationProgress)progress {
   if(_isAnimating){
      progress=MAX(0.0,MIN(1.0,progress));
      [self setCurrentProgress:progress];

      if(progress>=1.0){
         if([_delegate respondsToSelector:@selector(animationDidEnd:)])
            [_delegate performSelector:@selector(animationDidEnd:) withObject:self];

         [self stopAnimation];
      }
   }
}

-(void)timer:(NSTimer *)timer {
   NSTimeInterval currentTime=[NSDate timeIntervalSinceReferenceDate];
   NSTimeInterval elapsedTime=currentTime-_startTime;
   float          progress=elapsedTime/_duration;

   [self _setCurrentProgressAndEndIfNeeded:progress];
}

-(void)startAnimation {
   if(!_isAnimating){

    if([_delegate respondsToSelector:@selector(animationShouldStart:)])
     if(![_delegate animationShouldStart:self])
      return;

    [self retain];
    _isAnimating=YES;
    _startTime=[NSDate timeIntervalSinceReferenceDate];

    switch(_blockingMode){

     case NSAnimationBlocking:
      _timer=[NSTimer timerWithTimeInterval:1.0/_frameRate target:self selector:@selector(timer:) userInfo:nil repeats:YES];

      [[NSRunLoop currentRunLoop] addTimer:_timer forMode:NSAnimationRunLoopMode];

      while(_isAnimating)
       [[NSRunLoop currentRunLoop] runMode:NSAnimationRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:_duration]];

      [self _setCurrentProgressAndEndIfNeeded:1.0];
      break;

     case NSAnimationNonblocking:
      _timer=[NSTimer scheduledTimerWithTimeInterval:1.0/_frameRate target:self selector:@selector(timer:) userInfo:nil repeats:YES];
      break;

     case NSAnimationNonblockingThreaded: {
      NSThread *thread=[[[NSThread alloc] initWithTarget:self selector:@selector(_runOnAnimationThread:) object:nil] autorelease];
      [thread start];
      [self autorelease];
      break;
     }
   }

}

}

-(void)stopAnimation {
   if(_isAnimating){
      _isAnimating=NO;
      [_timer invalidate];
      _timer=nil;
      [self autorelease];
   }
}

-(void)_runOnAnimationThread:(id)unused {
   (void)unused;
   NSAutoreleasePool *pool=[[NSAutoreleasePool alloc] init];
   _isAnimating=YES;
   _startTime=[NSDate timeIntervalSinceReferenceDate];
   _timer=[NSTimer timerWithTimeInterval:1.0/_frameRate target:self selector:@selector(timer:) userInfo:nil repeats:YES];
   [[NSRunLoop currentRunLoop] addTimer:_timer forMode:NSDefaultRunLoopMode];
   while(_isAnimating)
      [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:_duration]];
   [self _setCurrentProgressAndEndIfNeeded:1.0];
   [_timer invalidate];
   _timer=nil;
   _isAnimating=NO;
   [self release];
   [pool release];
}

-(void)startWhenAnimation:(NSAnimation *)animation reachesProgress:(NSAnimationProgress)progress {
   if(animation==nil)
      return;
   if(sAnimationConditions==nil)
      sAnimationConditions=[[NSMutableArray alloc] init];
   [sAnimationConditions addObject:[NSDictionary dictionaryWithObjectsAndKeys:
      [NSValue valueWithNonretainedObject:animation],@"trigger",
      [NSValue valueWithNonretainedObject:self],@"target",
      [NSNumber numberWithFloat:progress],@"progress",
      @"start",@"kind",nil]];
}

-(void)stopWhenAnimation:(NSAnimation *)animation reachesProgress:(NSAnimationProgress)progress {
   if(animation==nil)
      return;
   if(sAnimationConditions==nil)
      sAnimationConditions=[[NSMutableArray alloc] init];
   [sAnimationConditions addObject:[NSDictionary dictionaryWithObjectsAndKeys:
      [NSValue valueWithNonretainedObject:animation],@"trigger",
      [NSValue valueWithNonretainedObject:self],@"target",
      [NSNumber numberWithFloat:progress],@"progress",
      @"stop",@"kind",nil]];
}

@end

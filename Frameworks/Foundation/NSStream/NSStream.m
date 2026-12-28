/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSStream.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSSocket.h>
#import <Foundation/NSHost.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSTimer.h>
#import <Foundation/NSDate.h>
#import "NSInputStream_socket.h"
#import "NSOutputStream_socket.h"

NSString * const NSStreamDataWrittenToMemoryStreamKey=@"kCFStreamPropertyDataWritten";
NSString * const NSStreamFileCurrentOffsetKey=@"kCFStreamPropertyFileCurrentOffset";

/************* These values are also in CFStream, keep in sync */

NSString * const NSStreamSocketSecurityLevelKey=@"kCFStreamPropertySocketSecurityLevel";

NSString * const NSStreamSocketSecurityLevelNone=@"kCFStreamSocketSecurityLevelNone";
NSString * const NSStreamSocketSecurityLevelSSLv2=@"kCFStreamSocketSecurityLevelSSLv2";
NSString * const NSStreamSocketSecurityLevelSSLv3=@"kCFStreamSocketSecurityLevelSSLv3";
NSString * const NSStreamSocketSecurityLevelTLSv1=@"kCFStreamSocketSecurityLevelTLSv1";
NSString * const NSStreamSocketSecurityLevelNegotiatedSSL=@"kCFStreamSocketSecurityLevelNegotiatedSSL";

@implementation NSStream

+(void)getStreamsToHost:(NSHost *)host port:(NSInteger)port inputStream:(NSInputStream **)inputStreamp outputStream:(NSOutputStream **)outputStreamp {
   NSSocket              *socket=[[[NSSocket alloc] initTCPStream] autorelease];
   NSError               *error;
   BOOL                   immediate;
   NSInputStream_socket  *input;
   NSOutputStream_socket *output;

   if((error=[socket connectToHost:host port:port immediate:&immediate])!=nil){
    *inputStreamp=nil;
    *outputStreamp=nil;
    return;
   }

   if (inputStreamp)
    *inputStreamp=input=[[[NSInputStream_socket alloc] initWithSocket:socket streamStatus:NSStreamStatusNotOpen] autorelease];
   if (outputStreamp)
    *outputStreamp=output=[[[NSOutputStream_socket alloc] initWithSocket:socket streamStatus:NSStreamStatusNotOpen] autorelease];
}

-delegate {
   NSInvalidAbstractInvocation();
   return nil;
}

-(void)setDelegate:delegate {
   NSInvalidAbstractInvocation();
}

-(NSError *)streamError {
   NSInvalidAbstractInvocation();
   return nil;
}

-(NSStreamStatus)streamStatus {
   NSInvalidAbstractInvocation();
   return 0;
}

-propertyForKey:(NSString *)key {
   NSInvalidAbstractInvocation();
   return nil;
}

-(BOOL)setProperty:property forKey:(NSString *)key {
   NSInvalidAbstractInvocation();
   return NO;
}

-(void)_edenInvalidateStreamTimer {
   [_edenTimer invalidate];
   [_edenTimer release];
   _edenTimer=nil;
}

-(void)_edenNotifyEvent:(NSStreamEvent)event {
   id _delegate=[self delegate];

   if(_delegate!=nil && [_delegate respondsToSelector:@selector(stream:handleEvent:)])
    [_delegate stream:self handleEvent:event];
}

-(void)_edenStreamTimerFire:(NSTimer *)timer {
   NSStreamStatus status=[self streamStatus];

   if(status==NSStreamStatusNotOpen||status==NSStreamStatusOpening)
    return;

   if(status==NSStreamStatusClosed){
    [self _edenInvalidateStreamTimer];
    return;
   }

   if(status==NSStreamStatusError){
    if(!_edenErrorFired){
     _edenErrorFired=YES;
     [self _edenNotifyEvent:NSStreamEventErrorOccurred];
    }
    [self _edenInvalidateStreamTimer];
    return;
   }

   if(!_edenOpenFired){
    _edenOpenFired=YES;
    [self _edenNotifyEvent:NSStreamEventOpenCompleted];
    status=[self streamStatus];
    if(status==NSStreamStatusClosed||status==NSStreamStatusError)
     return;
   }

   if([self isKindOfClass:[NSInputStream class]]){
    if(status==NSStreamStatusAtEnd){
     if(!_edenEndFired){
      _edenEndFired=YES;
      [self _edenNotifyEvent:NSStreamEventEndEncountered];
     }
     [self _edenInvalidateStreamTimer];
    }
    else if([(id)self hasBytesAvailable])
     [self _edenNotifyEvent:NSStreamEventHasBytesAvailable];
   }
   else if([self isKindOfClass:[NSOutputStream class]]){
    if([(id)self hasSpaceAvailable])
     [self _edenNotifyEvent:NSStreamEventHasSpaceAvailable];
   }
}

-(void)scheduleInRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode {
   [self _edenInvalidateStreamTimer];
   [_edenRunLoop release];
   _edenRunLoop=[runLoop retain];
   [_edenMode release];
   _edenMode=[mode copy];
   _edenOpenFired=NO;
   _edenEndFired=NO;
   _edenErrorFired=NO;
   _edenTimer=[[NSTimer timerWithTimeInterval:0.01 target:self selector:@selector(_edenStreamTimerFire:) userInfo:nil repeats:YES] retain];
   [_edenRunLoop addTimer:_edenTimer forMode:_edenMode];
}

-(void)removeFromRunLoop:(NSRunLoop *)runLoop forMode:(NSString *)mode {
   if(runLoop==_edenRunLoop && (mode==_edenMode||[mode isEqualToString:_edenMode])){
    [self _edenInvalidateStreamTimer];
    [_edenRunLoop release];
    _edenRunLoop=nil;
    [_edenMode release];
    _edenMode=nil;
   }
}

-(void)dealloc {
   [self _edenInvalidateStreamTimer];
   [_edenRunLoop release];
   [_edenMode release];
   [super dealloc];
}

-(void)open {
   NSInvalidAbstractInvocation();
}

-(void)close {
   NSInvalidAbstractInvocation();
}

@end

/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
                 2009 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#include <Block.h>
#include <os/lock.h>
#import <Foundation/NSTask.h>
#import <Foundation/NSPlatform.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSError.h>

NSString * const NSTaskDidTerminateNotification=@"NSTaskDidTerminateNotification";

@implementation NSTask {
    os_unfair_lock _propLock;
    void (^_terminationHandler)(NSTask *);
}

+allocWithZone:(NSZone *)zone {
   if(self==[NSTask class])
    return NSAllocateObject([[NSPlatform currentPlatform] taskClass],0,zone);
   else
    return NSAllocateObject(self,0,zone);
}

+(NSTask *)launchedTaskWithLaunchPath:(NSString *)path arguments:(NSArray *)arguments {
   NSTask *task=[[NSTask new] autorelease];
   [task setLaunchPath:path];
   [task setArguments:arguments];
   [task launch];
   return task;
}

+(NSTask *)launchedTaskWithExecutableURL:(NSURL *)url
                               arguments:(NSArray *)arguments
                                   error:(NSError **)error
                      terminationHandler:(void (^)(NSTask *))terminationHandler {
   NSTask *task = [[NSTask new] autorelease];
   [task setExecutableURL:url];
   [task setArguments:arguments];
   [task setTerminationHandler:terminationHandler];
   if (![task launchAndReturnError:error]) {
       return nil;
   }
   return task;
}

-init {
   self=[super init];
   if(self!=nil){
    _propLock = OS_UNFAIR_LOCK_INIT;
    _terminationHandler = NULL;
    launchPath=nil;
    arguments=nil;
    currentDirectoryPath=[[[NSFileManager defaultManager] currentDirectoryPath] copy];
    standardInput=nil;
    standardOutput=nil;
    standardError=nil;
    terminationReason = 0;
   }
   return self;
}

-(void)dealloc {
  if (_terminationHandler != NULL) {
      Block_release(_terminationHandler);
      _terminationHandler = NULL;
  }
  [launchPath release];
  [arguments release];
  [currentDirectoryPath release];
  [standardInput release];
  [standardOutput release];
  [standardError release];
  [environment release];
  [super dealloc];
}

-(NSString *)currentDirectoryPath {
   os_unfair_lock_lock(&_propLock);
   NSString *res = [currentDirectoryPath retain];
   os_unfair_lock_unlock(&_propLock);
   return [res autorelease];
}

-(NSURL *)currentDirectoryURL {
   NSString *path = [self currentDirectoryPath];
   return path ? [NSURL fileURLWithPath:path] : nil;
}

-(NSString *)launchPath {
   os_unfair_lock_lock(&_propLock);
   NSString *res = [launchPath retain];
   os_unfair_lock_unlock(&_propLock);
   return [res autorelease];
}

-(NSURL *)executableURL {
   NSString *path = [self launchPath];
   return path ? [NSURL fileURLWithPath:path] : nil;
}

-(NSArray *)arguments {
   os_unfair_lock_lock(&_propLock);
   NSArray *res = [arguments retain];
   os_unfair_lock_unlock(&_propLock);
   return [res autorelease];
}

-(NSDictionary *)environment {
   os_unfair_lock_lock(&_propLock);
   NSDictionary *res = [environment retain];
   os_unfair_lock_unlock(&_propLock);
   return [res autorelease];
}

-(id)standardError {
   os_unfair_lock_lock(&_propLock);
   id res = [standardError retain];
   os_unfair_lock_unlock(&_propLock);
   return [res autorelease];
}

-(id)standardInput {
   os_unfair_lock_lock(&_propLock);
   id res = [standardInput retain];
   os_unfair_lock_unlock(&_propLock);
   return [res autorelease];
}

-(id)standardOutput {
   os_unfair_lock_lock(&_propLock);
   id res = [standardOutput retain];
   os_unfair_lock_unlock(&_propLock);
   return [res autorelease];
}

-(void (^)(NSTask *))terminationHandler {
   os_unfair_lock_lock(&_propLock);
   void (^handler)(NSTask *) = _terminationHandler ? Block_copy(_terminationHandler) : NULL;
   os_unfair_lock_unlock(&_propLock);
   return handler ? [handler autorelease] : NULL;
}

-(void)setTerminationHandler:(void (^)(NSTask *))handler {
   void (^copied)(NSTask *) = handler ? Block_copy(handler) : NULL;
   os_unfair_lock_lock(&_propLock);
   void (^old)(NSTask *) = _terminationHandler;
   _terminationHandler = copied;
   os_unfair_lock_unlock(&_propLock);
   if (old != NULL) {
       Block_release(old);
   }
}

-(void)setCurrentDirectoryPath:(NSString *)path {
   NSString *copied = [path copy];
   os_unfair_lock_lock(&_propLock);
   NSString *old = currentDirectoryPath;
   currentDirectoryPath = copied;
   os_unfair_lock_unlock(&_propLock);
   [old release];
}

-(void)setCurrentDirectoryURL:(NSURL *)url {
   [self setCurrentDirectoryPath:[url path]];
}

-(void)setLaunchPath:(NSString *)path {
   NSString *copied = [path copy];
   os_unfair_lock_lock(&_propLock);
   NSString *old = launchPath;
   launchPath = copied;
   os_unfair_lock_unlock(&_propLock);
   [old release];
}

-(void)setExecutableURL:(NSURL *)url {
   [self setLaunchPath:[url path]];
}

-(void)setArguments:(NSArray *)args {
   NSArray *copied = [args copy];
   os_unfair_lock_lock(&_propLock);
   NSArray *old = arguments;
   arguments = copied;
   os_unfair_lock_unlock(&_propLock);
   [old release];
}

-(void)setEnvironment:(NSDictionary *)values {
   NSDictionary *copied = [values copy];
   os_unfair_lock_lock(&_propLock);
   NSDictionary *old = environment;
   environment = copied;
   os_unfair_lock_unlock(&_propLock);
   [old release];
}

-(void)setStandardInput:(id)input {
   id retained = [input retain];
   os_unfair_lock_lock(&_propLock);
   id old = standardInput;
   standardInput = retained;
   os_unfair_lock_unlock(&_propLock);
   [old release];
}

-(void)setStandardOutput:(id)output {
   id retained = [output retain];
   os_unfair_lock_lock(&_propLock);
   id old = standardOutput;
   standardOutput = retained;
   os_unfair_lock_unlock(&_propLock);
   [old release];
}

-(void)setStandardError:(id)error {
   id retained = [error retain];
   os_unfair_lock_lock(&_propLock);
   id old = standardError;
   standardError = retained;
   os_unfair_lock_unlock(&_propLock);
   [old release];
}

-(void)launch {
   NSInvalidAbstractInvocation();
}

-(BOOL)launchAndReturnError:(NSError **)error {
   (void)error;
   NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)isRunning {
    NSInvalidAbstractInvocation();
    return NO;
}

-(void)interrupt {
   NSInvalidAbstractInvocation();
}

-(BOOL)suspend {
   NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)resume {
   NSInvalidAbstractInvocation();
   return NO;
}

-(void)terminate {
   NSInvalidAbstractInvocation();
}

-(int)terminationStatus {
   NSInvalidAbstractInvocation();
   return -1;
}

-(NSTaskTerminationReason)terminationReason {
   os_unfair_lock_lock(&_propLock);
   NSTaskTerminationReason r = terminationReason;
   os_unfair_lock_unlock(&_propLock);
   return r;
}

-(void)setTerminationReason:(NSTaskTerminationReason)reason {
   os_unfair_lock_lock(&_propLock);
   terminationReason = (int)reason;
   os_unfair_lock_unlock(&_propLock);
}

-(void)waitUntilExit {
    while([self isRunning]) {
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                 beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.25]];
    }
}

-(int)processIdentifier {
   NSInvalidAbstractInvocation();
   return -1;
}

@end

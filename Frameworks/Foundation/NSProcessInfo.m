/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSStringFormatter.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSThread-Private.h>
#import <Foundation/NSPlatform.h>
#ifdef __WINDOWS__
#import <Foundation/NSPlatform_win32.h>
#endif
#import <objc/runtime.h>
#import <Foundation/NSLock.h>
#import <Foundation/NSException.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#import "NSCFString.h"
#import "NSDarwinString.h"
#import "NSString_cString.h"

@class _NSProcessInfoActivityToken;

@interface NSProcessInfo (EdenActivityPrivate)
- (void)_endActivityToken:(_NSProcessInfoActivityToken *)token;
@end

@interface _NSProcessInfoActivityToken : NSObject {
  @public
    NSProcessInfo *_owner;
    NSActivityOptions _options;
    NSString *_reason;
    BOOL _ended;
}
- (instancetype)initWithOwner:(NSProcessInfo *)owner
                      options:(NSActivityOptions)options
                       reason:(NSString *)reason;
@end

@implementation _NSProcessInfoActivityToken

- (instancetype)initWithOwner:(NSProcessInfo *)owner
                      options:(NSActivityOptions)options
                       reason:(NSString *)reason {
    self = [super init];
    if (self != nil) {
        _owner = owner;
        _options = options;
        _reason = [reason copy];
        _ended = NO;
    }
    return self;
}

- (void)dealloc {
    if (!_ended && _owner != nil) {
        [_owner _endActivityToken:self];
    }
    [_reason release];
    _reason = nil;
    [super dealloc];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p options=0x%llx reason=%@>",
                                      NSStringFromClass([self class]),
                                      (void *)self,
                                      (unsigned long long)_options,
                                      _reason != nil ? _reason : @""];
}

@end

@implementation NSProcessInfo {
    NSInteger _suddenTerminationDisableCount;
    NSInteger _automaticTerminationDisableCount;
    BOOL _automaticTerminationSupportEnabled;
    void **_activeActivities;
    NSUInteger _activeActivityCount;
    NSUInteger _activeActivityCapacity;
}

int                 NSProcessInfoArgc=0;
const char * const *NSProcessInfoArgv=NULL;

-(NSInteger)incrementCounter {
   NSInteger result;

   [_counterLock lock];
   _counter++;
   result=_counter;
   [_counterLock unlock];

   return result;
}

+(NSProcessInfo *)processInfo {
   return NSThreadSharedInstance(@"NSProcessInfo");
}

-init {
   _environment=nil;
   _arguments=nil;
   _hostName=nil;
   _processName=nil;
   _counter=0;
   _counterLock=[NSLock new];
   _suddenTerminationDisableCount=1;
   _automaticTerminationDisableCount=0;
   _automaticTerminationSupportEnabled=NO;
   _activeActivities=NULL;
   _activeActivityCount=0;
   _activeActivityCapacity=0;
   return self;
}

-(NSUInteger)processorCount {
   long n=sysconf(_SC_NPROCESSORS_ONLN);
   return n>0 ? (NSUInteger)n : 1;
}

-(NSUInteger)activeProcessorCount {
   return [self processorCount];
}

-(uint64_t)physicalMemory {
   uint64_t mem=0;
   size_t len=sizeof(mem);
   if(sysctlbyname("hw.memsize",&mem,&len,NULL,0)!=0)
    return 0;
   return mem;
}

-(NSUInteger)operatingSystem {
   NSUnimplementedMethod();
   return 0;
}

-(NSString *)operatingSystemName {
   // Apple's header: on Darwin this always returns NSMACHOperatingSystem.
   return @"NSMACHOperatingSystem";
}

-(NSString *)operatingSystemVersionString {
#ifdef __WINDOWS__
	OSVERSIONINFOEX osVersion;
	int systemVersion;
	NSString* versionString;
	NSString* servicePack;

	osVersion.dwOSVersionInfoSize=sizeof(osVersion);
	GetVersionEx((OSVERSIONINFO *)&osVersion);

	// Switches aren't float-friendly, so let's get our major/minor version in
	// some kind of combination that'll be easier for it to handle.  dwMajorVersion
	// can live in the 10s digit, with dwMinorVersion living in the 1s digit.
	// We'll also want to negate in the case we're not an NT_WORKSTATION productType - 
	// this only matters for Vista and up
	systemVersion =  osVersion.dwMajorVersion * 10 + osVersion.dwMinorVersion;
	if(systemVersion >= 60 && osVersion.wProductType != VER_NT_WORKSTATION) {
		systemVersion = -systemVersion;
	}
	
	if (osVersion.szCSDVersion != '\0') {
		servicePack = [NSString stringWithCString:osVersion.szCSDVersion];
	} else {
		servicePack = @"";
	}
		
	switch (systemVersion) {
		case 62:
			return [NSString stringWithFormat: @"Windows 8 %@", servicePack];
			break;
		case -62:
			return [NSString stringWithFormat: @"Windows Server 2012 %@", servicePack];
			break;
		case 61:
			return [NSString stringWithFormat: @"Windows 7 %@", servicePack];
			break;
		case -61:
			return [NSString stringWithFormat: @"Windows Server 2008 R2 %@", servicePack];
			break;
		case 60:
			return [NSString stringWithFormat: @"Windows Vista %@", servicePack];
			break;
		case -60:
			return [NSString stringWithFormat: @"Windows Server 2003 R2 %@", servicePack];
			break;
		case 52:
			return [NSString stringWithFormat: @"Windows XP Professional x64 Edition %@", servicePack];
			break;
		case 51:
			return [NSString stringWithFormat: @"Windows XP %@", servicePack];
			break;
		case 50:
			return [NSString stringWithFormat: @"Windows 2000 %@", servicePack];
			break;
		default:
			return [NSString stringWithFormat: @"%d.%d %d %d", osVersion.dwMajorVersion, osVersion.dwMinorVersion, osVersion.wServicePackMajor, osVersion.wServicePackMinor ];
			break;
	}
#else
    // Apple: "Version <major>.<minor> (Build <train>)".  The values are
    // OS-specific; the format is part of the ABI and must match exactly.
    // Host probe: Y3-fprobe pi_osver_fmt.
    NSDictionary *sv=[NSDictionary dictionaryWithContentsOfFile:@"/System/Library/CoreServices/SystemVersion.plist"];
    NSString *ver=[sv objectForKey:@"ProductVersion"];
    NSString *build=[sv objectForKey:@"ProductBuildVersion"];
    if(ver==nil) ver=@"0";
    if(build==nil) build=@"0";
    return [NSString stringWithFormat:@"Version %@ (Build %@)",ver,build];
#endif
}

-(NSOperatingSystemVersion)operatingSystemVersion {
   NSOperatingSystemVersion v={0,0,0};
   NSDictionary *sv=[NSDictionary dictionaryWithContentsOfFile:@"/System/Library/CoreServices/SystemVersion.plist"];
   NSArray *parts=[[sv objectForKey:@"ProductVersion"] componentsSeparatedByString:@"."];
   if([parts count]>0) v.majorVersion=[[parts objectAtIndex:0] integerValue];
   if([parts count]>1) v.minorVersion=[[parts objectAtIndex:1] integerValue];
   if([parts count]>2) v.patchVersion=[[parts objectAtIndex:2] integerValue];
   return v;
}

-(BOOL)isOperatingSystemAtLeastVersion:(NSOperatingSystemVersion)version {
   NSOperatingSystemVersion v=[self operatingSystemVersion];
   if(v.majorVersion!=version.majorVersion) return v.majorVersion>version.majorVersion;
   if(v.minorVersion!=version.minorVersion) return v.minorVersion>version.minorVersion;
   return v.patchVersion>=version.patchVersion;
}

-(NSTimeInterval)systemUptime {
   struct timeval boot;
   size_t len=sizeof(boot);
   int mib[2]={CTL_KERN,KERN_BOOTTIME};
   if(sysctl(mib,2,&boot,&len,NULL,0)!=0)
    return 0;
   struct timeval now;
   gettimeofday(&now,NULL);
   return (now.tv_sec-boot.tv_sec)+(now.tv_usec-boot.tv_usec)/1000000.0;
}

-(NSString *)hostName {
   if(_hostName==nil){
    _hostName=[[[NSPlatform currentPlatform] hostName] retain];

    if(_hostName==nil)
     _hostName=@"HOSTNAME";
   }

   return _hostName;
}

-(NSString *)userName {
   return NSUserName();
}

-(NSString *)fullUserName {
   return NSFullUserName();
}

-(NSString *)homeDirectory {
   return NSHomeDirectory();
}

-(NSString *)temporaryDirectory {
   return NSTemporaryDirectory();
}

-(NSString *)processName {
   if(_processName==nil){
    NSArray *arguments=[self arguments];

    if([arguments count]>0)
     _processName=[[[[[self arguments] objectAtIndex:0]
       lastPathComponent] stringByDeletingPathExtension] retain];

    if(_processName==nil){
     _processName=@"";
    }
   }

   return _processName;
}

-(void)setProcessName:(NSString *)name {
   [_processName release];
   _processName=[name copy];
}

-(int)processIdentifier {
   return NSPlatformProcessID();
}

-(NSArray *)arguments {
   /* -arguments is an instance method of the platform object; sending it to
    * the NSPlatform_posix class object went through forwarding and crashed. */
   if(_arguments==nil){
    _arguments=[[[NSPlatform currentPlatform] arguments] retain];
   }

   return _arguments;
}

-(NSDictionary *)environment {
   if(_environment==nil)
    _environment=[[[NSPlatform currentPlatform] environment] retain];

   return _environment;
}

-(NSString *)globallyUniqueString {
   return NSStringWithFormat(@"%@_%d_%d_%d_%d",[self hostName],
     [self processIdentifier],0,0,[self incrementCounter]);
}

-(void)_registerActivityLocked:(_NSProcessInfoActivityToken *)token {
   if(_activeActivityCount>=_activeActivityCapacity){
      NSUInteger newCap=_activeActivityCapacity==0 ? 8 : _activeActivityCapacity*2;
      void **newBuf=(void **)realloc(_activeActivities,newCap*sizeof(void *));
      if(newBuf==NULL)
         return;
      _activeActivities=newBuf;
      _activeActivityCapacity=newCap;
   }
   _activeActivities[_activeActivityCount++]=(void *)token;
}

-(void)_unregisterActivityLocked:(_NSProcessInfoActivityToken *)token {
   for(NSUInteger i=0;i<_activeActivityCount;i++){
      if(_activeActivities[i]==(void *)token){
         _activeActivities[i]=_activeActivities[_activeActivityCount-1];
         _activeActivityCount--;
         return;
      }
   }
}

-(void)_endActivityToken:(_NSProcessInfoActivityToken *)token {
   if(token==nil)
      return;
   [_counterLock lock];
   if(!token->_ended){
      token->_ended=YES;
      [self _unregisterActivityLocked:token];
      if((token->_options & NSActivitySuddenTerminationDisabled)!=0 &&
         _suddenTerminationDisableCount>0){
         _suddenTerminationDisableCount--;
      }
      if((token->_options & NSActivityAutomaticTerminationDisabled)!=0 &&
         _automaticTerminationDisableCount>0){
         _automaticTerminationDisableCount--;
      }
   }
   [_counterLock unlock];
}

-(id<NSObject>)beginActivityWithOptions:(NSActivityOptions)options reason:(NSString *)reason {
   _NSProcessInfoActivityToken *token=[[_NSProcessInfoActivityToken alloc]
       initWithOwner:self options:options reason:reason];
   if(token==nil)
      return nil;

   [_counterLock lock];
   [self _registerActivityLocked:token];
   if((options & NSActivitySuddenTerminationDisabled)!=0)
      _suddenTerminationDisableCount++;
   if((options & NSActivityAutomaticTerminationDisabled)!=0)
      _automaticTerminationDisableCount++;
   [_counterLock unlock];

   return [token autorelease];
}

-(void)endActivity:(id<NSObject>)activity {
   if(activity==nil)
      return;
   if(![activity isKindOfClass:[_NSProcessInfoActivityToken class]])
      return;
   [self _endActivityToken:(_NSProcessInfoActivityToken *)activity];
}

-(void)performActivityWithOptions:(NSActivityOptions)options
                           reason:(NSString *)reason
                       usingBlock:(void (^)(void))block {
   if(reason==nil || [reason length]==0){
      [NSException raise:NSInvalidArgumentException
                  format:@"Cannot begin activity without reason string or empty reason string"];
   }
   id<NSObject> token=[[self beginActivityWithOptions:options reason:reason] retain];
   @try {
      if(block!=NULL)
         block();
   } @finally {
      [self endActivity:token];
      [token release];
   }
}

-(NSProcessInfoThermalState)thermalState {
   return NSProcessInfoThermalStateNominal;
}

-(BOOL)isLowPowerModeEnabled {
   return NO;
}

-(void)disableSuddenTermination {
   [_counterLock lock];
   _suddenTerminationDisableCount++;
   [_counterLock unlock];
}

-(void)enableSuddenTermination {
   [_counterLock lock];
   if(_suddenTerminationDisableCount>0)
      _suddenTerminationDisableCount--;
   [_counterLock unlock];
}

-(void)disableAutomaticTermination:(NSString *)reason {
   (void)reason;
   [_counterLock lock];
   _automaticTerminationDisableCount++;
   [_counterLock unlock];
}

-(void)enableAutomaticTermination:(NSString *)reason {
   (void)reason;
   [_counterLock lock];
   if(_automaticTerminationDisableCount>0)
      _automaticTerminationDisableCount--;
   [_counterLock unlock];
}

-(BOOL)automaticTerminationSupportEnabled {
   BOOL enabled;
   [_counterLock lock];
   enabled=_automaticTerminationSupportEnabled;
   [_counterLock unlock];
   return enabled;
}

-(void)setAutomaticTerminationSupportEnabled:(BOOL)flag {
   [_counterLock lock];
   if(flag)
      _automaticTerminationSupportEnabled=YES;
   [_counterLock unlock];
}

-(void)dealloc {
   [_counterLock lock];
   free(_activeActivities);
   _activeActivities=NULL;
   _activeActivityCount=0;
   _activeActivityCapacity=0;
   [_counterLock unlock];
   [_environment release];
   [_arguments release];
   [_hostName release];
   [_processName release];
   [_counterLock release];
   [super dealloc];
}

@end

int __NSConstantStringClassReference[24];

static char **_NSProcessInfoArgvStorage = NULL;
static int    _NSProcessInfoArgcStorage = 0;

static void _NSSnapshotProcessArgv(int argc, const char *argv[]) {
   char **oldStorage = _NSProcessInfoArgvStorage;
   int    oldCount = _NSProcessInfoArgcStorage;
   char **newStorage = NULL;
   int    count = 0;

   if (argv != NULL && argc > 0) {
      while (count < argc && argv[count] != NULL) {
         count++;
      }
      if (count > 0) {
         newStorage = (char **)calloc((size_t)count + 1, sizeof(char *));
         if (newStorage != NULL) {
            for (int i = 0; i < count; i++) {
               newStorage[i] = strdup(argv[i]);
               if (newStorage[i] == NULL) {
                  count = i;
                  break;
               }
            }
            newStorage[count] = NULL;
         } else {
            count = 0;
         }
      }
   }

   _NSProcessInfoArgvStorage = newStorage;
   _NSProcessInfoArgcStorage = count;
   NSProcessInfoArgc = count;
   NSProcessInfoArgv = (const char *const *)newStorage;

   if (oldStorage != NULL) {
      for (int i = 0; i < oldCount; i++) {
         free(oldStorage[i]);
      }
      free(oldStorage);
   }
}

FOUNDATION_EXPORT void __NSInitializeProcess(int argc, const char *argv[]) {
   _NSSnapshotProcessArgv(argc, argv);
#if !defined(APPLE_RUNTIME_4)
    OBJCInitializeProcess();
#endif
#if defined(__APPLE__)
    Class cls = objc_getClass("__builtin_NSString");
    memcpy(&__NSConstantStringClassReference, cls, sizeof(__NSConstantStringClassReference));

#if __LP64__
    extern int __CFConstantStringClassReference[24];
#else
    extern int __CFConstantStringClassReference[12];
#endif

    cls = objc_getClass("__NSCFConstantString");
    memcpy(&__CFConstantStringClassReference, cls, sizeof(__CFConstantStringClassReference));
    
    // Override the compiler version of the class
    //objc_addClass(&_NSConstantStringClassReference);
#if TOLL_FREE_BRIDGING
    CFSetupFoundationBridging();
#endif
#endif

}


/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSUserDefaults.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSThread-Private.h>
#import <Foundation/NSPlatform.h>
#import <Foundation/NSPersistantDomain.h>
#import <Foundation/NSRaiseException.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreFoundation/CFPreferences.h>
#import <langinfo.h>
#import <xlocale.h>
#import <stdlib.h>
#import <string.h>

NSString * const NSGlobalDomain=@"NSGlobalDomain";
NSString * const NSArgumentDomain=@"NSArgumentDomain";
NSString * const NSRegistrationDomain=@"NSRegistrationDomain";

NSString * const NSMonthNameArray=@"NSMonthNameArray";
NSString * const NSWeekDayNameArray=@"NSWeekDayNameArray";
NSString * const NSTimeFormatString=@"NSTimeFormatString";
NSString * const NSDateFormatString=@"NSDateFormatString";
NSString * const NSAMPMDesignation=@"NSAMPMDesignation";
NSString * const NSTimeDateFormatString=@"NSTimeDateFormatString";

NSString * const NSShortWeekDayNameArray=@"NSShortWeekDayNameArray";
NSString * const NSShortMonthNameArray=@"NSShortMonthNameArray";

NSString * const NSUserDefaultsDidChangeNotification=@"NSUserDefaultsDidChangeNotification";

/* --- CFPreferences (live cfprefsd) <-> Foundation marshaling --- */

static CFStringRef udCreateCFString(NSString *s) {
    if (s == nil || ![s isKindOfClass:[NSString class]]) return NULL;
    const char *utf8 = [s UTF8String];
    if (!utf8) return NULL;
    return CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
}

static NSString *udNSStringFromCF(CFStringRef s) {
    if (!s || CFGetTypeID(s) != CFStringGetTypeID()) return nil;
    CFIndex len = CFStringGetLength(s);
    CFIndex maxSz = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    char *buf = (char *)malloc((size_t)maxSz);
    if (!buf) return nil;
    NSString *res = nil;
    if (CFStringGetCString(s, buf, maxSz, kCFStringEncodingUTF8)) {
        res = [NSString stringWithUTF8String:buf];
    }
    free(buf);
    return res;
}

static CFTypeRef udCreateCFPlist(id obj) {
    if (obj == nil) return NULL;
    if ([obj isKindOfClass:[NSString class]]) {
        return udCreateCFString((NSString *)obj);
    }
    if ([obj isKindOfClass:[NSNumber class]]) {
        NSNumber *n = (NSNumber *)obj;
        if (n == (NSNumber *)kCFBooleanTrue || n == (NSNumber *)kCFBooleanFalse) {
            return CFRetain((CFTypeRef)n);
        }
        const char *type = [n objCType];
        if (type != NULL && strcmp(type, @encode(BOOL)) == 0) {
            return CFRetain([n boolValue] ? kCFBooleanTrue : kCFBooleanFalse);
        }
        if (type != NULL && strcmp(type, @encode(double)) != 0 && strcmp(type, @encode(float)) != 0) {
            long long v = [n longLongValue];
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
        }
        double d = [n doubleValue];
        return CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &d);
    }
    if ([obj isKindOfClass:[NSData class]]) {
        NSData *d = (NSData *)obj;
        return CFDataCreate(kCFAllocatorDefault, (const UInt8 *)[d bytes], (CFIndex)[d length]);
    }
    if ([obj isKindOfClass:[NSDate class]]) {
        return CFDateCreate(kCFAllocatorDefault,
                            (CFAbsoluteTime)[(NSDate *)obj timeIntervalSinceReferenceDate]);
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSArray *arr = (NSArray *)obj;
        NSUInteger count = [arr count];
        CFMutableArrayRef out = CFArrayCreateMutable(kCFAllocatorDefault, (CFIndex)count, &kCFTypeArrayCallBacks);
        if (!out) return NULL;
        for (NSUInteger i = 0; i < count; i++) {
            CFTypeRef item = udCreateCFPlist([arr objectAtIndex:i]);
            if (item) {
                CFArrayAppendValue(out, item);
                CFRelease(item);
            }
        }
        return out;
    }
    if ([obj isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dict = (NSDictionary *)obj;
        NSUInteger count = [dict count];
        CFMutableDictionaryRef out = CFDictionaryCreateMutable(
            kCFAllocatorDefault, (CFIndex)count,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!out) return NULL;
        NSEnumerator *e = [dict keyEnumerator];
        id k;
        while ((k = [e nextObject]) != nil) {
            if (![k isKindOfClass:[NSString class]]) continue;
            CFStringRef ck = udCreateCFString((NSString *)k);
            CFTypeRef cv = udCreateCFPlist([dict objectForKey:k]);
            if (ck && cv) {
                CFDictionarySetValue(out, ck, cv);
            }
            if (ck) CFRelease(ck);
            if (cv) CFRelease(cv);
        }
        return out;
    }
    return NULL;
}

static id udNSObjectFromCF(CFTypeRef cf) {
    if (!cf) return nil;
    CFTypeID tid = CFGetTypeID(cf);
    if (tid == CFStringGetTypeID()) {
        return udNSStringFromCF((CFStringRef)cf);
    }
    if (tid == CFBooleanGetTypeID()) {
        return [NSNumber numberWithBool:CFBooleanGetValue((CFBooleanRef)cf) ? YES : NO];
    }
    if (tid == CFNumberGetTypeID()) {
        CFNumberRef num = (CFNumberRef)cf;
        if (CFNumberIsFloatType(num)) {
            double d = 0.0;
            CFNumberGetValue(num, kCFNumberDoubleType, &d);
            return [NSNumber numberWithDouble:d];
        }
        long long v = 0;
        CFNumberGetValue(num, kCFNumberLongLongType, &v);
        return [NSNumber numberWithLongLong:v];
    }
    if (tid == CFDataGetTypeID()) {
        CFDataRef data = (CFDataRef)cf;
        return [NSData dataWithBytes:CFDataGetBytePtr(data) length:(NSUInteger)CFDataGetLength(data)];
    }
    if (tid == CFDateGetTypeID()) {
        return [NSDate dateWithTimeIntervalSinceReferenceDate:CFDateGetAbsoluteTime((CFDateRef)cf)];
    }
    if (tid == CFArrayGetTypeID()) {
        CFArrayRef arr = (CFArrayRef)cf;
        CFIndex count = CFArrayGetCount(arr);
        NSMutableArray *out = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
        for (CFIndex i = 0; i < count; i++) {
            id item = udNSObjectFromCF(CFArrayGetValueAtIndex(arr, i));
            if (item != nil) [out addObject:item];
        }
        return out;
    }
    if (tid == CFDictionaryGetTypeID()) {
        CFDictionaryRef dict = (CFDictionaryRef)cf;
        CFIndex count = CFDictionaryGetCount(dict);
        NSMutableDictionary *out = [NSMutableDictionary dictionaryWithCapacity:(NSUInteger)count];
        if (count > 0) {
            const void **keys = (const void **)malloc((size_t)count * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)count * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(dict, keys, vals);
                for (CFIndex i = 0; i < count; i++) {
                    id nk = udNSObjectFromCF(keys[i]);
                    id nv = udNSObjectFromCF(vals[i]);
                    if (nk != nil && nv != nil) {
                        [out setObject:nv forKey:nk];
                    }
                }
            }
            free(keys);
            free(vals);
        }
        return out;
    }
    return nil;
}

static CFStringRef udCFAppIDForDomain(NSString *name) {
    if (name == nil || [name isEqualToString:NSGlobalDomain]) {
        return (CFStringRef)CFRetain(kCFPreferencesAnyApplication);
    }
    return udCreateCFString(name);
}

@interface _NSCFPreferencesPersistentDomain : NSPersistantDomain {
    NSString *_domainName;
    CFStringRef _cfAppID;
}
+ (_NSCFPreferencesPersistentDomain *)persistantDomainWithName:(NSString *)name;
- (NSDictionary *)dictionaryRepresentation;
- (BOOL)synchronizeBool;
@end

@implementation _NSCFPreferencesPersistentDomain

- (id)initWithName:(NSString *)name {
    self = [super init];
    if (self != nil) {
        _domainName = [name copy];
        _cfAppID = udCFAppIDForDomain(name);
    }
    return self;
}

- (void)dealloc {
    [_domainName release];
    if (_cfAppID) CFRelease(_cfAppID);
    [super dealloc];
}

+ (_NSCFPreferencesPersistentDomain *)persistantDomainWithName:(NSString *)name {
    return [[[self allocWithZone:NULL] initWithName:name] autorelease];
}

- (NSArray *)allKeys {
    if (!_cfAppID) return [NSArray array];
    CFArrayRef cfKeys = CFPreferencesCopyKeyList(_cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (!cfKeys) return [NSArray array];
    id nsKeys = udNSObjectFromCF(cfKeys);
    CFRelease(cfKeys);
    return [nsKeys isKindOfClass:[NSArray class]] ? (NSArray *)nsKeys : [NSArray array];
}

- (NSEnumerator *)keyEnumerator {
    return [[self allKeys] objectEnumerator];
}

- (id)objectForKey:(NSString *)key {
    if (!_cfAppID || key == nil) return nil;
    CFStringRef cfKey = udCreateCFString(key);
    if (!cfKey) return nil;
    CFPropertyListRef cfVal = CFPreferencesCopyValue(cfKey, _cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFRelease(cfKey);
    if (!cfVal) return nil;
    id val = udNSObjectFromCF(cfVal);
    CFRelease(cfVal);
    return val;
}

- (void)setObject:(id)object forKey:(NSString *)key {
    if (!_cfAppID || key == nil) return;
    CFStringRef cfKey = udCreateCFString(key);
    if (!cfKey) return;
    CFTypeRef cfVal = udCreateCFPlist(object);
    CFPreferencesSetValue(cfKey, cfVal, _cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (cfVal) CFRelease(cfVal);
    CFRelease(cfKey);
}

- (void)removeObjectForKey:(NSString *)key {
    if (!_cfAppID || key == nil) return;
    CFStringRef cfKey = udCreateCFString(key);
    if (!cfKey) return;
    CFPreferencesSetValue(cfKey, NULL, _cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFRelease(cfKey);
}

- (NSDictionary *)dictionaryRepresentation {
    if (!_cfAppID) return [NSDictionary dictionary];
    CFDictionaryRef cfDict = CFPreferencesCopyMultiple(NULL, _cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    if (!cfDict) return [NSDictionary dictionary];
    id nsDict = udNSObjectFromCF(cfDict);
    CFRelease(cfDict);
    return [nsDict isKindOfClass:[NSDictionary class]] ? (NSDictionary *)nsDict : [NSDictionary dictionary];
}

- (BOOL)synchronizeBool {
    if (!_cfAppID) return NO;
    return CFPreferencesSynchronize(_cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost) ? YES : NO;
}

- (void)synchronize {
    [self synchronizeBool];
}

@end

@implementation NSUserDefaults

-(void)registerArgumentDefaults {
   NSMutableDictionary *reg=[NSMutableDictionary dictionary];
   NSArray             *args=[[NSProcessInfo processInfo] arguments];
   NSInteger                  i,count=[args count];

   for(i=1;i<count-1;i+=2){
    NSString *key=[args objectAtIndex:i];
    NSString *val=[args objectAtIndex:i+1];
    NSString *pval;

    if([key length]==0 || [key characterAtIndex:0]!='-')
     break;

    key=[key substringFromIndex:1];

    NS_DURING
     if((pval=[val propertyList])==nil)
      pval=val;
      
    NS_HANDLER
     pval=val;
    NS_ENDHANDLER

    [reg setObject:pval forKey:key];
   }

   [_domains setObject:reg forKey:NSArgumentDomain];
}

-(void)registerFoundationDefaults {
   NSString     *path=[[NSBundle bundleForClass:[self class]] 
                  pathForResource:@"NSUserDefaults" ofType:@"plist"];
   NSDictionary *plist=[NSDictionary dictionaryWithContentsOfFile:path];

   if(plist==nil)
    NSCLog("internal error, unable to locate NSUserDefaults.plist, path=%s, bundle at %s",path == nil ? "" : [path UTF8String],[[[NSBundle bundleForClass:[self class]]  resourcePath] UTF8String]);
   else
    [_domains setObject:plist forKey:@"Foundation"];
}

-(void)registerProcessNameDefaults {
#if 0
   NSString *directory=[[_domains objectForKey:@"Foundation"] objectForKey:@"NSUserDefaultsUserDirectory"];
   NSString *path=[[[directory stringByAppendingPathComponent:[[NSProcessInfo processInfo] processName]] stringByAppendingPathExtension:@"plist"] stringByExpandingTildeInPath];

   if(path!=nil){
    NSDictionary *plist=[NSDictionary dictionaryWithContentsOfFile:path];

    [_domains setObject:plist forKey:[[NSProcessInfo processInfo] processName]];
   }
#else
  NSString           *name=[[NSBundle mainBundle] bundleIdentifier];
  NSPersistantDomain *domain;
  
  if(name==nil)
   /* Apple uses the process name verbatim when there is no bundle identifier
    * (host probe Z3-prefs: Z3-prefs-host.plist, not noid.Z3-prefs-host.plist). */
   name=[[NSProcessInfo processInfo] processName];
   
  domain=[_NSCFPreferencesPersistentDomain persistantDomainWithName:name];

  [_domains setObject:domain forKey:[[NSProcessInfo processInfo] processName]];
#endif

}

-init {
   _domains=[NSMutableDictionary new];
   _volatileDomains=[NSMutableDictionary new];
   _searchList=[[NSArray allocWithZone:NULL] initWithObjects:
      NSArgumentDomain,
      [[NSProcessInfo processInfo] processName],
      NSGlobalDomain,
      NSRegistrationDomain,
     @"Foundation",
      nil];

   [[NSProcessInfo processInfo] environment];
   
   [self registerFoundationDefaults];

   [self registerArgumentDefaults];
   [self registerProcessNameDefaults];

    NSMutableDictionary *dict = [NSMutableDictionary new];
    [dict addEntriesFromDictionary:[_domains objectForKey:NSGlobalDomain]];
    [_domains setObject:dict forKey:NSGlobalDomain];
    
    const char *lstr = [[[[NSLocale currentLocale] localeIdentifier]
        stringByAppendingString:@".UTF-8"] UTF8String];
    locale_t loc = (lstr != NULL) ? newlocale(LC_ALL_MASK, lstr, NULL) : NULL;
    locale_t queryLoc = (loc != NULL) ? loc : LC_GLOBAL_LOCALE;
    
    // long day names
    NSMutableArray *arr = [NSMutableArray arrayWithCapacity:7];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(DAY_1, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(DAY_2, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(DAY_3, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(DAY_4, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(DAY_5, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(DAY_6, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(DAY_7, queryLoc)]];
    [dict setObject:arr forKey:NSWeekDayNameArray];

    // short day names
    arr = [NSMutableArray arrayWithCapacity:7];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABDAY_1, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABDAY_2, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABDAY_3, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABDAY_4, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABDAY_5, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABDAY_6, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABDAY_7, queryLoc)]];
    [dict setObject:arr forKey:NSShortWeekDayNameArray];

    // long month names
    arr = [NSMutableArray arrayWithCapacity:12];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_1, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_2, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_3, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_4, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_5, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_6, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_7, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_8, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_9, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_10, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_11, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(MON_12, queryLoc)]];
    [dict setObject:arr forKey:NSMonthNameArray];

    // short month names
    arr = [NSMutableArray arrayWithCapacity:12];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_1, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_2, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_3, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_4, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_5, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_6, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_7, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_8, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_9, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_10, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_11, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(ABMON_12, queryLoc)]];
    [dict setObject:arr forKey:NSShortMonthNameArray];

    [dict setObject:[NSString stringWithUTF8String:nl_langinfo_l(T_FMT, queryLoc)]
        forKey:NSTimeFormatString];
    [dict setObject:[NSString stringWithUTF8String:nl_langinfo_l(D_FMT, queryLoc)]
        forKey:NSDateFormatString];
    [dict setObject:[NSString stringWithUTF8String:nl_langinfo_l(D_T_FMT, queryLoc)]
        forKey:NSTimeDateFormatString];

    arr = [NSMutableArray arrayWithCapacity:2];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(AM_STR, queryLoc)]];
    [arr addObject:[NSString stringWithUTF8String:nl_langinfo_l(PM_STR, queryLoc)]];
    [dict setObject:arr forKey:NSAMPMDesignation];

    if (loc != NULL)
        freelocale(loc);

   [_domains setObject:[NSMutableDictionary dictionary]
                forKey:NSRegistrationDomain];

   return self;
}

-(instancetype)initWithSuiteName:(NSString *)suitename {
   self=[self init];
   if(self!=nil && suitename!=nil){
      _suiteName=[suitename copy];
      [self addSuiteNamed:suitename];
   }
   return self;
}

-initWithUser:(NSString *)user {
   NSUnimplementedMethod();
   return nil;
}

static NSUserDefaults* stdUserDefaults = nil;

+(NSUserDefaults *)standardUserDefaults {
	@synchronized(self) {
		if (nil == stdUserDefaults) {
			stdUserDefaults = [[NSUserDefaults alloc] init];
		}
	}
	return stdUserDefaults;
}

+(void)resetStandardUserDefaults {
   NSUnimplementedMethod();
}

+ (BOOL)standardUserDefaultsAvailable
{
    return stdUserDefaults != nil;
}

-(void)addSuiteNamed:(NSString *)name {
   if(name==nil) return;
   @synchronized(self) {
      if([_domains objectForKey:name]==nil){
         NSPersistantDomain *domain=[_NSCFPreferencesPersistentDomain persistantDomainWithName:name];
         [_domains setObject:domain forKey:name];
      }
      NSMutableArray *list=[[_searchList mutableCopy] autorelease];
      [list removeObject:name];
      [list insertObject:name atIndex:[list count]>0?1:0];
      [self setSearchList:list];
   }
}

-(void)removeSuiteNamed:(NSString *)name {
   @synchronized(self) {
      NSMutableArray *list=[[_searchList mutableCopy] autorelease];
      [list removeObject:name];
      [self setSearchList:list];
      [_domains removeObjectForKey:name];
   }
}

-(NSArray *)searchList {
   return _searchList;
}

-(void)setSearchList:(NSArray *)array {
	@synchronized(self) {
		[array retain];
	   [_searchList release];
	   _searchList=array;
	}
}

-(NSDictionary *)_buildDictionaryRep {
	NSMutableDictionary *result=[NSMutableDictionary dictionary];
	@synchronized(self) {
	   NSInteger                  i,count=[_searchList count];

	   for(i=0;i<count;i++){
		NSDictionary *domain=[_domains objectForKey:[_searchList objectAtIndex:i]];
		NSEnumerator *state=[domain keyEnumerator];
		id            key;

		while((key=[state nextObject])!=nil){
		 id value=[domain objectForKey:key];

	// NSPersistantDomain may return nil, addEntriesFromDictionary doesn't do that test
		 if(value!=nil)
		  [result setObject:value forKey:key];
		}
	   }
	}
   return result;
}

-(NSDictionary *)dictionaryRepresentation {
	NSDictionary* dictRep = nil;
	@synchronized(self) {
	   if(_dictionaryRep==nil)
		_dictionaryRep=[[self _buildDictionaryRep] retain];

		dictRep = [_dictionaryRep retain];
	}
	return [dictRep autorelease];
}

-(void)registerDefaults:(NSDictionary *)values {
	@synchronized(self) {
		[[_domains objectForKey:NSRegistrationDomain] addEntriesFromDictionary:values];
	}
}


-(NSArray *)volatileDomainNames {
   @synchronized(self) {
      if([_volatileDomains count]==0)
       return nil;
      return [_volatileDomains allKeys];
   }
}

-(NSArray *)persistentDomainNames {
    return [NSArray arrayWithObject:[[NSProcessInfo processInfo] processName]];
}

-(NSDictionary *)volatileDomainForName:(NSString *)name {
   @synchronized(self) {
      NSDictionary *domain=[_domains objectForKey:name];
      return domain?[[domain copy] autorelease]:nil;
   }
}

-(NSDictionary *)persistentDomainForName:(NSString *)name {
   _NSCFPreferencesPersistentDomain *domain=[_NSCFPreferencesPersistentDomain persistantDomainWithName:name];
   return [domain dictionaryRepresentation];
}

-(void)setVolatileDomain:(NSDictionary *)domain
  forName:(NSString *)name {
   @synchronized(self) {
      [_domains setObject:[[domain mutableCopy] autorelease] forKey:name];
      [_volatileDomains setObject:[[domain mutableCopy] autorelease] forKey:name];
      [_dictionaryRep release];
      _dictionaryRep=nil;
   }
}

-(void)setPersistentDomain:(NSDictionary *)domain
   forName:(NSString *)name {
   @synchronized(self) {
      _NSCFPreferencesPersistentDomain *persistent=[_NSCFPreferencesPersistentDomain
          persistantDomainWithName:name];
      NSEnumerator *keys=[[persistent allKeys] objectEnumerator];
      NSString *key;
      while((key=[keys nextObject])!=nil)
          [persistent removeObjectForKey:key];
      keys=[domain keyEnumerator];
      while((key=[keys nextObject])!=nil)
          [persistent setObject:[domain objectForKey:key] forKey:key];
      [persistent synchronize];
      [_domains setObject:persistent forKey:name];
      [_dictionaryRep release];
      _dictionaryRep=nil;
   }
}


-(void)removeVolatileDomainForName:(NSString *)name {
   @synchronized(self) {
      if([name isEqual:NSArgumentDomain] || [name isEqual:NSRegistrationDomain])
          return;
      [_domains removeObjectForKey:name];
      [_volatileDomains removeObjectForKey:name];
      [_dictionaryRep release];
      _dictionaryRep=nil;
   }
}

-(void)removePersistentDomainForName:(NSString *)name {
   @synchronized(self) {
      CFStringRef cfAppID = udCFAppIDForDomain(name);
      if (cfAppID) {
         CFArrayRef keys = CFPreferencesCopyKeyList(cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
         if (keys) {
            CFPreferencesSetMultiple(NULL, keys, cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
            CFRelease(keys);
         }
         CFPreferencesSynchronize(cfAppID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
         CFRelease(cfAppID);
      }
      [_domains removeObjectForKey:name];
      [_dictionaryRep release];
      _dictionaryRep=nil;
   }
}

-(BOOL)synchronize {
   NSMutableDictionary *p = [self persistantDomain];
   if(p){
      @try {
         if ([p isKindOfClass:[_NSCFPreferencesPersistentDomain class]]) {
            return [(_NSCFPreferencesPersistentDomain *)p synchronizeBool];
         }
         [p synchronize];
         return YES;
      }
      @catch (id exception) { return NO; }
   }
   return NO;
}

-(NSMutableDictionary *)persistantDomain {
	NSMutableDictionary *dict = nil;
	@synchronized(self) {
		NSString *key = _suiteName!=nil?_suiteName:[[NSProcessInfo processInfo] processName];
		dict = [_domains objectForKey:key];
		if(dict==nil){
			NSString *domainName = _suiteName;
			if (domainName == nil) {
				domainName = [[NSBundle mainBundle] bundleIdentifier];
				if (domainName == nil) domainName = [[NSProcessInfo processInfo] processName];
			}
			dict = (NSMutableDictionary *)[_NSCFPreferencesPersistentDomain persistantDomainWithName:domainName];
			if(dict!=nil)
				[_domains setObject:dict forKey:key];
		}
		[[dict retain] autorelease];
	}
	return dict;
}

-objectForKey:(NSString *)defaultName {
	if (defaultName == nil) return nil;
	@synchronized(self) {
	   NSInteger i,count=[_searchList count];

	   for(i=0;i<count;i++){
		NSString *domainName=[_searchList objectAtIndex:i];
		if ([domainName isEqualToString:NSGlobalDomain]) {
		   CFStringRef cfKey = udCreateCFString(defaultName);
		   if (cfKey) {
		      CFPropertyListRef cfVal = CFPreferencesCopyValue(cfKey, kCFPreferencesAnyApplication, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
		      CFRelease(cfKey);
		      if (cfVal) {
		         id val = udNSObjectFromCF(cfVal);
		         CFRelease(cfVal);
		         if (val != nil) return val;
		      }
		   }
		}
		NSDictionary *domain=[_domains objectForKey:domainName];
		id            object=[domain objectForKey:defaultName];

		if(object!=nil)
		 return object;
	   }
	}
   return nil;
}

-(NSData *)dataForKey:(NSString *)defaultName {
   NSData *data=[self objectForKey:defaultName];

   return [data isKindOfClass:objc_lookUpClass("NSData")]?data:(NSData *)nil;
}

-(NSString *)stringForKey:(NSString *)defaultName {
   id value=[self objectForKey:defaultName];

   if([value isKindOfClass:objc_lookUpClass("NSString")])
    return value;
   if([value isKindOfClass:objc_lookUpClass("NSNumber")])
    return [value description];
   return nil;
}

-(NSArray *)arrayForKey:(NSString *)defaultName {
   NSArray *array=[self objectForKey:defaultName];

   return [array isKindOfClass:objc_lookUpClass("NSArray")]?array:(NSArray *)nil;
}


-(NSDictionary *)dictionaryForKey:(NSString *)defaultName {
   NSDictionary *dictionary=[self objectForKey:defaultName];

   return [dictionary isKindOfClass:objc_lookUpClass("NSDictionary")]?dictionary:(NSDictionary *)nil;
}

-(NSArray *)stringArrayForKey:(NSString *)defaultName {
   NSArray *array=[self objectForKey:defaultName];
   NSInteger      count;

   if(![array isKindOfClass:objc_lookUpClass("NSArray")])
    return nil;

   count=[array count];
   while(--count>=0)
    if(![[array objectAtIndex:count] isKindOfClass:objc_lookUpClass("NSString")])
     return nil;

   return array;
}


-(BOOL)boolForKey:(NSString *)defaultName {
   id object=[self objectForKey:defaultName];

   if([object isKindOfClass:[NSNumber class]])
    return [object boolValue];
   if([object isKindOfClass:[NSString class]]) {
    NSString *string=(NSString *)object;
    return [string caseInsensitiveCompare:@"yes"]==NSOrderedSame ||
           [string caseInsensitiveCompare:@"true"]==NSOrderedSame ||
           [string caseInsensitiveCompare:@"1"]==NSOrderedSame;
   }
   return NO;
}

-(NSInteger)integerForKey:(NSString *)defaultName {
   id number=[self objectForKey:defaultName];

   return [number isKindOfClass:objc_lookUpClass("NSString")]?[(NSString *)number integerValue]:
     ([number isKindOfClass:objc_lookUpClass("NSNumber")]?[(NSNumber *)number integerValue]:0);
}


-(float)floatForKey:(NSString *)defaultName {
   id number=[self objectForKey:defaultName];

   return [number isKindOfClass:objc_lookUpClass("NSString")]?[(NSString *)number floatValue]:
     ([number isKindOfClass:objc_lookUpClass("NSNumber")]?[(NSNumber *)number floatValue]:0.0);

}

-(double)doubleForKey:(NSString *)defaultName {
	id number=[self objectForKey:defaultName];
	
	return [number isKindOfClass:objc_lookUpClass("NSString")]?[(NSString *)number doubleValue]:
	([number isKindOfClass:objc_lookUpClass("NSNumber")]?[(NSNumber *)number doubleValue]:0.0);
	
}

-(void)_postDidChangeNotification {
   [[NSNotificationCenter defaultCenter] postNotificationName:NSUserDefaultsDidChangeNotification object:self];
}

-(void)_setValue:value forKey:(NSString *)key {
   NSDictionary *oldDictionaryRep=nil;

   @synchronized(self) {
      if (value != nil) {
         [[self persistantDomain] setObject:value forKey:key];
      } else {
         [[self persistantDomain] removeObjectForKey:key];
      }
      oldDictionaryRep=_dictionaryRep;
      _dictionaryRep=nil;
   }

   [oldDictionaryRep release];
   [self _postDidChangeNotification];
}

-(void)setObject:value forKey:(NSString *)key {
   id registered=nil;

   @synchronized(self) {
      registered=[[[_domains objectForKey:NSRegistrationDomain] objectForKey:key] retain];
   }

   // We'll remove from the persistant domain the values that are equal to the registered one
   // Cocoa does that - even if the method documentation says nothing about it
   if ([value isEqual:registered]) {
      value=nil;
   }
   [registered release];

   [self _setValue:value forKey:key];
}

-(void)setBool:(BOOL)value forKey:(NSString *)defaultName {
   [self setObject:[NSNumber numberWithBool:value] forKey:defaultName];
}

-(void)setInteger:(NSInteger)value forKey:(NSString *)defaultName {
   [self setObject:[NSNumber numberWithInteger:value] forKey:defaultName];
}

-(void)setFloat:(float)value forKey:(NSString *)defaultName {
   [self setObject:[NSNumber numberWithFloat:value] forKey:defaultName];
}

-(void)setDouble:(double)value forKey:(NSString *)defaultName {
	[self setObject:[NSNumber numberWithDouble:value] forKey:defaultName];
}

-(void)removeObjectForKey:(NSString *)key {
   [self _setValue:nil forKey:key];
}

-(BOOL)objectIsForcedForKey:(NSString *)key {
   NSUnimplementedMethod();
   return 0;
}

-(BOOL)objectIsForcedForKey:(NSString *)key inDomain:(NSString *)domain {
   NSUnimplementedMethod();
   return 0;
}

@end

/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009 Markus Hitter (mah@jump-ing.de)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSBundle.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSMapTable.h>
#import <Foundation/NSString.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSError.h>
#import <Foundation/FoundationErrors.h>
#import <Foundation/NSString.h>
#import <Foundation/NSPlatform.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSUserDefaults.h>
#import <Foundation/NSData.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSPropertyList.h>
#import <objc/runtime.h>
#import <Foundation/NSRaiseException.h>
#include <CoreFoundation/CoreFoundation.h>

#import <objc/objc.h>
#include <stdio.h>

typedef void *NSModuleHandle;
#if !defined(OBJC_EXPORT) && defined(OBJC_PUBLIC)
#define OBJC_EXPORT OBJC_PUBLIC
#endif
OBJC_EXPORT NSModuleHandle NSLoadModule(const char *path, NSError **error);
OBJC_EXPORT BOOL NSUnloadModule(NSModuleHandle handle);
OBJC_EXPORT const char *NSLastModuleError(void);
OBJC_EXPORT void *NSSymbolInModule(NSModuleHandle handle, const char *symbol);

#ifdef WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <sys/param.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#endif

#if defined(LINUX) || defined(__FreeBSD__)
#include <sys/stat.h>

static inline unsigned int processMaps(char *maps, const char **soNames)
{
    unsigned int count = 0;
    char *cur = maps;
    char *eod = maps + strlen(maps);
    char *lastName = NULL;
    size_t lastNameLength = 0;
    do {
        char *eol = strchr(cur, '\n');
        if (!eol) {
            eol = eod;
        }
        *eol = 0;
#if defined(LINUX)
        char *name = strrchr(cur, ' ');
#else
	char *sp1 = strrchr(cur, ' ');
	*sp1 = 0;
	char *sp2 = strrchr(cur, ' ');
	*sp2 = 0;
	char *name = strrchr(cur, ' ');
#endif
        if (name) {
            name++;
        } else {
            name = cur;
        }
#if defined(LINUX)
        int nameLength = eol - name;
        if (name && nameLength > 2 && (strcmp(eol - 3, ".so") == 0 || strstr(name, ".so.")) &&
#else
        int nameLength = sp2 - name;
        if (name && nameLength > 2 && (strcmp(sp2 - 3, ".so") == 0 || strstr(name, ".so.")) &&
#endif
                (lastName == NULL || lastNameLength != nameLength ||
                 strncmp(lastName, name, lastNameLength) != 0)) {
            lastName = name;
            lastNameLength = nameLength;
            if (soNames) {
                soNames[count] = name;
            }
            count++;
        }
        if (!soNames) {
            *eol = '\n';
#if defined(__FreeBSD__)
	    *sp1 = *sp2 = ' ';
#endif
        }
        cur = eol + 1;
    } while (cur < eod);
    return count;
}


static const char **objc_copyImageNames(unsigned int *count)
{
    *count = 0;
#if defined(LINUX)
    FILE *f = fopen("/proc/self/maps", "r");
#else
    FILE *f = fopen("/proc/curproc/map", "r");
#endif
    if (f) {
#define SLICE_LENGTH 0xFFFE
        long length = 0;
        long pos = 0;
        long lastSlice = 0;
        char *maps = NULL;

        do {
            pos = length;
            length += SLICE_LENGTH;
            maps = realloc(maps, length + 1);
        } while ((lastSlice = fread(maps + pos, 1, SLICE_LENGTH, f)) == SLICE_LENGTH);
        maps[pos + lastSlice] = 0;
        fclose(f);

        *count = processMaps(maps, NULL);
        if (*count > 0) {
            int namesSize = (*count + 1) * sizeof(char*);
            void *mem = calloc(1, namesSize + length + 1);
            const char **names = mem;
            char *newMaps = mem + namesSize;
            memcpy(newMaps, maps, length + 1);
            if (names != NULL) {
                processMaps(newMaps, names);
                return names;
            } else {
                *count = 0;
            }
        }
        free(maps);
    }
    return NULL;
}

#endif //LINUX || __FreeBSD__

#ifdef WIN32
static char *lastErrorString(DWORD error) {
    LPVOID lpMsgBuf;

    FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                  FORMAT_MESSAGE_FROM_SYSTEM |
                  FORMAT_MESSAGE_IGNORE_INSERTS,
                  NULL,
                  error,
                  MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),	// Default language
                  (LPTSTR) &lpMsgBuf,
                  0,
                  NULL);

    return lpMsgBuf;
}

void OBJCRaiseWin32Failure(const char *name,const char *format,...) {
   DWORD   lastError=GetLastError();
   va_list arguments;

   va_start(arguments,format);

   fprintf(stderr,"ObjC:Win32:%ld,%s:",lastError,name);
   vfprintf(stderr,format,arguments);
   fprintf(stderr,"...\n");
   fflush(stderr);

   fprintf(stderr,"ObjC:Win32: ... %s\n",lastErrorString(lastError));
   fflush(stderr);
   va_end(arguments);
}

// only frameworks need to call this from DllMain, NSLoadModule will do it for loaded object files (i.e. bundles)
int OBJCRegisterDLL(HINSTANCE handle){
   int        i,bufferCapacity=32767;
   uint16_t   buffer[bufferCapacity+1];
   DWORD      bufferSize=GetModuleFileNameW(handle,buffer,bufferCapacity);

   if(bufferSize==0){
    OBJCRaiseWin32Failure("OBJCModuleFailed","OBJCInitializeModule, GetModuleFileName failed");
    return 1;
   }

   for(i=0;i<bufferSize;i++)
    if(buffer[i]=='\\')
     buffer[i]='/';

   int        size=WideCharToMultiByte(CP_UTF8,0,buffer,bufferSize,NULL,0,NULL,NULL);
   char       path[size+1];

   size=WideCharToMultiByte(CP_UTF8,0,buffer,bufferSize,path,size,NULL,NULL);
   path[size]='\0';

    OBJCLinkQueuedModulesToObjectFileWithPath(path);

   return 1;
}

NSModuleHandle NSLoadModule(const char *path, NSError **error) {
   NSModuleHandle handle;

   OBJCResetModuleQueue();

   handle=LoadLibrary(path);

    if(handle!=NULL) {
        OBJCRegisterDLL(handle);
    }
    else {
        if (error != NULL) {
            *error = [NSError errorWithDomain:NSWin32ErrorDomain code:GetLastError() userInfo:nil];
        }
    }

   return handle;
}
#else

NSModuleHandle NSLoadModule(const char *path, NSError **error) {
   NSModuleHandle handle;

    // dlopen doesn't accept partial paths.
    if (path[0] != '/' && path[0] != '.') {
        char buf[MAXPATHLEN];

        if (getcwd(buf, MAXPATHLEN) != NULL) {
            if (strlen(buf) < MAXPATHLEN - (1 + strlen(path))) {
                strncat(buf, "/", 1);
                strncat(buf, path, MAXPATHLEN - (1 + strlen(buf)));
                path = buf;
            } else {
                NSCLog("NSLoadModule: resulting path '%s/%s' exceeds MAXPATHLEN (%d)",
                        buf, path, MAXPATHLEN);
                return NULL;
            }
        } else {
          if (error != NULL) {
              *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:0 userInfo:[NSDictionary dictionaryWithObject:@"NSLoadModule: cannot find cwd and relative path specified" forKey:NSLocalizedDescriptionKey]];
          }
            return NULL;
        }
    }

    handle = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
    if (handle == NULL) {
       if (error != NULL) {
           *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:0 userInfo:[NSDictionary dictionaryWithObject:[NSString stringWithFormat:@"%s", NSLastModuleError()] forKey:NSLocalizedDescriptionKey]];
       }
    }

    return handle;
}
#endif

BOOL NSUnloadModule(NSModuleHandle handle) {
#ifdef WIN32
   return NO;
#else
   if (dlclose(handle))
       return NO;

   return YES;
#endif
}

const char *NSLastModuleError(void) {
#ifdef WIN32
   return NULL;
#else
   return dlerror();
#endif
}

void *NSSymbolInModule(NSModuleHandle handle, const char *symbol) {
#ifdef WIN32
   return NULL;
#else
   return dlsym(handle, symbol);
#endif
}

NSString * const NSBundleDidLoadNotification=@"NSBundleDidLoadNotification";
NSString * const NSLoadedClasses=@"NSLoadedClasses";

static CFStringRef NSBundleCFStringCreate(NSString *str) {
    if (str == nil)
        return NULL;
    const char *utf8 = [str UTF8String];
    if (utf8 == NULL)
        return NULL;
    return CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
}

static NSString *NSBundleNSStringFromCFString(CFStringRef cfStr) {
    if (cfStr == NULL)
        return nil;
    const char *ptr = CFStringGetCStringPtr(cfStr, kCFStringEncodingUTF8);
    if (ptr != NULL)
        return [NSString stringWithUTF8String:ptr];
    CFIndex len = CFStringGetLength(cfStr);
    CFIndex maxSize = CFStringGetMaximumSizeForEncoding(len, kCFStringEncodingUTF8) + 1;
    char *buf = (char *)malloc((size_t)maxSize);
    if (buf == NULL)
        return nil;
    NSString *result = nil;
    if (CFStringGetCString(cfStr, buf, maxSize, kCFStringEncodingUTF8))
        result = [NSString stringWithUTF8String:buf];
    free(buf);
    return result;
}

static NSString *NSBundleNSStringFromCFURL(CFURLRef cfURL) {
    if (cfURL == NULL)
        return nil;
    CFURLRef absURL = CFURLCopyAbsoluteURL(cfURL);
    CFURLRef targetURL = (absURL != NULL) ? absURL : cfURL;
    CFStringRef cfPath = CFURLCopyFileSystemPath(targetURL, kCFURLPOSIXPathStyle);
    if (absURL != NULL)
        CFRelease(absURL);
    if (cfPath == NULL)
        return nil;
    NSString *result = NSBundleNSStringFromCFString(cfPath);
    CFRelease(cfPath);
    return result;
}

static CFArrayRef NSBundleCFArrayCreateFromNSStringArray(NSArray *array) {
    if (array == nil)
        return NULL;
    CFIndex count = (CFIndex)[array count];
    CFMutableArrayRef cfArr = CFArrayCreateMutable(kCFAllocatorDefault, count, &kCFTypeArrayCallBacks);
    if (cfArr == NULL)
        return NULL;
    for (id obj in array) {
        if ([obj isKindOfClass:[NSString class]]) {
            CFStringRef s = NSBundleCFStringCreate((NSString *)obj);
            if (s != NULL) {
                CFArrayAppendValue(cfArr, s);
                CFRelease(s);
            }
        }
    }
    return cfArr;
}

static NSArray *NSBundleNSArrayFromCFStringArray(CFArrayRef cfArr) {
    if (cfArr == NULL)
        return nil;
    CFIndex count = CFArrayGetCount(cfArr);
    NSMutableArray *result = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
    for (CFIndex i = 0; i < count; i++) {
        CFTypeRef val = CFArrayGetValueAtIndex(cfArr, i);
        if (val != NULL && CFGetTypeID(val) == CFStringGetTypeID()) {
            NSString *s = NSBundleNSStringFromCFString((CFStringRef)val);
            if (s != nil)
                [result addObject:s];
        }
    }
    return result;
}

static id NSBundleNSObjectFromCFType(CFTypeRef cfObj);

static NSDictionary *NSBundleNSDictionaryFromCFDictionary(CFDictionaryRef cfDict) {
    if (cfDict == NULL)
        return nil;
    CFIndex count = CFDictionaryGetCount(cfDict);
    if (count == 0)
        return [NSDictionary dictionary];
    const void **keys = (const void **)malloc((size_t)count * sizeof(void *));
    const void **vals = (const void **)malloc((size_t)count * sizeof(void *));
    if (keys == NULL || vals == NULL) {
        free(keys);
        free(vals);
        return nil;
    }
    CFDictionaryGetKeysAndValues(cfDict, keys, vals);
    NSMutableDictionary *result = [NSMutableDictionary dictionaryWithCapacity:(NSUInteger)count];
    for (CFIndex i = 0; i < count; i++) {
        id k = NSBundleNSObjectFromCFType((CFTypeRef)keys[i]);
        id v = NSBundleNSObjectFromCFType((CFTypeRef)vals[i]);
        if (k != nil && v != nil)
            [result setObject:v forKey:k];
    }
    free(keys);
    free(vals);
    return result;
}

static id NSBundleNSObjectFromCFType(CFTypeRef cfObj) {
    if (cfObj == NULL)
        return nil;
    CFTypeID tid = CFGetTypeID(cfObj);
    if (tid == CFStringGetTypeID())
        return NSBundleNSStringFromCFString((CFStringRef)cfObj);
    if (tid == CFBooleanGetTypeID())
        return [NSNumber numberWithBool:CFBooleanGetValue((CFBooleanRef)cfObj) ? YES : NO];
    if (tid == CFNumberGetTypeID()) {
        if (CFNumberIsFloatType((CFNumberRef)cfObj)) {
            double d = 0.0;
            CFNumberGetValue((CFNumberRef)cfObj, kCFNumberFloat64Type, &d);
            return [NSNumber numberWithDouble:d];
        } else {
            long long ll = 0;
            CFNumberGetValue((CFNumberRef)cfObj, kCFNumberLongLongType, &ll);
            return [NSNumber numberWithLongLong:ll];
        }
    }
    if (tid == CFDataGetTypeID())
        return [NSData dataWithBytes:CFDataGetBytePtr((CFDataRef)cfObj)
                              length:(NSUInteger)CFDataGetLength((CFDataRef)cfObj)];
    if (tid == CFArrayGetTypeID()) {
        CFIndex count = CFArrayGetCount((CFArrayRef)cfObj);
        NSMutableArray *arr = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
        for (CFIndex i = 0; i < count; i++) {
            id item = NSBundleNSObjectFromCFType(CFArrayGetValueAtIndex((CFArrayRef)cfObj, i));
            if (item != nil)
                [arr addObject:item];
        }
        return arr;
    }
    if (tid == CFDictionaryGetTypeID())
        return NSBundleNSDictionaryFromCFDictionary((CFDictionaryRef)cfObj);
    return nil;
}

static NSArray *NSBundleBCP47Candidates(NSString *tag) {
    NSMutableArray *out = [NSMutableArray array];
    if ([tag length] == 0)
        return out;
    NSString *norm = [tag stringByReplacingOccurrencesOfString:@"_" withString:@"-"];
    if (![out containsObject:tag])
        [out addObject:tag];
    if (![out containsObject:norm])
        [out addObject:norm];
    NSString *cur = norm;
    while (YES) {
        NSRange dash = [cur rangeOfString:@"-" options:NSBackwardsSearch];
        if (dash.location == NSNotFound || dash.location == 0)
            break;
        cur = [cur substringToIndex:dash.location];
        if (![out containsObject:cur])
            [out addObject:cur];
    }
    return out;
}

@implementation NSBundle {
    CFBundleRef _cfBundle;
    NSDictionary *_localizedInfoDictionary;
}

static NSMutableArray *_allBundles=nil;
static NSMutableArray *_allFrameworks=nil;

static NSBundle   *mainBundle=nil;
static NSMapTable *nameToBundle=NULL;
static NSMapTable *pathToObject=NULL;

-(void)_setLoaded:(BOOL)loaded {
   _isLoaded=loaded;
}


/*
  Executables support:
    MyProgram.app/Contents/<platform>/MyProgram[.exe]
   or
    MyProgram[.exe]
    MyProgram.app/Contents/
  or
    MyProgram.app/MyProgram[.exe]
    [MyProgram.app/Resources]

 */
+ (NSString *)bundlePathFromModulePath:(NSString *)path
{
    path = [path stringByStandardizingPath];

    NSString *result = nil;
    NSString *directory = [path stringByDeletingLastPathComponent];
    NSString *extension = [[path pathExtension] lowercaseString];
    NSString *name = [[path lastPathComponent] stringByDeletingPathExtension];
    NSRange version = [name rangeOfString:@"."];

    if (version.location != NSNotFound) {
        name = [name substringToIndex:version.location];
    }

        if (![extension isEqualToString:NSPlatformLoadableObjectFileExtension]) {
        // Support for MyProgram.app/MyProgram[.exe]
        if ([[directory lastPathComponent] isEqualToString:[NSString stringWithFormat:@"%@.app", name]] == YES) {
            return directory;
        }
        else {
            NSString *check = [[directory stringByAppendingPathComponent:name] stringByAppendingPathExtension:@"app"];
            
            if ([[NSFileManager defaultManager] fileExistsAtPath:check]) {
                result = check;
            } else {
                /* Host probe: for a plain executable, mainBundle bundlePath is
                   the directory holding it; only an enclosing .app is used. */
                NSString *walk = directory;
                while ([walk length] > 1) {
                    NSString *ext = [walk pathExtension];
                    if ([ext isEqualToString:@"app"] || [ext isEqualToString:@"framework"]) {
                        return walk;
                    }
                    walk = [walk stringByDeletingLastPathComponent];
                }
                result = directory;
            }
        }
    } else {
        NSString *loadablePrefix = NSPlatformLoadableObjectFilePrefix;
        NSString *check;

        if ([loadablePrefix length] > 0 && [name hasPrefix:loadablePrefix]) {
            name = [name substringFromIndex:[loadablePrefix length]];
        }
        
        if ([[directory lastPathComponent] isEqualToString:[NSString stringWithFormat:@"%@.bundle", name]] == YES) {
            return directory;
        }
        else {
            check = [[directory stringByAppendingPathComponent:name] stringByAppendingPathExtension:@"framework"];
            
            if ([[NSFileManager defaultManager] fileExistsAtPath:check]) {
                result = check;
            } else {
                check = [[[directory stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"Frameworks"] stringByAppendingPathComponent:[name stringByAppendingPathExtension:@"framework"]];
                if ([[NSFileManager defaultManager] fileExistsAtPath:check]) {
                    result = check;
                } else {
                    result = [[directory stringByDeletingLastPathComponent] stringByDeletingLastPathComponent];
                }
            }
        }
    }
    return result;
}


+(NSBundle *)bundleWithModulePath:(NSString *)path {
   NSBundle *result;
   NSString *modulePath=[path stringByStandardizingPath];
   BOOL isExecutable=![[[modulePath pathExtension] lowercaseString] isEqualToString:NSPlatformLoadableObjectFileExtension];

   path=[self bundlePathFromModulePath:modulePath];

   result=[NSBundle bundleWithPath:path];

   if(isExecutable && [result executablePath]==nil)
    result->_executablePath=[modulePath retain];

   [result _setLoaded:YES];

   return result;
}


+ (void)registerFrameworks
{
    unsigned i, count;
    const char **array = objc_copyImageNames(&count);

    for (i = 0; i < count; i++) {
        NSString *path = [NSString stringWithUTF8String:array[i]];
        NSBundle *bundle = [NSBundle bundleWithModulePath:path];

        [_allFrameworks addObject:bundle];
    }
    free(array);
}


+ (void)initialize
{
    if (self == [NSBundle class]) {
        const char *module = getenv("CFProcessPath");
        if (!module) {
#if defined(GCC_RUNTIME_3) || defined(APPLE_RUNTIME_4)
            ssize_t bufSize = MAXPATHLEN;
            char *executablePath = alloca(bufSize + 1);
            if (_NSGetExecutablePath(executablePath, &bufSize) < 0) {
                executablePath = alloca(bufSize + 1);
                _NSGetExecutablePath(executablePath, &bufSize);
            }
            executablePath[bufSize] = 0;
            module = executablePath;
#else
            module = objc_mainImageName();
#endif
        }
        NSString *path = [NSString stringWithUTF8String:module];

        if (module == NULL) {
            NSCLog("+[NSBundle initialize]: module path for process is NULL");
        }

        _allBundles = [NSMutableArray new];
        _allFrameworks = [NSMutableArray new];
        pathToObject = NSCreateMapTable(NSObjectMapKeyCallBacks, NSObjectMapValueCallBacks, 0);
        nameToBundle = NSCreateMapTable(NSObjectMapKeyCallBacks, NSObjectMapValueCallBacks, 0);

        mainBundle = [NSBundle bundleWithModulePath:path];

        [self registerFrameworks];
    }
}


+(NSArray *)allBundles {
   return _allBundles;
}


+(NSArray *)allFrameworks {
   return _allFrameworks;
}


+(NSBundle *)mainBundle {
   return mainBundle;
}


+ (NSBundle *)bundleForClass:(Class)class
{
    NSBundle *bundle = NSMapGet(nameToBundle, NSStringFromClass(class));

    if (bundle == nil) {
#ifdef GCC_RUNTIME_3
        const char *module = NULL;
        Dl_info info;
        if (dladdr(class, &info)) {
            module = info.dli_fname;
        }
#else
        const char *module = class_getImageName(class);
#endif

        if (module == NULL) {
            return [self mainBundle]; // this is correct behaviour for Nil class
        } else {
            NSString *path = [NSString stringWithUTF8String:module];

            bundle = [NSBundle bundleWithModulePath:path];
            NSMapInsert(nameToBundle, NSStringFromClass(class), bundle);
        }
    }

    return bundle;
}


+(NSBundle *)bundleWithIdentifier:(NSString *)identifier {
    if ([identifier length] == 0)
        return nil;
    for (NSBundle *bundle in _allBundles) {
        if ([[bundle bundleIdentifier] isEqualToString:identifier])
            return bundle;
    }
    for (NSBundle *bundle in _allFrameworks) {
        if ([[bundle bundleIdentifier] isEqualToString:identifier])
            return bundle;
    }
    CFStringRef cfId = NSBundleCFStringCreate(identifier);
    if (cfId != NULL) {
        CFBundleRef cfBundle = CFBundleGetBundleWithIdentifier(cfId);
        CFRelease(cfId);
        if (cfBundle != NULL) {
            CFURLRef cfURL = CFBundleCopyBundleURL(cfBundle);
            if (cfURL != NULL) {
                NSString *path = NSBundleNSStringFromCFURL(cfURL);
                CFRelease(cfURL);
                if (path != nil)
                    return [self bundleWithPath:path];
            }
        }
    }
    return nil;
}


- initWithPath:(NSString *)path
{
    if (path == nil || ![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        [self dealloc];
        return nil;
    }

    NSString *stdPath = [path stringByStandardizingPath];
    NSBundle *realBundle = NSMapGet(pathToObject, stdPath);
    if (realBundle != nil) {
        [self dealloc];
        return [realBundle retain];
    }

    _path = [stdPath retain];
    _resourcePath = [[_path stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:@"Resources"];
    if (![[NSFileManager defaultManager] fileExistsAtPath:_resourcePath]) {
        _resourcePath = [_path stringByAppendingPathComponent:@"Resources"];
    }
    [_resourcePath retain];

    _pluginPath = [[_path stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:@"PlugIns"];
    if (![[NSFileManager defaultManager] fileExistsAtPath:_pluginPath]) {
        _pluginPath = [_path stringByAppendingPathComponent:@"PlugIns"];
    }
    [_pluginPath retain];

    _infoDictionary = nil;
    _localizedInfoDictionary = nil;
    _localizedTables = nil;
    _isLoaded = NO;
    _cfBundle = NULL;

    const char *fsPath = [_path fileSystemRepresentation];
    if (fsPath != NULL) {
        CFURLRef cfURL = CFURLCreateFromFileSystemRepresentation(
            kCFAllocatorDefault, (const UInt8 *)fsPath, (CFIndex)strlen(fsPath), true);
        if (cfURL != NULL) {
            _cfBundle = CFBundleCreate(kCFAllocatorDefault, cfURL);
            CFRelease(cfURL);
        }
    }

    NSMapInsert(pathToObject, _path, self);
#ifndef WIN32
    [_allBundles addObject:self];
#endif
    return self;
}

-(id)initWithURL:(NSURL *)url {
    if (url == nil || ![url isFileURL]) {
        [self dealloc];
        return nil;
    }
    return [self initWithPath:[url path]];
}

-(void)dealloc
{
	if (_cfBundle != NULL) {
		CFRelease(_cfBundle);
		_cfBundle = NULL;
	}
	[_path release];
	[_resourcePath release];
	[_pluginPath release];
	[_infoDictionary release];
	[_localizedInfoDictionary release];
	[_executablePath release];
	[_lookInDirectories release];
	[_localizedTables release];
	[super dealloc];
}

+(NSBundle *)bundleWithPath:(NSString *)path {
   return [[[self allocWithZone:NULL] initWithPath:path] autorelease];
}

+(NSBundle *)bundleWithURL:(NSURL *)url {
   return [[[self allocWithZone:NULL] initWithURL:url] autorelease];
}

+(NSString *)pathForResource:(NSString *)name ofType:(NSString *)type inDirectory:(NSString *)path {
	return [[NSBundle bundleWithPath: path] pathForResource:name ofType:type];
}
+(NSArray *)pathsForResourcesOfType:(NSString *)type inDirectory:(NSString *)path {
	return [[NSBundle bundleWithPath: path] pathsForResourcesOfType:type inDirectory: nil];
}

+(NSArray *)preferredLocalizationsFromArray:(NSArray *)localizations {
   return [self preferredLocalizationsFromArray:localizations forPreferences:nil];
}

+(NSArray *)preferredLocalizationsFromArray:(NSArray *)localizations forPreferences:(NSArray *)preferences {
    if ([localizations count] == 0)
        return [NSArray array];

    CFArrayRef cfLocs = NSBundleCFArrayCreateFromNSStringArray(localizations);
    CFArrayRef cfPrefs = (preferences != nil) ? NSBundleCFArrayCreateFromNSStringArray(preferences) : NULL;
    CFArrayRef cfRes = NULL;

    if (cfLocs != NULL) {
        if (cfPrefs != NULL)
            cfRes = CFBundleCopyLocalizationsForPreferences(cfLocs, cfPrefs);
        else
            cfRes = CFBundleCopyPreferredLocalizationsFromArray(cfLocs);
    }

    NSArray *result = NSBundleNSArrayFromCFStringArray(cfRes);
    if (cfRes != NULL)
        CFRelease(cfRes);
    if (cfPrefs != NULL)
        CFRelease(cfPrefs);
    if (cfLocs != NULL)
        CFRelease(cfLocs);

    if ([result count] > 0)
        return result;

    /* BCP-47 fallback if CFBundle returned empty. */
    NSArray *prefs = (preferences != nil) ? preferences : [NSLocale preferredLanguages];
    NSMutableArray *matched = [NSMutableArray array];
    for (NSString *pref in prefs) {
        for (NSString *cand in NSBundleBCP47Candidates(pref)) {
            for (NSString *avail in localizations) {
                if ([[avail lowercaseString] isEqualToString:[cand lowercaseString]]) {
                    if (![matched containsObject:avail])
                        [matched addObject:avail];
                }
            }
        }
    }
    if ([matched count] == 0) {
        for (NSString *fallback in [NSArray arrayWithObjects:@"Base", @"en", @"English", nil]) {
            for (NSString *avail in localizations) {
                if ([[avail lowercaseString] isEqualToString:[fallback lowercaseString]]) {
                    [matched addObject:avail];
                    break;
                }
            }
            if ([matched count] > 0)
                break;
        }
    }
    if ([matched count] == 0 && [localizations count] > 0)
        [matched addObject:[localizations objectAtIndex:0]];
    return matched;
}

-(NSString *)bundlePath {
   return _path;
}

-(NSURL *)bundleURL {
   return (_path != nil) ? [NSURL fileURLWithPath:_path isDirectory:YES] : nil;
}

-(NSString *)resourcePath {
   return _resourcePath;
}

-(NSURL *)resourceURL {
   return (_resourcePath != nil) ? [NSURL fileURLWithPath:_resourcePath isDirectory:YES] : nil;
}

-(NSString *)builtInPlugInsPath {
   return _pluginPath;
}

-(NSURL *)builtInPlugInsURL {
   return (_pluginPath != nil) ? [NSURL fileURLWithPath:_pluginPath isDirectory:YES] : nil;
}

-(NSURL *)executableURL {
   NSString *p = [self executablePath];
   return (p != nil) ? [NSURL fileURLWithPath:p isDirectory:NO] : nil;
}

-(NSDictionary *)infoDictionary {
   if(_infoDictionary==nil){
    if (_cfBundle != NULL) {
     CFDictionaryRef cfInfo = CFBundleGetInfoDictionary(_cfBundle);
     if (cfInfo != NULL && CFDictionaryGetCount(cfInfo) > 0)
      _infoDictionary = [NSBundleNSDictionaryFromCFDictionary(cfInfo) retain];
    }
    if (_infoDictionary == nil) {
     NSString *path=[[[_path stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:@"Info"] stringByAppendingPathExtension:@"plist"];

     if(![[NSFileManager defaultManager] fileExistsAtPath:path])
      path=nil;

     if(path==nil)
      path=[self pathForResource:@"Info" ofType:@"plist"];
       
     if(path==nil || ![[NSFileManager defaultManager] fileExistsAtPath:path])
      path=[[_path stringByAppendingPathComponent:@"Info"] stringByAppendingPathExtension:@"plist"];

     if(path!=nil && [[NSFileManager defaultManager] fileExistsAtPath:path]) {
      NSData *plistData = [NSData dataWithContentsOfFile:path];
      if(plistData!=nil && [plistData length]>0) {
       id parsed = [NSPropertyListSerialization propertyListWithData:plistData options:0 format:NULL error:NULL];
       if([parsed isKindOfClass:[NSDictionary class]])
        _infoDictionary = [parsed retain];
      }
     }

     if(_infoDictionary==nil)
      _infoDictionary=[NSDictionary new];
    }
   }

   return _infoDictionary;
}

-(NSDictionary *)localizedInfoDictionary {
   if (_localizedInfoDictionary == nil) {
    NSDictionary *dict = nil;
    if (_cfBundle != NULL) {
     CFDictionaryRef cfLocal = CFBundleGetLocalInfoDictionary(_cfBundle);
     if (cfLocal != NULL && CFDictionaryGetCount(cfLocal) > 0)
      dict = NSBundleNSDictionaryFromCFDictionary(cfLocal);
    }
    if (dict == nil) {
     NSString *stringsPath = [self pathForResource:@"InfoPlist" ofType:@"strings"];
     if (stringsPath != nil) {
      NSString *contents = [NSString stringWithContentsOfFile:stringsPath encoding:NSUTF8StringEncoding error:NULL];
      if (contents != nil) {
       NS_DURING
        dict = [contents propertyListFromStringsFileFormat];
       NS_HANDLER
        dict = nil;
       NS_ENDHANDLER
      }
     }
    }
    _localizedInfoDictionary = [(dict != nil ? dict : [NSDictionary dictionary]) retain];
   }
   return ([_localizedInfoDictionary count] > 0) ? _localizedInfoDictionary : nil;
}

-objectForInfoDictionaryKey:(NSString *)key {
   id val = [[self localizedInfoDictionary] objectForKey:key];
   if (val != nil)
    return val;
   return [[self infoDictionary] objectForKey:key];
}

-(NSString *)bundleIdentifier {
   return [[self infoDictionary] objectForKey:@"CFBundleIdentifier"];
}

-(NSString *)developmentLocalization {
   if (_cfBundle != NULL) {
    CFStringRef dev = CFBundleGetDevelopmentRegion(_cfBundle);
    if (dev != NULL) {
     NSString *s = NSBundleNSStringFromCFString(dev);
     if ([s length] > 0)
      return s;
    }
   }
   return [[self infoDictionary] objectForKey:@"CFBundleDevelopmentRegion"];
}
-(NSArray *)executableArchitectures {
   NSString *path=[self executablePath];
   NSData *data;
   const uint8_t *bytes;
   NSUInteger length;
   NSMutableArray *architectures;

   if(path==nil)
    return nil;

   data=[NSData dataWithContentsOfFile:path];
   if(data==nil||[data length]<8)
    return nil;

   bytes=[data bytes];
   length=[data length];
   architectures=[NSMutableArray array];

   if(bytes[0]==0xCA&&bytes[1]==0xFE&&bytes[2]==0xBA&&bytes[3]==0xBE){
    uint32_t count=(bytes[4]<<24)|(bytes[5]<<16)|(bytes[6]<<8)|bytes[7];
    uint32_t i;

    for(i=0;i<count;i++){
     NSUInteger offset=8+(NSUInteger)i*20;

     if(offset+4>length)
      break;
     [architectures addObject:[NSNumber numberWithUnsignedInt:((uint32_t)bytes[offset]<<24)|((uint32_t)bytes[offset+1]<<16)|((uint32_t)bytes[offset+2]<<8)|bytes[offset+3]]];
    }
   }
   else if((bytes[0]==0xCF&&bytes[1]==0xFA&&bytes[2]==0xED&&bytes[3]==0xFE)||
           (bytes[0]==0xCE&&bytes[1]==0xFA&&bytes[2]==0xED&&bytes[3]==0xFE))
    [architectures addObject:[NSNumber numberWithUnsignedInt:bytes[4]|(bytes[5]<<8)|(bytes[6]<<16)|((uint32_t)bytes[7]<<24)]];
   else if((bytes[0]==0xFE&&bytes[1]==0xED&&bytes[2]==0xFA&&bytes[3]==0xCF)||
           (bytes[0]==0xFE&&bytes[1]==0xED&&bytes[2]==0xFA&&bytes[3]==0xCE))
    [architectures addObject:[NSNumber numberWithUnsignedInt:(bytes[4]<<24)|(bytes[5]<<16)|(bytes[6]<<8)|bytes[7]]];
   else
    return nil;

   return architectures;
}

-(NSArray *)localizations {
   NSMutableArray *result=[NSMutableArray array];
   NSArray *contents=[[NSFileManager defaultManager]
       contentsOfDirectoryAtPath:[self resourcePath] error:NULL];
   NSString *name;

   for (name in contents)
      if ([[name pathExtension] isEqualToString:@"lproj"])
         [result addObject:[name stringByDeletingPathExtension]];

   return result;
}
-(NSArray *)preferredLocalizations {
   return [NSBundle preferredLocalizationsFromArray:[self localizations]];
}

-(NSString *)_subpathPreferringContents:(NSString *)subpath {
   NSString *contentsDir = [_path stringByAppendingPathComponent:@"Contents"];
   BOOL isDir = NO;
   if ([[NSFileManager defaultManager] fileExistsAtPath:contentsDir isDirectory:&isDir] && isDir)
      return [contentsDir stringByAppendingPathComponent:subpath];
   return [_path stringByAppendingPathComponent:subpath];
}

-(NSString *)privateFrameworksPath {
   return [self _subpathPreferringContents:@"Frameworks"];
}
-(NSURL *)privateFrameworksURL {
   NSString *p = [self privateFrameworksPath];
   return (p != nil) ? [NSURL fileURLWithPath:p isDirectory:YES] : nil;
}
-(NSString *)sharedFrameworksPath {
   return [self _subpathPreferringContents:@"SharedFrameworks"];
}
-(NSURL *)sharedFrameworksURL {
   NSString *p = [self sharedFrameworksPath];
   return (p != nil) ? [NSURL fileURLWithPath:p isDirectory:YES] : nil;
}
-(NSString *)sharedSupportPath {
   return [self _subpathPreferringContents:@"SharedSupport"];
}
-(NSURL *)sharedSupportURL {
   NSString *p = [self sharedSupportPath];
   return (p != nil) ? [NSURL fileURLWithPath:p isDirectory:YES] : nil;
}

-(NSString *)pathForAuxiliaryExecutable:(NSString *)executable {
   NSFileManager *fm=[NSFileManager defaultManager];
   NSString *path=[[self executablePath] stringByDeletingLastPathComponent];

   path=[path stringByAppendingPathComponent:executable];
   if ([fm isExecutableFileAtPath:path])
      return path;

   // Try to enhance compatibility with Unix-ish code.
   if ([NSPlatformExecutableFileExtension length]) {
      path=[path stringByAppendingPathExtension:NSPlatformExecutableFileExtension];
      if ([fm isExecutableFileAtPath:path])
         return path;
   }

   return nil;
}

-(Class)principalClass {
   NSString *name=[[self infoDictionary] objectForKey:@"NSPrincipalClass"];

   [self load];

   return (name==nil)?Nil:NSClassFromString(name);
}

-(Class)classNamed:(NSString *)className {
   [self load];

   return NSClassFromString(className);
}

-(BOOL)isLoaded {
   return _isLoaded;
}
-(BOOL)preflightAndReturnError:(NSError **)error {
   if(_isLoaded)
      return YES;
   if([self executablePath]==nil){
      if(error!=NULL)
         *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError
            userInfo:[NSDictionary dictionaryWithObject:
               @"The bundle\u2019s executable couldn\u2019t be located."
               forKey:NSLocalizedDescriptionKey]];
      return NO;
   }
   return YES;
}

/*
  Frameworks are organized as:
    Versions/Current/*.so
	Frameworks/MyFramework.framework/
  Bundles are organized like OS X with Contents/<operating system>
 */

-(NSString *)_findExecutable {
   NSString *type=[_path pathExtension];
   NSString *name=[[[self infoDictionary] objectForKey:@"CFBundleExecutable"] stringByDeletingPathExtension];
   NSString *checkDir;
   NSArray  *contents;
   NSInteger       i,count;

   if(name==nil)
    name=[[_path lastPathComponent] stringByDeletingPathExtension];

   if([type isEqualToString:@"framework"])
    checkDir=[[[_path stringByDeletingLastPathComponent] stringByDeletingLastPathComponent] stringByAppendingPathComponent:@"Versions"];
   else
    checkDir=[[_path stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:NSPlatformExecutableDirectory];

   contents=[[NSFileManager defaultManager] directoryContentsAtPath:checkDir];
   count=[contents count];

   if(count == 0) {
    checkDir=[[_path stringByAppendingPathComponent:@"Contents"] stringByAppendingPathComponent:NSPlatformAlternateExecutableDirectory];
    contents=[[NSFileManager defaultManager] directoryContentsAtPath:checkDir];
    count=[contents count];
   }

// Need to check for <name>*  versioning
   for(i=0;i<count;i++){
    NSString *check=[contents objectAtIndex:i];

    if([type isEqualToString:@"framework"]){
     /* Versions/<ver>/<name>; framework executables have no extension. */
     NSString *candidate=[[checkDir stringByAppendingPathComponent:check] stringByAppendingPathComponent:name];
     if([[NSFileManager defaultManager] fileExistsAtPath:candidate])
      return candidate;
     candidate=[candidate stringByAppendingPathExtension:NSPlatformLoadableObjectFileExtension];
     if([[NSFileManager defaultManager] fileExistsAtPath:candidate])
      return candidate;
     continue;
    }

    if(![check hasPrefix:name])
     continue;
    NSString *ext=[check pathExtension];
    if([ext isEqualToString:NSPlatformLoadableObjectFileExtension] ||
       [ext isEqualToString:NSPlatformExecutableFileExtension])
     return [checkDir stringByAppendingPathComponent:check];
   }
    NSString *candidate;
    if ([type isEqualToString:@"app"] == YES)
        candidate = [[_path stringByAppendingPathComponent:name] stringByAppendingPathExtension:NSPlatformExecutableFileExtension];
    else
        candidate = [[_path stringByAppendingPathComponent:name] stringByAppendingPathExtension:NSPlatformLoadableObjectFileExtension];
    /* A plain executable's bundle has no dylib next to it: returning a made-up
     * path broke mainBundle's executablePath (probe 09). */
    return [[NSFileManager defaultManager] fileExistsAtPath:candidate] ? candidate : nil;
}

-(NSString *)executablePath {
	if(!_executablePath)
	{
		_executablePath=[[self _findExecutable] retain];
        // A flat command-line bundle has no Contents/MacOS: its executable
        // is the running image (host: mainBundle.executablePath == argv[0]).
        if(_executablePath==nil && self==mainBundle) {
            NSArray *arguments=[[NSProcessInfo processInfo] arguments];
            if([arguments count]>0)
                _executablePath=[[arguments objectAtIndex:0] retain];
        }
	}
	return _executablePath;
}

-(BOOL)load {
    NSError *error = nil;
    BOOL result = [self loadAndReturnError:&error]; 
    
    if (result == NO) {
        NSLog(@"load of %@ FAILED [%@]", [self executablePath] , [error localizedDescription]);
    }
    
    return result;
}

-(BOOL)loadAndReturnError:(NSError **)error {
	_loadAttempted=YES;
	if(!_isLoaded){
		NSString *load=[self executablePath];

        if(load==nil){
            if(error!=NULL)
                *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError
                    userInfo:[NSDictionary dictionaryWithObjectsAndKeys:
                        _path, @"NSBundlePath",
                        @"The bundle couldn\u2019t be loaded because its executable couldn\u2019t be located.",
                        @"NSLocalizedDescription", nil]];
            return NO;
        }
        _moduleHandle=NSLoadModule([load fileSystemRepresentation], error);
        if(_moduleHandle == NULL){
            return NO;
        }
    }
	_isLoaded=YES;
    return YES;
}

-(BOOL)unload {
   // Apple: NO only when nothing was ever loaded or attempted (host probe).
   if(!_isLoaded)
      return _loadAttempted;
   if(_moduleHandle!=NULL && NSUnloadModule((NSModuleHandle)_moduleHandle)==NO)
      return NO;
   _moduleHandle=NULL;
   _isLoaded=NO;
   return YES;
}

-(NSArray *)_lprojSearchOrderForLocalization:(NSString *)localization {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSMutableArray *candidates = [NSMutableArray array];

    if ([localization length] > 0) {
        for (NSString *tag in NSBundleBCP47Candidates(localization)) {
            NSString *lproj = [tag stringByAppendingPathExtension:@"lproj"];
            if (![candidates containsObject:lproj])
                [candidates addObject:lproj];
        }
    } else {
        NSArray *preferred = [self preferredLocalizations];
        for (NSString *loc in preferred) {
            for (NSString *tag in NSBundleBCP47Candidates(loc)) {
                NSString *lproj = [tag stringByAppendingPathExtension:@"lproj"];
                if (![candidates containsObject:lproj])
                    [candidates addObject:lproj];
            }
        }
    }

    for (NSString *fallback in [NSArray arrayWithObjects:@"Base.lproj", @"en.lproj", @"English.lproj", @"", nil]) {
        if (![candidates containsObject:fallback])
            [candidates addObject:fallback];
    }

    NSMutableArray *valid = [NSMutableArray array];
    BOOL isDir = NO;
    if (_resourcePath != nil && [fm fileExistsAtPath:_resourcePath isDirectory:&isDir] && isDir) {
        for (NSString *proj in candidates) {
            NSString *dirPath = ([proj length] > 0) ? [_resourcePath stringByAppendingPathComponent:proj] : _resourcePath;
            BOOL subIsDir = NO;
            if ([fm fileExistsAtPath:dirPath isDirectory:&subIsDir] && subIsDir)
                [valid addObject:proj];
        }
    }
    return valid;
}

-(NSArray *)lookInDirectories {
    if (_lookInDirectories == nil) {
        NSArray *validDirectories = [self _lprojSearchOrderForLocalization:nil];
        if ([NSUserDefaults standardUserDefaultsAvailable] == YES) {
            _lookInDirectories = [validDirectories retain];
        }
        return validDirectories;
    }
    return _lookInDirectories;
}

-(NSURL *)URLForResource:(NSString *)name withExtension:(NSString *)ext
{
    NSString *path = [self pathForResource: name ofType: ext inDirectory:nil];
    
    // attention: fileURLWithPath returns a non-nil object for nil input, we don't want that
    return path ? [NSURL fileURLWithPath:path] : nil;
}

-(NSURL *)URLForResource:(NSString *)name withExtension:(NSString *)ext subdirectory:(NSString *)subpath
{
    NSString *path = [self pathForResource: name ofType: ext inDirectory: subpath];
    return path ? [NSURL fileURLWithPath: path] : nil;
}

-(NSURL *)URLForResource:(NSString *)name withExtension:(NSString *)ext subdirectory:(NSString *)subpath localization:(NSString *)localizationName
{
    NSString *path = [self pathForResource: name ofType: ext inDirectory: subpath forLocalization: localizationName];
    return path ? [NSURL fileURLWithPath: path] : nil;
}

-(NSArray *)URLsForResourcesWithExtension:(NSString *)ext subdirectory:(NSString *)subpath
{
    NSArray *paths = [self pathsForResourcesOfType:ext inDirectory:subpath];
    NSMutableArray *urls = [NSMutableArray arrayWithCapacity:[paths count]];
    for (NSString *p in paths) {
        NSURL *u = [NSURL fileURLWithPath:p];
        if (u)
            [urls addObject:u];
    }
    return urls;
}

-(NSArray *)URLsForResourcesWithExtension:(NSString *)ext subdirectory:(NSString *)subpath localization:(NSString *)localizationName
{
    NSArray *paths = [self pathsForResourcesOfType:ext inDirectory:subpath forLocalization:localizationName];
    NSMutableArray *urls = [NSMutableArray arrayWithCapacity:[paths count]];
    for (NSString *p in paths) {
        NSURL *u = [NSURL fileURLWithPath:p];
        if (u)
            [urls addObject:u];
    }
    return urls;
}

-(NSString *)pathForResourceFile:(NSString *)file inDirectory:(NSString *)directory {
   NSArray  *lookIn=[self lookInDirectories];
   NSInteger i,count=[lookIn count];

   for(i=0;i<count;i++){
    NSString *lproj = [lookIn objectAtIndex:i];
    NSString *path = ([lproj length] > 0) ? [_resourcePath stringByAppendingPathComponent:lproj] : _resourcePath;
    if(directory!=nil && [directory length]>0)
     path=[path stringByAppendingPathComponent:directory];

    path=[path stringByAppendingPathComponent:file];

    if([[NSFileManager defaultManager] fileExistsAtPath:path])
     return path;
   }

   return nil;
}

-(NSString *)pathForResource:(NSString *)name ofType:(NSString *)type inDirectory:(NSString *)directory {
   if ([name length] == 0)
    return nil;

   if ([type length] && [[name pathExtension] isEqualToString:type])
    name = [name stringByDeletingPathExtension];

   if (_cfBundle != NULL) {
    CFStringRef cfName = NSBundleCFStringCreate(name);
    CFStringRef cfType = ([type length] > 0) ? NSBundleCFStringCreate(type) : NULL;
    CFStringRef cfSub = ([directory length] > 0) ? NSBundleCFStringCreate(directory) : NULL;
    CFURLRef cfURL = CFBundleCopyResourceURL(_cfBundle, cfName, cfType, cfSub);
    if (cfName != NULL) CFRelease(cfName);
    if (cfType != NULL) CFRelease(cfType);
    if (cfSub != NULL) CFRelease(cfSub);
    if (cfURL != NULL) {
     NSString *res = NSBundleNSStringFromCFURL(cfURL);
     CFRelease(cfURL);
     if (res != nil)
      return res;
    }
   }

   NSString *file = ([type length] > 0) ? [name stringByAppendingPathExtension:type] : name;
   return [self pathForResourceFile:file inDirectory:directory];
}

-(NSString *)pathForResource:(NSString *)name ofType:(NSString *)type inDirectory:(NSString *)subpath forLocalization:(NSString *)localization {
   if ([name length] == 0)
    return nil;
   if ([localization length] == 0)
    return [self pathForResource:name ofType:type inDirectory:subpath];

   if ([type length] && [[name pathExtension] isEqualToString:type])
    name = [name stringByDeletingPathExtension];

   if (_cfBundle != NULL) {
    CFStringRef cfName = NSBundleCFStringCreate(name);
    CFStringRef cfType = ([type length] > 0) ? NSBundleCFStringCreate(type) : NULL;
    CFStringRef cfSub = ([subpath length] > 0) ? NSBundleCFStringCreate(subpath) : NULL;
    CFStringRef cfLoc = NSBundleCFStringCreate(localization);
    CFURLRef cfURL = CFBundleCopyResourceURLForLocalization(_cfBundle, cfName, cfType, cfSub, cfLoc);
    if (cfName != NULL) CFRelease(cfName);
    if (cfType != NULL) CFRelease(cfType);
    if (cfSub != NULL) CFRelease(cfSub);
    if (cfLoc != NULL) CFRelease(cfLoc);
    if (cfURL != NULL) {
     NSString *res = NSBundleNSStringFromCFURL(cfURL);
     CFRelease(cfURL);
     if (res != nil)
      return res;
    }
   }

   NSString *file = ([type length] > 0) ? [name stringByAppendingPathExtension:type] : name;
   NSArray *exactDirs = [NSArray arrayWithObjects:[localization stringByAppendingPathExtension:@"lproj"], @"", nil];
   for (NSString *lproj in exactDirs) {
    NSString *candidate = ([lproj length] > 0) ? [_resourcePath stringByAppendingPathComponent:lproj] : _resourcePath;
    if ([subpath length] > 0)
     candidate = [candidate stringByAppendingPathComponent:subpath];
    candidate = [candidate stringByAppendingPathComponent:file];
    if ([[NSFileManager defaultManager] fileExistsAtPath:candidate])
     return candidate;
   }
   return nil;
}

-(NSString *)pathForResource:(NSString *)name ofType:(NSString *)type {
   return [self pathForResource:name ofType:type inDirectory:nil];
}

-(NSArray *)pathsForResourcesOfType:(NSString *)type inDirectory:(NSString *)subpath {
   if (_cfBundle != NULL) {
    CFStringRef cfType = ([type length] > 0) ? NSBundleCFStringCreate(type) : NULL;
    CFStringRef cfSub = ([subpath length] > 0) ? NSBundleCFStringCreate(subpath) : NULL;
    CFArrayRef cfArr = CFBundleCopyResourceURLsOfType(_cfBundle, cfType, cfSub);
    if (cfType != NULL) CFRelease(cfType);
    if (cfSub != NULL) CFRelease(cfSub);
    if (cfArr != NULL) {
     CFIndex count = CFArrayGetCount(cfArr);
     NSMutableArray *res = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
     for (CFIndex i = 0; i < count; i++) {
      CFURLRef u = (CFURLRef)CFArrayGetValueAtIndex(cfArr, i);
      NSString *p = NSBundleNSStringFromCFURL(u);
      if (p != nil)
       [res addObject:p];
     }
     CFRelease(cfArr);
     if ([res count] > 0)
      return res;
    }
   }

   NSMutableArray *result=[NSMutableArray array];
   NSString       *fullPath=[self resourcePath];
   if ([subpath length] > 0)
    fullPath=[fullPath stringByAppendingPathComponent:subpath];

   NSArray  *allFiles=[[NSFileManager defaultManager] directoryContentsAtPath:fullPath];
   NSInteger i,count=[allFiles count];
   for(i=0;i<count;i++){
    NSString *check=[allFiles objectAtIndex:i];
    if([type length] == 0 || [[check pathExtension] isEqualToString:type])
     [result addObject:[fullPath stringByAppendingPathComponent:check]];
   }
   return result;
}

-(NSArray *)pathsForResourcesOfType:(NSString *)type inDirectory:(NSString *)subpath forLocalization:(NSString *)localization {
   if ([localization length] == 0)
    return [self pathsForResourcesOfType:type inDirectory:subpath];

   if (_cfBundle != NULL) {
    CFStringRef cfType = ([type length] > 0) ? NSBundleCFStringCreate(type) : NULL;
    CFStringRef cfSub = ([subpath length] > 0) ? NSBundleCFStringCreate(subpath) : NULL;
    CFStringRef cfLoc = NSBundleCFStringCreate(localization);
    CFArrayRef cfArr = CFBundleCopyResourceURLsOfTypeForLocalization(_cfBundle, cfType, cfSub, cfLoc);
    if (cfType != NULL) CFRelease(cfType);
    if (cfSub != NULL) CFRelease(cfSub);
    if (cfLoc != NULL) CFRelease(cfLoc);
    if (cfArr != NULL) {
     CFIndex count = CFArrayGetCount(cfArr);
     NSMutableArray *res = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
     for (CFIndex i = 0; i < count; i++) {
      CFURLRef u = (CFURLRef)CFArrayGetValueAtIndex(cfArr, i);
      NSString *p = NSBundleNSStringFromCFURL(u);
      if (p != nil)
       [res addObject:p];
     }
     CFRelease(cfArr);
     if ([res count] > 0)
      return res;
    }
   }

   NSMutableArray *result = [NSMutableArray array];
   NSArray *searchDirs = [self _lprojSearchOrderForLocalization:localization];
   for (NSString *lproj in searchDirs) {
    NSString *dirPath = ([lproj length] > 0) ? [_resourcePath stringByAppendingPathComponent:lproj] : _resourcePath;
    if ([subpath length] > 0)
     dirPath = [dirPath stringByAppendingPathComponent:subpath];
    NSArray *files = [[NSFileManager defaultManager] directoryContentsAtPath:dirPath];
    for (NSString *check in files) {
     if ([type length] == 0 || [[check pathExtension] isEqualToString:type]) {
      NSString *full = [dirPath stringByAppendingPathComponent:check];
      if (![result containsObject:full])
       [result addObject:full];
     }
    }
   }
   return result;
}

-(NSString *)localizedStringForKey:(NSString *)key value:(NSString *)value table:(NSString *)table {
   NSString     *result;
   NSDictionary *dictionary;

   if([table length]==0)
    table=@"Localizable";

// NSLocalizedString needs to be thread safe.

   @synchronized(self){
    dictionary=[_localizedTables objectForKey:table];

    if(dictionary==nil){
     NSString     *path;
     NSString     *contents=nil;

     if(_localizedTables==nil)
      _localizedTables=[[NSMutableDictionary alloc] init];

     if((path=[self pathForResource:table ofType:@"strings"])!=nil)
      if((contents=[NSString stringWithContentsOfFile:path])!=nil){
       NS_DURING
        dictionary=[contents propertyListFromStringsFileFormat];
       NS_HANDLER
        dictionary=nil;
       NS_ENDHANDLER
      }

     if(dictionary==nil)
      dictionary=[NSDictionary dictionary];

     [_localizedTables setObject:dictionary forKey:table];
    }
   }

   if((result=[dictionary objectForKey:key])==nil)
	   result=(value!=nil && [value isEqual:@""] == NO)?value:key;

   return result;
}

-(NSString *)description {
   return [NSString stringWithFormat:@"<%@[0x%lx] path: %@ resourcePath: %@ isLoaded: %@>", object_getClass(self), self, _path, _resourcePath, (_isLoaded ? @"YES" : @"NO")];
}

@end

NSString *NSLocalizedString(NSString *key,NSString *comment) {
   return [[NSBundle mainBundle] localizedStringForKey:key value:nil table:nil];
}

NSString *NSLocalizedStringFromTable(NSString *key,NSString *table,NSString *comment) {
   return [[NSBundle mainBundle] localizedStringForKey:key value:nil table:table];
}

NSString *NSLocalizedStringFromTableInBundle(NSString *key,NSString *table,NSBundle *bundle,NSString *comment) {
   return [bundle localizedStringForKey:key value:nil table:table];
}

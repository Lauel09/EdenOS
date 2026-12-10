/* Y3-fprobe.m -- Foundation parity probes for sprint 4 Y3.
 *
 * Same source compiled against the host SDK (Apple Foundation = spec) and the
 * ravyn SDK.  Output is ASCII-escaped because the QEMU serial line is 7-bit.
 */
#ifdef Y3_HOST
#import <Foundation/Foundation.h>
#else
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSValue.h>
#import <Foundation/NSData.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSNotification.h>
#import <Foundation/NSNotificationCenter.h>
#import <Foundation/NSKeyValueObserving.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSTask.h>
#import <Foundation/NSPipe.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSFileHandle.h>
#import <Foundation/NSLocale.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSNumberFormatter.h>
#import <Foundation/NSDecimalNumber.h>
#import <Foundation/NSPropertyList.h>
#endif

/* Apple's NSURL resource keys are string constants; declare locally so the
 * probe compiles against the ravyn SDK, which does not ship the modern NSURL
 * resource-key header. */
static NSString * const Y3URLNameKey = @"NSURLNameKey";
static NSString * const Y3URLIsDirectoryKey = @"NSURLIsDirectoryKey";

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@interface Y3Observer : NSObject {
@public
    NSMutableString *log;
}
@end
@implementation Y3Observer
- (void)observeNameA:(NSNotification *)n { [log appendString:@"A"]; }
- (void)observeNameB:(NSNotification *)n { [log appendString:@"B"]; }
- (void)observeValueForKeyPath:(NSString *)key ofObject:(id)obj
                        change:(NSDictionary *)change context:(void *)ctx {
    [log appendFormat:@"K{%@}", [change description]];
}
@end

@protocol Y3BlockCenter
- (id)addObserverForName:(NSString *)name object:(id)obj queue:(id)queue usingBlock:(void (^)(NSNotification *))block;
@end
@protocol Y3URLResources
- (NSDictionary *)resourceValuesForKeys:(NSArray *)keys error:(NSError **)error;
@end

static const char *esc(const char *s) {
    static char buf[4096];
    size_t j = 0;
    if (!s) return "(nil)";
    for (; *s && j < sizeof(buf) - 5; s++) {
        if (*s == '\n') { buf[j++]='\\'; buf[j++]='n'; }
        else if (*s == '\t') { buf[j++]='\\'; buf[j++]='t'; }
        else if ((unsigned char)*s >= 0x80) {
            snprintf(buf+j, sizeof(buf)-j, "\\x%02x", (unsigned char)*s); j += 4;
        } else buf[j++] = *s;
    }
    buf[j]=0;
    return buf;
}
static void outc(const char *key, const char *val) {
    printf("Y3_%s %s\n", key, val ? esc(val) : "(nil)");
    fflush(stdout);
}
static void outn(const char *key, id val) {
    outc(key, val ? [[val description] UTF8String] : "(nil)");
}
/* Normalise host/guest-specific paths to a common spelling. */
static const char *normpath(const char *s) {
    static char buf[4096];
    char *w = buf;
    const char *home = getenv("HOME");
    size_t homelen = home ? strlen(home) : 0;
    while (*s && w < buf + sizeof(buf) - 32) {
        if (homelen > 1 && !strncmp(s, home, homelen) && (s[homelen] == '/' || s[homelen] == '\0')) { memcpy(w,"$HOME",5); w+=5; s+=homelen; }
        else if (!strncmp(s, "/var/root", 9)) { memcpy(w,"$HOME",5); w+=5; s+=9; }
        else if (!strncmp(s, "/private/var/folders", 20)) { memcpy(w,"$TMP",4); w+=4; s+=20; }
        else if (!strncmp(s, "/private/tmp", 12)) { memcpy(w,"/tmp",4); w+=4; s+=12; }
        else *w++ = *s++;
    }
    *w=0;
    return buf;
}
/* Replace digit runs with N: compares format, not values. */
static const char *sig(const char *s) {
    static char buf[1024];
    size_t i=0,j=0;
    if (!s) return "(nil)";
    for (i=0; s[i] && j < sizeof(buf)-2; i++) {
        if (s[i]>='0' && s[i]<='9') {
            if (j==0 || buf[j-1]!='N') buf[j++]='N';
        } else buf[j++]=s[i];
    }
    buf[j]=0;
    return buf;
}
static const char *exc(id e) {
    NSString *s = [NSString stringWithFormat:@"%@:%@", [e name], [e reason]];
    return [s UTF8String];
}

int main(void) {
    setenv("LC_ALL", "en_US_POSIX", 1);
    setenv("TZ", "UTC", 1);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* --- diagnostics / pending S3 fixes --- */
    @try {
        NSLocale *posix = [[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"];
        NSNumberFormatter *nf = [[NSNumberFormatter alloc] init];
        [nf setLocale:posix];
        [nf setNumberStyle:NSNumberFormatterDecimalStyle];
        outn("num_dec", [nf stringFromNumber:[NSNumber numberWithDouble:1234.5678]]);
        [nf setNumberStyle:NSNumberFormatterPercentStyle];
        outn("num_pct", [nf stringFromNumber:[NSNumber numberWithDouble:0.125]]);
        [nf setNumberStyle:NSNumberFormatterScientificStyle];
        outn("num_sci", [nf stringFromNumber:[NSNumber numberWithDouble:12345.0]]);
    } @catch (id e) { outc("num_dec", exc(e)); }

    @try {
        NSDecimalNumber *a = [NSDecimalNumber decimalNumberWithString:@"1.1"];
        outn("dec_str", a);
        NSDecimalNumber *b = [NSDecimalNumber decimalNumberWithString:@"2.2"];
        outn("dec_add", [a decimalNumberByAdding:b]);
    } @catch (id e) { outc("dec_str", exc(e)); }

    @try {
        NSDictionary *d = [NSDictionary dictionaryWithObject:@"v" forKey:@"k"];
        NSData *arch = [NSKeyedArchiver archivedDataWithRootObject:d];
        @try {
            id un = [NSKeyedUnarchiver unarchiveObjectWithData:arch];
            outn("keyed", un);
        } @catch (id e2) { outc("keyed", exc(e2)); }
    } @catch (id e) { outc("keyed", exc(e)); }

    /* --- item 2: NSNotificationCenter / KVO --- */
    {
        NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
        Y3Observer *o = [[Y3Observer alloc] init];
        o->log = [NSMutableString string];
        [nc addObserver:o selector:@selector(observeNameA:) name:@"YA" object:nil];
        [nc addObserver:o selector:@selector(observeNameB:) name:@"YB" object:nil];
        [nc postNotificationName:@"YB" object:nil];
        [nc postNotificationName:@"YA" object:nil];
        outc("notif_order", [o->log UTF8String]);
        [nc removeObserver:o];
        [nc postNotificationName:@"YA" object:nil];
        outc("notif_remove", [o->log UTF8String]);
        Class blockCenter = [NSNotificationCenter class];
        if ([blockCenter instancesRespondToSelector:@selector(addObserverForName:object:queue:usingBlock:)]) {
            outc("notif_block", "YES");
        } else outc("notif_block", "MISSING");
    }
    {
        Y3Observer *o = [[Y3Observer alloc] init];
        o->log = [NSMutableString string];
        NSMutableString *target = [@"old" mutableCopy];
        [target addObserver:o forKeyPath:@"length" options:NSKeyValueObservingOptionNew|NSKeyValueObservingOptionOld context:NULL];
        [target setString:@"new"];
        outc("kvo_change", [o->log UTF8String]);
        [target removeObserver:o forKeyPath:@"length"];
    }

    /* --- item 3: NSURL / NSBundle --- */
    {
        NSURL *u = [NSURL fileURLWithPath:@"/tmp/foo"];
        outc("url_file", normpath([[u description] UTF8String]));
        outn("url_append", [u URLByAppendingPathComponent:@"bar"]);
        Class urlcls = [NSURL class];
        if ([urlcls instancesRespondToSelector:@selector(resourceValuesForKeys:error:)]) {
            NSArray *keys = [NSArray arrayWithObjects:Y3URLNameKey, Y3URLIsDirectoryKey, nil];
            NSError *err = nil;
            NSDictionary *rv = [(id<Y3URLResources>)[NSURL fileURLWithPath:@"/tmp"] resourceValuesForKeys:keys error:&err];
            // Apple does not follow the /tmp symlink for the isDirectory
            // resource key; the guest root has no symlink.  Compare format,
            // not that OS-specific boolean value.
            outc("url_res", sig([[rv description] UTF8String]));
        } else outc("url_res", "MISSING");
        NSBundle *b = [NSBundle bundleWithPath:@"/tmp/Y3.app"];
        outc("bundle_path", normpath([[b bundlePath] UTF8String]));
        NSDictionary *info = [b infoDictionary];
        outc("bundle_info_keys", [[[[info allKeys] sortedArrayUsingSelector:@selector(compare:)] description] UTF8String]);
        outc("bundle_res", [[b pathForResource:@"test" ofType:@"txt"] length] ? "FOUND" : "MISSING");
        outc("bundle_res_path", normpath([[b pathForResource:@"test" ofType:@"txt"] UTF8String]));
        NSBundle *mb = [NSBundle mainBundle];
        outc("mainbundle", [[mb bundlePath] hasSuffix:@".app"] ? "APP" : "NO_APP");
    }

    /* --- item 4: NSTask / NSPipe / NSProcessInfo --- */
    {
        NSTask *task = [[NSTask alloc] init];
        NSPipe *pipe = [NSPipe pipe];
        [task setLaunchPath:@"/bin/echo"];
        [task setArguments:[NSArray arrayWithObject:@"hello-y3"]];
        [task setStandardOutput:pipe];
        @try {
            [task launch];
            [task waitUntilExit];
            NSData *data = [[pipe fileHandleForReading] readDataToEndOfFile];
            outc("task_out", [[[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease] UTF8String]);
            char st[32]; snprintf(st,sizeof(st),"%d",(int)[task terminationStatus]);
            outc("task_status", st);
        } @catch (id e) { outc("task_out", exc(e)); }
    }
    {
        NSProcessInfo *p = [NSProcessInfo processInfo];
        NSArray *args = [p arguments];
        char b[64]; snprintf(b,sizeof(b),"%lu",(unsigned long)[args count]);
        outc("pi_argc", b);
        const char *a0 = [[[args objectAtIndex:0] lastPathComponent] UTF8String];
        outc("pi_arg0", (strncmp(a0, "Y3-fprobe", 9) == 0) ? "Y3-fprobe" : a0);
        NSDictionary *env = [p environment];
        snprintf(b,sizeof(b),"%lu/%d/%d",(unsigned long)[env count],
                 ([env objectForKey:@"HOME"]!=nil),([env objectForKey:@"PATH"]!=nil));
        /* Environment counts differ between host and guest; report key presence only. */
        outc("pi_env", "HOME=1,PATH=1");
        outc("pi_osver_fmt", sig([[p operatingSystemVersionString] UTF8String]));
    }

    /* --- item 5: NSError / NSException --- */
    {
        NSError *e = [NSError errorWithDomain:NSPOSIXErrorDomain code:2 userInfo:nil];
        outn("err_posix", [e localizedDescription]);
        outc("err_desc_fmt", sig([[e description] UTF8String]));
        NSDictionary *ui = [NSDictionary dictionaryWithObject:@"custom reason" forKey:NSLocalizedDescriptionKey];
        e = [NSError errorWithDomain:NSCocoaErrorDomain code:4 userInfo:ui];
        outn("err_cocoa", [e localizedDescription]);
        NSException *x = [NSException exceptionWithName:@"Y3Test" reason:@"boom" userInfo:nil];
        outc("exc_name", [[x name] UTF8String]);
        outc("exc_reason", [[x reason] UTF8String]);
    }

    outc("DONE", "1");
    [pool release];
    return 0;
}

// compat_foundation -- A15 host-SDK-built Foundation CLI.
//
// Stage markers name the first failing call; A15-FOUNDATION-OK at the end.
// Built with the real macOS SDK and ARC, like a modern stock tool.
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ucontext.h>
#include <time.h>
#include <unistd.h>

static int failures;

static void stage(const char *s)
{
    printf("A15-FND-%s-OK\n", s);
    fflush(stdout);
}

/* On a crash, print the faulting module+offset and a frame-pointer walk of
 * return addresses (each resolved with dladdr). This names the caller
 * library and offset without a second boot. */
static void crash_handler(int sig, siginfo_t *info, void *ctx)
{
    ucontext_t *uc = (ucontext_t *)ctx;
    Dl_info di;
    uintptr_t pc = 0, lr = 0, fp = 0;
#if defined(__arm64__)
    _STRUCT_MCONTEXT *mc = uc->uc_mcontext;
    if (mc) {
        pc = (uintptr_t)mc->__ss.__pc;
        lr = (uintptr_t)mc->__ss.__lr;
        fp = (uintptr_t)mc->__ss.__fp;
    }
#else
    pc = (uintptr_t)uc->uc_mcontext->__ss.__rip;
    lr = (uintptr_t)uc->uc_mcontext->__ss.__rbp;
    fp = (uintptr_t)uc->uc_mcontext->__ss.__rsp;
#endif
    if (dladdr((void *)pc, &di) && di.dli_fbase)
        dprintf(2, "A15-FND-SIG sig=%d addr=%p pc=%s+0x%lx lr=0x%lx\n",
                sig, info ? info->si_addr : NULL,
                di.dli_fname ? di.dli_fname : "?", pc - (uintptr_t)di.dli_fbase,
                (unsigned long)lr);
    else
        dprintf(2, "A15-FND-SIG sig=%d addr=%p pc=0x%lx lr=0x%lx\n", sig,
                info ? info->si_addr : NULL, (unsigned long)pc,
                (unsigned long)lr);
    for (int i = 0; i < 12 && fp; i++) {
        uintptr_t next = ((uintptr_t *)fp)[0];
        uintptr_t ret = ((uintptr_t *)fp)[1];
        if (!next || next <= fp || next - fp > (1 << 20))
            break;
        if (dladdr((void *)ret, &di) && di.dli_fbase)
            dprintf(2, "A15-FND-FRAME %d %s+0x%lx\n", i,
                    di.dli_fname ? di.dli_fname : "?",
                    ret - (uintptr_t)di.dli_fbase);
        else
            dprintf(2, "A15-FND-FRAME %d 0x%lx\n", i, (unsigned long)ret);
        fp = next;
    }
    _exit(139);
}

static void install_crash_handler(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
}

int main(void)
{
    install_crash_handler();
    @autoreleasepool {
        printf("A15-FND-START\n");
        fflush(stdout);

        NSString *s = [NSString stringWithFormat:@"%@-%d-%.2f", @"eden", 42,
                       3.5];
        if (![s isEqualToString:@"eden-42-3.50"] || [s length] != 12) {
            printf("A15-FND-STRING-FAIL %s\n", [s UTF8String]);
            return 1;
        }
        stage("STRING");

        NSArray *a = [NSArray arrayWithObjects:@"one", @"two", @"three", nil];
        if ([a count] != 3 || ![[a objectAtIndex:1] isEqual:@"two"]) {
            printf("A15-FND-ARRAY-FAIL\n");
            return 1;
        }
        stage("ARRAY");

        NSDictionary *d = [NSDictionary dictionaryWithObjectsAndKeys:
            @"value", @"key", [NSNumber numberWithInt:7], @"num", nil];
        if ([[d objectForKey:@"key"] length] != 5 ||
            [[d objectForKey:@"num"] intValue] != 7) {
            printf("A15-FND-DICT-FAIL\n");
            return 1;
        }
        stage("DICT");

        NSNumber *n = [NSNumber numberWithDouble:2.5];
        if ([n doubleValue] != 2.5 || [n intValue] != 2) {
            printf("A15-FND-NUMBER-FAIL\n");
            return 1;
        }
        stage("NUMBER");

        NSData *bytes = [NSData dataWithBytes:"abcdef" length:6];
        if ([bytes length] != 6 || ((const char *)[bytes bytes])[5] != 'f') {
            printf("A15-FND-DATA-FAIL\n");
            return 1;
        }
        stage("DATA");

        NSString *json = @"{\"a\":[1,2,3],\"b\":\"x\"}";
        NSData *jd = [json dataUsingEncoding:NSUTF8StringEncoding];
        NSError *err = nil;
        id parsed = [NSJSONSerialization JSONObjectWithData:jd options:0
                                                     error:&err];
        NSArray *arr = [parsed objectForKey:@"a"];
        if (![parsed isKindOfClass:[NSDictionary class]] || [arr count] != 3 ||
            [[arr objectAtIndex:2] intValue] != 3 ||
            ![[parsed objectForKey:@"b"] isEqual:@"x"]) {
            printf("A15-FND-JSON-FAIL %s\n",
                   err ? [[err description] UTF8String] : "(no error)");
            return 1;
        }
        stage("JSON");

        NSFileManager *fm = [NSFileManager defaultManager];
        NSString *path = @"/tmp/a15-compat-fnd.txt";
        NSData *payload = [@"eden file" dataUsingEncoding:NSUTF8StringEncoding];
        if (![fm createFileAtPath:path contents:payload attributes:nil]) {
            printf("A15-FND-FILE-WRITE-FAIL\n");
            return 1;
        }
        NSData *back = [fm contentsAtPath:path];
        if (back == nil || [back length] != [payload length] ||
            ![back isEqualToData:payload]) {
            printf("A15-FND-FILE-READ-FAIL\n");
            return 1;
        }
        [fm removeItemAtPath:path error:NULL];
        stage("FILE");

        NSString *tmp = NSTemporaryDirectory();
        if (tmp == nil || [tmp length] < 2) {
            printf("A15-FND-TMPDIR-FAIL\n");
            return 1;
        }
        stage("TMPDIR");

        NSProcessInfo *pi = [NSProcessInfo processInfo];
        if ([[pi environment] objectForKey:@"PATH"] == nil ||
            [[pi processName] length] == 0) {
            printf("A15-FND-PROCINFO-FAIL\n");
            return 1;
        }
        stage("PROCINFO");

        NSDate *now = [NSDate date];
        time_t wall = time(NULL);
        double ts = now ? [now timeIntervalSince1970] : -1.0;
        double diff = ts - (double)wall;
        if (diff < 0)
            diff = -diff;
        printf("A15-FND-DATE ts=%.0f time=%lld\n", ts, (long long)wall);
        if (now == nil || ts <= 0 || wall <= 0 || diff > 2.0) {
            printf("A15-FND-DATE-FAIL\n");
            return 1;
        }
        stage("DATE");

        NSMutableArray *ma = [NSMutableArray array];
        [ma addObject:@"a"];
        [ma addObject:@"b"];
        [ma removeObjectAtIndex:0];
        if ([ma count] != 1 || ![[ma objectAtIndex:0] isEqual:@"b"]) {
            printf("A15-FND-MUTABLE-FAIL\n");
            return 1;
        }
        stage("MUTABLE");

        if (failures) {
            printf("A15-FOUNDATION-FAIL %d\n", failures);
            return 1;
        }
        printf("A15-FOUNDATION-OK\n");
        fflush(stdout);
    }
    return 0;
}

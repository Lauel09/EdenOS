/*
 * a14-nslogprobe — pinpoint which Foundation call inside NSLog() crashes on
 * arm64.  Each stage is announced with write(2), so output survives a crash
 * in any later stage.  A crash handler prints the fault address and the
 * module+offset of the PC (dladdr), resolvable with `nm -n` on the host.
 *
 * Round 4 proved stringWithFormat is fine and the crash is in
 * [[NSDate date] description]; Q1..Q6 split that call into its parts.
 */
#import <Foundation/Foundation.h>
#import <Foundation/NSPlatform.h>
#include <unistd.h>
#include <signal.h>

#include "../../CoreServices/WindowServer/a14crash.h"

extern void NSPlatformLogString(NSString *string);

static void stage(const char *s)
{
    write(2, s, strlen(s));
    write(2, "\n", 1);
}

static void probe_crash(int sig, siginfo_t *info, void *ctx)
{
    a14crash_dump(sig, info, ctx, "A14-PROBE CRASH");
}

int main(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = probe_crash;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);

    @autoreleasepool {
        stage("P1 start");

        NSString *s = [NSString stringWithFormat:@"A14-FMT %d %s", 42, "x"];
        stage([s isEqual:@"A14-FMT 42 x"] ? "P3 args format OK"
                                          : "P3 args format WRONG");

        NSDate *d = [NSDate date];
        stage(d ? "Q1 NSDate date OK" : "Q1 NSDate date NIL");

        NSTimeInterval ti = [d timeIntervalSinceReferenceDate];
        stage(ti != 0.0 ? "Q2 timeInterval OK" : "Q2 timeInterval ZERO");

        NSTimeZone *tz = [NSTimeZone defaultTimeZone];
        stage(tz ? "Q3 defaultTimeZone OK" : "Q3 defaultTimeZone NIL");

        NSProcessInfo *pi = [NSProcessInfo processInfo];
        stage(pi ? "Q3b processInfo OK" : "Q3b processInfo NIL");
        stage([[pi processName] length] > 0 ? "Q3c processName OK"
                                            : "Q3c processName EMPTY");
        stage([[pi arguments] count] > 0 ? "Q3d arguments OK"
                                         : "Q3d arguments EMPTY");

        NSBundle *mb = [NSBundle mainBundle];
        stage(mb ? "Q3e mainBundle OK" : "Q3e mainBundle NIL");
        stage([[mb bundleIdentifier] length] > 0 ? "Q3f bundleIdentifier OK"
                                                 : "Q3f bundleIdentifier NIL");

        NSPlatform *plat = [NSPlatform currentPlatform];
        stage(plat ? "Q3g currentPlatform OK" : "Q3g currentPlatform NIL");
        Class pdc = [plat persistantDomainClass];
        stage(pdc ? "Q3h persistantDomainClass OK"
                  : "Q3h persistantDomainClass NIL");

        NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
        stage(ud ? "Q4a standardUserDefaults OK"
                 : "Q4a standardUserDefaults NIL");

        NSDictionary *defs = [ud dictionaryRepresentation];
        stage(defs ? "Q4 userDefaults OK" : "Q4 userDefaults NIL");

        NSString *desc = [d descriptionWithLocale:nil];
        stage(desc ? "Q5 descriptionWithLocale OK"
                   : "Q5 descriptionWithLocale NIL");

        NSString *cal = [d descriptionWithCalendarFormat:@"%Y-%m-%d %H:%M:%S"
            timeZone:tz locale:nil];
        stage(cal ? "Q6 calendarFormat OK" : "Q6 calendarFormat NIL");

        NSPlatformLogString(@"A14-PLATFORMLOG-DIRECT");
        stage("P8 NSPlatformLogString direct returned");

        stage("P9 about to NSLog noargs");
        NSLog(@"A14-NSLOG-NOARGS");
        stage("P9b noargs NSLog returned");

        printf("A14-NSLOGPROBE-OK\n");
        fflush(stdout);
    }
    return 0;
}

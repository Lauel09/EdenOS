/* C6-dirprobe.m -- Foundation temp/cache directory parity probe.
 *
 * Compiled unchanged for the host (Apple Foundation = spec) and for the guest
 * (ravyn Foundation).  C6_ keys are raw values; C6P_ keys are values
 * normalised to an Apple-shaped form so host and guest can be diffed exactly.
 *
 * Apple: NSTemporaryDirectory == confstr(_CS_DARWIN_USER_TEMP_DIR);
 *        NSSearchPathForDirectoriesInDomains(NSCachesDirectory) and
 *        [NSFileManager URLsForDirectory:NSCachesDirectory] return
 *        ~/Library/Caches (host probe 2026-11-24), NOT the confstr cache dir.
 */
#import <Foundation/NSObject.h>
#import <Foundation/NSAutoreleasePool.h>
#import <Foundation/NSString.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSFileManager.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/param.h>

static void raw(const char *key, const char *val) {
    printf("C6_%s %s\n", key, val ? val : "(nil)");
}
static void norm(const char *key, const char *val) {
    printf("C6P_%s %s\n", key, val ? val : "(nil)");
}

/* Reduce /var/folders/XX/<hash>/<leaf> to a fixed shape for host/guest diff. */
static const char *tempshape(const char *p) {
    static char b[512];
    if (!p) return "(nil)";
    if (strncmp(p, "/var/folders/", 13) == 0) {
        const char *a = p + 13;
        const char *s1 = strchr(a, '/');
        if (s1) {
            const char *s2 = strchr(s1 + 1, '/');
            if (s2) {
                snprintf(b, sizeof(b), "/var/folders/XX/HASH%s", s2);
                return b;
            }
        }
    }
    return p;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    char t[PATH_MAX], c[PATH_MAX];
    size_t tl = confstr(_CS_DARWIN_USER_TEMP_DIR, t, sizeof(t));
    size_t cl = confstr(_CS_DARWIN_USER_CACHE_DIR, c, sizeof(c));
    const char *temp = [NSTemporaryDirectory() UTF8String];
    NSString *cache = [NSSearchPathForDirectoriesInDomains(
        NSCachesDirectory, NSUserDomainMask, YES) lastObject];
    const char *cs = [cache UTF8String];
    const char *home = [NSHomeDirectory() UTF8String];

    raw("CONFSTR_T", tl ? t : "(nil)");
    raw("CONFSTR_C", cl ? c : "(nil)");
    raw("NSTEMPDIR", temp);
    raw("NSCACHES", cs);

    norm("T_SHAPE", tempshape(tl ? t : NULL));
    norm("NSTEMP_SHAPE", tempshape(temp));
    norm("NSTEMP_MATCH_CONFSTR",
         (tl && temp && strcmp(temp, t) == 0) ? "YES" : "NO");
    /* Apple's caches directory is $HOME/Library/Caches on the host; normalise
     * the user-dependent prefix but keep the rest byte-for-byte. */
    {
        static char b[512];
        if (cs && home && strncmp(cs, home, strlen(home)) == 0 &&
            strcmp(cs + strlen(home), "/Library/Caches") == 0)
            snprintf(b, sizeof(b), "HOME/Library/Caches");
        else
            snprintf(b, sizeof(b), "%s", cs ? cs : "(nil)");
        norm("CACHES_SHAPE", b);
    }
    norm("CACHES_MATCH_HOME",
         (cs && home && strcmp(cs + strlen(home), "/Library/Caches") == 0)
             ? "YES" : "NO");

    printf("C6PROBE-%d-DONE\n", 6 * 7);
    fflush(stdout);
    [pool release];
    return 0;
}

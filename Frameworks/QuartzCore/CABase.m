#import <Foundation/NSString.h>
#import <QuartzCore/CABase.h>
#include <mach/mach_time.h>
#include <pthread.h>

static double s_timebase_scale = 1e-9;
static pthread_once_t s_timebase_once = PTHREAD_ONCE_INIT;

static void initTimebaseScale(void) {
    struct mach_timebase_info timebase;
    kern_return_t error = mach_timebase_info(&timebase);

    if (error != KERN_SUCCESS || timebase.denom == 0) {
        NSLog(@"mach_timebase_info returned %d", error);
        s_timebase_scale = 1e-9;
        return;
    }

    s_timebase_scale = 1e-9 * ((double)timebase.numer / (double)timebase.denom);
}

CFTimeInterval CACurrentMediaTime(void) {
    pthread_once(&s_timebase_once, initTimebaseScale);
    uint64_t value = mach_absolute_time();

    return ((double)value) * s_timebase_scale;
}

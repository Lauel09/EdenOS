#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#import "probeutil.h"

static NSLock *gLock = nil;
static int gCounter = 0;
static dispatch_semaphore_t gSema = NULL;
static int gWorkerRan = 0;

@interface DiffWorker : NSObject
- (void)run:(id)ignored;
@end

@implementation DiffWorker
- (void)run:(id)ignored {
    @autoreleasepool {
        gWorkerRan = 1;
        dispatch_semaphore_signal(gSema);
    }
}
@end

int main(void) {
    @autoreleasepool {
        printf("main main=%d\n", [NSThread isMainThread]);
        [[NSThread currentThread] setName:@"diffcf-main"];
        printf("name %s\n", [[[NSThread currentThread] name] UTF8String]);
        [[[NSThread currentThread] threadDictionary] setObject:@"v" forKey:@"k"];
        printf("dict %s\n", [[[[NSThread currentThread] threadDictionary] objectForKey:@"k"] UTF8String]);

        gSema = dispatch_semaphore_create(0);
        [NSThread detachNewThreadSelector:@selector(run:) toTarget:[[DiffWorker alloc] init] withObject:nil];
        long w = dispatch_semaphore_wait(gSema, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC));
        printf("thread wait=%ld ran=%d multi=%d\n", w, gWorkerRan, [NSThread isMultiThreaded]);

        gLock = [[NSLock alloc] init];
        gCounter = 0;
        dispatch_apply(4, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^(size_t i) {
            for (int j = 0; j < 500; j++) {
                [gLock lock];
                gCounter++;
                [gLock unlock];
            }
        });
        printf("lock counter=%d\n", gCounter);

        dispatch_queue_t q = dispatch_queue_create("diffcf.serial", NULL);
        dispatch_queue_set_specific(q, "diffcf.key", "val", NULL);
        __block int syncValue = 0;
        dispatch_sync(q, ^{
            syncValue = 1;
            const char *spec = dispatch_queue_get_specific(q, "diffcf.key");
            printf("sync main=%d specific=%s\n", [NSThread isMainThread], spec ? spec : "-");
        });
        printf("sync value=%d label=%s\n", syncValue, dispatch_queue_get_label(q));

        __block int asyncValue = 0;
        dispatch_semaphore_t sema2 = dispatch_semaphore_create(0);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
            asyncValue = 7;
            dispatch_semaphore_signal(sema2);
        });
        long w2 = dispatch_semaphore_wait(sema2, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC));
        printf("async wait=%ld value=%d\n", w2, asyncValue);

        dispatch_group_t group = dispatch_group_create();
        dispatch_queue_t q2 = dispatch_queue_create("diffcf.group", NULL);
        __block int groupValue = 0;
        dispatch_group_async(group, q2, ^{ groupValue += 1; });
        dispatch_group_async(group, q2, ^{ groupValue += 1; });
        long gw = dispatch_group_wait(group, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC));
        printf("group wait=%ld value=%d\n", gw, groupValue);

        static dispatch_once_t once;
        __block int onceCount = 0;
        for (int i = 0; i < 3; i++)
            dispatch_once(&once, ^{ onceCount++; });
        printf("once %d\n", onceCount);

        __block long sum = 0;
        dispatch_apply(4, q2, ^(size_t i) { sum += (long)i; });
        printf("apply sum=%ld\n", sum);

        dispatch_release(q);
        dispatch_release(q2);
        dispatch_release(group);
        printf("end\n");
    }
    return 0;
}

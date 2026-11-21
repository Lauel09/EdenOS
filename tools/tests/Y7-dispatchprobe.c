/* Y7-dispatchprobe.c — libdispatch ordering/timing classes (item 3).
 * Only prints ordering guarantees that are deterministic on the host and in
 * the guest; absolute timings are allocator/scheduler specific and are not
 * compared (the gate compares the printed lines). */
#include <stdio.h>
#include <stdint.h>
#include <dispatch/dispatch.h>

int main(void)
{
    dispatch_queue_t q = dispatch_queue_create("y7.probe", DISPATCH_QUEUE_SERIAL);
    printf("queue nonnull=%d\n", q != NULL);

    /* dispatch_async: FIFO on a serial queue */
    for (int i = 0; i < 8; i++)
        dispatch_async(q, ^{ printf("async %d\n", i); });
    dispatch_sync(q, ^{ printf("async MARK\n"); });

    /* dispatch_group: notify runs after all group work drains */
    dispatch_group_t g = dispatch_group_create();
    for (int i = 0; i < 4; i++)
        dispatch_group_async(g, q, ^{ printf("group %d\n", i); });
    dispatch_group_notify(g, q, ^{ printf("group NOTIFY\n"); });
    dispatch_sync(q, ^{ printf("group MARK\n"); });

    /* dispatch_semaphore: cross-thread signal releases a waiter */
    dispatch_semaphore_t sem = dispatch_semaphore_create(0);
    dispatch_async(q, ^{ printf("sem SIGNAL\n"); dispatch_semaphore_signal(sem); });
    dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
    printf("sem WAIT-OK\n");

    /* dispatch_after: a delayed block runs after the synchronous marker */
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(500 * NSEC_PER_MSEC)),
                   q, ^{ printf("after FIRED\n"); });
    dispatch_sync(q, ^{ printf("after MARK\n"); });

    /* dispatch_source timer: fires (bounded wait), then is cancelled */
    dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,
        0, 0, dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0));
    printf("timer nonnull=%d\n", t != NULL);
    dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(50 * NSEC_PER_MSEC)),
                              (uint64_t)(50 * NSEC_PER_MSEC), 0);
    __block int fired = 0;
    dispatch_source_set_event_handler(t, ^{
        if (++fired == 1) printf("timer FIRED\n");
        dispatch_source_cancel(t);
    });
    dispatch_resume(t);
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2 * NSEC_PER_SEC)),
                   q, ^{ dispatch_semaphore_signal(done); });
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);

    printf("Y7_DISPATCHPROBE_DONE\n");
    return 0;
}

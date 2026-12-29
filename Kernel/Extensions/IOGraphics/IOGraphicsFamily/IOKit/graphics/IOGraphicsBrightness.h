/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Kernel-side interface for brightness key and ACPI notification handling.
 * It changes the same IODisplay brightness parameter that user space uses
 * through IODisplaySetFloatParameter(kIODisplayBrightnessKey).
 */

#ifndef _IOKIT_IOGRAPHICSBRIGHTNESS_H
#define _IOKIT_IOGRAPHICSBRIGHTNESS_H

#include <stdint.h>

enum {
    kIODisplayBrightnessActionStepDown = -1,
    kIODisplayBrightnessActionStepUp = 1,
    kIODisplayBrightnessActionSetMinimum = 2,
    kIODisplayBrightnessActionSetMaximum = 3,
    kIODisplayBrightnessActionCycle = 4,
};

/*
 * The single copy of the 16-step brightness curve shared by the IODisplay
 * action and the host test.  Values are on the parameter's own min..max range.
 */
static inline int32_t IODisplayBrightnessStepValue(int32_t value, int32_t min, int32_t max,
                                                    int direction, int wrap)
{
    const int32_t last = 15;
    int64_t range = (int64_t)max - (int64_t)min;
    int64_t step;

    if (range <= 0)
        return value;
    if (value < min)
        value = min;
    if (value > max)
        value = max;
    step = ((int64_t)(value - min) * last + (range / 2)) / range;
    if (step < 0)
        step = 0;
    if (step > last)
        step = last;
    if (direction > 0) {
        if (step < last)
            step++;
        else if (wrap)
            step = 0;
    } else if (direction < 0) {
        if (step > 0)
            step--;
        else if (wrap)
            step = last;
    }
    return (int32_t)((int64_t)min + (step * range + (last / 2)) / last);
}

/*
 * Single FIFO for brightness actions from HID keys and ACPI notifications.
 * The IODisplay code owns the lock and worker; this struct is plain data so
 * the host test can exercise queue order and wrap-around directly.
 */
enum { kIODisplayBrightnessQueueCapacity = 128 };

typedef struct {
    int32_t actions[kIODisplayBrightnessQueueCapacity];
    unsigned int head;
    unsigned int tail;
    unsigned int count;
} IODisplayBrightnessQueue;

static inline void IODisplayBrightnessQueueInit(IODisplayBrightnessQueue *queue)
{
    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
}

static inline int IODisplayBrightnessQueuePush(IODisplayBrightnessQueue *queue, int32_t action)
{
    if (queue->count >= kIODisplayBrightnessQueueCapacity)
        return 0;
    queue->actions[queue->tail] = action;
    queue->tail = (queue->tail + 1) % kIODisplayBrightnessQueueCapacity;
    queue->count++;
    return 1;
}

static inline int IODisplayBrightnessQueuePop(IODisplayBrightnessQueue *queue, int32_t *action)
{
    if (queue->count == 0)
        return 0;
    *action = queue->actions[queue->head];
    queue->head = (queue->head + 1) % kIODisplayBrightnessQueueCapacity;
    queue->count--;
    return 1;
}

#ifdef __cplusplus
extern "C" {
#endif

/* Producer side used by HID keys and ACPI notifications; never blocks on display locks. */
int IODisplayEnqueueBrightnessAction(int32_t action);
int32_t IODisplayPerformBrightnessAction(int32_t action);
int IODisplayBrightnessSupported(void);

#ifdef __cplusplus
}
#endif

#endif /* _IOKIT_IOGRAPHICSBRIGHTNESS_H */

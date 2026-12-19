// SPDX-License-Identifier: MPL-2.0
// C shims for dual-arch Darwin Dispatch Swift overlay (arm64 + x86_64).

#include <dispatch/dispatch.h>
#include <stdint.h>

char _swift_FORCE_LOAD_$_swiftDispatch = 0;

dispatch_queue_t _eden_dispatch_get_main_queue(void) {
    return dispatch_get_main_queue();
}

dispatch_queue_attr_t _eden_dispatch_queue_attr_make(int concurrent,
                                                     int initially_inactive,
                                                     unsigned long autorelease_freq,
                                                     unsigned int qos_class,
                                                     int relative_priority) {
    dispatch_queue_attr_t attr = concurrent ? DISPATCH_QUEUE_CONCURRENT : DISPATCH_QUEUE_SERIAL;
    if (initially_inactive) {
        attr = dispatch_queue_attr_make_initially_inactive(attr);
    }
    if (autorelease_freq != DISPATCH_AUTORELEASE_FREQUENCY_INHERIT) {
        attr = dispatch_queue_attr_make_with_autorelease_frequency(
            attr, (dispatch_autorelease_frequency_t)autorelease_freq);
    }
    if (qos_class != QOS_CLASS_UNSPECIFIED) {
        attr = dispatch_queue_attr_make_with_qos_class(
            attr, (dispatch_qos_class_t)qos_class, relative_priority);
    }
    return attr;
}

void _eden_dispatch_sync_f_helper(dispatch_queue_t queue,
                                  void *context,
                                  void (*work)(void *)) {
    dispatch_sync_f(queue, context, work);
}

void _eden_dispatch_barrier_sync_f_helper(dispatch_queue_t queue,
                                          void *context,
                                          void (*work)(void *)) {
    dispatch_barrier_sync_f(queue, context, work);
}

// SPDX-License-Identifier: MPL-2.0
// C shims for dual-arch Darwin Dispatch Swift overlay (arm64 + x86_64).

#include <dispatch/dispatch.h>
#include <stdint.h>
#include <string.h>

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

dispatch_data_t _eden_dispatch_data_empty(void) {
    return dispatch_data_empty;
}

dispatch_data_t _eden_dispatch_data_create_copy(const void *buffer, size_t size) {
    if (!buffer || size == 0) {
        return dispatch_data_empty;
    }
    return dispatch_data_create(buffer, size, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
}

dispatch_data_t _eden_dispatch_data_create_nocopy(const void *buffer,
                                                  size_t size,
                                                  int deallocator_kind,
                                                  dispatch_queue_t queue,
                                                  dispatch_block_t custom_block) {
    if (!buffer || size == 0) {
        return dispatch_data_empty;
    }
    dispatch_block_t destructor = DISPATCH_DATA_DESTRUCTOR_FREE;
    if (deallocator_kind == 1) {
        destructor = DISPATCH_DATA_DESTRUCTOR_MUNMAP;
    } else if (deallocator_kind == 2) {
        destructor = custom_block;
    }
    return dispatch_data_create(buffer, size, queue, destructor);
}

uint8_t _eden_dispatch_data_copy_byte(dispatch_data_t data, size_t index) {
    size_t offset = 0;
    dispatch_data_t region = dispatch_data_copy_region(data, index, &offset);
    const void *buf = NULL;
    size_t size = 0;
    dispatch_data_t mapped = dispatch_data_create_map(region, &buf, &size);
    uint8_t byte = 0;
    if (buf && index >= offset && (index - offset) < size) {
        byte = ((const uint8_t *)buf)[index - offset];
    }
    dispatch_release(mapped);
    dispatch_release(region);
    return byte;
}

void _eden_dispatch_assert_queue(dispatch_queue_t queue) {
    dispatch_assert_queue(queue);
}

void _eden_dispatch_assert_queue_barrier(dispatch_queue_t queue) {
    dispatch_assert_queue_barrier(queue);
}

void _eden_dispatch_assert_queue_not(dispatch_queue_t queue) {
    dispatch_assert_queue_not(queue);
}

dispatch_source_t _eden_dispatch_source_create(int kind,
                                               uintptr_t handle,
                                               uintptr_t mask,
                                               dispatch_queue_t queue) {
    dispatch_source_type_t type = DISPATCH_SOURCE_TYPE_TIMER;
    switch (kind) {
    case 0:
        type = DISPATCH_SOURCE_TYPE_TIMER;
        break;
    case 1:
        type = DISPATCH_SOURCE_TYPE_READ;
        break;
    case 2:
        type = DISPATCH_SOURCE_TYPE_WRITE;
        break;
    case 3:
        type = DISPATCH_SOURCE_TYPE_SIGNAL;
        break;
    case 4:
        type = DISPATCH_SOURCE_TYPE_PROC;
        break;
    case 5:
        type = DISPATCH_SOURCE_TYPE_DATA_ADD;
        break;
    case 6:
        type = DISPATCH_SOURCE_TYPE_DATA_OR;
        break;
    case 7:
        type = DISPATCH_SOURCE_TYPE_DATA_REPLACE;
        break;
    case 8:
        type = DISPATCH_SOURCE_TYPE_VNODE;
        break;
    case 9:
        type = DISPATCH_SOURCE_TYPE_MEMORYPRESSURE;
        break;
    case 10:
        type = DISPATCH_SOURCE_TYPE_MACH_SEND;
        break;
    case 11:
        type = DISPATCH_SOURCE_TYPE_MACH_RECV;
        break;
    default:
        return NULL;
    }
    return dispatch_source_create(type, handle, mask, queue);
}

void _eden_dispatch_source_activate(dispatch_source_t source) {
    dispatch_activate(source);
}

void _eden_dispatch_source_resume(dispatch_source_t source) {
    dispatch_resume(source);
}

void _eden_dispatch_source_suspend(dispatch_source_t source) {
    dispatch_suspend(source);
}

void _eden_dispatch_source_set_event_handler(dispatch_source_t source, dispatch_block_t handler) {
    dispatch_source_set_event_handler(source, handler);
}

void _eden_dispatch_source_set_cancel_handler(dispatch_source_t source, dispatch_block_t handler) {
    dispatch_source_set_cancel_handler(source, handler);
}

void _eden_dispatch_source_set_registration_handler(dispatch_source_t source,
                                                    dispatch_block_t handler) {
    dispatch_source_set_registration_handler(source, handler);
}

void _eden_dispatch_source_cancel(dispatch_source_t source) {
    dispatch_source_cancel(source);
}

long _eden_dispatch_source_testcancel(dispatch_source_t source) {
    return dispatch_source_testcancel(source);
}

uintptr_t _eden_dispatch_source_get_handle(dispatch_source_t source) {
    return dispatch_source_get_handle(source);
}

uintptr_t _eden_dispatch_source_get_mask(dispatch_source_t source) {
    return dispatch_source_get_mask(source);
}

uintptr_t _eden_dispatch_source_get_data(dispatch_source_t source) {
    return dispatch_source_get_data(source);
}

void _eden_dispatch_source_merge_data(dispatch_source_t source, uintptr_t value) {
    dispatch_source_merge_data(source, value);
}

void _eden_dispatch_source_set_timer(dispatch_source_t source,
                                     dispatch_time_t start,
                                     uint64_t interval,
                                     uint64_t leeway) {
    dispatch_source_set_timer(source, start, interval, leeway);
}

#include <mach/mach_time.h>

static mach_timebase_info_data_t _eden_get_timebase(void) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) {
        mach_timebase_info(&tb);
        if (tb.denom == 0) {
            tb.numer = 1;
            tb.denom = 1;
        }
    }
    return tb;
}

uint64_t _eden_dispatch_nsec_to_mach(uint64_t ns) {
    if (ns == UINT64_MAX) {
        return UINT64_MAX;
    }
    mach_timebase_info_data_t tb = _eden_get_timebase();
    if (tb.numer == tb.denom) {
        return ns;
    }
    __uint128_t v = ((__uint128_t)ns * (__uint128_t)tb.denom) / (__uint128_t)tb.numer;
    return v > UINT64_MAX ? UINT64_MAX : (uint64_t)v;
}

uint64_t _eden_dispatch_mach_to_nsec(uint64_t ticks) {
    if (ticks == UINT64_MAX) {
        return UINT64_MAX;
    }
    mach_timebase_info_data_t tb = _eden_get_timebase();
    if (tb.numer == tb.denom) {
        return ticks;
    }
    __uint128_t v = ((__uint128_t)ticks * (__uint128_t)tb.numer) / (__uint128_t)tb.denom;
    return v > UINT64_MAX ? UINT64_MAX : (uint64_t)v;
}

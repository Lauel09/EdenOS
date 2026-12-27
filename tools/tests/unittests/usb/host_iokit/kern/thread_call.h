// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_KERN_THREAD_CALL_H
#define _HOST_KERN_THREAD_CALL_H
#include <IOKit/IOTypes.h>
typedef void *thread_call_t;
typedef void *thread_call_param_t;
typedef void (*thread_call_func_t)(thread_call_param_t param0, thread_call_param_t param1);
static inline thread_call_t thread_call_allocate(thread_call_func_t f, thread_call_param_t p) {
    (void)f;
    (void)p;
    return NULL;
}
static inline bool thread_call_free(thread_call_t c) {
    (void)c;
    return true;
}
static inline bool thread_call_enter(thread_call_t c) {
    (void)c;
    return false;
}
static inline bool thread_call_cancel(thread_call_t c) {
    (void)c;
    return false;
}
#endif

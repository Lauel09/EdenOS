// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_KERN_THREAD_H
#define _HOST_KERN_THREAD_H
#include <IOKit/IOLocks.h>

typedef void *thread_t;
#define THREAD_NULL ((thread_t)0)
typedef void (*thread_continue_t)(void *parameter, wait_result_t wait_result);

#ifdef __cplusplus
extern "C" {
#endif
kern_return_t kernel_thread_start(thread_continue_t continuation, void *parameter,
                                  thread_t *new_thread);
void thread_deallocate(thread_t thread);
thread_t current_thread(void);
kern_return_t thread_terminate(thread_t thread);
#ifdef __cplusplus
}
#endif
#endif

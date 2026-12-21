// SPDX-License-Identifier: MPL-2.0
// PrivateFrameworks/ktrace/ktrace/session.h
// EdenOS clean-room ktrace.framework public C/Blocks API over XNU KERN_KDEBUG.

#ifndef _KTRACE_SESSION_H_
#define _KTRACE_SESSION_H_

#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/cdefs.h>
#include <sys/time.h>
#include <sys/kdebug.h>
#include <dispatch/dispatch.h>

__BEGIN_DECLS

struct trace_point {
    uint64_t timestamp;
    uint64_t arg1;
    uint64_t arg2;
    uint64_t arg3;
    uint64_t arg4;
    uint64_t arg5;
    uint64_t threadid;
    uint32_t debugid;
    uint32_t cpuid;
    struct timeval walltime;
    const char *command;
    const char *debugname;
};

typedef struct trace_point *ktrace_event_t;
typedef struct ktrace_session *ktrace_session_t;

#define KTRACE_FEATURE_DISABLED 0
#define KTRACE_FEATURE_ENABLED  1
#define KTRACE_FEATURE_LAZY     2

ktrace_session_t ktrace_session_create(void);
void ktrace_session_destroy(ktrace_session_t s);

int ktrace_start(ktrace_session_t s, dispatch_queue_t queue);
int ktrace_end(ktrace_session_t s, int mode);

int ktrace_events_range(ktrace_session_t s, uint32_t start_id, uint32_t end_id,
                        void (^callback)(ktrace_event_t));
int ktrace_events_single(ktrace_session_t s, uint32_t eventid,
                         void (^callback)(ktrace_event_t));
int ktrace_events_all(ktrace_session_t s, void (^callback)(ktrace_event_t));

int ktrace_filter_pid(ktrace_session_t s, pid_t pid);
int ktrace_filter_process(ktrace_session_t s, const char *name);
int ktrace_exclude_pid(ktrace_session_t s, pid_t pid);
int ktrace_exclude_process(ktrace_session_t s, const char *name);

int ktrace_set_file(ktrace_session_t s, const char *name);
int ktrace_set_completion_handler(ktrace_session_t s, void (^handler)(void));
int ktrace_set_dropped_events_handler(ktrace_session_t s, void (^handler)(void));
int ktrace_convert_timestamp_to_nanoseconds(ktrace_session_t s, uint64_t mach_time,
                                            uint64_t *nanoseconds);
int ktrace_ignore_process_filter_for_event(ktrace_session_t s, uint32_t eventid);

void ktrace_set_signal_handler(ktrace_session_t s);
void ktrace_set_default_event_names_enabled(ktrace_session_t s, int mode);
void ktrace_set_execnames_enabled(ktrace_session_t s, int mode);
void ktrace_set_uuid_map_enabled(ktrace_session_t s, int mode);
void ktrace_set_vnode_paths_enabled(ktrace_session_t s, int mode);

const char *ktrace_get_execname_for_thread(ktrace_session_t s, uint64_t threadid);
pid_t ktrace_get_pid_for_thread(ktrace_session_t s, uint64_t threadid);
const char *ktrace_get_path_for_vp(ktrace_session_t s, uint64_t vp);

const char *ktrace_lookup_event_name(ktrace_session_t s, uint32_t debugid);

#define ktrace_events_subclass(s, dbg_class, dbg_subclass, block) \
    ktrace_events_range((s), \
        (((uint32_t)(dbg_class) << KDBG_CLASS_OFFSET) | ((uint32_t)(dbg_subclass) << KDBG_SUBCLASS_OFFSET)), \
        (((uint32_t)(dbg_class) << KDBG_CLASS_OFFSET) | (((uint32_t)(dbg_subclass) + 1U) << KDBG_SUBCLASS_OFFSET)), \
        (block))

__END_DECLS

#endif /* _KTRACE_SESSION_H_ */

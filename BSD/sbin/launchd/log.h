#ifndef __LAUNCHD_LOG_H__
#define __LAUNCHD_LOG_H__

#include <mach/mach.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/queue.h>
#include <sys/fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <syslog.h>

extern const char *launchd_username;
extern const char *launchd_label;
extern mach_port_t launchd_drain_reply_port;
extern bool launchd_var_available;
extern int64_t launchd_system_start;

struct launchd_syslog_attr {
	const char *from_name;
	const char *about_name;
	const char *session_name;
	int priority;
	uid_t from_uid;
	pid_t from_pid;
	pid_t about_pid;
};

/* These constants must not have the high bit set so we can safely mask them
 * mask them with LOG_CONSOLE.
 */
#define LOG_PERF 0x5252615d
#define LOG_APPLEONLY 0x4141504c
/* Our FreeBSD-derived <sys/syslog.h> defines LOG_CONSOLE as the openlog()
 * option 0x02 (LOG_CONS is its alias).  launchd uses LOG_CONSOLE as a
 * priority flag, as Apple's does: with 0x02, launchd_vsyslog() echoed DEBUG,
 * INFO, ERR and CRIT to the console and cleared bit 1 of every priority
 * (DEBUG became NOTICE, ERR became ALERT).  Keep the openlog() option as
 * LOG_CONS.
 */
#undef LOG_CONSOLE
#undef LOG_CONS
#define LOG_CONS 0x02
#define LOG_CONSOLE (1 << 31)
__attribute__((visibility("default")))
__attribute__((used))
extern bool
_launchd_os_redirect(const char *message);

int
runtime_setlogmask(int maskpri);

void
launchd_closelog(void);

__attribute__((format(printf, 2, 3)))
void
launchd_syslog(int pri, const char *message, ...);

__attribute__((format(printf, 2, 0)))
void
launchd_vsyslog(struct launchd_syslog_attr *attr, const char *message, va_list args);

void
launchd_log_push(void);

kern_return_t
launchd_log_forward(uid_t forward_uid, gid_t forward_gid, vm_offset_t inval, mach_msg_type_number_t invalCnt);

kern_return_t
launchd_log_drain(mach_port_t srp, vm_offset_t *outval, mach_msg_type_number_t *outvalCnt);

#endif /* __LAUNCHD_LOG_H__ */

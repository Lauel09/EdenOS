/*
 * notify_probes.h — the DTrace provider in notify_probes.d with every probe
 * disabled (the form `dtrace -h` gives when DTrace is unavailable).  Probes
 * must not become calls: an earlier -DNOTIFY_CHECK=notify_check made
 * NOTIFY_CHECK(token, *check) call notify_check() recursively with the check
 * value as the pointer, and NOTIFY_POST(name) posted twice.
 */
#ifndef _NOTIFY_PROBES_H
#define _NOTIFY_PROBES_H

#define NOTIFY_REGISTER_MACH_PORT(arg0, arg1, arg2, arg3)	do { } while (0)
#define NOTIFY_REGISTER_MACH_PORT_ENABLED()			(0)
#define NOTIFY_POST(arg0)					do { } while (0)
#define NOTIFY_POST_ENABLED()					(0)
#define NOTIFY_CHECK(arg0, arg1)				do { } while (0)
#define NOTIFY_CHECK_ENABLED()					(0)
#define NOTIFY_DELIVER_START(arg0)				do { } while (0)
#define NOTIFY_DELIVER_START_ENABLED()				(0)
#define NOTIFY_DELIVER_END(arg0)				do { } while (0)
#define NOTIFY_DELIVER_END_ENABLED()				(0)

#endif /* _NOTIFY_PROBES_H */

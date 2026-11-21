/*
 * Z5 os_log probe.  Calls the public <os/log.h> Mach-O entry points the same
 * way an unmodified Mac binary does, so the guest's libsystem_trace ABI and
 * the read path can be compared with the host.  The ravyn SDK's os/log.h is
 * a declaration-only stub (no os_log() macros and no os_log_t typedef), so the
 * Apple ABI is declared here exactly as in the host SDK (SDK: os/log.h:436-475).
 *
 * Stage prints isolate any ravyn libsystem_trace defect to one call.
 *
 * Apple: usr/include/os/log.h (SDK), os_log(3).
 */
#include <stdint.h>
#include <stdio.h>

typedef struct os_log_s *os_log_t;
typedef enum {
	OS_LOG_TYPE_DEFAULT = 0x00,
	OS_LOG_TYPE_ERROR   = 0x03
} os_log_type_t;

extern os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_impl(void *dso, os_log_t log, os_log_type_t type,
    const char *format, uint8_t *buf, uint32_t size);
extern void _os_log_error_impl(void *dso, os_log_t log, os_log_type_t type,
    const char *format, uint8_t *buf, uint32_t size);

#define STAGE(n) do { printf("Z5STAGE-%d\n", (n)); fflush(stdout); } while (0)

int
main(void)
{
	STAGE(1);
	os_log_t log = os_log_create("org.ravyn.z5", "probe");
	printf("Z5OSLOG-CREATE=%p\n", (void *)log);
	fflush(stdout);
	if (!log)
		return 1;
	STAGE(2);
	_os_log_impl(0, log, OS_LOG_TYPE_DEFAULT,
	    "Z5OSLOGPROBE42 value=42", 0, 0);
	STAGE(3);
	_os_log_error_impl(0, log, OS_LOG_TYPE_ERROR,
	    "Z5OSLOGERR43 value=43", 0, 0);
	STAGE(4);
	printf("Z5OSLOGRC=0\n");
	return 0;
}

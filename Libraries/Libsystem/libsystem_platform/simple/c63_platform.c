/* SPDX-License-Identifier: MPL-2.0 */
// C63: libsystem_platform residual exports. Clean-room from SDK headers
// (os/security_config.h, timingsafe.h) and host probes
// (tools/tests/C63-probe.c goldens). Additive file.
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <sys/types.h>

extern void __eden_unimpl_report(const char *lib, const char *sym);
#define UNIMPL_ONCE(sym) do { static int done; \
	if (!done) { done = 1; __eden_unimpl_report("libsystem_platform", sym); } } while (0)

/* --- os_security_config (SDK: os/security_config.h) --- */
uint64_t os_security_config_get(void);
int os_security_config_get_for_proc(pid_t pid, uint64_t *config);
int os_security_config_get_for_task(task_t task, uint64_t *config);

uint64_t
os_security_config_get(void)
{
	// Eden has no hardened-heap/TPRO/MTE security config: 0 (NONE),
	// matching the customer-macOS host probe.
	return 0;
}

int
os_security_config_get_for_proc(pid_t pid, uint64_t *config)
{
	if (!config)
		return -1;
	*config = 0;
	if (pid == getpid())
		return 0;
	if (pid <= 0 || kill(pid, 0) != 0)
		return -1;
	return 0;
}

int
os_security_config_get_for_task(task_t task, uint64_t *config)
{
	mach_port_type_t type = 0;

	if (!config)
		return -1;
	*config = 0;
	if (task == MACH_PORT_NULL)
		return -1;
	if (task == mach_task_self())
		return 0;
	if (mach_port_type(mach_task_self(), task, &type) == KERN_SUCCESS)
		return 0;
	return -1;
}

/* --- timingsafe (SDK: timingsafe.h); host token is 0 (no features) --- */
uint64_t timingsafe_enable_if_supported(void);
void timingsafe_restore_if_supported(uint64_t token);

uint64_t
timingsafe_enable_if_supported(void)
{
	return 0;
}

void
timingsafe_restore_if_supported(uint64_t token __attribute__((unused)))
{
}

/* --- os_log_simple helpers --- */
uint64_t os_log_simple_now(void);
int os_log_simple_type_from_asl(int level);

uint64_t
os_log_simple_now(void)
{
	static mach_timebase_info_data_t tb;
	static int have_tb;

	if (!have_tb) {
		if (mach_timebase_info(&tb) == KERN_SUCCESS && tb.denom)
			have_tb = 1;
	}
	if (have_tb)
		return mach_absolute_time() * tb.numer / tb.denom;
	return mach_absolute_time();
}

int
os_log_simple_type_from_asl(int level)
{
	// Host probe: ASL err(<=3)->ERROR(16), warning/notice(4-5)->DEFAULT(0),
	// info(6)->INFO(1), debug(>=7)->DEBUG(2).
	if (level <= 3)
		return 16;
	if (level <= 5)
		return 0;
	if (level == 6)
		return 1;
	return 2;
}

/* --- simple ASL / os_log_simple --- */
#include <_simple.h>
extern void _simple_asl_init(const char *envp[], const void *vars);
void _simple_asl_log_prog(int level, const char *facility,
    const char *message, const char *prog);
void _simple_asl_send(_SIMPLE_STRING b);

int _simple_asl_get_fd(void);

void
_os_log_simple_reinit_4launchd(void)
{
	_simple_asl_init(NULL, NULL);
}

void
_os_log_simple(void *dso __attribute__((unused)), void *log __attribute__((unused)),
    int type, const char *message)
{
	int level;

	if (!message)
		return;
	switch (type) {
	case 16: case 17: level = 3; break;	// ERROR/FAULT -> ASL err
	case 1: level = 6; break;		// INFO
	case 2: level = 7; break;		// DEBUG
	default: level = 5; break;		// DEFAULT -> notice
	}
	_simple_asl_log_prog(level, "os_log_simple", message, NULL);
}

void
_os_log_simple_send(_SIMPLE_STRING b)
{
	if (b)
		_simple_asl_send(b);
}

void
_os_log_simple_shim(void *dso, void *log, int type, const char *message)
{
	UNIMPL_ONCE("_os_log_simple_shim");
	_os_log_simple(dso, log, type, message);
}

void *
__os_log_simple_offset(void *dso __attribute__((unused)))
{
	UNIMPL_ONCE("__os_log_simple_offset");
	return NULL;
}

int
_platform_memcmp_zero_aligned8(const void *a, const void *b, size_t n)
{
	// Host fn is a page-optimised memcmp variant (crashes in-probe for
	// ordinary buffers); memcmp gives identical comparison semantics.
	return memcmp(a, b, n);
}

// _os_log_simple_parse* family: INFO_NEEDED (host-probed shapes all
// fault; signature unconfirmed, see Docs/compat/C63.md). Return EINVAL
// without touching caller buffers, logged once per site.
#define PARSEFN(name) \
	int name(const char *s __attribute__((unused)), \
	    char *o __attribute__((unused)), size_t n __attribute__((unused))) \
	{ \
		UNIMPL_ONCE(#name); \
		return 22; /* EINVAL */ \
	}
PARSEFN(_os_log_simple_parse)
PARSEFN(_os_log_simple_parse_identifiers)
PARSEFN(_os_log_simple_parse_message)
PARSEFN(_os_log_simple_parse_subsystem)
PARSEFN(_os_log_simple_parse_timestamp)
PARSEFN(_os_log_simple_parse_type)

/* --- swift APT hooks: no-op, logged once (INFO_NEEDED: exact task ABI) --- */
void os_apt_msg_async_task_running_4swift(void *task);
void os_apt_msg_async_task_waiting_on_4swift(void *task, void *on);

void
os_apt_msg_async_task_running_4swift(void *task __attribute__((unused)))
{
	UNIMPL_ONCE("os_apt_msg_async_task_running_4swift");
}

void
os_apt_msg_async_task_waiting_on_4swift(void *task __attribute__((unused)),
    void *on __attribute__((unused)))
{
	UNIMPL_ONCE("os_apt_msg_async_task_waiting_on_4swift");
}

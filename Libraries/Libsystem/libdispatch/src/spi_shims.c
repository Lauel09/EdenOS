// SPDX-License-Identifier: MPL-2.0
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <pthread.h>
#include <mach/mach.h>
#include <dispatch/dispatch.h>
#include "eden_unimpl.h"

__attribute__((visibility("default"))) void *
os_eventlink_create(void)
{
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_create);
	errno = ENOSYS;
	return NULL;
}

__attribute__((visibility("default"))) void *
os_eventlink_create_with_port(mach_port_t port)
{
	(void)port;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_create_with_port);
	errno = ENOSYS;
	return NULL;
}

__attribute__((visibility("default"))) void *
os_eventlink_create_remote_with_eventlink(void *eventlink, mach_port_t *port_out)
{
	(void)eventlink; (void)port_out;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_create_remote_with_eventlink);
	errno = ENOSYS;
	return NULL;
}

__attribute__((visibility("default"))) void
os_eventlink_activate(void *eventlink)
{
	(void)eventlink;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_activate);
}

__attribute__((visibility("default"))) int
os_eventlink_cancel(void *eventlink)
{
	(void)eventlink;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_cancel);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_associate(void *eventlink, void *object)
{
	(void)eventlink; (void)object;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_associate);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_disassociate(void *eventlink, void *object)
{
	(void)eventlink; (void)object;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_disassociate);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_extract_remote_port(void *eventlink, mach_port_t *port_out)
{
	(void)eventlink; (void)port_out;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_extract_remote_port);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_signal(void *eventlink)
{
	(void)eventlink;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_signal);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_signal_and_wait(void *eventlink, void *other)
{
	(void)eventlink; (void)other;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_signal_and_wait);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_signal_and_wait_until(void *eventlink, void *other, uint64_t deadline)
{
	(void)eventlink; (void)other; (void)deadline;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_signal_and_wait_until);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_wait(void *eventlink)
{
	(void)eventlink;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_wait);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
os_eventlink_wait_until(void *eventlink, uint64_t deadline)
{
	(void)eventlink; (void)deadline;
	EDEN_UNIMPL_LOG("libdispatch", os_eventlink_wait_until);
	return ENOSYS;
}

__attribute__((visibility("default"))) void *
voucher_activity_create_with_data_2(void *arg1, void *arg2, void *arg3)
{
	(void)arg1; (void)arg2; (void)arg3;
	EDEN_UNIMPL_LOG("libdispatch", voucher_activity_create_with_data_2);
	return NULL;
}

__attribute__((visibility("default"))) void *
voucher_activity_get_logging_preferences_with_port(mach_port_t port)
{
	(void)port;
	EDEN_UNIMPL_LOG("libdispatch", voucher_activity_get_logging_preferences_with_port);
	return NULL;
}

__attribute__((visibility("default"))) void *
voucher_copy_with_persona_mach_voucher_and_error(void *arg1, void *arg2, void *arg3)
{
	(void)arg1; (void)arg2; (void)arg3;
	EDEN_UNIMPL_LOG("libdispatch", voucher_copy_with_persona_mach_voucher_and_error);
	return NULL;
}

__attribute__((visibility("default"))) int
voucher_process_can_use_arbitrary_personas(void)
{
	EDEN_UNIMPL_LOG("libdispatch", voucher_process_can_use_arbitrary_personas);
	return 0;
}

__attribute__((visibility("default"))) int
dispatch_mach_can_handoff_4libxpc(void)
{
	return 0;
}

__attribute__((visibility("default"))) uint64_t
dispatch_mach_msg_get_filter_policy_id(void *msg)
{
	(void)msg;
	return 0;
}

__attribute__((visibility("default"))) int
dispatch_mach_notify_no_senders(mach_port_t port, uint32_t mscnt)
{
	(void)port; (void)mscnt;
	return 0;
}

__attribute__((visibility("default"))) int
dispatch_allow_send_signals(int preserve_signum)
{
	(void)preserve_signum;
	EDEN_UNIMPL_LOG("libdispatch", dispatch_allow_send_signals);
	return 0;
}

static __thread unsigned dispatch_tls_qos_override;

__attribute__((visibility("default"))) unsigned
dispatch_thread_override_self(unsigned qos)
{
	unsigned prev = dispatch_tls_qos_override;

	dispatch_tls_qos_override = qos;
	return prev;
}

__attribute__((visibility("default"))) unsigned
dispatch_thread_get_current_override_qos_floor(void)
{
	return dispatch_tls_qos_override;
}

__attribute__((visibility("default"))) uint64_t
dispatch_lock_override_start_with_debounce(uint64_t a, uint64_t b)
{
	(void)a; (void)b;
	EDEN_UNIMPL_LOG("libdispatch", dispatch_lock_override_start_with_debounce);
	return 0;
}

__attribute__((visibility("default"))) void
dispatch_lock_override_end(uint64_t token)
{
	(void)token;
	EDEN_UNIMPL_LOG("libdispatch", dispatch_lock_override_end);
}

__attribute__((visibility("default"))) uint64_t
dispatch_queue_get_threadid_4wdt(dispatch_queue_t queue)
{
	(void)queue;
	return (uint64_t)(uintptr_t)pthread_self();
}

__attribute__((visibility("default"))) int
dispatch_workloop_set_os_workgroup(void *workloop, void *workgroup)
{
	(void)workloop; (void)workgroup;
	EDEN_UNIMPL_LOG("libdispatch", dispatch_workloop_set_os_workgroup);
	return 0;
}

__attribute__((visibility("default"))) int
dispatch_workloop_set_uses_bound_thread(void *workloop, int uses_bound_thread)
{
	(void)workloop; (void)uses_bound_thread;
	EDEN_UNIMPL_LOG("libdispatch", dispatch_workloop_set_uses_bound_thread);
	return 0;
}

__attribute__((visibility("default"))) int
dispatch_async_swift_job(void *job, uint64_t flags)
{
	(void)job; (void)flags;
	EDEN_UNIMPL_LOG("libdispatch", dispatch_async_swift_job);
	return ENOSYS;
}

__attribute__((visibility("default"))) int
dispatch_swift_job_should_yield(void *job)
{
	(void)job;
	return 0;
}

__attribute__((visibility("default"))) void
dispatch_verify_current_queue_4swiftonly(dispatch_queue_t queue)
{
	(void)queue;
}

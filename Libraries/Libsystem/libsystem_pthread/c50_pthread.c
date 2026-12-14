/*
 * C50: libsystem_pthread exports still missing vs the host SDK .tbd.
 *
 * Sources of the behavior encoded here:
 *   Apple OSS libpthread src/qos.c, src/pthread.c (qos override/sched-pri
 *   encode/decode, workgroup functions, workqueue SPIs, late init).
 *   Host probe: tools/tests/C50-probe.c golden C50-probe.host.txt.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include "internal.h"
#include "qos_private.h"
#include "workqueue_private.h"

#include <mach/mach.h>
#include <pthread/workqueue_syscalls.h>

#include "../eden_unimpl.h"

#define C50_OVERRIDE_QOS_FLAG       0x00800000u
#define C50_QOS_OVERRIDE_SHIFT      14ull
#define C50_VALID_OVERRIDE_QOS_MASK 0x003fc000u

static qos_class_t
c50_qos_from_thread_qos(thread_qos_t tqos)
{
	switch (tqos) {
	case THREAD_QOS_MAINTENANCE:      return QOS_CLASS_MAINTENANCE;
	case THREAD_QOS_BACKGROUND:       return QOS_CLASS_BACKGROUND;
	case THREAD_QOS_UTILITY:          return QOS_CLASS_UTILITY;
	case THREAD_QOS_LEGACY:           return QOS_CLASS_DEFAULT;
	case THREAD_QOS_USER_INITIATED:   return QOS_CLASS_USER_INITIATED;
	case THREAD_QOS_USER_INTERACTIVE: return QOS_CLASS_USER_INTERACTIVE;
	default:                         return QOS_CLASS_UNSPECIFIED;
	}
}

pthread_priority_t
_pthread_qos_class_and_override_encode(qos_class_t qc, int relpri,
    unsigned long flags, qos_class_t qco)
{
	thread_qos_t req = _pthread_qos_class_to_thread_qos(qc);
	thread_qos_t ovr = _pthread_qos_class_to_thread_qos(qco);
	pthread_priority_t pp = _pthread_priority_make_from_thread_qos(req, relpri, flags);

	if (ovr && ovr < THREAD_QOS_LAST) {
		pp |= (1ull << (C50_QOS_OVERRIDE_SHIFT + (ovr - 1)));
		pp |= C50_OVERRIDE_QOS_FLAG;
	}
	return pp;
}

qos_class_t
_pthread_qos_class_and_override_decode(pthread_priority_t pp, int *relpri,
    unsigned long *flags, qos_class_t *qco)
{
	/*
	 * The override QoS bits overlap _PTHREAD_PRIORITY_QOS_CLASS_MASK, which
	 * would make _pthread_priority_has_qos() reject the value; the host
	 * decodes the request class from the value with the override bits
	 * cleared (probe: dec(0x8220fa)=0x21 rp=-5).
	 */
	pthread_priority_t base = pp & ~(pthread_priority_t)C50_VALID_OVERRIDE_QOS_MASK;
	thread_qos_t req = _pthread_priority_thread_qos(base);
	thread_qos_t ovr = THREAD_QOS_UNSPECIFIED;

	if ((pp & (_PTHREAD_PRIORITY_SCHED_PRI_FLAG |
	    _PTHREAD_PRIORITY_EVENT_MANAGER_FLAG)) == 0 &&
	    (pp & C50_OVERRIDE_QOS_FLAG) != 0 &&
	    (pp & C50_VALID_OVERRIDE_QOS_MASK) != 0) {
		ovr = (thread_qos_t)__builtin_ffs(
		    (int)((pp & C50_VALID_OVERRIDE_QOS_MASK) >> C50_QOS_OVERRIDE_SHIFT));
	}
	if (qco) *qco = c50_qos_from_thread_qos(ovr);
	if (flags) *flags = (pp & _PTHREAD_PRIORITY_FLAGS_MASK);
	if (relpri) *relpri = _pthread_priority_relpri(base);
	return c50_qos_from_thread_qos(req);
}

pthread_priority_t
_pthread_sched_pri_encode(int sched_pri, unsigned long flags)
{
	pthread_priority_t pp = (flags & _PTHREAD_PRIORITY_FLAGS_MASK);

	pp |= _PTHREAD_PRIORITY_SCHED_PRI_FLAG;
	pp |= (pthread_priority_t)sched_pri;
	return pp;
}

int
_pthread_sched_pri_decode(pthread_priority_t pp, unsigned long *flags)
{
	if (flags) {
		*flags = (pp & (_PTHREAD_PRIORITY_FLAGS_MASK &
		    ~_PTHREAD_PRIORITY_SCHED_PRI_FLAG));
	}
	if ((pp & _PTHREAD_PRIORITY_SCHED_PRI_FLAG) == 0) return 0;
	return (int)(pp & _PTHREAD_PRIORITY_SCHED_PRI_MASK);
}

void
__pthread_late_init(const char *envp[], const char *apple[], const void *vars)
{
	(void)envp;
	(void)apple;
	(void)vars;
}

int
pthread_attr_setworkinterval_np(pthread_attr_t *attr,
    mach_port_t work_interval_port)
{
	int ret = EINVAL;

	if (attr->sig == _PTHREAD_ATTR_SIG && MACH_PORT_VALID(work_interval_port)) {
		ret = mach_port_mod_refs(mach_task_self(), work_interval_port,
		    MACH_PORT_RIGHT_SEND, 1);
		if (ret == KERN_SUCCESS) {
			/* Same slot the host uses (attr byte offset 48). */
			attr->_reserved[0] = work_interval_port;
		}
	}
	return ret;
}

struct pthread_workgroup_functions_s {
	int pwgf_version;
	int (*pwgf_create_with_workgroup)(pthread_t *, void *,
	    const pthread_attr_t *, void *(*)(void *), void *);
};

static struct pthread_workgroup_functions_s *_pthread_workgroup_functions;

void
pthread_install_workgroup_functions_np(
    const struct pthread_workgroup_functions_s *pwgf)
{
	if (_pthread_workgroup_functions != NULL) {
		EDEN_UNIMPL_LOG("libsystem_pthread",
		    _pthread_install_workgroup_functions_np);
		return;
	}
	_pthread_workgroup_functions = (struct pthread_workgroup_functions_s *)pwgf;
}

int
pthread_create_with_workgroup_np(pthread_t *thread, void *wg,
    const pthread_attr_t *attr, void *(*start_routine)(void *), void *arg)
{
	if (_pthread_workgroup_functions == NULL ||
	    _pthread_workgroup_functions->pwgf_create_with_workgroup == NULL) {
		EDEN_UNIMPL_LOG("libsystem_pthread", _pthread_create_with_workgroup_np);
		return EINVAL;
	}
	return _pthread_workgroup_functions->pwgf_create_with_workgroup(thread, wg,
	    attr, start_routine, arg);
}

int
_pthread_workqueue_add_cooperativethreads(int numthreads,
    pthread_priority_t priority)
{
	int res;

	if (!_pthread_workqueue_has_workerfunction()) {
		return EPERM;
	}
	res = __workq_kernreturn(WQOPS_QUEUE_REQTHREADS2, NULL, numthreads,
	    (int)priority);
	if (res == -1) {
		res = errno;
	}
	return res;
}

int
_pthread_workqueue_allow_send_signals(int preserve_signum)
{
	/*
	 * The Eden kernel has no workqueue threads to restrict, so keeping the
	 * signal deliverable is already true; the host call returns 0.
	 */
	(void)preserve_signum;
	return 0;
}

int
_pthread_yield_to_enqueuer_4dispatch(unsigned long tsd_slot,
    void *expected_val, unsigned int timeout_ms)
{
	(void)tsd_slot;
	(void)expected_val;
	thread_switch(MACH_PORT_NULL, SWITCH_OPTION_DEPRESS,
	    (mach_msg_timeout_t)timeout_ms);
	return 0;
}

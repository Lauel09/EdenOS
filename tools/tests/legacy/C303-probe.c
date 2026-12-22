/*
 * C303: libsystem_pthread breadth 12 - differential probe for the layer C299
 * left unpinned: attr set/get matrices and create-time effects, mutex protocol
 * corners and cross-thread ownership, rwlock recursion/fork/unlock edges, cond
 * invalid timespecs and foreign-mutex errors, once/key guard corners, 200-deep
 * cleanup on pop and exit, nested QoS overrides and role setters, semaphore
 * O_EXCL/getvalue/EOVERFLOW/EINTR/fork, fork children (rwlock held, pthread_exit,
 * new thread, atfork, POSIX_SPAWN_SETEXEC, pending cancel), cancellation state
 * machine (self, disabled, async, suspended, exit), stack size/guard/join edges,
 * naming and signal masks, misc SPI and the next dlsym tranche.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing are
 * printed. Every case runs in a forked child so a crash or deadlock in one
 * area cannot truncate the rest.
 *
 * Usage: C303-probe                 print all checks
 *        C303-probe --check GOLDEN  compare with the host golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach/mach.h>
#include <mach/thread_act.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern int pthread_cond_timedwait_monotonic_np(pthread_cond_t *, pthread_mutex_t *,
    const struct timespec *);
extern int pthread_create_suspended_np(pthread_t *, const pthread_attr_t *,
    void *(*)(void *), void *);
extern void pthread_yield_np(void);
extern int pthread_set_qos_class_np(pthread_t, qos_class_t, int);
extern int pthread_qos_max_parallelism(qos_class_t, unsigned long);
extern int pthread_time_constraint_max_parallelism(unsigned long);
extern int pthread_chdir_np(const char *);
extern int pthread_fchdir_np(int);
extern int pthread_jit_write_protect_supported_np(void);
extern int pthread_set_fixedpriority_self(void);
extern int pthread_set_timeshare_self(void);
extern int pthread_prefer_alternate_cluster_self(void);
extern int pthread_prefer_alternate_amx_self(void);
extern pthread_t pthread_main_thread_np(void);
extern int pthread_key_init_np(int, void (*)(void *));
extern int pthread_attr_setcpupercent_np(pthread_attr_t *, int, unsigned long);
extern int pthread_attr_setworkinterval_np(pthread_attr_t *, int);
extern int pthread_current_stack_contains_np(const void *);

#define P(...) do { \
	char _pb[512]; \
	int _pn = snprintf(_pb, sizeof _pb, __VA_ARGS__); \
	if (_pn > 0) { \
		if (_pn < (int)sizeof _pb - 1) \
			_pb[_pn++] = '\n'; \
		write(1, _pb, (size_t)_pn); \
	} \
} while (0)
#define PI(id, v) P(id "=%lld", (long long)(v))

static void
run(const char *name, void (*fn)(void))
{
	fflush(stdout);
	pid_t p = fork();
	if (p == 0) {
		alarm(6);
		fn();
		_exit(0);
	}
	if (p < 0) {
		P("case.%s.fork=FAIL", name);
		return;
	}
	int st = 0;
	waitpid(p, &st, 0);
	if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
		P("case.%s.status=%d", name,
		    WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st));
}

static void
raw_int(const char *id, int v)
{
	char b[64];
	int n = snprintf(b, sizeof b, "%s=%d\n", id, v);
	if (n > 0)
		write(1, b, (size_t)n);
}

static void
raw_str(const char *id, const char *s)
{
	char b[96];
	int n = snprintf(b, sizeof b, "%s=%s\n", id, s);
	if (n > 0)
		write(1, b, (size_t)n);
}

static int
has(const char *s)
{
	return dlsym(RTLD_DEFAULT, s) != NULL;
}

/* ---- attr set/get matrix and create-time effects 6 --------------------- */

static void *
at6_worker(void *a)
{
	int pol = -1; struct sched_param sp; size_t ss;

	(void)a;
	memset(&sp, 0, sizeof sp);
	pthread_getschedparam(pthread_self(), &pol, &sp);
	raw_int("at6.worker_pol", pol);
	raw_int("at6.worker_prio", sp.sched_priority);
	ss = pthread_get_stacksize_np(pthread_self());
	raw_int("at6.worker_stack_page_multiple", ss % (size_t)getpagesize() == 0);
	return NULL;
}

static void
at6_case(void)
{
	pthread_attr_t a; struct sched_param sp; int v, rc; size_t sz; void *sa;
	qos_class_t qc; int rp; pthread_t t;

	memset(&sp, 0, sizeof sp);
	v = -1; sz = 0; sa = (void *)1; qc = (qos_class_t)0; rp = -1;
	PI("at6.init", pthread_attr_init(&a));
	PI("at6.getdetach_default_rc", pthread_attr_getdetachstate(&a, &v));
	PI("at6.detach_default", v);
	PI("at6.setdetach_2", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED));
	PI("at6.getdetach_2_rc", pthread_attr_getdetachstate(&a, &v));
	PI("at6.detach_2", v);
	PI("at6.setdetach_1", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_JOINABLE));
	PI("at6.getdetach_1_rc", pthread_attr_getdetachstate(&a, &v));
	PI("at6.detach_1", v);
	v = -1;
	PI("at6.getscope_default_rc", pthread_attr_getscope(&a, &v));
	PI("at6.scope_default", v);
	PI("at6.setscope_process", pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS));
	v = -1;
	PI("at6.getscope_after_process_rc", pthread_attr_getscope(&a, &v));
	PI("at6.scope_after_process", v);
	PI("at6.setscope_system", pthread_attr_setscope(&a, PTHREAD_SCOPE_SYSTEM));
	v = -1;
	PI("at6.getscope_after_system_rc", pthread_attr_getscope(&a, &v));
	PI("at6.scope_after_system", v);
	PI("at6.setinherit_1", pthread_attr_setinheritsched(&a, PTHREAD_INHERIT_SCHED));
	v = -1;
	PI("at6.getinherit_1_rc", pthread_attr_getinheritsched(&a, &v));
	PI("at6.inherit_1", v);
	PI("at6.setinherit_2", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	v = -1;
	PI("at6.getinherit_2_rc", pthread_attr_getinheritsched(&a, &v));
	PI("at6.inherit_2", v);
	PI("at6.setguardsize_0", pthread_attr_setguardsize(&a, 0));
	sz = 0;
	PI("at6.getguardsize_rc", pthread_attr_getguardsize(&a, &sz));
	PI("at6.guardsize_0", sz);
	PI("at6.setguardsize_page", pthread_attr_setguardsize(&a, (size_t)getpagesize()));
	sz = 0;
	PI("at6.getguardsize_page_rc", pthread_attr_getguardsize(&a, &sz));
	PI("at6.guardsize_page_eq", sz == (size_t)getpagesize());
	PI("at6.setstacksize_100000", pthread_attr_setstacksize(&a, 100000));
	sz = 0; sa = (void *)1;
	PI("at6.getstack_100000_rc", pthread_attr_getstack(&a, &sa, &sz));
	PI("at6.stack_100000_addr_null", sa == NULL);
	PI("at6.stack_100000_size", sz);
	PI("at6.setstackaddr_null", pthread_attr_setstackaddr(&a, NULL));
	sz = 0; sa = (void *)1;
	PI("at6.getstack_nulladdr_rc", pthread_attr_getstack(&a, &sa, &sz));
	PI("at6.stack_nulladdr_addr_null", sa == NULL);
	sa = (void *)1;
	PI("at6.getstackaddr_rc", pthread_attr_getstackaddr(&a, &sa));
	PI("at6.stackaddr_null", sa == NULL);
	qc = (qos_class_t)0; rp = -1;
	PI("at6.getqos_default_rc", pthread_attr_get_qos_class_np(&a, &qc, &rp));
	PI("at6.qos_default", (int)qc);
	PI("at6.qos_default_rp", rp);
	PI("at6.setqos_util_5", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 5));
	qc = (qos_class_t)0; rp = -1;
	PI("at6.getqos_util_rc", pthread_attr_get_qos_class_np(&a, &qc, &rp));
	PI("at6.qos_util", (int)qc);
	PI("at6.qos_util_rp", rp);
	PI("at6.setqos_util_m3", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, -3));
	qc = (qos_class_t)0; rp = -1;
	PI("at6.getqos_util_m3_rc", pthread_attr_get_qos_class_np(&a, &qc, &rp));
	PI("at6.qos_util_m3", (int)qc);
	PI("at6.qos_util_m3_rp", rp);
	PI("at6.setstacksize_default", pthread_attr_setstacksize(&a, 524288));
	PI("at6.setguardsize_default", pthread_attr_setguardsize(&a, (size_t)getpagesize()));
	rc = pthread_attr_setcpupercent_np(&a, 10, 0);
	PI("at6.cpupercent_10", rc);
	rc = pthread_attr_setcpupercent_np(&a, -1, 0);
	PI("at6.cpupercent_m1", rc);
	{
		pthread_attr_t wa;
		mach_port_t wp = MACH_PORT_NULL;

		PI("at6.wa_init", pthread_attr_init(&wa));
		PI("at6.wa_alloc_port", mach_port_allocate(mach_task_self(),
		    MACH_PORT_RIGHT_RECEIVE, &wp));
		PI("at6.wa_insert_send", wp == MACH_PORT_NULL ? -1 :
		    mach_port_insert_right(mach_task_self(), wp, wp, MACH_MSG_TYPE_MAKE_SEND));
		PI("at6.wa_port_nonnull", wp != MACH_PORT_NULL);
		if (wp != MACH_PORT_NULL)
			PI("at6.wa_setworkinterval", pthread_attr_setworkinterval_np(&wa, (int)wp));
		PI("at6.wa_setworkinterval_null",
		    pthread_attr_setworkinterval_np(&wa, MACH_PORT_NULL));
		PI("at6.wa_destroy", pthread_attr_destroy(&wa));
	}
	rc = pthread_create(&t, &a, at6_worker, NULL);
	PI("at6.create_special", rc);
	if (rc == 0)
		PI("at6.join_special", pthread_join(t, NULL));
	PI("at6.attr_destroy", pthread_attr_destroy(&a));
}

/* ---- mutex protocol / policy corners 6 -------------------------------- */

static void *
mx6_worker(void *a)
{
	pthread_mutex_t *m = a; int rc;

	rc = pthread_mutex_trylock(m);
	raw_int("mx6.worker_trylock", rc);
	rc = pthread_mutex_unlock(m);
	raw_int("mx6.worker_unlock", rc);
	return NULL;
}

static void *
mx6_err_worker(void *a)
{
	pthread_mutex_t *m = a;

	raw_int("mx6.err_worker_trylock", pthread_mutex_trylock(m));
	return NULL;
}

static void
mx6_case(void)
{
	pthread_mutex_t m; pthread_mutexattr_t a; pthread_t t; int v, pol;
	struct sched_param sp;

	memset(&sp, 0, sizeof sp);
	PI("mx6.init", pthread_mutex_init(&m, NULL));
	v = -1;
	PI("mx6.getceil_normal_rc", pthread_mutex_getprioceiling(&m, &v));
	PI("mx6.getceil_normal", v);
	v = -1;
	PI("mx6.setceil_normal_rc", pthread_mutex_setprioceiling(&m, 20, &v));
	PI("mx6.setceil_normal_old", v);
	PI("mx6.lock_normal", pthread_mutex_lock(&m));
	PI("mx6.create_normal_holder", pthread_create(&t, NULL, mx6_worker, &m));
	PI("mx6.join_normal_holder", pthread_join(t, NULL));
	PI("mx6.unlock_normal", pthread_mutex_unlock(&m));
	PI("mx6.destroy_normal", pthread_mutex_destroy(&m));

	PI("mx6.attr_init", pthread_mutexattr_init(&a));
	PI("mx6.setproto_protect", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_PROTECT));
	PI("mx6.setceil_attr_20", pthread_mutexattr_setprioceiling(&a, 20));
	PI("mx6.init_protect", pthread_mutex_init(&m, &a));
	PI("mx6.attr_destroy_after_init", pthread_mutexattr_destroy(&a));
	v = -1;
	PI("mx6.getceil_protect_rc", pthread_mutex_getprioceiling(&m, &v));
	PI("mx6.getceil_protect", v);
	PI("mx6.getsched_before_rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("mx6.prio_before", sp.sched_priority);
	PI("mx6.lock_protect", pthread_mutex_lock(&m));
	PI("mx6.getsched_inside_rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("mx6.prio_inside", sp.sched_priority);
	PI("mx6.unlock_protect", pthread_mutex_unlock(&m));
	PI("mx6.getsched_after_rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("mx6.prio_after", sp.sched_priority);
	PI("mx6.destroy_protect", pthread_mutex_destroy(&m));

	PI("mx6.attr_init2", pthread_mutexattr_init(&a));
	PI("mx6.setproto_inherit2", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT));
	PI("mx6.init_inherit", pthread_mutex_init(&m, &a));
	v = -1;
	PI("mx6.getceil_inherit_rc", pthread_mutex_getprioceiling(&m, &v));
	PI("mx6.getceil_inherit", v);
	PI("mx6.lock_inherit", pthread_mutex_lock(&m));
	PI("mx6.unlock_inherit", pthread_mutex_unlock(&m));
	PI("mx6.destroy_inherit", pthread_mutex_destroy(&m));
	PI("mx6.attr_destroy2", pthread_mutexattr_destroy(&a));

	PI("mx6.attr_init3", pthread_mutexattr_init(&a));
	v = -1;
	PI("mx6.gettype_default_rc", pthread_mutexattr_gettype(&a, &v));
	PI("mx6.type_default", v);
	PI("mx6.settype_recursive", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE));
	v = -1;
	PI("mx6.gettype_recursive_rc", pthread_mutexattr_gettype(&a, &v));
	PI("mx6.type_recursive", v);
	v = -1;
	PI("mx6.getpshared_default_rc", pthread_mutexattr_getpshared(&a, &v));
	PI("mx6.pshared_default", v);
	PI("mx6.setpshared_0", pthread_mutexattr_setpshared(&a, 0));
	v = -1;
	PI("mx6.getpshared_0_rc", pthread_mutexattr_getpshared(&a, &v));
	PI("mx6.pshared_0", v);
	PI("mx6.init_recursive", pthread_mutex_init(&m, &a));
	PI("mx6.attr_destroy3", pthread_mutexattr_destroy(&a));
	PI("mx6.rec_lock1", pthread_mutex_lock(&m));
	PI("mx6.rec_lock2", pthread_mutex_lock(&m));
	PI("mx6.rec_unlock1", pthread_mutex_unlock(&m));
	PI("mx6.rec_unlock2", pthread_mutex_unlock(&m));
	PI("mx6.rec_destroy", pthread_mutex_destroy(&m));

	PI("mx6.attr_init4", pthread_mutexattr_init(&a));
	PI("mx6.settype_errorcheck", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK));
	PI("mx6.init_errorcheck", pthread_mutex_init(&m, &a));
	PI("mx6.attr_destroy4", pthread_mutexattr_destroy(&a));
	PI("mx6.ec_lock", pthread_mutex_lock(&m));
	PI("mx6.ec_create", pthread_create(&t, NULL, mx6_err_worker, &m));
	PI("mx6.ec_join", pthread_join(t, NULL));
	PI("mx6.ec_unlock", pthread_mutex_unlock(&m));
	PI("mx6.ec_destroy", pthread_mutex_destroy(&m));
}

/* ---- rwlock recursion / wakeup / fork / foreign unlock 6 --------------- */

static pthread_rwlock_t rw6_rw;
static volatile int rw6_hold, rw6_acquired;

static void *
rw6_reader(void *a)
{
	(void)a;
	pthread_rwlock_rdlock(&rw6_rw);
	rw6_acquired = 1;
	while (!rw6_hold)
		sched_yield();
	pthread_rwlock_unlock(&rw6_rw);
	return NULL;
}

static void *
rw6_unlocker(void *a)
{
	(void)a;
	raw_int("rw6.other_unlock", pthread_rwlock_unlock(&rw6_rw));
	return NULL;
}

static void
rw6_case(void)
{
	pthread_rwlock_t rw; pthread_rwlockattr_t a; pthread_t t; int i, rc, v;
	pid_t p; int st = 0;

	PI("rw6.init", pthread_rwlock_init(&rw, NULL));
	rc = 0;
	for (i = 0; i < 5; i++)
		rc |= pthread_rwlock_rdlock(&rw);
	PI("rw6.rd5_or", rc);
	PI("rw6.trywr_self_rd5", pthread_rwlock_trywrlock(&rw));
	rc = 0;
	for (i = 0; i < 5; i++)
		rc |= pthread_rwlock_unlock(&rw);
	PI("rw6.unlock5_or", rc);
	PI("rw6.trywr_after", pthread_rwlock_trywrlock(&rw));
	PI("rw6.unlock_w", pthread_rwlock_unlock(&rw));
	PI("rw6.destroy", pthread_rwlock_destroy(&rw));

	PI("rw6.attr_init", pthread_rwlockattr_init(&a));
	v = -1;
	PI("rw6.getps_default_rc", pthread_rwlockattr_getpshared(&a, &v));
	PI("rw6.ps_default", v);
	PI("rw6.setps_0", pthread_rwlockattr_setpshared(&a, 0));
	v = -1;
	PI("rw6.getps_0_rc", pthread_rwlockattr_getpshared(&a, &v));
	PI("rw6.ps_0", v);
	PI("rw6.setps_1", pthread_rwlockattr_setpshared(&a, 1));
	v = -1;
	PI("rw6.getps_1_rc", pthread_rwlockattr_getpshared(&a, &v));
	PI("rw6.ps_1", v);
	PI("rw6.init_ps1", pthread_rwlock_init(&rw, &a));
	PI("rw6.ps1_rd", pthread_rwlock_rdlock(&rw));
	PI("rw6.ps1_unlock", pthread_rwlock_unlock(&rw));
	PI("rw6.ps1_wr", pthread_rwlock_wrlock(&rw));
	PI("rw6.ps1_wunlock", pthread_rwlock_unlock(&rw));
	PI("rw6.ps1_destroy", pthread_rwlock_destroy(&rw));
	PI("rw6.attr_destroy", pthread_rwlockattr_destroy(&a));

	PI("rw6.init_fork", pthread_rwlock_init(&rw, NULL));
	PI("rw6.wr_fork", pthread_rwlock_wrlock(&rw));
	p = fork();
	if (p == 0) {
		raw_int("rw6.child_tryrd_wrheld", pthread_rwlock_tryrdlock(&rw));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("rw6.child_rw_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("rw6.unlock_fork", pthread_rwlock_unlock(&rw));
	PI("rw6.destroy_fork", pthread_rwlock_destroy(&rw));

	PI("rw6.init2", pthread_rwlock_init(&rw6_rw, NULL));
	rw6_hold = rw6_acquired = 0;
	PI("rw6.reader_create", pthread_create(&t, NULL, rw6_reader, NULL));
	while (!rw6_acquired)
		sched_yield();
	PI("rw6.trywr_reader", pthread_rwlock_trywrlock(&rw6_rw));
	rw6_hold = 1;
	PI("rw6.reader_join", pthread_join(t, NULL));
	PI("rw6.wr_after_reader", pthread_rwlock_wrlock(&rw6_rw));
	PI("rw6.unlock2", pthread_rwlock_unlock(&rw6_rw));
	PI("rw6.destroy2", pthread_rwlock_destroy(&rw6_rw));

	PI("rw6.init3", pthread_rwlock_init(&rw, NULL));
	PI("rw6.rd3", pthread_rwlock_rdlock(&rw));
	PI("rw6.unlocker_create", pthread_create(&t, NULL, rw6_unlocker, NULL));
	PI("rw6.unlocker_join", pthread_join(t, NULL));
	PI("rw6.unlock_main", pthread_rwlock_unlock(&rw));
	PI("rw6.destroy3", pthread_rwlock_destroy(&rw));
}

/* ---- cond invalid timespecs / foreign mutex / destroy with waiter 6 --- */

static pthread_cond_t cd6_c;

static void *
cd6_foreign_waiter(void *a)
{
	pthread_mutex_t *m = a;

	raw_int("cd6.foreign_wait", pthread_cond_wait(&cd6_c, m));
	return NULL;
}

static void
cd6_case(void)
{
	pthread_cond_t c; pthread_condattr_t a; pthread_mutex_t m;
	struct timespec ts; pthread_t t; int v;

	PI("cd6.init", pthread_cond_init(&c, NULL));
	PI("cd6.signal_no_waiters", pthread_cond_signal(&c));
	PI("cd6.broadcast_no_waiters", pthread_cond_broadcast(&c));
	PI("cd6.m_init", pthread_mutex_init(&m, NULL));
	PI("cd6.m_lock", pthread_mutex_lock(&m));
	ts.tv_sec = 0; ts.tv_nsec = 0;
	PI("cd6.timedwait_zero", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_sec = 1; ts.tv_nsec = -1;
	PI("cd6.timedwait_nsec_m1", pthread_cond_timedwait(&c, &m, &ts));
	{
		int (*twr)(pthread_cond_t *, pthread_mutex_t *, const struct timespec *) =
		    (int (*)(pthread_cond_t *, pthread_mutex_t *, const struct timespec *))
		    dlsym(RTLD_DEFAULT, "pthread_cond_timedwait_relative_np");

		PI("cd6.has_rel", twr != NULL);
		if (twr) {
			ts.tv_sec = 1; ts.tv_nsec = 1000000000;
			PI("cd6.rel_nsec1e9", twr(&c, &m, &ts));
		}
	}
	PI("cd6.m_unlock", pthread_mutex_unlock(&m));
	PI("cd6.m_destroy", pthread_mutex_destroy(&m));

	{
		pthread_mutexattr_t ma;

		pthread_mutexattr_init(&ma);
		pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
		PI("cd6.m_ec_init", pthread_mutex_init(&m, &ma));
		pthread_mutexattr_destroy(&ma);
		PI("cd6.m_ec_lock", pthread_mutex_lock(&m));
		PI("cd6.foreign_create", pthread_create(&t, NULL, cd6_foreign_waiter, &m));
		PI("cd6.foreign_join", pthread_join(t, NULL));
		PI("cd6.m_ec_unlock", pthread_mutex_unlock(&m));
		PI("cd6.m_ec_destroy", pthread_mutex_destroy(&m));
	}

	PI("cd6.destroy1", pthread_cond_destroy(&c));
	PI("cd6.destroy_twice", pthread_cond_destroy(&c));
	PI("cd6.reinit", pthread_cond_init(&c, NULL));

	{
		pthread_mutexattr_t ma;

		pthread_mutexattr_init(&ma);
		pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
		PI("cd6.m_rec_init", pthread_mutex_init(&m, &ma));
		pthread_mutexattr_destroy(&ma);
		PI("cd6.rec_lock1", pthread_mutex_lock(&m));
		PI("cd6.rec_lock2", pthread_mutex_lock(&m));
		ts.tv_sec = 0; ts.tv_nsec = 0;
		PI("cd6.rec_timedwait_past", pthread_cond_timedwait(&c, &m, &ts));
		PI("cd6.rec_trylock_after", pthread_mutex_trylock(&m));
		PI("cd6.rec_unlock1", pthread_mutex_unlock(&m));
		PI("cd6.rec_unlock2", pthread_mutex_unlock(&m));
		PI("cd6.rec_unlock3", pthread_mutex_unlock(&m));
		PI("cd6.m_rec_destroy", pthread_mutex_destroy(&m));
		PI("cd6.cond_reinit", pthread_cond_init(&c, NULL));
		PI("cd6.cond_destroy2", pthread_cond_destroy(&c));
	}

	PI("cd6.attr_init", pthread_condattr_init(&a));
	v = -1;
	PI("cd6.getps_default_rc", pthread_condattr_getpshared(&a, &v));
	PI("cd6.ps_default", v);
	PI("cd6.setps_0", pthread_condattr_setpshared(&a, 0));
	v = -1;
	PI("cd6.getps_0_rc", pthread_condattr_getpshared(&a, &v));
	PI("cd6.ps_0", v);
	PI("cd6.setps_1", pthread_condattr_setpshared(&a, 1));
	v = -1;
	PI("cd6.getps_1_rc", pthread_condattr_getpshared(&a, &v));
	PI("cd6.ps_1", v);
	PI("cd6.attr_destroy", pthread_condattr_destroy(&a));
}

/* ---- once / key guard corners 6 --------------------------------------- */

static pthread_key_t ok6_k, ok6_k2;
static pthread_once_t ok6_once = PTHREAD_ONCE_INIT;
static pthread_once_t ok6_once2 = PTHREAD_ONCE_INIT;
static int ok6_destr, ok6_once_cnt, ok6_once2_cnt;

static void
ok6_dtor(void *v)
{
	(void)v;
	ok6_destr++;
}

static void
ok6_once_fn(void)
{
	ok6_once_cnt++;
	pthread_setspecific(ok6_k, (void *)1);
}

static void *
ok6_once_thread(void *a)
{
	(void)a;
	pthread_once(&ok6_once, ok6_once_fn);
	return NULL;
}

static void
ok6_once_exit_fn(void)
{
	ok6_once2_cnt++;
	pthread_exit(NULL);
}

static void *
ok6_once_exit_thread(void *a)
{
	(void)a;
	pthread_once(&ok6_once2, ok6_once_exit_fn);
	return NULL;
}

static void *
ok6_setter(void *a)
{
	(void)a;
	pthread_setspecific(ok6_k2, (void *)5);
	return NULL;
}

static void
ok6_case(void)
{
	pthread_t t; pthread_key_t k; int i;

	ok6_destr = 0;
	PI("ok6.key_create", pthread_key_create(&ok6_k, ok6_dtor));
	ok6_once_cnt = 0;
	for (i = 0; i < 3; i++) {
		PI("ok6.once_create", pthread_create(&t, NULL, ok6_once_thread, NULL));
		PI("ok6.once_join", pthread_join(t, NULL));
	}
	PI("ok6.once_cnt", ok6_once_cnt);
	PI("ok6.main_specific_null", pthread_getspecific(ok6_k) == NULL);

	PI("ok6.key_create_null", pthread_key_create(&k, NULL));
	PI("ok6.set_null_dtor", pthread_setspecific(k, (void *)7));
	PI("ok6.get_null_dtor", pthread_getspecific(k) == (void *)7);
	PI("ok6.key_delete_null", pthread_key_delete(k));

	PI("ok6.set_invalid", pthread_setspecific((pthread_key_t)1000, (void *)1));

	PI("ok6.key_create2", pthread_key_create(&ok6_k2, NULL));
	PI("ok6.setter_create", pthread_create(&t, NULL, ok6_setter, NULL));
	PI("ok6.setter_join", pthread_join(t, NULL));
	PI("ok6.main_specific2_null", pthread_getspecific(ok6_k2) == NULL);
	PI("ok6.key_delete2", pthread_key_delete(ok6_k2));

	PI("ok6.key_delete", pthread_key_delete(ok6_k));
	errno = 0;
	PI("ok6.key_delete_twice", pthread_key_delete(ok6_k));
	PI("ok6.key_delete_twice_errno", errno);

	ok6_once2_cnt = 0;
	PI("ok6.create_once_exit", pthread_create(&t, NULL, ok6_once_exit_thread, NULL));
	PI("ok6.join_once_exit", pthread_join(t, NULL));
	PI("ok6.once_exit_cnt", ok6_once2_cnt);
}

/* ---- cleanup stack depth 200 6 ---------------------------------------- */

static int cl6_cnt, cl6_first, cl6_last;

static void
cl6_h(void *a)
{
	int v = (int)(intptr_t)a;

	if (cl6_cnt == 0)
		cl6_first = v;
	cl6_last = v;
	cl6_cnt++;
}

static void
cl6_deep_exit(int n)
{
	pthread_cleanup_push(cl6_h, (void *)(intptr_t)n);
	if (n > 1)
		cl6_deep_exit(n - 1);
	else
		pthread_exit(NULL);
	pthread_cleanup_pop(0);
}

static void
cl6_deep_pop(int n)
{
	pthread_cleanup_push(cl6_h, (void *)(intptr_t)n);
	if (n > 1)
		cl6_deep_pop(n - 1);
	pthread_cleanup_pop(1);
}

static void *
cl6_exit_thread(void *a)
{
	(void)a;
	cl6_deep_exit(200);
	return NULL;
}

static void
cl6_pop_case(void)
{
	cl6_cnt = cl6_first = cl6_last = 0;
	cl6_deep_pop(200);
	PI("cl6.pop_cnt", cl6_cnt);
	PI("cl6.pop_first", cl6_first);
	PI("cl6.pop_last", cl6_last);
}

static void
cl6_exit_case(void)
{
	pthread_t t;

	cl6_cnt = cl6_first = cl6_last = 0;
	PI("cl6.exit_create", pthread_create(&t, NULL, cl6_exit_thread, NULL));
	PI("cl6.exit_join", pthread_join(t, NULL));
	PI("cl6.exit_cnt", cl6_cnt);
	PI("cl6.exit_first", cl6_first);
	PI("cl6.exit_last", cl6_last);
}

static sem_t *cl6_sem;
static int cl6_tc_cnt;

static void
cl6_tc_h(void *a)
{
	(void)a;
	cl6_tc_cnt++;
	pthread_testcancel();
	cl6_tc_cnt += 100;
}

static void *
cl6_tc_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(cl6_tc_h, NULL);
	pthread_cleanup_push(cl6_tc_h, NULL);
	sem_wait(cl6_sem);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cl6_tc_case(void)
{
	char name[64]; pthread_t t; void *v = NULL;

	snprintf(name, sizeof name, "/c303-cl6-%d", (int)getpid());
	sem_unlink(name);
	cl6_sem = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	PI("cl6.tc_open", cl6_sem != SEM_FAILED);
	if (cl6_sem == SEM_FAILED)
		return;
	cl6_tc_cnt = 0;
	PI("cl6.tc_create", pthread_create(&t, NULL, cl6_tc_thread, NULL));
	usleep(100000);
	PI("cl6.tc_cancel", pthread_cancel(t));
	PI("cl6.tc_join", pthread_join(t, &v));
	PI("cl6.tc_cnt", cl6_tc_cnt);
	PI("cl6.tc_canceled", v == PTHREAD_CANCELED);
	sem_close(cl6_sem);
	sem_unlink(name);
}

/* ---- QoS override / role corners 6 ------------------------------------ */

static int qo6_w_set, qo6_w_class, qo6_w_rp, qo6_w_set99, qo6_w_class99;

static void *
qo6_worker(void *a)
{
	qos_class_t qc = (qos_class_t)0; int rp = -1;

	(void)a;
	qo6_w_set = pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
	pthread_get_qos_class_np(pthread_self(), &qc, &rp);
	qo6_w_class = (int)qc;
	qo6_w_rp = rp;
	qo6_w_set99 = pthread_set_qos_class_self_np((qos_class_t)99, 0);
	pthread_get_qos_class_np(pthread_self(), &qc, &rp);
	qo6_w_class99 = (int)qc;
	return NULL;
}

static void
qo6_case(void)
{
	qos_class_t qc = (qos_class_t)0; int rp = -1;
	void *o1, *o2;
	pthread_t t; struct sched_param sp, sp0; int pol;

	PI("qo6.get_main_rc", pthread_get_qos_class_np(pthread_self(), &qc, &rp));
	PI("qo6.main_class", (int)qc);
	PI("qo6.main_rp", rp);
	o1 = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_USER_INTERACTIVE, 0);
	PI("qo6.o1_nonnull", o1 != NULL);
	o2 = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UTILITY, 0);
	PI("qo6.o2_nonnull", o2 != NULL);
	pthread_get_qos_class_np(pthread_self(), &qc, &rp);
	PI("qo6.class_nested", (int)qc);
	PI("qo6.end_o2", pthread_override_qos_class_end_np(o2));
	pthread_get_qos_class_np(pthread_self(), &qc, &rp);
	PI("qo6.class_after_o2", (int)qc);
	PI("qo6.end_o1", pthread_override_qos_class_end_np(o1));
	pthread_get_qos_class_np(pthread_self(), &qc, &rp);
	PI("qo6.class_after_o1", (int)qc);

	{
		int rc = pthread_qos_max_parallelism(QOS_CLASS_UTILITY, 1);

		PI("qo6.max_par_flags1_ge0", rc >= 0);
		rc = pthread_qos_max_parallelism(QOS_CLASS_UTILITY, 2);
		PI("qo6.max_par_flags2_ge0", rc >= 0);
		rc = pthread_qos_max_parallelism(QOS_CLASS_UNSPECIFIED, 1);
		PI("qo6.max_par_unspec_ge0", rc >= 0);
	}

	PI("qo6.set_fixedpriority", pthread_set_fixedpriority_self());
	PI("qo6.set_timeshare", pthread_set_timeshare_self());
	PI("qo6.prefer_alt_cluster", pthread_prefer_alternate_cluster_self());
	PI("qo6.prefer_alt_amx", pthread_prefer_alternate_amx_self());

	memset(&sp, 0, sizeof sp);
	PI("qo6.getsched_rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("qo6.pol", pol);
	PI("qo6.prio", sp.sched_priority);
	memset(&sp0, 0, sizeof sp0);
	PI("qo6.setsched_0", pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp0));
	PI("qo6.getsched_after_rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("qo6.prio_after", sp.sched_priority);

	{
		int rc;

		qo6_w_set = qo6_w_class = qo6_w_rp = qo6_w_set99 = qo6_w_class99 = -1;
		rc = pthread_create(&t, NULL, qo6_worker, NULL);
		PI("qo6.worker_create", rc);
		PI("qo6.worker_join", rc == 0 ? pthread_join(t, NULL) : -1);
		PI("qo6.self_set", qo6_w_set);
		PI("qo6.self_class", qo6_w_class);
		PI("qo6.self_rp", qo6_w_rp);
		PI("qo6.self_set_99", qo6_w_set99);
		PI("qo6.self_class_after_99", qo6_w_class99);
	}
}

static void
qo6b_case(void)
{
	raw_int("qo6b.end_null", pthread_override_qos_class_end_np(NULL));
}

/* ---- semaphore matrix 6 ----------------------------------------------- */

static sem_t *sm6_s;
static int sm6_res;

static void *
sm6_waiter(void *a)
{
	(void)a;
	sm6_res = sem_wait(sm6_s);
	return NULL;
}

static void
sm6_alarm(int s)
{
	(void)s;
}

static void
sm6_case(void)
{
	char name[64], name2[64];
	sem_t *s, *s2;
	int v, rc;
	pthread_t t;
	struct sigaction sa;
	struct itimerval it;

	snprintf(name, sizeof name, "/c303-sem-%d", (int)getpid());
	snprintf(name2, sizeof name2, "/c303-sem2-%d", (int)getpid());
	sem_unlink(name);
	sem_unlink(name2);
	s = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	PI("sm6.open", s != SEM_FAILED);
	if (s == SEM_FAILED)
		return;
	v = -1;
	PI("sm6.getvalue_open_rc", sem_getvalue(s, &v));
	PI("sm6.getvalue_open", v);
	errno = 0;
	PI("sm6.open_excl_again_fail", sem_open(name, O_CREAT | O_EXCL, 0600, 0) == SEM_FAILED);
	PI("sm6.open_excl_again_errno", errno);
	PI("sm6.post", sem_post(s));
	v = -1;
	PI("sm6.getvalue_1_rc", sem_getvalue(s, &v));
	PI("sm6.getvalue_1", v);
	PI("sm6.trywait", sem_trywait(s));
	v = -1;
	PI("sm6.getvalue_0_rc", sem_getvalue(s, &v));
	PI("sm6.getvalue_0", v);

	sm6_s = s;
	sm6_res = -1;
	PI("sm6.waiter_create", pthread_create(&t, NULL, sm6_waiter, NULL));
	PI("sm6.post_waiter", sem_post(s));
	PI("sm6.waiter_join", pthread_join(t, NULL));
	PI("sm6.waiter_rc", sm6_res);

	s2 = sem_open(name2, O_CREAT | O_EXCL, 0600, SEM_VALUE_MAX);
	PI("sm6.open_max", s2 != SEM_FAILED);
	if (s2 != SEM_FAILED) {
		errno = 0;
		PI("sm6.post_max", sem_post(s2));
		PI("sm6.post_max_errno", errno);
		PI("sm6.close_max", sem_close(s2));
	}
	sem_unlink(name2);

	memset(&sa, 0, sizeof sa);
	sa.sa_handler = sm6_alarm;
	sigaction(SIGALRM, &sa, NULL);
	memset(&it, 0, sizeof it);
	it.it_value.tv_usec = 100000;
	setitimer(ITIMER_REAL, &it, NULL);
	errno = 0;
	rc = sem_wait(s);
	memset(&it, 0, sizeof it);
	setitimer(ITIMER_REAL, &it, NULL);
	PI("sm6.wait_alarm_rc", rc);
	PI("sm6.wait_alarm_errno", errno);

	{
		pid_t p = fork();

		if (p == 0) {
			sem_post(s);
			_exit(0);
		}
		int st = 0;

		waitpid(p, &st, 0);
		PI("sm6.post_fork_child", sem_wait(s));
	}

	PI("sm6.unlink", sem_unlink(name));
	errno = 0;
	PI("sm6.open_after_unlink_fail", sem_open(name, 0) == SEM_FAILED);
	PI("sm6.open_after_unlink_errno", errno);
	s2 = sem_open(name, O_CREAT | O_EXCL, 0600, 5);
	PI("sm6.recreate", s2 != SEM_FAILED);
	if (s2 != SEM_FAILED) {
		v = -1;
		PI("sm6.recreate_value_rc", sem_getvalue(s2, &v));
		PI("sm6.recreate_value", v);
		PI("sm6.close2", sem_close(s2));
	}
	PI("sm6.close", sem_close(s));
	sem_unlink(name);
}

/* ---- fork children 6 -------------------------------------------------- */

static pthread_mutex_t fx6_m;
static volatile int fx6_stage, fx6_rel;

static void *
fx6_blocker(void *a)
{
	pthread_mutex_t *m = a;

	pthread_mutex_lock(m);
	fx6_stage = 1;
	while (!fx6_rel)
		sched_yield();
	pthread_mutex_unlock(m);
	return NULL;
}

static pthread_key_t fx6_key;
static int fx6_destr;

static void
fx6_dtor(void *v)
{
	(void)v;
	fx6_destr++;
	raw_int("fx6.child_dtor_ran", 1);
}

static void *
fx6_ret42(void *a)
{
	(void)a;
	return (void *)42;
}

static void
fx6_case(void)
{
	pthread_rwlock_t rw; pthread_t t;
	pid_t p;
	int st = 0;

	PI("fx6.rw_init", pthread_rwlock_init(&rw, NULL));
	PI("fx6.rw_wrlock", pthread_rwlock_wrlock(&rw));
	p = fork();
	if (p == 0) {
		raw_int("fx6.child_tryrd_wrheld", pthread_rwlock_tryrdlock(&rw));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx6.child_rw_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx6.rw_unlock", pthread_rwlock_unlock(&rw));
	PI("fx6.rw_destroy", pthread_rwlock_destroy(&rw));

	PI("fx6.key_create", pthread_key_create(&fx6_key, fx6_dtor));
	PI("fx6.set_key", pthread_setspecific(fx6_key, (void *)1));
	fx6_destr = 0;
	p = fork();
	if (p == 0) {
		pthread_exit((void *)9);
	}
	waitpid(p, &st, 0);
	PI("fx6.child_exit_status", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx6.child_exit_signaled", WIFSIGNALED(st));

	p = fork();
	if (p == 0) {
		pthread_t ct; void *cv = NULL;
		int crc = pthread_create(&ct, NULL, fx6_ret42, NULL);

		raw_int("fx6.child_create", crc);
		if (crc == 0) {
			raw_int("fx6.child_join", pthread_join(ct, &cv));
			raw_int("fx6.child_value42", cv == (void *)42);
		}
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx6.child2_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	p = fork();
	if (p == 0) {
		raw_int("fx6.child_atfork_null", pthread_atfork(NULL, NULL, NULL));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx6.child3_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	p = fork();
	if (p == 0) {
		posix_spawnattr_t attr;
		char *argv[] = { (char *)"true", NULL };
		char *envp[] = { (char *)"PATH=/usr/bin:/bin", NULL };
		pid_t sp = -1;
		int src = posix_spawnattr_init(&attr);

		src |= posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETEXEC);
		src |= posix_spawn(&sp, "/usr/bin/true", NULL, &attr, argv, envp);
		_exit(src == 0 ? 0 : 70 + (src & 7));
	}
	waitpid(p, &st, 0);
	PI("fx6.setexec_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	PI("fx6.m_init", pthread_mutex_init(&fx6_m, NULL));
	fx6_stage = fx6_rel = 0;
	PI("fx6.blocker_create", pthread_create(&t, NULL, fx6_blocker, &fx6_m));
	while (!fx6_stage)
		sched_yield();
	fx6_rel = 1;
	PI("fx6.blocker_join", pthread_join(t, NULL));
	PI("fx6.m_destroy", pthread_mutex_destroy(&fx6_m));

	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	pthread_cancel(pthread_self());
	p = fork();
	if (p == 0) {
		pthread_cleanup_push(cl6_h, NULL);
		pthread_testcancel();
		raw_int("fx6.child_after_tc", 1);
		pthread_cleanup_pop(0);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx6.child_pending_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

/* ---- cancellation state machine 6 ------------------------------------- */

static void
cn6_h(void *a)
{
	(void)a;
	raw_int("cn6.h", 1);
}

static void
cn6_self_case(void)
{
	pthread_cleanup_push(cn6_h, NULL);
	pthread_cancel(pthread_self());
	pthread_testcancel();
	raw_int("cn6.self_after_tc", 1);
	pthread_cleanup_pop(0);
}

static void
cn6_self_disabled_case(void)
{
	int old = -1;

	raw_int("cn6.disable", pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old));
	pthread_cancel(pthread_self());
	pthread_testcancel();
	raw_int("cn6.tc_disabled_returns", 1);
	raw_int("cn6.enable", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old));
	raw_int("cn6.enable_old", old);
	raw_int("cn6.after_enable", 1);
	pthread_cleanup_push(cn6_h, NULL);
	pthread_testcancel();
	raw_int("cn6.after_tc2", 1);
	pthread_cleanup_pop(0);
}

static void
cn6_types_case(void)
{
	int old = -1;

	raw_int("cn6.settype_99", pthread_setcanceltype(99, &old));
	raw_int("cn6.old_after_99", old);
	old = -1;
	raw_int("cn6.setstate_99", pthread_setcancelstate(99, &old));
	raw_int("cn6.old_state_after_99", old);
}

static sem_t *cn6_s1, *cn6_s2;
static volatile int cn6_stop;

static void
cn6_ah(void *a)
{
	(void)a;
	raw_int("cn6.async_h", 1);
}

static void *
cn6_async_worker(void *a)
{
	volatile long i;

	(void)a;
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);
	pthread_cleanup_push(cn6_ah, NULL);
	sem_post(cn6_s1);
	for (i = 0; i < 100000000L && !cn6_stop; i++)
		;
	raw_int("cn6.spin_done", 1);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn6_ret7(void *a)
{
	(void)a;
	return (void *)7;
}

static void *
cn6_disabled_exit(void *a)
{
	(void)a;
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL);
	pthread_cancel(pthread_self());
	pthread_cleanup_push(cn6_h, NULL);
	pthread_exit((void *)7);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cn6_case(void)
{
	char name1[64], name2[64];
	pthread_t t; void *v; pthread_attr_t a;

	snprintf(name1, sizeof name1, "/c303-cn1-%d", (int)getpid());
	snprintf(name2, sizeof name2, "/c303-cn2-%d", (int)getpid());
	sem_unlink(name1);
	sem_unlink(name2);
	cn6_s1 = sem_open(name1, O_CREAT | O_EXCL, 0600, 0);
	cn6_s2 = sem_open(name2, O_CREAT | O_EXCL, 0600, 0);
	PI("cn6.sems_open", cn6_s1 != SEM_FAILED && cn6_s2 != SEM_FAILED);
	if (cn6_s1 != SEM_FAILED && cn6_s2 != SEM_FAILED) {
		cn6_stop = 0;
		v = NULL;
		PI("cn6.async_create", pthread_create(&t, NULL, cn6_async_worker, NULL));
		PI("cn6.async_wait_ready", sem_wait(cn6_s1));
		PI("cn6.async_cancel", pthread_cancel(t));
		cn6_stop = 1;
		PI("cn6.async_join", pthread_join(t, &v));
		PI("cn6.async_canceled", v == PTHREAD_CANCELED);
		sem_close(cn6_s1);
		sem_close(cn6_s2);
		sem_unlink(name1);
		sem_unlink(name2);
	}

	PI("cn6.attr_init", pthread_attr_init(&a));
	v = NULL;
	PI("cn6.susp_create", pthread_create_suspended_np(&t, &a, cn6_ret7, NULL));
	PI("cn6.susp_cancel", pthread_cancel(t));
	PI("cn6.susp_resume", thread_resume(pthread_mach_thread_np(t)));
	PI("cn6.susp_join", pthread_join(t, &v));
	PI("cn6.susp_canceled", v == PTHREAD_CANCELED);
	PI("cn6.susp_value7", v == (void *)7);
	PI("cn6.attr_destroy", pthread_attr_destroy(&a));

	v = NULL;
	PI("cn6.disabled_create", pthread_create(&t, NULL, cn6_disabled_exit, NULL));
	PI("cn6.disabled_join", pthread_join(t, &v));
	PI("cn6.disabled_value7", v == (void *)7);
	PI("cn6.disabled_canceled", v == PTHREAD_CANCELED);
}

/* ---- stack size / guard / join edges 6 -------------------------------- */

static size_t sk6_size;

static void *
sk6_record(void *a)
{
	(void)a;
	sk6_size = pthread_get_stacksize_np(pthread_self());
	return NULL;
}

static void *
sk6_custom(void *a)
{
	void *base = a;

	raw_int("sk6.custom_addr_top",
	    pthread_get_stackaddr_np(pthread_self()) == (char *)base + 65536);
	raw_int("sk6.custom_size",
	    pthread_get_stacksize_np(pthread_self()) == 65536);
	return NULL;
}

static void *
sk6_contains(void *a)
{
	char local;

	(void)a;
	raw_int("sk6.contains_local", pthread_current_stack_contains_np(&local));
	raw_int("sk6.contains_top_minus16",
	    pthread_current_stack_contains_np((char *)pthread_get_stackaddr_np(pthread_self()) - 16));
	return NULL;
}

static volatile int sk6_alive, sk6_release;

static void *
sk6_spin(void *a)
{
	(void)a;
	sk6_alive = 1;
	while (!sk6_release)
		sched_yield();
	return NULL;
}

static void
sk6_case(void)
{
	pthread_attr_t a; pthread_t t; int rc; void *base;

	PI("sk6.attr_init", pthread_attr_init(&a));
	PI("sk6.setstack_20000", pthread_attr_setstacksize(&a, 20000));
	sk6_size = 0;
	rc = pthread_create(&t, &a, sk6_record, NULL);
	PI("sk6.create_20000", rc);
	if (rc == 0) {
		PI("sk6.join_20000", pthread_join(t, NULL));
		PI("sk6.size_20000", sk6_size);
	}
	PI("sk6.attr_destroy", pthread_attr_destroy(&a));

	PI("sk6.attr_init2", pthread_attr_init(&a));
	PI("sk6.setguard_2p", pthread_attr_setguardsize(&a, 32768));
	PI("sk6.setstack_2p", pthread_attr_setstacksize(&a, 32768));
	rc = pthread_create(&t, &a, sk6_record, NULL);
	PI("sk6.create_guard_eq_stack", rc);
	if (rc == 0)
		PI("sk6.join_guard_eq_stack", pthread_join(t, NULL));
	PI("sk6.attr_destroy2", pthread_attr_destroy(&a));

	PI("sk6.attr_init3", pthread_attr_init(&a));
	PI("sk6.setstack_min1", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN + 1));
	sk6_size = 0;
	rc = pthread_create(&t, &a, sk6_record, NULL);
	PI("sk6.create_min1", rc);
	if (rc == 0) {
		PI("sk6.join_min1", pthread_join(t, NULL));
		PI("sk6.size_min1", sk6_size);
	}
	PI("sk6.attr_destroy3", pthread_attr_destroy(&a));

	base = mmap(NULL, 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	PI("sk6.mmap_ok", base != MAP_FAILED);
	if (base != MAP_FAILED) {
		PI("sk6.attr_init4", pthread_attr_init(&a));
		PI("sk6.setstack_custom", pthread_attr_setstack(&a, base, 65536));
		rc = pthread_create(&t, &a, sk6_custom, base);
		PI("sk6.create_custom", rc);
		if (rc == 0)
			PI("sk6.join_custom", pthread_join(t, NULL));
		PI("sk6.attr_destroy4", pthread_attr_destroy(&a));
		munmap(base, 65536);
	}

	PI("sk6.join_self", pthread_join(pthread_self(), NULL));

	sk6_alive = sk6_release = 0;
	rc = pthread_create(&t, NULL, sk6_spin, NULL);
	PI("sk6.create_det", rc);
	if (rc == 0) {
		while (!sk6_alive)
			sched_yield();
		PI("sk6.detach", pthread_detach(t));
		PI("sk6.detach_again", pthread_detach(t));
		sk6_release = 1;
	}

	rc = pthread_create(&t, NULL, sk6_record, NULL);
	PI("sk6.create_join", rc);
	if (rc == 0) {
		PI("sk6.join", pthread_join(t, NULL));
		PI("sk6.join_again", pthread_join(t, NULL));
	}

	{
		pthread_attr_t da;

		pthread_attr_init(&da);
		pthread_attr_setdetachstate(&da, PTHREAD_CREATE_DETACHED);
		sk6_alive = sk6_release = 0;
		rc = pthread_create(&t, &da, sk6_spin, NULL);
		PI("sk6.create_det_attr", rc);
		if (rc == 0) {
			while (!sk6_alive)
				sched_yield();
			PI("sk6.join_detached", pthread_join(t, NULL));
			sk6_release = 1;
		}
		pthread_attr_destroy(&da);
	}

	rc = pthread_create(&t, NULL, sk6_contains, NULL);
	PI("sk6.create_contains", rc);
	if (rc == 0)
		PI("sk6.join_contains", pthread_join(t, NULL));

	PI("sk6.main_size_gt0", pthread_get_stacksize_np(pthread_self()) > 0);
	PI("sk6.main_addr_aligned",
	    (uintptr_t)pthread_get_stackaddr_np(pthread_self()) % (uintptr_t)getpagesize() == 0);
	PI("sk6.main_np", pthread_main_np());
}

/* ---- naming / signal masks 6 ------------------------------------------ */

static volatile int nm6_go, nm6_release;
static char nm6_seen[64];
static int nm6_hits;

static void *
nm6_named(void *a)
{
	(void)a;
	pthread_setname_np("C303-other");
	nm6_go = 1;
	while (!nm6_release)
		sched_yield();
	return NULL;
}

static void
nm6_sig(int s)
{
	(void)s;
	nm6_hits++;
}

static void
nm6_case(void)
{
	pthread_t t; char b[64]; sigset_t set, cur, old; int sig;

	nm6_go = nm6_release = 0;
	nm6_seen[0] = 0;
	PI("nm6.create_named", pthread_create(&t, NULL, nm6_named, NULL));
	while (!nm6_go)
		sched_yield();
	memset(b, 0, sizeof b);
	PI("nm6.getname_other_rc", pthread_getname_np(t, b, sizeof b));
	PI("nm6.other_name_eq", strcmp(b, "C303-other") == 0);
	nm6_release = 1;
	PI("nm6.join_named", pthread_join(t, NULL));

	PI("nm6.setname_main", pthread_setname_np("C303-main"));
	memset(b, 0, sizeof b);
	PI("nm6.getname_main_rc", pthread_getname_np(pthread_self(), b, sizeof b));
	PI("nm6.main_name_eq", strcmp(b, "C303-main") == 0);

	memset(b, 0, sizeof b);
	PI("nm6.getname_size1_rc", pthread_getname_np(pthread_self(), b, 1));
	PI("nm6.getname_size1_len", (int)strlen(b));

	PI("nm6.setname_utf8", pthread_setname_np("h\xc3\xa9llo"));
	memset(b, 0, sizeof b);
	PI("nm6.getname_utf8_rc", pthread_getname_np(pthread_self(), b, sizeof b));
	PI("nm6.utf8_eq", strcmp(b, "h\xc3\xa9llo") == 0);

	sigfillset(&set);
	PI("nm6.sigmask_full", pthread_sigmask(SIG_SETMASK, &set, &old));
	PI("nm6.sigmask_get", pthread_sigmask(SIG_SETMASK, NULL, &cur));
	PI("nm6.usr1_blocked", sigismember(&cur, SIGUSR1));
	PI("nm6.kill_blocked", sigismember(&cur, SIGKILL));
	PI("nm6.sigmask_restore", pthread_sigmask(SIG_SETMASK, &old, NULL));

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	sigaddset(&set, SIGUSR2);
	PI("nm6.block2", pthread_sigmask(SIG_BLOCK, &set, NULL));
	PI("nm6.kill_usr1", pthread_kill(pthread_self(), SIGUSR1));
	PI("nm6.kill_usr2", pthread_kill(pthread_self(), SIGUSR2));
	sig = 0;
	PI("nm6.sigwait1", sigwait(&set, &sig));
	PI("nm6.got1_member", sig == SIGUSR1 || sig == SIGUSR2);
	sig = 0;
	PI("nm6.sigwait2", sigwait(&set, &sig));
	PI("nm6.got2_member", sig == SIGUSR1 || sig == SIGUSR2);
	PI("nm6.unblock2", pthread_sigmask(SIG_UNBLOCK, &set, NULL));

	nm6_hits = 0;
	signal(SIGUSR1, nm6_sig);
	PI("nm6.kill_self_usr1", pthread_kill(pthread_self(), SIGUSR1));
	PI("nm6.handler_hits", nm6_hits);
	PI("nm6.kill_sig0", pthread_kill(pthread_self(), 0));
}

/* ---- misc SPI 6 ------------------------------------------------------- */

static void *
ms6_worker(void *a)
{
	int *out = a;

	out[0] = pthread_main_np();
	out[1] = (pthread_main_thread_np() == pthread_self());
	out[2] = pthread_is_threaded_np();
	return NULL;
}

static void
ms6_case(void)
{
	int fd, out[3]; pthread_t t; char cwd[PATH_MAX];
	uint64_t id1 = 0, id2 = 0;
	size_t cpu = 0;
	void *v = NULL;

	out[0] = out[1] = out[2] = -1;
	PI("ms6.main_np", pthread_main_np());
	PI("ms6.main_thread_eq_self", pthread_main_thread_np() == pthread_self());
	PI("ms6.is_threaded_before", pthread_is_threaded_np());
	PI("ms6.chdir_usr", pthread_chdir_np("/usr"));
	fd = open(".", O_RDONLY);
	PI("ms6.chdir_root", pthread_chdir_np("/"));
	cwd[0] = 0;
	PI("ms6.getcwd_rc", getcwd(cwd, sizeof cwd) != NULL);
	PI("ms6.cwd_root", strcmp(cwd, "/") == 0);
	PI("ms6.fchdir_back", pthread_fchdir_np(fd));
	cwd[0] = 0;
	PI("ms6.getcwd_back_rc", getcwd(cwd, sizeof cwd) != NULL);
	PI("ms6.cwd_back_usr", strcmp(cwd, "/usr") == 0);
	errno = 0;
	PI("ms6.fchdir_bad", pthread_fchdir_np(-1));
	PI("ms6.fchdir_bad_errno", errno);
	close(fd);
	PI("ms6.setconc_0", pthread_setconcurrency(0));
	PI("ms6.getconc_0", pthread_getconcurrency());
	PI("ms6.setconc_m2", pthread_setconcurrency(-2));
	PI("ms6.mach_thread_gt0", pthread_mach_thread_np(pthread_self()) > 0);
	PI("ms6.jit_protect_supported", pthread_jit_write_protect_supported_np());
	PI("ms6.cpu_rc", pthread_cpu_number_np(&cpu));
	PI("ms6.cpu_lt_256", cpu < 256);
	PI("ms6.threadid_main_rc", pthread_threadid_np(NULL, &id1));
	PI("ms6.threadid_main_gt0", id1 > 0);
	PI("ms6.create", pthread_create(&t, NULL, ms6_worker, out));
	PI("ms6.join", pthread_join(t, &v));
	PI("ms6.worker_main_np", out[0]);
	PI("ms6.worker_main_thread_eq", out[1]);
	PI("ms6.is_threaded_worker", out[2]);
	PI("ms6.is_threaded_after_join", pthread_is_threaded_np());
	PI("ms6.threadid_after_rc", pthread_threadid_np(NULL, &id2));
	PI("ms6.threadid_same", id1 == id2);
}

/* ---- dlsym surface 7 -------------------------------------------------- */

static void
dg7_case(void)
{
	static const char *names[] = {
		"_pthread_self",
		"_pthread_set_properties_self",
		"_pthread_setspecific_static",
		"_pthread_exit_if_canceled",
		"_pthread_qos_class_encode",
		"_pthread_qos_class_decode",
		"_pthread_sched_pri_encode",
		"_pthread_sched_pri_decode",
		"_pthread_workqueue_supported",
		"_pthread_workqueue_setkill",
		"_pthread_workloop_create",
		"_pthread_clear_qos_tsd",
		"pthread_attr_setcpupercent_np",
		"pthread_attr_setworkinterval_np",
		"pthread_attr_get_qos_class_np",
		"pthread_attr_set_qos_class_np",
		"pthread_get_qos_class_np",
		"pthread_set_qos_class_np",
		"pthread_threadid_np",
		"pthread_getspecific",
		"pthread_setspecific",
		"pthread_once",
		"pthread_key_create",
		"pthread_key_delete",
		"pthread_cancel",
		"pthread_exit",
		"pthread_join",
		"pthread_mutex_timedlock",
		"pthread_jit_write_protect_np",
		"pthread_create_with_workgroup_np",
		"pthread_dependency_init_np",
		"pthread_dependency_wait_np",
		"pthread_dependency_fulfill_np",
		"pthread_install_workgroup_functions_np",
		"posix_spawnattr_get_qos_class_np",
		"posix_spawnattr_set_qos_class_np",
		"qos_class_self",
		"sched_yield",
		"sigwait",
		"thread_start",
		"cthread_yield",
	};
	size_t i;

	for (i = 0; i < sizeof names / sizeof names[0]; i++) {
		char id[128];

		snprintf(id, sizeof id, "dg7.%s", names[i]);
		raw_int(id, has(names[i]));
	}
}

static void
run_all(void)
{
	run("attr_more6", at6_case);
	run("mutex_more6", mx6_case);
	run("rwlock_more6", rw6_case);
	run("cond_more6", cd6_case);
	run("once_key6", ok6_case);
	run("cleanup_pop6", cl6_pop_case);
	run("cleanup_exit6", cl6_exit_case);
	run("cleanup_tc6", cl6_tc_case);
	run("qos_more6", qo6_case);
	run("qos_endnull6", qo6b_case);
	run("sem_more6", sm6_case);
	run("fork_more6", fx6_case);
	run("cancel_more6", cn6_case);
	run("cancel_self6", cn6_self_case);
	run("cancel_self_disabled6", cn6_self_disabled_case);
	run("cancel_types6", cn6_types_case);
	run("stack_more6", sk6_case);
	run("name_mask6", nm6_case);
	run("misc_spi6", ms6_case);
	run("symbol_gaps7", dg7_case);
}

static int
guest_extra_symbol(const char *g, const char *o)
{
	const char *ge, *oe;

	if (strncmp(g, "dg7.", 4) != 0 || strncmp(o, "dg7.", 4) != 0)
		return 0;
	ge = strchr(g, '=');
	oe = strchr(o, '=');
	if (ge == NULL || oe == NULL || ge - g != oe - o || strncmp(g, o, ge - g) != 0)
		return 0;
	if (strcmp(ge, "=0\n") != 0 || strcmp(oe, "=1\n") != 0)
		return 0;
	return 1;
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0, known = 0;

	if (gold == NULL) {
		P("C303-SURVEY golden=missing %s", golden_path);
		return 1;
	}
	while (1) {
		char *gr = fgets(g, sizeof g, gold);
		char *or = fgets(o, sizeof o, got);

		if (gr == NULL && or == NULL)
			break;
		n++;
		if (gr == NULL || or == NULL || strcmp(g, o) != 0) {
			if (gr != NULL && or != NULL && guest_extra_symbol(g, o)) {
				known++;
				continue;
			}
			diffs++;
			if (diffs <= 60) {
				P("DIFF %d golden=%s", n, gr ? g : "<eof>");
				P("DIFF %d got   =%s", n, or ? o : "<eof>");
			}
			if (gr == NULL)
				break;
			if (or == NULL) {
				while (fgets(g, sizeof g, gold))
					n++;
				break;
			}
		}
	}
	fclose(gold);
	if (known > 0)
		P("C303-KNOWN guest-extra=%d", known);
	P("C303-SURVEY lines=%d diffs=%d", n, diffs);
	P("C303-%s", diffs == 0 ? "PASS" : "FAIL");
	return diffs != 0;
}

int
main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc > 2 && strcmp(argv[1], "--check") == 0) {
		FILE *tmp = tmpfile();
		int saved = dup(1);

		if (tmp == NULL || saved < 0 || dup2(fileno(tmp), 1) < 0)
			return 2;
		run_all();
		fflush(stdout);
		dup2(saved, 1);
		close(saved);
		rewind(tmp);
		int bad = compare(tmp, argv[2]);

		fclose(tmp);
		return bad ? 1 : 0;
	}
	run_all();
	return 0;
}

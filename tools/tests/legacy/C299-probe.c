/*
 * C299: libsystem_pthread breadth 11 - differential probe for what C291 left
 * unpinned: attr scheduling policy/param and stack defaults, mutex protocol
 * and policy attrs, rwlock pshared/held edges, cond clock and relative edges,
 * once/key guards, cleanup stack depth, QoS override on other threads,
 * semaphore wait/timeout matrix, fork/exec inheritance, cancellation state
 * machine and cancel points, thread stack sizes, naming/signal masks, misc
 * SPI and the remaining dlsym surface.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing are
 * printed. Every case runs in a forked child so a crash or deadlock in one
 * area cannot truncate the rest.
 *
 * Usage: C299-probe                 print all checks
 *        C299-probe --check GOLDEN  compare with the host golden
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
#include <pthread/introspection.h>
#include <pthread/qos.h>
#include <pthread/spawn.h>
#include <pthread/stack_np.h>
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

#define P(...) do { printf(__VA_ARGS__); printf("\n"); } while (0)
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

/* ---- attr scheduling policy / param 4 --------------------------------- */

static void
as4_worker(void)
{
	struct sched_param sp;
	int pol = -1;

	sp.sched_priority = -1;
	pthread_getschedparam(pthread_self(), &pol, &sp);
	raw_int("as4.worker_pol", pol);
	raw_int("as4.worker_prio", sp.sched_priority);
}

static void
attr_sched4_case(void)
{
	pthread_attr_t a;
	struct sched_param sp;
	int pol, inh;

	PI("as4.init", pthread_attr_init(&a));
	pol = -1;
	PI("as4.getpol_default_rc", pthread_attr_getschedpolicy(&a, &pol));
	PI("as4.getpol_default", pol);
	sp.sched_priority = -1;
	PI("as4.getparam_default_rc", pthread_attr_getschedparam(&a, &sp));
	PI("as4.getparam_default", sp.sched_priority);
	inh = -1;
	PI("as4.getinherit_default_rc", pthread_attr_getinheritsched(&a, &inh));
	PI("as4.getinherit_default", inh);
	PI("as4.setpol_fifo", pthread_attr_setschedpolicy(&a, SCHED_FIFO));
	pol = -1;
	pthread_attr_getschedpolicy(&a, &pol);
	PI("as4.pol_after_fifo", pol);
	PI("as4.setpol_99", pthread_attr_setschedpolicy(&a, 99));
	pol = -1;
	pthread_attr_getschedpolicy(&a, &pol);
	PI("as4.pol_after_99", pol);
	PI("as4.setpol_rr", pthread_attr_setschedpolicy(&a, SCHED_RR));
	sp.sched_priority = 47;
	PI("as4.setparam_47", pthread_attr_setschedparam(&a, &sp));
	sp.sched_priority = -1;
	PI("as4.getparam_rc", pthread_attr_getschedparam(&a, &sp));
	PI("as4.param_after_47", sp.sched_priority);
	sp.sched_priority = -5;
	PI("as4.setparam_m5", pthread_attr_setschedparam(&a, &sp));
	sp.sched_priority = -1;
	pthread_attr_getschedparam(&a, &sp);
	PI("as4.param_after_m5", sp.sched_priority);
	PI("as4.setinherit_explicit", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	inh = -1;
	pthread_attr_getinheritsched(&a, &inh);
	PI("as4.inherit_after_explicit", inh);
	{
		pthread_t t;
		int rc;

		PI("as4.setpol_other", pthread_attr_setschedpolicy(&a, SCHED_OTHER));
		sp.sched_priority = 0;
		PI("as4.setparam_0", pthread_attr_setschedparam(&a, &sp));
		rc = pthread_create(&t, &a, (void *(*)(void *))as4_worker, NULL);
		PI("as4.create_explicit", rc);
		if (rc == 0)
			PI("as4.join_explicit", pthread_join(t, NULL));
	}
	PI("as4.destroy", pthread_attr_destroy(&a));
}

/* ---- attr stack defaults 4 -------------------------------------------- */

static void
attr_stack4_case(void)
{
	pthread_attr_t a;
	size_t sz, g;
	void *addr;

	PI("st4.init", pthread_attr_init(&a));
	g = (size_t)-1;
	PI("st4.getguard_default_rc", pthread_attr_getguardsize(&a, &g));
	PI("st4.guard_default", g);
	PI("st4.setguard_2p", pthread_attr_setguardsize(&a, 32768));
	g = 0;
	pthread_attr_getguardsize(&a, &g);
	PI("st4.guard_after_2p", g);
	PI("st4.setguard_1", pthread_attr_setguardsize(&a, 1));
	g = 0;
	pthread_attr_getguardsize(&a, &g);
	PI("st4.guard_after_1", g);
	PI("st4.setguard_max", pthread_attr_setguardsize(&a, (size_t)-1));
	g = 0;
	pthread_attr_getguardsize(&a, &g);
	PI("st4.guard_after_max_eq", g == (size_t)-1);

	addr = (void *)1;
	sz = 1;
	PI("st4.getstack_fresh_rc", pthread_attr_getstack(&a, &addr, &sz));
	PI("st4.getstack_fresh_null", addr == NULL);
	PI("st4.getstack_fresh_size", sz);

	PI("st4.setstack_min", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	sz = 0;
	pthread_attr_getstacksize(&a, &sz);
	PI("st4.size_after_min", sz);
	PI("st4.setstack_1", pthread_attr_setstacksize(&a, 1));
	sz = 0;
	pthread_attr_getstacksize(&a, &sz);
	PI("st4.size_after_1", sz);
	PI("st4.setstack_max", pthread_attr_setstacksize(&a, (size_t)-1));
	sz = 0;
	pthread_attr_getstacksize(&a, &sz);
	PI("st4.size_after_max_eq", sz == (size_t)-1);
	PI("st4.destroy", pthread_attr_destroy(&a));
}

/* ---- mutex protocol / policy 4 ---------------------------------------- */

static void
mutex_protocol4_case(void)
{
	pthread_mutex_t m;
	pthread_mutexattr_t ma;
	int v, ceil, old, rc;

	PI("mp4.init", pthread_mutexattr_init(&ma));
	v = -1;
	PI("mp4.getproto_default_rc", pthread_mutexattr_getprotocol(&ma, &v));
	PI("mp4.proto_default", v);
	PI("mp4.setproto_protect", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_PROTECT));
	v = -1;
	pthread_mutexattr_getprotocol(&ma, &v);
	PI("mp4.proto_after_protect", v);
	PI("mp4.setceil_20", pthread_mutexattr_setprioceiling(&ma, 20));
	v = -1;
	pthread_mutexattr_getprioceiling(&ma, &v);
	PI("mp4.ceil_after_20", v);
	rc = pthread_mutex_init(&m, &ma);
	PI("mp4.mutex_init_protect", rc);
	if (rc == 0) {
		ceil = -1;
		PI("mp4.mutex_getceil_rc", pthread_mutex_getprioceiling(&m, &ceil));
		PI("mp4.mutex_getceil_init", ceil);
		PI("mp4.mutex_lock", pthread_mutex_lock(&m));
		old = -1;
		PI("mp4.mutex_setceil_locked", pthread_mutex_setprioceiling(&m, 30, &old));
		PI("mp4.mutex_setceil_old", old);
		PI("mp4.mutex_unlock", pthread_mutex_unlock(&m));
		ceil = -1;
		pthread_mutex_getprioceiling(&m, &ceil);
		PI("mp4.mutex_getceil_after", ceil);
		PI("mp4.mutex_destroy", pthread_mutex_destroy(&m));
	}
	PI("mp4.setproto_inherit", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT));
	v = -1;
	pthread_mutexattr_getprotocol(&ma, &v);
	PI("mp4.proto_after_inherit", v);
	rc = pthread_mutex_init(&m, &ma);
	PI("mp4.mutex_init_inherit", rc);
	if (rc == 0) {
		PI("mp4.inherit_lock", pthread_mutex_lock(&m));
		PI("mp4.inherit_unlock", pthread_mutex_unlock(&m));
		PI("mp4.inherit_destroy", pthread_mutex_destroy(&m));
	}
	PI("mp4.setproto_99", pthread_mutexattr_setprotocol(&ma, 99));
	v = -1;
	pthread_mutexattr_getprotocol(&ma, &v);
	PI("mp4.proto_after_99", v);

	{
		int (*setpol)(pthread_mutexattr_t *, int) =
		    (int (*)(pthread_mutexattr_t *, int))
		    dlsym(RTLD_DEFAULT, "pthread_mutexattr_setpolicy_np");
		int (*getpol)(pthread_mutexattr_t *, int *) =
		    (int (*)(pthread_mutexattr_t *, int *))
		    dlsym(RTLD_DEFAULT, "pthread_mutexattr_getpolicy_np");

		PI("mp4.has_policy", setpol != NULL && getpol != NULL);
		if (setpol && getpol) {
			v = -1;
			PI("mp4.getpol_default_rc", getpol(&ma, &v));
			PI("mp4.pol_default", v);
			PI("mp4.setpol_firstfit", setpol(&ma, 1));
			v = -1;
			getpol(&ma, &v);
			PI("mp4.pol_after_1", v);
			PI("mp4.setpol_99", setpol(&ma, 99));
			v = -1;
			getpol(&ma, &v);
			PI("mp4.pol_after_99", v);
		}
	}
	PI("mp4.attr_destroy", pthread_mutexattr_destroy(&ma));
}

/* ---- rwlock more 4 ---------------------------------------------------- */

static pthread_rwlock_t rw4_l = PTHREAD_RWLOCK_INITIALIZER;
static volatile int rw4_stage, rw4_rel;
static int rw4_res[2];

static void *
rw4_reader(void *a)
{
	(void)a;
	rw4_res[0] = pthread_rwlock_rdlock(&rw4_l);
	rw4_stage = 1;
	while (!rw4_rel)
		sched_yield();
	rw4_res[1] = pthread_rwlock_unlock(&rw4_l);
	return NULL;
}

static void
rwlock_more4_case(void)
{
	pthread_rwlockattr_t ra;
	pthread_rwlock_t w;
	pthread_t t;
	struct timespec ts;
	int ps;

	PI("rw4.attr_init", pthread_rwlockattr_init(&ra));
	PI("rw4.setps_99", pthread_rwlockattr_setpshared(&ra, 99));
	ps = -1;
	pthread_rwlockattr_getpshared(&ra, &ps);
	PI("rw4.ps_after_99", ps);
	PI("rw4.setps_m1", pthread_rwlockattr_setpshared(&ra, -1));
	ps = -1;
	pthread_rwlockattr_getpshared(&ra, &ps);
	PI("rw4.ps_after_m1", ps);
	PI("rw4.attr_destroy", pthread_rwlockattr_destroy(&ra));

	PI("rw4.init", pthread_rwlock_init(&w, NULL));
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	{
		int (*trd)(pthread_rwlock_t *, const struct timespec *) =
		    (int (*)(pthread_rwlock_t *, const struct timespec *))
		    dlsym(RTLD_DEFAULT, "pthread_rwlock_timedrdlock");
		int (*twr)(pthread_rwlock_t *, const struct timespec *) =
		    (int (*)(pthread_rwlock_t *, const struct timespec *))
		    dlsym(RTLD_DEFAULT, "pthread_rwlock_timedwrlock");
		int (*rrd)(pthread_rwlock_t *, const struct timespec *) =
		    (int (*)(pthread_rwlock_t *, const struct timespec *))
		    dlsym(RTLD_DEFAULT, "pthread_rwlock_reltimedrdlock_np");
		int (*rwr)(pthread_rwlock_t *, const struct timespec *) =
		    (int (*)(pthread_rwlock_t *, const struct timespec *))
		    dlsym(RTLD_DEFAULT, "pthread_rwlock_reltimedwrlock_np");

		PI("rw4.has_timedrd", trd != NULL);
		PI("rw4.has_timedwr", twr != NULL);
		PI("rw4.has_relrd", rrd != NULL);
		PI("rw4.has_relwr", rwr != NULL);
		if (trd) {
			PI("rw4.timedrd_free", trd(&w, &ts));
			PI("rw4.timedrd_unlock", pthread_rwlock_unlock(&w));
			ts.tv_nsec = 1000000000;
			PI("rw4.timedrd_nsec1e9", trd(&w, &ts));
			ts.tv_nsec = 0;
		}
		if (twr) {
			PI("rw4.timedwr_free", twr(&w, &ts));
			PI("rw4.timedwr_unlock", pthread_rwlock_unlock(&w));
		}
		if (rrd) {
			struct timespec z = { 0, 0 };
			PI("rw4.relrd_free", rrd(&w, &z));
			PI("rw4.relrd_unlock", pthread_rwlock_unlock(&w));
		}
		if (rwr) {
			struct timespec z = { 0, 0 };
			PI("rw4.relwr_free", rwr(&w, &z));
			PI("rw4.relwr_unlock", pthread_rwlock_unlock(&w));
		}
	}

	rw4_stage = rw4_rel = 0;
	rw4_res[0] = rw4_res[1] = -1;
	PI("rw4.rd_create", pthread_create(&t, NULL, rw4_reader, NULL));
	while (!rw4_stage)
		sched_yield();
	PI("rw4.rd_rc", rw4_res[0]);
	PI("rw4.trywr_other_reader", pthread_rwlock_trywrlock(&rw4_l));
	PI("rw4.tryrd_other_reader", pthread_rwlock_tryrdlock(&rw4_l));
	PI("rw4.tryrd_unlock", pthread_rwlock_unlock(&rw4_l));
	rw4_rel = 1;
	PI("rw4.rd_join", pthread_join(t, NULL));
	PI("rw4.rd_unlock_rc", rw4_res[1]);
	PI("rw4.destroy", pthread_rwlock_destroy(&w));
	PI("rw4.destroy_twice", pthread_rwlock_destroy(&w));
}

/* ---- cond more 4 ------------------------------------------------------ */

static volatile int cd4_rel;

static void *
cd4_idle_worker(void *a)
{
	(void)a;
	while (!cd4_rel)
		sched_yield();
	return NULL;
}

static void
cond_more4_case(void)
{
	pthread_cond_t c;
	pthread_condattr_t ca;
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	struct timespec ts;
	int ps;

	PI("cd4.attr_init", pthread_condattr_init(&ca));
	PI("cd4.setps_99", pthread_condattr_setpshared(&ca, 99));
	ps = -1;
	pthread_condattr_getpshared(&ca, &ps);
	PI("cd4.ps_after_99", ps);
	PI("cd4.cond_init_attr", pthread_cond_init(&c, &ca));
	{
		int (*setclock)(pthread_condattr_t *, clockid_t) =
		    (int (*)(pthread_condattr_t *, clockid_t))
		    dlsym(RTLD_DEFAULT, "pthread_condattr_setclock");

		PI("cd4.has_setclock", setclock != NULL);
		if (setclock) {
			PI("cd4.setclock_mono", setclock(&ca, CLOCK_MONOTONIC));
			PI("cd4.setclock_99", setclock(&ca, 99));
		}
	}
	{
		int (*mtw)(pthread_cond_t *, pthread_mutex_t *, const struct timespec *) =
		    (int (*)(pthread_cond_t *, pthread_mutex_t *, const struct timespec *))
		    dlsym(RTLD_DEFAULT, "pthread_cond_timedwait_monotonic_np");

		PI("cd4.has_mono_timedwait", mtw != NULL);
		PI("cd4.m_lock", pthread_mutex_lock(&m));
		if (mtw) {
			clock_gettime(CLOCK_MONOTONIC, &ts);
			ts.tv_sec -= 1;
			PI("cd4.mono_past", mtw(&c, &m, &ts));
		}
		ts.tv_sec = 1;
		ts.tv_nsec = 0;
		PI("cd4.timedwait_past2", pthread_cond_timedwait(&c, &m, &ts));
		PI("cd4.m_unlock", pthread_mutex_unlock(&m));
	}
	{
		pthread_t t;

		cd4_rel = 0;
		PI("cd4.idle_create", pthread_create(&t, NULL, cd4_idle_worker, NULL));
		PI("cd4.signal_thread_idle", pthread_cond_signal_thread_np(&c, t));
		cd4_rel = 1;
		PI("cd4.idle_join", pthread_join(t, NULL));
	}
	PI("cd4.cond_destroy", pthread_cond_destroy(&c));
	PI("cd4.attr_destroy", pthread_condattr_destroy(&ca));
	PI("cd4.m_destroy", pthread_mutex_destroy(&m));
}

/* ---- once / key guards 4 ---------------------------------------------- */

static pthread_once_t ok4_once = PTHREAD_ONCE_INIT;
static pthread_key_t ok4_key;
static int ok4_cnt, ok4_destr;

static void
ok4_init_fn(void)
{
	ok4_cnt++;
}

static void
ok4_destr_fn(void *a)
{
	(void)a;
	ok4_destr++;
}

static void *
ok4_null_worker(void *a)
{
	(void)a;
	pthread_setspecific(ok4_key, NULL);
	return NULL;
}

static void
once_key4_case(void)
{
	pid_t p;
	int st = 0;
	pthread_t t;
	pthread_key_t k;

	ok4_cnt = 0;
	p = fork();
	if (p == 0) {
		pthread_once(&ok4_once, ok4_init_fn);
		raw_int("ok4.child_ran", ok4_cnt);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("ok4.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("ok4.parent_cnt_before", ok4_cnt);
	pthread_once(&ok4_once, ok4_init_fn);
	PI("ok4.parent_cnt_after", ok4_cnt);

	ok4_destr = 0;
	PI("ok4.key_create_unset", pthread_key_create(&k, ok4_destr_fn));
	PI("ok4.key_delete_unset", pthread_key_delete(k));
	PI("ok4.destr_after_unset_delete", ok4_destr);

	ok4_destr = 0;
	PI("ok4.key_create_null", pthread_key_create(&ok4_key, ok4_destr_fn));
	PI("ok4.null_worker_create", pthread_create(&t, NULL, ok4_null_worker, NULL));
	PI("ok4.null_worker_join", pthread_join(t, NULL));
	PI("ok4.destr_after_null", ok4_destr);
	PI("ok4.key_delete", pthread_key_delete(ok4_key));
}

/* ---- cleanup stack depth 5 -------------------------------------------- */

static char cd5_log[160];

static void
cd5_h(void *a)
{
	strlcat(cd5_log, (const char *)a, sizeof cd5_log);
}

static void
cd5_recurse(int n)
{
	char tag[2] = { (char)('a' + (n % 26)), 0 };

	pthread_cleanup_push(cd5_h, tag);
	if (n > 0)
		cd5_recurse(n - 1);
	pthread_cleanup_pop(1);
}

static void
cd5_recurse_exit(int n)
{
	char tag[2] = { (char)('a' + (n % 26)), 0 };

	pthread_cleanup_push(cd5_h, tag);
	if (n > 0)
		cd5_recurse_exit(n - 1);
	else
		pthread_exit(NULL);
	pthread_cleanup_pop(0);
}

static void *
cd5_exit_worker(void *a)
{
	(void)a;
	cd5_recurse_exit(63);
	return NULL;
}

static void
cleanup_depth5_case(void)
{
	char pop_log[160];
	pthread_t t;

	cd5_log[0] = 0;
	cd5_recurse(63);
	PI("cd5.pop_len", (int)strlen(cd5_log));
	PI("cd5.pop_first", cd5_log[0]);
	PI("cd5.pop_last", cd5_log[strlen(cd5_log) - 1]);
	strlcpy(pop_log, cd5_log, sizeof pop_log);

	cd5_log[0] = 0;
	PI("cd5.exit_create", pthread_create(&t, NULL, cd5_exit_worker, NULL));
	PI("cd5.exit_join", pthread_join(t, NULL));
	PI("cd5.exit_len", (int)strlen(cd5_log));
	PI("cd5.exit_first", cd5_log[0]);
	PI("cd5.exit_last", cd5_log[strlen(cd5_log) - 1]);
	PI("cd5.exit_order_eq_pop", strcmp(cd5_log, pop_log) == 0);
}

/* ---- QoS override / role corners 5 ------------------------------------ */

static volatile int qo5_stage, qo5_rel;
static qos_class_t qo5_cls;
static int qo5_relpri;

static void *
qo5_worker(void *a)
{
	qos_class_t q;
	int r;

	(void)a;
	pthread_get_qos_class_np(pthread_self(), &q, &r);
	qo5_cls = q;
	qo5_relpri = r;
	qo5_stage = 1;
	while (!qo5_rel)
		sched_yield();
	return NULL;
}

static void
qos_override5_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	qos_class_t q;
	int rel;
	pthread_override_t tok;

	PI("qo5.attr_init", pthread_attr_init(&a));
	PI("qo5.attr_set_99", pthread_attr_set_qos_class_np(&a, (qos_class_t)99, 0));
	q = 0;
	rel = 99;
	pthread_attr_get_qos_class_np(&a, &q, &rel);
	P("qo5.attr_after_99=%d,%d", (int)q, rel);
	PI("qo5.attr_set_util", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 0));
	qo5_stage = qo5_rel = 0;
	qo5_cls = 0;
	qo5_relpri = 99;
	PI("qo5.create", pthread_create(&t, &a, qo5_worker, NULL));
	while (!qo5_stage)
		sched_yield();
	P("qo5.worker_class=%d", (int)qo5_cls);
	PI("qo5.worker_class_util", qo5_cls == QOS_CLASS_UTILITY);
	q = 0;
	rel = 99;
	PI("qo5.get_other_rc", pthread_get_qos_class_np(t, &q, &rel));
	PI("qo5.other_eq_worker", q == qo5_cls);
	PI("qo5.set_other", pthread_set_qos_class_np(t, QOS_CLASS_USER_INITIATED, 0));
	q = 0;
	rel = 99;
	pthread_get_qos_class_np(t, &q, &rel);
	P("qo5.other_after_set=%d", (int)q);
	tok = pthread_override_qos_class_start_np(t, QOS_CLASS_USER_INTERACTIVE, 0);
	PI("qo5.ov_other_nonnull", tok != NULL);
	PI("qo5.ov_other_end", tok ? pthread_override_qos_class_end_np(tok) : -1);
	qo5_rel = 1;
	PI("qo5.join", pthread_join(t, NULL));
	PI("qo5.attr_destroy", pthread_attr_destroy(&a));

	tok = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UNSPECIFIED, 0);
	PI("qo5.ov_self_unspec_nonnull", tok != NULL);
	PI("qo5.ov_self_unspec_end", tok ? pthread_override_qos_class_end_np(tok) : -1);
	PI("qo5.main_class_eq_main", qos_class_main() == qos_class_self());
	PI("qo5.set_self_default", pthread_set_qos_class_self_np(QOS_CLASS_DEFAULT, 0));
	PI("qo5.max_flags1_gt0", pthread_qos_max_parallelism(QOS_CLASS_DEFAULT, 1) > 0);
	PI("qo5.tc_flags1_ge0", pthread_time_constraint_max_parallelism(1) >= 0);
}

/* ---- semaphore wait / timeout matrix 4 -------------------------------- */

static sem_t *sw4_s;
static int sw4_res;

static void *
sw4_waiter(void *a)
{
	(void)a;
	sw4_res = sw4_s ? sem_wait(sw4_s) : -2;
	return NULL;
}

static void
sem_wait4_case(void)
{
	char name[64], longname[80];
	sem_t *s, *s2;
	struct timespec ts;
	pthread_t t;

	snprintf(name, sizeof name, "/c299-sem-%d", (int)getpid());
	sem_unlink(name);
	s = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	PI("sm4.open", s != SEM_FAILED);
	if (s == SEM_FAILED)
		return;
	PI("sm4.post", sem_post(s));
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	{
		int (*tw)(sem_t *, const struct timespec *) =
		    (int (*)(sem_t *, const struct timespec *))
		    dlsym(RTLD_DEFAULT, "sem_timedwait");

		PI("sm4.has_timedwait", tw != NULL);
		if (tw) {
			PI("sm4.timedwait_avail", tw(s, &ts));
			ts.tv_sec = 0;
			ts.tv_nsec = 1000000000;
			PI("sm4.timedwait_nsec1e9", tw(s, &ts));
			ts.tv_sec = 1;
			ts.tv_nsec = 0;
			errno = 0;
			PI("sm4.timedwait_empty_past", tw(s, &ts));
			PI("sm4.timedwait_empty_errno", errno);
		}
	}
	s2 = sem_open(name, 0);
	PI("sm4.reopen", s2 != SEM_FAILED);
	if (s2 != SEM_FAILED) {
		PI("sm4.post_s", sem_post(s));
		PI("sm4.trywait_s2", sem_trywait(s2));
		errno = 0;
		PI("sm4.trywait_s2_empty", sem_trywait(s2));
		PI("sm4.trywait_s2_errno", errno);
		PI("sm4.close_s2", sem_close(s2));
	}

	sw4_s = s;
	sw4_res = -1;
	PI("sm4.waiter_create", pthread_create(&t, NULL, sw4_waiter, NULL));
	PI("sm4.post_waiter", sem_post(s));
	PI("sm4.waiter_join", pthread_join(t, NULL));
	PI("sm4.waiter_rc", sw4_res);

	snprintf(longname, sizeof longname, "/c299-%064d", 0);
	errno = 0;
	PI("sm4.open_long", sem_open(longname, O_CREAT | O_EXCL, 0600, 0) == SEM_FAILED);
	PI("sm4.open_long_errno", errno);

	PI("sm4.unlink", sem_unlink(name));
	errno = 0;
	PI("sm4.unlink_twice", sem_unlink(name));
	PI("sm4.unlink_twice_errno", errno);
	PI("sm4.close", sem_close(s));
}

/* ---- fork / exec inheritance 4 --------------------------------------- */

static volatile int fx4_stage, fx4_rel;
static char fx4_gprep[8], fx4_gpar[8], fx4_gchi[8];

static void *
fx4_blocker(void *a)
{
	pthread_mutex_t *m = a;

	pthread_mutex_lock(m);
	fx4_stage = 1;
	while (!fx4_rel)
		sched_yield();
	pthread_mutex_unlock(m);
	return NULL;
}

static void fx4_ga(void) { strlcat(fx4_gprep, "A", sizeof fx4_gprep); }
static void fx4_gb(void) { strlcat(fx4_gpar, "B", sizeof fx4_gpar); }
static void fx4_gc(void) { strlcat(fx4_gchi, "C", sizeof fx4_gchi); }

static void
fork_exec4_case(void)
{
	pid_t p;
	int st = 0;
	pthread_mutex_t m;
	pthread_t t;
	sigset_t set;

	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	PI("fx4.block", pthread_sigmask(SIG_BLOCK, &set, NULL));
	p = fork();
	if (p == 0) {
		sigset_t c;

		sigprocmask(SIG_SETMASK, NULL, &c);
		raw_int("fx4.child_usr2_blocked", sigismember(&c, SIGUSR2));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx4.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx4.unblock", pthread_sigmask(SIG_UNBLOCK, &set, NULL));

	PI("fx4.m_init", pthread_mutex_init(&m, NULL));
	fx4_stage = fx4_rel = 0;
	PI("fx4.blocker_create", pthread_create(&t, NULL, fx4_blocker, &m));
	while (!fx4_stage)
		sched_yield();
	p = fork();
	if (p == 0) {
		raw_int("fx4.child_mutex_trylock", pthread_mutex_trylock(&m));
		raw_int("fx4.child_mutex_unlock", pthread_mutex_unlock(&m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx4.child_mutex_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	fx4_rel = 1;
	PI("fx4.blocker_join", pthread_join(t, NULL));
	PI("fx4.m_destroy", pthread_mutex_destroy(&m));

	p = fork();
	if (p == 0) {
		execl("/usr/bin/true", "true", (char *)NULL);
		_exit(127);
	}
	waitpid(p, &st, 0);
	PI("fx4.exec_child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	{
		char *argv[] = { (char *)"true", NULL };
		char *envp[] = { (char *)"PATH=/usr/bin:/bin", NULL };
		pid_t sp = -1;
		int rc = posix_spawnp(&sp, "true", NULL, NULL, argv, envp);

		PI("fx4.spawnp_rc", rc);
		PI("fx4.spawnp_pid_gt0", sp > 0);
		if (rc == 0) {
			int sst = 0;

			waitpid(sp, &sst, 0);
			PI("fx4.spawnp_exit", WIFEXITED(sst) ? WEXITSTATUS(sst) : -1);
		}
	}

	fx4_gprep[0] = fx4_gpar[0] = fx4_gchi[0] = 0;
	p = fork();
	if (p == 0) {
		pid_t gp;

		pthread_atfork(fx4_ga, fx4_gb, fx4_gc);
		gp = fork();
		if (gp == 0) {
			raw_str("fx4.gchild_prep", fx4_gprep);
			raw_str("fx4.gchild_handlers", fx4_gchi);
			_exit(0);
		}
		int gst = 0;

		waitpid(gp, &gst, 0);
		raw_str("fx4.gp_parent_handlers", fx4_gpar);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx4.gchild_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	PI("fx4.m_init2", pthread_mutex_init(&m, NULL));
	fx4_stage = fx4_rel = 0;
	PI("fx4.blocker_create2", pthread_create(&t, NULL, fx4_blocker, &m));
	while (!fx4_stage)
		sched_yield();
	p = fork();
	if (p == 0) {
		raw_int("fx4.child_is_threaded", pthread_is_threaded_np());
		_exit(0);
	}
	waitpid(p, &st, 0);
	fx4_rel = 1;
	PI("fx4.blocker_join2", pthread_join(t, NULL));
	PI("fx4.m_destroy2", pthread_mutex_destroy(&m));
}

/* ---- cancellation state machine / cancel points 5 --------------------- */

static pthread_cond_t cn5_c;
static volatile int cn5_h1;
static sem_t *cn5_sem;

static void
cn5_h(void *a)
{
	(void)a;
	cn5_h1++;
}

static void *
cn5_sem_waiter(void *a)
{
	(void)a;
	pthread_cleanup_push(cn5_h, NULL);
	sem_wait(cn5_sem);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn5_cond_waiter(void *a)
{
	pthread_mutex_t *m = a;
	struct timespec ts;

	pthread_cleanup_push(cn5_h, NULL);
	pthread_mutex_lock(m);
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec += 3600;
	pthread_cond_timedwait(&cn5_c, m, &ts);
	pthread_mutex_unlock(m);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn5_rw_waiter(void *a)
{
	pthread_rwlock_t *rw = a;

	pthread_cleanup_push(cn5_h, NULL);
	pthread_rwlock_wrlock(rw);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cancel_more5_case(void)
{
	pthread_t t;
	void *v;
	int old;

	{
		char name[64];

		snprintf(name, sizeof name, "/c299-cn-%d", (int)getpid());
		sem_unlink(name);
		cn5_sem = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	}
	PI("cn5.sem_open", cn5_sem != SEM_FAILED);
	if (cn5_sem != SEM_FAILED) {
		cn5_h1 = 0;
		PI("cn5.sem_create", pthread_create(&t, NULL, cn5_sem_waiter, NULL));
		PI("cn5.sem_cancel", pthread_cancel(t));
		v = NULL;
		PI("cn5.sem_join", pthread_join(t, &v));
		PI("cn5.sem_canceled", v == PTHREAD_CANCELED);
		PI("cn5.sem_handler", cn5_h1);
		sem_close(cn5_sem);
	}

	{
		pthread_mutex_t m;

		PI("cn5.m_init", pthread_mutex_init(&m, NULL));
		PI("cn5.cond_init", pthread_cond_init(&cn5_c, NULL));
		cn5_h1 = 0;
		PI("cn5.cond_create", pthread_create(&t, NULL, cn5_cond_waiter, &m));
		PI("cn5.cond_cancel", pthread_cancel(t));
		v = NULL;
		PI("cn5.cond_join", pthread_join(t, &v));
		PI("cn5.cond_canceled", v == PTHREAD_CANCELED);
		PI("cn5.cond_handler", cn5_h1);
		PI("cn5.cond_mutex_held", pthread_mutex_trylock(&m) == EBUSY);
		PI("cn5.cond_mutex_unlock", pthread_mutex_unlock(&m));
		PI("cn5.cond_destroy", pthread_cond_destroy(&cn5_c));
		PI("cn5.m_destroy", pthread_mutex_destroy(&m));
	}

	{
		pthread_rwlock_t rw;

		PI("cn5.rw_init", pthread_rwlock_init(&rw, NULL));
		PI("cn5.rw_rdlock", pthread_rwlock_rdlock(&rw));
		cn5_h1 = 0;
		PI("cn5.rw_create", pthread_create(&t, NULL, cn5_rw_waiter, &rw));
		PI("cn5.rw_cancel", pthread_cancel(t));
		PI("cn5.rw_unlock", pthread_rwlock_unlock(&rw));
		v = NULL;
		PI("cn5.rw_join", pthread_join(t, &v));
		PI("cn5.rw_canceled", v == PTHREAD_CANCELED);
		PI("cn5.rw_handler", cn5_h1);
		PI("cn5.rw_destroy", pthread_rwlock_destroy(&rw));
	}

	old = -1;
	PI("cn5.settype_async", pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &old));
	PI("cn5.old_type_deferred", old);
	old = -1;
	PI("cn5.settype_deferred", pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &old));
	PI("cn5.old_type_async", old);
	old = -1;
	PI("cn5.setstate_disable", pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old));
	PI("cn5.old_state_enabled", old);
	old = -1;
	PI("cn5.setstate_enable", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old));
	PI("cn5.old_state_disabled", old);
}

/* ---- stack size / guard edges 4 -------------------------------------- */

static void *
sk4_thread(void *a)
{
	size_t *out = a;

	out[0] = pthread_get_stacksize_np(pthread_self());
	out[1] = (size_t)((uintptr_t)pthread_get_stackaddr_np(pthread_self()) %
	    (uintptr_t)getpagesize() == 0);
	return NULL;
}

static void
stack_edges4_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	size_t out[2];
	size_t ps = (size_t)getpagesize();

	PI("sk4.init", pthread_attr_init(&a));
	PI("sk4.stack_min", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	out[0] = out[1] = 0;
	PI("sk4.create_min", pthread_create(&t, &a, sk4_thread, out));
	PI("sk4.join_min", pthread_join(t, NULL));
	PI("sk4.size_min_ge", out[0] >= (size_t)PTHREAD_STACK_MIN);
	PI("sk4.top_aligned_min", out[1]);
	PI("sk4.destroy", pthread_attr_destroy(&a));

	PI("sk4.init2", pthread_attr_init(&a));
	PI("sk4.guard_2p", pthread_attr_setguardsize(&a, 2 * ps));
	PI("sk4.stack_128k", pthread_attr_setstacksize(&a, 131072));
	out[0] = 0;
	PI("sk4.create2", pthread_create(&t, &a, sk4_thread, out));
	PI("sk4.join2", pthread_join(t, NULL));
	PI("sk4.size_2p_guard", out[0]);
	PI("sk4.destroy2", pthread_attr_destroy(&a));

	PI("sk4.init3", pthread_attr_init(&a));
	out[0] = 0;
	PI("sk4.create3", pthread_create(&t, &a, sk4_thread, out));
	PI("sk4.join3", pthread_join(t, NULL));
	PI("sk4.size_default", out[0]);
	PI("sk4.destroy3", pthread_attr_destroy(&a));

	PI("sk4.init4", pthread_attr_init(&a));
	PI("sk4.stack_1", pthread_attr_setstacksize(&a, 1));
	PI("sk4.create_1", pthread_create(&t, &a, sk4_thread, out));
	PI("sk4.destroy4", pthread_attr_destroy(&a));
}

/* ---- naming / signal masks 5 ----------------------------------------- */

static volatile int nm5_got, nm5_ready, nm5_go, nm5_done;

static void
nm5_handler(int sig)
{
	(void)sig;
	nm5_got = 1;
}

static void *
nm5_sig_worker(void *a)
{
	sigset_t s;

	(void)a;
	sigemptyset(&s);
	sigaddset(&s, SIGUSR1);
	pthread_sigmask(SIG_UNBLOCK, &s, NULL);
	nm5_ready = 1;
	while (!nm5_go)
		sched_yield();
	while (!nm5_got)
		sched_yield();
	nm5_done = 1;
	return NULL;
}

static void *
nm5_sigwait_worker(void *a)
{
	sigset_t s;
	int sig = -1;

	(void)a;
	sigemptyset(&s);
	sigaddset(&s, SIGUSR2);
	pthread_sigmask(SIG_BLOCK, &s, NULL);
	nm5_ready = 1;
	int rc = sigwait(&s, &sig);
	nm5_got = (rc == 0 && sig == SIGUSR2);
	return NULL;
}

static void *
nm5_idle(void *a)
{
	(void)a;
	return NULL;
}

static void
name_mask5_case(void)
{
	char buf[64], small[8];
	sigset_t s;
	pthread_t t;
	int r;

	PI("nm5.setname_63", pthread_setname_np(
	    "012345678901234567890123456789012345678901234567890123456789012"));
	PI("nm5.getname_64_rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm5.getname_64_len", (int)strlen(buf));
	PI("nm5.getname_8_rc", pthread_getname_np(pthread_self(), small, sizeof small));
	PI("nm5.getname_8_len", (int)strlen(small));
	PI("nm5.setname_64", pthread_setname_np(
	    "0123456789012345678901234567890123456789012345678901234567890123"));
	PI("nm5.reset", pthread_setname_np(""));
	PI("nm5.sigmask_null", pthread_sigmask(SIG_SETMASK, NULL, NULL));

	nm5_got = nm5_ready = nm5_go = nm5_done = 0;
	signal(SIGUSR1, nm5_handler);
	sigemptyset(&s);
	sigaddset(&s, SIGUSR1);
	PI("nm5.block_usr1", pthread_sigmask(SIG_BLOCK, &s, NULL));
	PI("nm5.handler_create", pthread_create(&t, NULL, nm5_sig_worker, NULL));
	while (!nm5_ready)
		sched_yield();
	PI("nm5.kill_usr1", kill(getpid(), SIGUSR1));
	nm5_go = 1;
	while (!nm5_done)
		sched_yield();
	PI("nm5.handler_ran", nm5_got);
	PI("nm5.handler_join", pthread_join(t, NULL));
	PI("nm5.unblock_usr1", pthread_sigmask(SIG_UNBLOCK, &s, NULL));

	nm5_got = nm5_ready = 0;
	sigemptyset(&s);
	sigaddset(&s, SIGUSR2);
	PI("nm5.block_usr2", pthread_sigmask(SIG_BLOCK, &s, NULL));
	PI("nm5.sigwait_create", pthread_create(&t, NULL, nm5_sigwait_worker, NULL));
	while (!nm5_ready)
		sched_yield();
	PI("nm5.pthread_kill_usr2", pthread_kill(t, SIGUSR2));
	PI("nm5.sigwait_join", pthread_join(t, NULL));
	PI("nm5.sigwait_got", nm5_got);
	PI("nm5.unblock_usr2", pthread_sigmask(SIG_UNBLOCK, &s, NULL));

	{
		pthread_t t2;

		PI("nm5.j_create", pthread_create(&t2, NULL, nm5_idle, NULL));
		PI("nm5.j_join", pthread_join(t2, NULL));
		r = pthread_kill(t2, 0);
		PI("nm5.kill_joined_rc", r);
	}
}

/* ---- misc SPI 4 ------------------------------------------------------- */

static void *
ms4_worker(void *a)
{
	(void)a;
	return (void *)42;
}

static void
misc_spi4_case(void)
{
	pthread_t t;
	void *v = NULL;
	int c0;

	pthread_yield_np();
	PI("ms4.main_np_after_yield", pthread_main_np());

	{
		int con = pthread_getconcurrency();

		PI("ms4.conc_initial_ge0", con >= 0);
		PI("ms4.setconc_4", pthread_setconcurrency(4));
		PI("ms4.conc_after_4", pthread_getconcurrency());
		PI("ms4.setconc_m1", pthread_setconcurrency(-1));
		c0 = pthread_getconcurrency();
		PI("ms4.conc_after_m1_ge0", c0 >= 0);
	}

	{
		size_t cpu = (size_t)-1;

		PI("ms4.cpu_rc", pthread_cpu_number_np(&cpu));
		PI("ms4.cpu_lt_256", cpu < 256);
	}

	{
		pthread_t st;
		int rc = pthread_create_suspended_np(&st, NULL, ms4_worker, NULL);

		PI("ms4.susp_create", rc);
		if (rc == 0) {
			mach_port_t mp = pthread_mach_thread_np(st);

			PI("ms4.susp_port_nonnull", mp != MACH_PORT_NULL);
			PI("ms4.susp_resume", thread_resume(mp));
			PI("ms4.susp_join", pthread_join(st, &v));
			PI("ms4.susp_value42", v == (void *)42);
		}
	}

	{
		pthread_key_t k;

		PI("ms4.intro_key", pthread_key_create(&k, NULL));
		PI("ms4.intro_key_delete", pthread_key_delete(k));
	}

	{
		void (*legacy)(void) = (void (*)(void))
		    dlsym(RTLD_DEFAULT, "_pthread_mutex_enable_legacy_mode");

		PI("ms4.has_legacy", legacy != NULL);
		if (legacy) {
			pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;

			legacy();
			PI("ms4.legacy_lock", pthread_mutex_lock(&m));
			PI("ms4.legacy_unlock", pthread_mutex_unlock(&m));
			PI("ms4.legacy_destroy", pthread_mutex_destroy(&m));
		}
	}

	{
		pthread_t (*pself)(void) = (pthread_t (*)(void))
		    dlsym(RTLD_DEFAULT, "__pthread_self");

		PI("ms4.has_pself", pself != NULL);
		if (pself)
			PI("ms4.pself_eq", pself() == pthread_self());
	}

	{
		uint64_t mid = 0, tid = 0;

		PI("ms4.main_tid_rc", pthread_threadid_np(NULL, &mid));
		PI("ms4.main_tid_gt0", mid > 0);
		PI("ms4.t_create", pthread_create(&t, NULL, ms4_worker, NULL));
		PI("ms4.t_tid_rc", pthread_threadid_np(t, &tid));
		PI("ms4.t_tid_gt0", tid > 0);
		PI("ms4.t_tid_ne_main", tid != mid);
		PI("ms4.t_join", pthread_join(t, &v));
	}
}

/* ---- dlsym surface 6 -------------------------------------------------- */

static void
symbol_gaps6_case(void)
{
	static const char *syms[] = {
		"pthread_chdir_np", "pthread_fchdir_np", "pthread_yield_np",
		"pthread_create_suspended_np", "pthread_mutexattr_getpolicy_np",
		"pthread_mutexattr_setpolicy_np", "pthread_cond_timedwait_relative_np",
		"pthread_cond_signal_thread_np", "pthread_jit_write_freeze_callbacks_np",
		"pthread_cpu_number_np", "pthread_stack_frame_decode_np",
		"pthread_introspection_getspecific_np",
		"pthread_introspection_setspecific_np", "pthread_qos_max_parallelism",
		"pthread_time_constraint_max_parallelism",
		"pthread_override_qos_class_start_np", "pthread_override_qos_class_end_np",
		"pthread_set_qos_class_self_np", "pthread_main_thread_np",
		"pthread_self_is_exiting_np", "pthread_current_stack_contains_np",
		"pthread_set_fixedpriority_self", "pthread_set_timeshare_self",
		"pthread_prefer_alternate_cluster_self",
		"pthread_prefer_alternate_amx_self", "pthread_key_init_np",
		"pthread_is_threaded_np", "pthread_detach", "pthread_equal",
		"pthread_atfork", "pthread_mach_thread_np",
		"pthread_from_mach_thread_np", "pthread_kill", "pthread_sigmask",
		"pthread_setname_np", "pthread_getname_np",
		"_pthread_mutex_enable_legacy_mode",
		"__pthread_mutex_enable_legacy_mode", "__pthread_self",
		"__pthread_is_threaded", "__is_threaded", "__unix_conforming",
		"pthread_layout_offsets", "pthread_workqueue_setup",
		"pthread_getschedparam", "pthread_setschedparam",
		"pthread_mutex_getprioceiling", "pthread_mutex_setprioceiling",
		"pthread_condattr_setclock", "pthread_cond_timedwait_monotonic_np",
		"pthread_getconcurrency", "pthread_setconcurrency",
		"pthread_get_stackaddr_np", "pthread_get_stacksize_np",
		"pthread_create_from_mach_thread",
		"pthread_introspection_hook_install",
		"pthread_jit_write_protect_supported_np", "qos_class_main",
	};

	for (size_t i = 0; i < sizeof syms / sizeof syms[0]; i++)
		P("dg6.%s=%d", syms[i], has(syms[i]));
}

static void
run_all(void)
{
	run("attr_sched4", attr_sched4_case);
	run("attr_stack4", attr_stack4_case);
	run("mutex_protocol4", mutex_protocol4_case);
	run("rwlock_more4", rwlock_more4_case);
	run("cond_more4", cond_more4_case);
	run("once_key4", once_key4_case);
	run("cleanup_depth5", cleanup_depth5_case);
	run("qos_override5", qos_override5_case);
	run("sem_wait4", sem_wait4_case);
	run("fork_exec4", fork_exec4_case);
	run("cancel_more5", cancel_more5_case);
	run("stack_edges4", stack_edges4_case);
	run("name_mask5", name_mask5_case);
	run("misc_spi4", misc_spi4_case);
	run("symbol_gaps6", symbol_gaps6_case);
}

static int
guest_extra_symbol(const char *g, const char *o)
{
	const char *ge, *oe;

	if (strncmp(g, "dg6.", 4) != 0 || strncmp(o, "dg6.", 4) != 0)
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
		P("C299-SURVEY golden=missing %s", golden_path);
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
		P("C299-KNOWN guest-extra=%d", known);
	P("C299-SURVEY lines=%d diffs=%d", n, diffs);
	P("C299-%s", diffs == 0 ? "PASS" : "FAIL");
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

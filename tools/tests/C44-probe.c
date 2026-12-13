/* SPDX-License-Identifier: MPL-2.0
 * C44 differential probe: libsystem_pthread (create/join/detach attributes,
 * mutex/cond/rwlock edge cases, thread-specific data, cancel, QoS) and the
 * small libSystem members (libmacho, libremovefile, libsystem_asl,
 * libsystem_darwin, libsystem_coreservices, libsystem_featureflags,
 * libsystem_sandbox). One deterministic line per check.
 */
#include <asl.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/arch.h>
#include <mach/mach.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <removefile.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>


static int nchecks;
static char outbuf[262144];
static size_t outlen;
static int check_mode;
static const char *golden_path;
static const char *variants_path;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0) {
		outlen += (size_t)n < sizeof(outbuf) - outlen ?
		    (size_t)n : sizeof(outbuf) - outlen - 1;
	}
}

static void
line(const char *name, const char *fmt, ...)
{
	va_list ap;
	emit("c44.%s=", name);
	va_start(ap, fmt);
	char tmp[512];
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("%s\n", tmp);
	if (getenv("C44_LIVE")) {
		printf("c44.%s=%s\n", name, tmp);
	}
	nchecks++;
}

static void
b(const char *name, bool v)
{
	line(name, "%d", v ? 1 : 0);
}

static void
i(const char *name, int v)
{
	line(name, "%d", v);
}

static void
u(const char *name, unsigned long long v)
{
	line(name, "%llu", v);
}

static struct timespec
ts_after_ms(long ms)
{
	struct timespec ts;
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec += ms / 1000;
	ts.tv_nsec += (ms % 1000) * 1000000L;
	ts.tv_sec += ts.tv_nsec / 1000000000L;
	ts.tv_nsec %= 1000000000L;
	return ts;
}

static struct timespec
ts_past(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec -= 2;
	return ts;
}

static bool
wait_atomic(_Atomic int *p, int want, int ms)
{
	for (int waited = 0; waited < ms; waited++) {
		if (atomic_load(p) == want) {
			return true;
		}
		usleep(1000);
	}
	return atomic_load(p) == want;
}

/* ------------------------------------------------------------------ */
/* create / join / detach                                              */

static pthread_t main_thread;
static _Atomic int thread_ran;

static void *
basic_thread(void *arg)
{
	atomic_store(&thread_ran, 1);
	b("thread.equal_self", pthread_equal(pthread_self(), pthread_self()));
	b("thread.equal_main", pthread_equal(pthread_self(), main_thread));
	b("thread.main_np", pthread_main_np() != 0);
	return arg;
}

static void *
exit_thread(void *arg)
{
	pthread_exit(arg);
	return NULL;
}

static void *
detached_body(void *arg)
{
	(void)arg;
	return NULL;
}

static void
basics(void)
{
	pthread_t t;
	void *val = NULL;
	int rc;

	b("self.nonzero", pthread_self() != NULL);
	b("equal.self", pthread_equal(pthread_self(), pthread_self()) != 0);
	i("main_np", pthread_main_np());
	main_thread = pthread_self();

	i("is_threaded.before", pthread_is_threaded_np());
	atomic_store(&thread_ran, 0);
	rc = pthread_create(&t, NULL, basic_thread, (void *)0x1234);
	i("create.rc", rc);
	b("create.thread_ran", wait_atomic(&thread_ran, 1, 2000));
	rc = pthread_join(t, &val);
	i("join.rc", rc);
	b("join.value", val == (void *)0x1234);
	rc = pthread_join(t, &val);
	i("join.twice.rc", rc);
	i("is_threaded.after", pthread_is_threaded_np());

	rc = pthread_create(&t, NULL, exit_thread, (void *)7);
	i("exit.create.rc", rc);
	val = NULL;
	rc = pthread_join(t, &val);
	i("exit.join.rc", rc);
	b("exit.value", val == (void *)7);

	rc = pthread_create(&t, NULL, detached_body, NULL);
	i("detach.create.rc", rc);
	rc = pthread_detach(t);
	i("detach.rc", rc);
	rc = pthread_join(t, NULL);
	i("detach.join.rc", rc);

	pthread_attr_t at;
	pthread_attr_init(&at);
	pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
	rc = pthread_create(&t, &at, detached_body, NULL);
	i("detachattr.create.rc", rc);
	rc = pthread_join(t, NULL);
	i("detachattr.join.rc", rc);
	pthread_attr_destroy(&at);
}

/* ------------------------------------------------------------------ */
/* attributes                                                          */

static _Atomic int qos_child_class;
static size_t child_stacksize;

static void *
stack_body(void *arg)
{
	(void)arg;
	child_stacksize = pthread_get_stacksize_np(pthread_self());
	return NULL;
}

static void *
qos_attr_body(void *arg)
{
	(void)arg;
	atomic_store(&qos_child_class, (int)qos_class_self());
	return NULL;
}

static void
attrs(void)
{
	pthread_attr_t at, copy;
	qos_class_t qdef = QOS_CLASS_UNSPECIFIED;
	int v = -1, rc;

	rc = pthread_attr_init(&at);
	i("attr.init.rc", rc);
	rc = pthread_attr_getdetachstate(&at, &v);
	line("attr.detachstate.default", "rc=%d v=%d", rc, v);
	rc = pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
	i("attr.detachstate.set.rc", rc);
	rc = pthread_attr_getdetachstate(&at, &v);
	line("attr.detachstate.get", "rc=%d v=%d", rc, v);
	i("attr.detachstate.bad.rc",
	    pthread_attr_setdetachstate(&at, 99));

	v = -1;
	rc = pthread_attr_getinheritsched(&at, &v);
	line("attr.inheritsched.default", "rc=%d v=%d", rc, v);
	rc = pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
	i("attr.inheritsched.set.rc", rc);
	rc = pthread_attr_getinheritsched(&at, &v);
	line("attr.inheritsched.get", "rc=%d v=%d", rc, v);

	rc = pthread_attr_setschedpolicy(&at, SCHED_OTHER);
	i("attr.schedpolicy.other.set.rc", rc);
	rc = pthread_attr_getschedpolicy(&at, &v);
	line("attr.schedpolicy.other.get", "rc=%d v=%d", rc, v);
	rc = pthread_attr_setschedpolicy(&at, SCHED_RR);
	i("attr.schedpolicy.rr.set.rc", rc);
	rc = pthread_attr_getschedpolicy(&at, &v);
	line("attr.schedpolicy.rr.get", "rc=%d v=%d", rc, v);
	i("attr.schedpolicy.bad.rc", pthread_attr_setschedpolicy(&at, 99));

	v = -1;
	rc = pthread_attr_getscope(&at, &v);
	line("attr.scope.default", "rc=%d v=%d", rc, v);
	rc = pthread_attr_setscope(&at, PTHREAD_SCOPE_SYSTEM);
	i("attr.scope.system.set.rc", rc);
	rc = pthread_attr_setscope(&at, PTHREAD_SCOPE_PROCESS);
	i("attr.scope.process.set.rc", rc);
	rc = pthread_attr_getscope(&at, &v);
	line("attr.scope.get", "rc=%d v=%d", rc, v);

	size_t sz = 0;
	rc = pthread_attr_getstacksize(&at, &sz);
	line("attr.stacksize.default", "rc=%d sz=%llu", rc,
	    (unsigned long long)sz);
	rc = pthread_attr_setstacksize(&at, 8192);
	i("attr.stacksize.toosmall.rc", rc);
	rc = pthread_attr_setstacksize(&at, 65536);
	i("attr.stacksize.64k.rc", rc);
	rc = pthread_attr_getstacksize(&at, &sz);
	line("attr.stacksize.64k.get", "rc=%d sz=%llu", rc,
	    (unsigned long long)sz);
	rc = pthread_attr_setstacksize(&at, 0);
	i("attr.stacksize.zero.rc", rc);

	size_t gs = 0;
	rc = pthread_attr_getguardsize(&at, &gs);
	line("attr.guardsize.default", "rc=%d sz=%llu", rc,
	    (unsigned long long)gs);
	rc = pthread_attr_setguardsize(&at, 4096);
	i("attr.guardsize.4k.rc", rc);
	rc = pthread_attr_getguardsize(&at, &gs);
	line("attr.guardsize.4k.get", "rc=%d sz=%llu", rc,
	    (unsigned long long)gs);
	rc = pthread_attr_setguardsize(&at, 0);
	i("attr.guardsize.zero.rc", rc);
	rc = pthread_attr_getguardsize(&at, &gs);
	line("attr.guardsize.zero.get", "rc=%d sz=%llu", rc,
	    (unsigned long long)gs);

	void *sa = (void *)1;
	sz = 0;
	rc = pthread_attr_getstack(&at, &sa, &sz);
	line("attr.stack.default", "rc=%d null=%d", rc, sa == NULL);

	static char stackbuf[128 * 1024];
	rc = pthread_attr_setstack(&at, stackbuf, sizeof(stackbuf));
	i("attr.stack.set.rc", rc);
	sa = NULL;
	sz = 0;
	rc = pthread_attr_getstack(&at, &sa, &sz);
	line("attr.stack.get", "rc=%d same=%d sz=%llu", rc,
	    sa == stackbuf, (unsigned long long)sz);

	struct sched_param sp, sp2;
	memset(&sp, 0, sizeof(sp));
	rc = pthread_attr_getschedparam(&at, &sp);
	line("attr.schedparam.default", "rc=%d prio=%d", rc, sp.sched_priority);
	sp.sched_priority = 10;
	rc = pthread_attr_setschedparam(&at, &sp);
	i("attr.schedparam.set.rc", rc);
	memset(&sp2, 0, sizeof(sp2));
	rc = pthread_attr_getschedparam(&at, &sp2);
	line("attr.schedparam.get", "rc=%d prio=%d", rc, sp2.sched_priority);
	sp.sched_priority = 99;
	i("attr.schedparam.bad.rc", pthread_attr_setschedparam(&at, &sp));

	rc = pthread_attr_get_qos_class_np(&at, &qdef, NULL);
	line("attr.qos.default", "rc=%d v=%d", rc, (int)qdef);
	pthread_attr_t qrt;
	pthread_attr_init(&qrt);
	static const struct { const char *n; qos_class_t c; } qcl[] = {
		{ "user_interactive", QOS_CLASS_USER_INTERACTIVE },
		{ "user_initiated", QOS_CLASS_USER_INITIATED },
		{ "default", QOS_CLASS_DEFAULT },
		{ "utility", QOS_CLASS_UTILITY },
		{ "background", QOS_CLASS_BACKGROUND },
		{ "unspecified", QOS_CLASS_UNSPECIFIED },
	};
	for (size_t k = 0; k < sizeof(qcl) / sizeof(qcl[0]); k++) {
		char name[80];
		qos_class_t got = QOS_CLASS_UNSPECIFIED;
		rc = pthread_attr_set_qos_class_np(&qrt, qcl[k].c, 0);
		int rc2 = pthread_attr_get_qos_class_np(&qrt, &got, NULL);
		snprintf(name, sizeof(name), "attr.qos.%s", qcl[k].n);
		line(name, "set=%d get=%d same=%d", rc, rc2,
		    got == qcl[k].c);
	}
	i("attr.qos.negative.rc",
	    pthread_attr_set_qos_class_np(&qrt, QOS_CLASS_UTILITY, -15));
	pthread_attr_destroy(&qrt);

	rc = pthread_attr_init(&copy);
	i("attr.copy.init.rc", rc);
	memcpy(&copy, &at, sizeof(copy));
	rc = pthread_attr_destroy(&copy);
	i("attr.copy.destroy.rc", rc);
	rc = pthread_attr_destroy(&at);
	i("attr.destroy.rc", rc);

	pthread_attr_t qat;
	pthread_attr_init(&qat);
	pthread_attr_set_qos_class_np(&qat, QOS_CLASS_UTILITY, 0);
	atomic_store(&qos_child_class, -1);
	pthread_t qt;
	rc = pthread_create(&qt, &qat, qos_attr_body, NULL);
	i("attr.qos.create.rc", rc);
	pthread_join(qt, NULL);
	i("attr.qos.child_class", atomic_load(&qos_child_class));
	pthread_attr_destroy(&qat);

	pthread_attr_t sat;
	pthread_attr_init(&sat);
	pthread_attr_setstacksize(&sat, 65536);
	pthread_attr_setguardsize(&sat, 0);
	pthread_t st;
	child_stacksize = 0;
	rc = pthread_create(&st, &sat, stack_body, NULL);
	i("attr.stacksize.honored.create.rc", rc);
	if (rc == 0) {
		pthread_join(st, NULL);
	}
	line("attr.stacksize.honored", "size=%llu",
	    (unsigned long long)child_stacksize);
	pthread_attr_destroy(&sat);

	line("stack_np.main", "size=%llu addr_nonnull=%d",
	    (unsigned long long)pthread_get_stacksize_np(pthread_self()),
	    pthread_get_stackaddr_np(pthread_self()) != NULL);
}

/* ------------------------------------------------------------------ */
/* mutex                                                               */

static pthread_mutex_t nmutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t emutex = PTHREAD_ERRORCHECK_MUTEX_INITIALIZER;
static pthread_mutex_t rmutex = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static int nonowner_rc;
static pthread_mutex_t *nonowner_m;

static void *
mutex_unlock_body(void *arg)
{
	nonowner_rc = pthread_mutex_unlock((pthread_mutex_t *)arg);
	return NULL;
}

static int
call_in_thread(void *(*fn)(void *), void *arg)
{
	pthread_t t;
	if (pthread_create(&t, NULL, fn, arg) != 0) {
		return -999;
	}
	pthread_join(t, NULL);
	return 0;
}

static void
mutex_section(void)
{
	pthread_mutex_t m;
	pthread_mutexattr_t ma;
	int v = -1, rc;

	/* static normal mutex */
	rc = pthread_mutex_lock(&nmutex);
	i("mutex.normal.lock", rc);
	rc = pthread_mutex_trylock(&nmutex);
	i("mutex.normal.trylock_self", rc);
	rc = pthread_mutex_unlock(&nmutex);
	i("mutex.normal.unlock", rc);
	rc = pthread_mutex_unlock(&nmutex);
	i("mutex.normal.unlock_unheld", rc);

	/* static errorcheck mutex */
	rc = pthread_mutex_lock(&emutex);
	i("mutex.err.lock", rc);
	rc = pthread_mutex_lock(&emutex);
	i("mutex.err.relock", rc);
	rc = pthread_mutex_trylock(&emutex);
	i("mutex.err.trylock_self", rc);
	nonowner_rc = -1;
	call_in_thread(mutex_unlock_body, &emutex);
	i("mutex.err.unlock_nonowner", nonowner_rc);
	rc = pthread_mutex_unlock(&emutex);
	i("mutex.err.unlock", rc);

	/* static recursive mutex */
	rc = pthread_mutex_lock(&rmutex);
	i("mutex.rec.lock1", rc);
	rc = pthread_mutex_lock(&rmutex);
	i("mutex.rec.lock2", rc);
	rc = pthread_mutex_trylock(&rmutex);
	i("mutex.rec.trylock3", rc);
	rc = pthread_mutex_unlock(&rmutex);
	i("mutex.rec.unlock1", rc);
	rc = pthread_mutex_unlock(&rmutex);
	i("mutex.rec.unlock2", rc);
	rc = pthread_mutex_unlock(&rmutex);
	i("mutex.rec.unlock3", rc);
	rc = pthread_mutex_unlock(&rmutex);
	i("mutex.rec.unlock4", rc);

	/* init types */
	pthread_mutexattr_init(&ma);
	rc = pthread_mutexattr_gettype(&ma, &v);
	line("mutexattr.type.default", "rc=%d v=%d", rc, v);
	static const int types[] = {
		PTHREAD_MUTEX_NORMAL, PTHREAD_MUTEX_ERRORCHECK,
		PTHREAD_MUTEX_RECURSIVE,
	};
	static const char *tn[] = { "normal", "error", "recursive" };
	for (int k = 0; k < 3; k++) {
		char name[80];
		v = -1;
		rc = pthread_mutexattr_settype(&ma, types[k]);
		int rc2 = pthread_mutexattr_gettype(&ma, &v);
		snprintf(name, sizeof(name), "mutexattr.type.%s", tn[k]);
		line(name, "set=%d get=%d same=%d", rc, rc2, v == types[k]);
	}
	i("mutexattr.type.bad", pthread_mutexattr_settype(&ma, 12345));
	v = -1;
	rc = pthread_mutexattr_getpshared(&ma, &v);
	line("mutexattr.pshared.default", "rc=%d v=%d", rc, v);
	i("mutexattr.pshared.shared",
	    pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED));
	i("mutexattr.pshared.private",
	    pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_PRIVATE));
	v = -1;
	rc = pthread_mutexattr_getprotocol(&ma, &v);
	line("mutexattr.protocol.default", "rc=%d v=%d", rc, v);
	i("mutexattr.protocol.inherit",
	    pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT));
	i("mutexattr.protocol.protect",
	    pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_PROTECT));
	i("mutexattr.protocol.none",
	    pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_NONE));
	v = -1;
	rc = pthread_mutexattr_getprioceiling(&ma, &v);
	line("mutexattr.prioceiling.default", "rc=%d v=%d", rc, v);
	i("mutexattr.prioceiling.set",
	    pthread_mutexattr_setprioceiling(&ma, 10));
	v = -1;
	rc = pthread_mutexattr_getpolicy_np(&ma, &v);
	line("mutexattr.policy.default", "rc=%d v=%d", rc, v);
	rc = pthread_mutexattr_setpolicy_np(&ma, PTHREAD_MUTEX_POLICY_FAIRSHARE_NP);
	i("mutexattr.policy.fairshare.set", rc);
	rc = pthread_mutexattr_getpolicy_np(&ma, &v);
	line("mutexattr.policy.fairshare.get", "rc=%d v=%d", rc, v);
	rc = pthread_mutexattr_setpolicy_np(&ma, PTHREAD_MUTEX_POLICY_FIRSTFIT_NP);
	i("mutexattr.policy.firstfit.set", rc);
	rc = pthread_mutexattr_getpolicy_np(&ma, &v);
	line("mutexattr.policy.firstfit.get", "rc=%d v=%d", rc, v);
	i("mutexattr.policy.bad", pthread_mutexattr_setpolicy_np(&ma, 99));
	pthread_mutexattr_destroy(&ma);

	/* destroy edges */
	pthread_mutex_init(&m, NULL);
	rc = pthread_mutex_destroy(&m);
	i("mutex.destroy.free", rc);

	pthread_mutex_init(&m, NULL);
	pthread_mutex_lock(&m);
	rc = pthread_mutex_destroy(&m);
	i("mutex.destroy.locked", rc);
	pthread_mutex_unlock(&m);
	pthread_mutex_destroy(&m);

	/* recursive attr, destroy attr before use */
	pthread_mutexattr_init(&ma);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&m, &ma);
	pthread_mutexattr_destroy(&ma);
	rc = pthread_mutex_lock(&m);
	int rc2 = pthread_mutex_lock(&m);
	line("mutex.rec.after_attr_destroy", "lock=%d lock2=%d", rc, rc2);
	pthread_mutex_unlock(&m);
	pthread_mutex_unlock(&m);
	pthread_mutex_destroy(&m);

	nonowner_m = NULL;
}

/* ------------------------------------------------------------------ */
/* cond                                                                */

static pthread_mutex_t cm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_cond_t cv_ready = PTHREAD_COND_INITIALIZER;
static volatile int c_ready, c_waiting, c_woke, c_go;

static void *
cond_body(void *arg)
{
	pthread_mutex_lock(&cm);
	c_waiting++;
	pthread_cond_signal(&cv_ready);
	while (!c_go) {
		pthread_cond_wait(&cv, &cm);
	}
	c_woke++;
	pthread_cond_signal(&cv_ready);
	pthread_mutex_unlock(&cm);
	return arg;
}

static void
cond_section(void)
{
	pthread_cond_t c;
	pthread_condattr_t ca;
	int v = -1, rc;

	rc = pthread_cond_signal(&cv);
	i("cond.signal.none", rc);
	rc = pthread_cond_broadcast(&cv);
	i("cond.broadcast.none", rc);

	pthread_mutex_lock(&cm);
	c_ready = c_waiting = c_woke = c_go = 0;
	pthread_t t;
	pthread_create(&t, NULL, cond_body, (void *)1);
	while (c_waiting < 1) {
		pthread_cond_wait(&cv_ready, &cm);
	}
	c_go = 1;
	pthread_cond_signal(&cv);
	pthread_mutex_unlock(&cm);
	void *rv = NULL;
	pthread_join(t, &rv);
	line("cond.signal.one", "woke=%d value=%d", c_woke, rv == (void *)1);

	pthread_mutex_lock(&cm);
	c_ready = c_waiting = c_woke = c_go = 0;
	pthread_t tt[4];
	for (int k = 0; k < 4; k++) {
		pthread_create(&tt[k], NULL, cond_body, (void *)(intptr_t)k);
	}
	while (c_waiting < 4) {
		pthread_cond_wait(&cv_ready, &cm);
	}
	c_go = 1;
	pthread_cond_broadcast(&cv);
	pthread_mutex_unlock(&cm);
	for (int k = 0; k < 4; k++) {
		pthread_join(tt[k], NULL);
	}
	i("cond.broadcast.four.woke", c_woke);

	pthread_mutex_lock(&cm);
	struct timespec cpast = ts_past();
	rc = pthread_cond_timedwait(&cv, &cm, &cpast);
	i("cond.timedwait.past", rc);
	struct timespec c20 = ts_after_ms(20);
	rc = pthread_cond_timedwait(&cv, &cm, &c20);
	i("cond.timedwait.20ms", rc);
	struct timespec rel = { 0, 10000000L };
	rc = pthread_cond_timedwait_relative_np(&cv, &cm, &rel);
	i("cond.timedwait_relative.10ms", rc);
	pthread_mutex_unlock(&cm);

	rc = pthread_condattr_init(&ca);
	i("condattr.init", rc);
	rc = pthread_condattr_getpshared(&ca, &v);
	line("condattr.pshared.default", "rc=%d v=%d", rc, v);
	i("condattr.pshared.shared",
	    pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED));
	i("condattr.pshared.private",
	    pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_PRIVATE));
	pthread_cond_init(&c, &ca);
	pthread_condattr_destroy(&ca);
	pthread_mutex_lock(&cm);
	struct timespec ts_past_l = ts_past();
	rc = pthread_cond_timedwait(&c, &cm, &ts_past_l);
	i("cond.attr.timedwait_past", rc);
	pthread_mutex_unlock(&cm);
	pthread_cond_destroy(&c);

	/* signal_thread_np targets one waiter */
	pthread_mutex_lock(&cm);
	c_ready = c_waiting = c_woke = c_go = 0;
	pthread_create(&t, NULL, cond_body, (void *)2);
	while (c_waiting < 1) {
		pthread_cond_wait(&cv_ready, &cm);
	}
	c_go = 1;
	rc = pthread_cond_signal_thread_np(&cv, t);
	i("cond.signal_thread.rc", rc);
	while (c_woke < 1) {
		pthread_cond_wait(&cv_ready, &cm);
	}
	pthread_mutex_unlock(&cm);
	pthread_join(t, NULL);
	i("cond.signal_thread.woke", c_woke);

	i("cond.destroy.after_waiters", pthread_cond_destroy(&cv));
}

/* ------------------------------------------------------------------ */
/* rwlock                                                              */

static int rw_thread_rc;

static void *
rw_unlock_body(void *arg)
{
	rw_thread_rc = pthread_rwlock_unlock((pthread_rwlock_t *)arg);
	return NULL;
}

static void *
rw_tryrd_body(void *arg)
{
	rw_thread_rc = pthread_rwlock_tryrdlock((pthread_rwlock_t *)arg);
	return NULL;
}

static void *
rw_trywr_body(void *arg)
{
	rw_thread_rc = pthread_rwlock_trywrlock((pthread_rwlock_t *)arg);
	return NULL;
}

static void
rwlock_section(void)
{
	pthread_rwlock_t l;
	pthread_rwlockattr_t la;
	int v = -1, rc;

	pthread_rwlock_t sl = PTHREAD_RWLOCK_INITIALIZER;
	rc = pthread_rwlock_tryrdlock(&sl);
	i("rw.static.tryrd", rc);
	if (rc == 0) {
		pthread_rwlock_unlock(&sl);
	}

	pthread_rwlock_init(&l, NULL);
	rc = pthread_rwlock_trywrlock(&l);
	i("rw.trywr.free", rc);
	if (rc == 0) {
		pthread_rwlock_unlock(&l);
	}
	rc = pthread_rwlock_rdlock(&l);
	int rc2 = pthread_rwlock_rdlock(&l);
	line("rw.rdlock.twice", "rc1=%d rc2=%d", rc, rc2);
	pthread_rwlock_unlock(&l);
	pthread_rwlock_unlock(&l);

	pthread_rwlock_wrlock(&l);
	rw_thread_rc = -1;
	call_in_thread(rw_tryrd_body, &l);
	i("rw.writer.tryrd", rw_thread_rc);
	rw_thread_rc = -1;
	call_in_thread(rw_trywr_body, &l);
	i("rw.writer.trywr", rw_thread_rc);
	pthread_rwlock_unlock(&l);

	pthread_rwlock_rdlock(&l);
	rw_thread_rc = -1;
	call_in_thread(rw_trywr_body, &l);
	i("rw.reader.trywr", rw_thread_rc);
	rw_thread_rc = -1;
	call_in_thread(rw_tryrd_body, &l);
	i("rw.reader.tryrd", rw_thread_rc);
	pthread_rwlock_unlock(&l);
	if (rw_thread_rc == 0) {
		pthread_rwlock_unlock(&l);
	}

	pthread_rwlock_destroy(&l);
	pthread_rwlock_init(&l, NULL);
	pthread_rwlock_wrlock(&l);
	rw_thread_rc = -1;
	call_in_thread(rw_unlock_body, &l);
	i("rw.unlock_nonowner.rc", rw_thread_rc);
	rc = pthread_rwlock_trywrlock(&l);
	b("rw.unlock_nonowner.released", rc == 0);
	pthread_rwlock_unlock(&l);
	i("rw.unlock_nonowner.after.unlock",
	    pthread_rwlock_unlock(&l));
	i("rw.unlock_nonowner.destroy", pthread_rwlock_destroy(&l));

	pthread_rwlock_init(&l, NULL);
	pthread_rwlock_rdlock(&l);
	rc = pthread_rwlock_destroy(&l);
	i("rw.destroy.rdlocked", rc);
	pthread_rwlock_unlock(&l);
	pthread_rwlock_destroy(&l);

	pthread_rwlockattr_init(&la);
	rc = pthread_rwlockattr_getpshared(&la, &v);
	line("rwattr.pshared.default", "rc=%d v=%d", rc, v);
	i("rwattr.pshared.shared",
	    pthread_rwlockattr_setpshared(&la, PTHREAD_PROCESS_SHARED));
	i("rwattr.pshared.private",
	    pthread_rwlockattr_setpshared(&la, PTHREAD_PROCESS_PRIVATE));
	pthread_rwlockattr_destroy(&la);
}

/* ------------------------------------------------------------------ */
/* thread-specific data                                                */

static pthread_key_t tsd_key;
static _Atomic int tsd_dtor_count;
static _Atomic int tsd_iter_count;

static void
tsd_dtor(void *v)
{
	(void)v;
	atomic_fetch_add(&tsd_dtor_count, 1);
}

static void
tsd_iter_dtor(void *v)
{
	int n = (int)(intptr_t)v;
	atomic_fetch_add(&tsd_iter_count, 1);
	if (n > 0) {
		pthread_setspecific(tsd_key, (void *)(intptr_t)(n - 1));
	}
}

static void *
tsd_thread_body(void *arg)
{
	pthread_setspecific(tsd_key, arg);
	return NULL;
}

static void
tsd_section(void)
{
	int rc;
	pthread_t t;

	atomic_store(&tsd_dtor_count, 0);
	rc = pthread_key_create(&tsd_key, tsd_dtor);
	i("tsd.key_create", rc);
	b("tsd.get.initial_null", pthread_getspecific(tsd_key) == NULL);
	rc = pthread_setspecific(tsd_key, (void *)0xabc);
	i("tsd.set", rc);
	b("tsd.get.roundtrip", pthread_getspecific(tsd_key) == (void *)0xabc);
	pthread_create(&t, NULL, tsd_thread_body, (void *)0xdef);
	pthread_join(t, NULL);
	i("tsd.dtor.on_thread_exit", atomic_load(&tsd_dtor_count));
	rc = pthread_key_delete(tsd_key);
	i("tsd.key_delete", rc);
	rc = pthread_setspecific(tsd_key, (void *)1);
	i("tsd.set_after_delete", rc);

	atomic_store(&tsd_iter_count, 0);
	rc = pthread_key_create(&tsd_key, tsd_iter_dtor);
	i("tsd.iter.key_create", rc);
	pthread_create(&t, NULL, tsd_thread_body,
	    (void *)(intptr_t)PTHREAD_DESTRUCTOR_ITERATIONS);
	pthread_join(t, NULL);
	i("tsd.iter.count", atomic_load(&tsd_iter_count));
	pthread_key_delete(tsd_key);

	u("tsd.keys_max_macro", (unsigned long long)PTHREAD_KEYS_MAX);
	static pthread_key_t keys[4096];
	int nkeys = 0, last = 0;
	while (nkeys < 4096 &&
	    (last = pthread_key_create(&keys[nkeys], NULL)) == 0) {
		nkeys++;
	}
	line("tsd.keys_available", "n=%d last=%d", nkeys, last);
	for (int k = 0; k < nkeys; k++) {
		pthread_key_delete(keys[k]);
	}
}

/* ------------------------------------------------------------------ */
/* cancel                                                              */

static _Atomic int cancel_ready, cancel_cleanup, cancel_enable;
static char cancel_order[8];
static _Atomic int cancel_order_n;

static void
cleanup_h1(void *arg)
{
	(void)arg;
	cancel_order[atomic_fetch_add(&cancel_order_n, 1)] = '1';
	cancel_cleanup++;
}

static void
cleanup_h2(void *arg)
{
	(void)arg;
	cancel_order[atomic_fetch_add(&cancel_order_n, 1)] = '2';
}

static void *
cancel_exit_body(void *arg)
{
	(void)arg;
	pthread_cleanup_push(cleanup_h1, NULL);
	pthread_cleanup_push(cleanup_h2, NULL);
	pthread_exit((void *)9);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cancel_wait_body(void *arg)
{
	(void)arg;
	pthread_cleanup_push(cleanup_h1, NULL);
	atomic_store(&cancel_ready, 1);
	for (;;) {
		pthread_testcancel();
		usleep(1000);
	}
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cancel_disabled_body(void *arg)
{
	(void)arg;
	int old = -1;
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
	atomic_store(&cancel_ready, old);
	while (!atomic_load(&cancel_enable)) {
		usleep(1000);
	}
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	pthread_testcancel();
	return NULL;
}

static void
cancel_section(void)
{
	pthread_t t;
	void *rv;
	int old = -1, rc;

	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
	i("cancel.state.disable.old", old);
	old = -1;
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old);
	i("cancel.state.enable.old", old);
	i("cancel.state.bad", pthread_setcancelstate(99, NULL));
	old = -1;
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &old);
	i("cancel.type.async.old", old);
	old = -1;
	pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &old);
	i("cancel.type.deferred.old", old);
	i("cancel.type.bad", pthread_setcanceltype(99, NULL));
	pthread_cleanup_push(cleanup_h1, NULL);
	pthread_cleanup_pop(0);
	i("cancel.cleanup.push_pop", 1);

	atomic_store(&cancel_order_n, 0);
	memset(cancel_order, 0, sizeof(cancel_order));
	rc = pthread_create(&t, NULL, cancel_exit_body, NULL);
	i("cancel.exit.create", rc);
	rc = pthread_join(t, &rv);
	line("cancel.exit.join", "rc=%d canceled=%d order=%s", rc,
	    rv == PTHREAD_CANCELED, cancel_order);

	atomic_store(&cancel_ready, 0);
	atomic_store(&cancel_cleanup, 0);
	rc = pthread_create(&t, NULL, cancel_wait_body, NULL);
	i("cancel.deferred.create", rc);
	wait_atomic(&cancel_ready, 1, 2000);
	rc = pthread_cancel(t);
	i("cancel.deferred.cancel", rc);
	rv = NULL;
	rc = pthread_join(t, &rv);
	line("cancel.deferred.join", "rc=%d canceled=%d cleanup=%d", rc,
	    rv == PTHREAD_CANCELED, cancel_cleanup);

	atomic_store(&cancel_ready, -1);
	atomic_store(&cancel_enable, 0);
	rc = pthread_create(&t, NULL, cancel_disabled_body, NULL);
	i("cancel.disabled.create", rc);
	wait_atomic(&cancel_ready, 0, 2000);
	rc = pthread_cancel(t);
	i("cancel.disabled.cancel", rc);
	usleep(50000);
	atomic_store(&cancel_enable, 1);
	rv = NULL;
	rc = pthread_join(t, &rv);
	line("cancel.disabled.join", "rc=%d canceled=%d", rc,
	    rv == PTHREAD_CANCELED);
}

/* ------------------------------------------------------------------ */
/* QoS                                                                 */

static qos_class_t saved_self_qos;

static void
qos_section(void)
{
	pthread_attr_t at;
	qos_class_t q = QOS_CLASS_UNSPECIFIED;
	int over = -1, rc;

	saved_self_qos = qos_class_self();
	i("qos.self.initial", (int)saved_self_qos);
	rc = pthread_get_qos_class_np(pthread_self(), &q, &over);
	line("qos.get.initial", "rc=%d class=%d override=%d", rc, (int)q,
	    over);

	rc = pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
	i("qos.set.self.utility.rc", rc);
	i("qos.class_self.after_utility", (int)qos_class_self());
	q = QOS_CLASS_UNSPECIFIED;
	over = -1;
	rc = pthread_get_qos_class_np(pthread_self(), &q, &over);
	line("qos.get.after_utility", "rc=%d class=%d override=%d", rc,
	    (int)q, over);

	pthread_override_t ov =
	    pthread_override_qos_class_start_np(pthread_self(),
	    QOS_CLASS_BACKGROUND, 0);
	b("qos.override.start.nonnull", ov != NULL);
	rc = pthread_override_qos_class_end_np(ov);
	i("qos.override.end.rc", rc);

	rc = pthread_set_qos_class_self_np(saved_self_qos, 0);
	i("qos.restore.rc", rc);
	i("qos.class_self.restored",
	    qos_class_self() == saved_self_qos);

	pthread_attr_init(&at);
	i("qos.attr.init", 0);
	pthread_attr_destroy(&at);
}

/* ------------------------------------------------------------------ */
/* misc                                                                */

static _Atomic int once_count;
static pthread_once_t once_ctl = PTHREAD_ONCE_INIT;

static void
once_init(void)
{
	atomic_fetch_add(&once_count, 1);
}

static void *
once_body(void *arg)
{
	(void)arg;
	pthread_once(&once_ctl, once_init);
	return NULL;
}

static volatile sig_atomic_t atfork_prepare, atfork_parent, atfork_child;

static void
atfork_prep(void)
{
	atfork_prepare++;
}

static void
atfork_par(void)
{
	atfork_parent++;
}

static void
atfork_chi(void)
{
	atfork_child++;
}

static volatile sig_atomic_t usr1_seen;

static void
usr1_handler(int sig)
{
	(void)sig;
	usr1_seen = 1;
}

static char child_thread_name[64];

static void *
name_body(void *arg)
{
	(void)arg;
	pthread_setname_np("c44-child");
	atomic_store(&cancel_ready, 1);
	return NULL;
}

static void
misc_section(void)
{
	int rc;

	atomic_store(&once_count, 0);
	pthread_t ot[8];
	for (int k = 0; k < 8; k++) {
		pthread_create(&ot[k], NULL, once_body, NULL);
	}
	for (int k = 0; k < 8; k++) {
		pthread_join(ot[k], NULL);
	}
	i("once.count", atomic_load(&once_count));

	atfork_prepare = atfork_parent = atfork_child = 0;
	rc = pthread_atfork(atfork_prep, atfork_par, atfork_chi);
	i("atfork.register.rc", rc);
	pid_t pid = fork();
	if (pid == 0) {
		_exit((int)atfork_child);
	}
	int status = 0;
	waitpid(pid, &status, 0);
	line("atfork.counts", "prepare=%d parent=%d child=%d",
	    (int)atfork_prepare, (int)atfork_parent,
	    WIFEXITED(status) ? WEXITSTATUS(status) : -1);

	sigset_t set, old, now;
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	rc = pthread_sigmask(SIG_BLOCK, &set, &old);
	i("sigmask.block.rc", rc);
	pthread_sigmask(SIG_BLOCK, NULL, &now);
	i("sigmask.blocked", sigismember(&now, SIGUSR2));
	rc = pthread_sigmask(SIG_SETMASK, &old, NULL);
	i("sigmask.restore.rc", rc);

	struct sigaction sa, osa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = usr1_handler;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, &osa);
	usr1_seen = 0;
	rc = pthread_kill(pthread_self(), 0);
	i("kill.zero.rc", rc);
	rc = pthread_kill(pthread_self(), SIGUSR1);
	i("kill.usr1.rc", rc);
	for (int k = 0; k < 2000 && !usr1_seen; k++) {
		usleep(1000);
	}
	i("kill.usr1.seen", usr1_seen);
	sigaction(SIGUSR1, &osa, NULL);

	uint64_t tid_main = 0, tid_child = 0;
	rc = pthread_threadid_np(pthread_self(), &tid_main);
	line("threadid.main", "rc=%d nonzero=%d", rc, tid_main != 0);
	pthread_t t;
	pthread_create(&t, NULL, basic_thread, NULL);
	pthread_threadid_np(t, &tid_child);
	pthread_join(t, NULL);
	line("threadid.child", "nonzero=%d differs=%d", tid_child != 0,
	    tid_child != tid_main);

	mach_port_t mt = pthread_mach_thread_np(pthread_self());
	b("mach.thread.nonzero", mt != MACH_PORT_NULL);
	b("mach.thread.roundtrip",
	    pthread_from_mach_thread_np(mt) == pthread_self());

	char name[64];
	memset(name, 0, sizeof(name));
	rc = pthread_getname_np(pthread_self(), name, sizeof(name));
	line("name.default", "rc=%d nonempty=%d", rc, name[0] != 0);
	rc = pthread_setname_np("c44-main");
	i("name.set.main.rc", rc);
	memset(name, 0, sizeof(name));
	rc = pthread_getname_np(pthread_self(), name, sizeof(name));
	line("name.get.main", "rc=%d is=%d", rc,
	    strcmp(name, "c44-main") == 0);
	char long63[64], long64[65];
	memset(long63, 'a', 63);
	long63[63] = 0;
	memset(long64, 'b', 64);
	long64[64] = 0;
	i("name.set.63.rc", pthread_setname_np(long63));
	i("name.set.64.rc", pthread_setname_np(long64));
	pthread_setname_np("c44-main");

	memset(child_thread_name, 0, sizeof(child_thread_name));
	atomic_store(&cancel_ready, 0);
	pthread_create(&t, NULL, name_body, NULL);
	wait_atomic(&cancel_ready, 1, 2000);
	rc = pthread_getname_np(t, child_thread_name,
	    sizeof(child_thread_name));
	pthread_join(t, NULL);
	line("name.child", "rc=%d is=%d", rc,
	    strcmp(child_thread_name, "c44-child") == 0);

	int pol = -1;
	struct sched_param sp;
	memset(&sp, 0, sizeof(sp));
	rc = pthread_getschedparam(pthread_self(), &pol, &sp);
	line("schedparam.default", "rc=%d policy=%d prio=%d", rc, pol,
	    sp.sched_priority);
	sp.sched_priority = 20;
	rc = pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
	i("schedparam.set.rc", rc);
	memset(&sp, 0, sizeof(sp));
	pthread_getschedparam(pthread_self(), &pol, &sp);
	i("schedparam.get.prio", sp.sched_priority);
	sp.sched_priority = 31;
	pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);

	int conc = pthread_getconcurrency();
	i("concurrency.default", conc);
	rc = pthread_setconcurrency(2);
	i("concurrency.set.rc", rc);
	i("concurrency.get", pthread_getconcurrency());
	pthread_setconcurrency(conc);

	size_t cpu = (size_t)-1;
	rc = pthread_cpu_number_np(&cpu);
	long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
	line("cpu_number", "rc=%d in_range=%d", rc,
	    cpu < (size_t)(ncpu > 0 ? ncpu : 1));
	pthread_yield_np();
	i("yield.done", 1);
}

/* ------------------------------------------------------------------ */
/* small libs: libmacho                                                 */

static void
macho_section(void)
{
	const NXArchInfo *ai = NXGetArchInfoFromCpuType(CPU_TYPE_ARM64,
	    CPU_SUBTYPE_ARM64_ALL);
	line("macho.arm64", "nonnull=%d name=%s", ai != NULL,
	    ai && ai->name ? ai->name : "(null)");
	const NXArchInfo *xi = NXGetArchInfoFromCpuType(CPU_TYPE_X86_64,
	    CPU_SUBTYPE_X86_64_ALL);
	line("macho.x86_64", "nonnull=%d name=%s", xi != NULL,
	    xi && xi->name ? xi->name : "(null)");
	const NXArchInfo *an = NXGetArchInfoFromName("arm64");
	b("macho.by_name.arm64", an != NULL);
	b("macho.by_name.bogus", NXGetArchInfoFromName("c44bogus") == NULL);

	void *h = dlopen("/usr/lib/system/libmacho.dylib",
	    RTLD_LAZY | RTLD_NOLOAD);
	char *(*get_etext)(void) = h ? (char *(*)(void))dlsym(h, "get_etext") : NULL;
	char *(*get_edata)(void) = h ? (char *(*)(void))dlsym(h, "get_edata") : NULL;
	char *(*get_end)(void) = h ? (char *(*)(void))dlsym(h, "get_end") : NULL;
	line("macho.get_etext", "present=%d", get_etext != NULL);
	line("macho.get_edata", "present=%d", get_edata != NULL);
	line("macho.get_end", "present=%d", get_end != NULL);
	if (get_etext && get_edata && get_end) {
		uintptr_t et = (uintptr_t)get_etext();
		uintptr_t ed = (uintptr_t)get_edata();
		uintptr_t en = (uintptr_t)get_end();
		line("macho.order", "text<=data=%d data<=end=%d",
		    et <= ed, ed <= en);
	} else {
		line("macho.order", "text<=data=0 data<=end=0");
	}
	if (h) {
		dlclose(h);
	}
}

/* ------------------------------------------------------------------ */
/* small libs: libremovefile                                            */

static int
make_tree(const char *root)
{
	char p[PATH_MAX];
	snprintf(p, sizeof(p), "%s/a", root);
	if (mkdir(p, 0700) != 0) {
		return -1;
	}
	snprintf(p, sizeof(p), "%s/b", root);
	if (mkdir(p, 0700) != 0) {
		return -1;
	}
	snprintf(p, sizeof(p), "%s/b/c", root);
	if (mkdir(p, 0700) != 0) {
		return -1;
	}
	snprintf(p, sizeof(p), "%s/f1", root);
	FILE *f = fopen(p, "w");
	if (f) {
		fputs("x", f);
		fclose(f);
	}
	snprintf(p, sizeof(p), "%s/b/c/f2", root);
	f = fopen(p, "w");
	if (f) {
		fputs("y", f);
		fclose(f);
	}
	return 0;
}

static void
removefile_section(void)
{
	const char *tmp = getenv("TMPDIR");
	if (!tmp || !tmp[0]) {
		tmp = "/tmp";
	}
	char tmpl[PATH_MAX];
	snprintf(tmpl, sizeof(tmpl), "%s/c44-rm-XXXXXX", tmp);
	char *root = mkdtemp(tmpl);
	b("removefile.mkdtemp", root != NULL);
	if (!root) {
		return;
	}
	removefile_state_t st = removefile_state_alloc();
	b("removefile.state_alloc", st != NULL);
	i("removefile.tree_create", make_tree(root));
	int rc = removefile(root, st, REMOVEFILE_RECURSIVE);
	i("removefile.recursive.rc", rc);
	b("removefile.recursive.gone", access(root, F_OK) != 0);

	int err = 0;
	rc = removefile("/c44-does-not-exist", st, 0);
	int saved = errno;
	int grc = removefile_state_get(st, REMOVEFILE_STATE_ERRNO, &err);
	line("removefile.missing", "rc=%d errno=%d stateget=%d stateerr=%d",
	    rc, saved, grc, err);

	char keep[PATH_MAX];
	snprintf(keep, sizeof(keep), "%s/c44-keep", tmp);
	mkdir(keep, 0700);
	char sub[PATH_MAX];
	snprintf(sub, sizeof(sub), "%s/x", keep);
	mkdir(sub, 0700);
	rc = removefile(keep, st, 0);
	line("removefile.nonempty", "rc=%d errno=%d", rc, errno);
	removefile(keep, st, REMOVEFILE_RECURSIVE);

	removefile_state_t st2 = removefile_state_alloc();
	rc = removefile_cancel(st2);
	i("removefile.cancel.fresh", rc);
	removefile_state_free(st2);
	i("removefile.state_free", removefile_state_free(st));

	snprintf(tmpl, sizeof(tmpl), "%s/c44-rmat-XXXXXX", tmp);
	char *root2 = mkdtemp(tmpl);
	b("removefileat.mkdtemp", root2 != NULL);
	typedef int (*removefileat_fn)(int, const char *, removefile_state_t,
	    removefile_flags_t);
	removefileat_fn rfat = (removefileat_fn)dlsym(RTLD_DEFAULT,
	    "removefileat");
	b("removefileat.present", rfat != NULL);
	if (!rfat) {
		i("removefileat.rc", -2);
		b("removefileat.gone", 0);
	}
	if (root2 && rfat) {
		char sub2[PATH_MAX];
		snprintf(sub2, sizeof(sub2), "%s/d", root2);
		mkdir(sub2, 0700);
		char f2[PATH_MAX];
		snprintf(f2, sizeof(f2), "%s/d/e", sub2);
		FILE *f = fopen(f2, "w");
		if (f) {
			fclose(f);
		}
		int fd = open(root2, O_RDONLY | O_DIRECTORY);
		removefile_state_t st3 = removefile_state_alloc();
		rc = rfat(fd, "d", st3, REMOVEFILE_RECURSIVE);
		i("removefileat.rc", rc);
		b("removefileat.gone", access(sub2, F_OK) != 0);
		removefile_state_free(st3);
		close(fd);
	}
	if (root2) {
		removefile(root2, NULL, REMOVEFILE_RECURSIVE);
	}
}

/* ------------------------------------------------------------------ */
/* small libs: libsystem_asl                                           */

static void
asl_section(void)
{
	aslmsg m = asl_new(ASL_TYPE_MSG);
	b("asl.new.msg", m != NULL);
	if (m) {
		int rc = asl_set(m, "c44key", "c44val");
		i("asl.set", rc);
		const char *v = asl_get(m, "c44key");
		line("asl.get", "is=%d", v && strcmp(v, "c44val") == 0);
		rc = asl_unset(m, "c44key");
		i("asl.unset", rc);
		b("asl.get.after_unset", asl_get(m, "c44key") == NULL);
		asl_free(m);
	}
	aslmsg q = asl_new(ASL_TYPE_QUERY);
	b("asl.new.query", q != NULL);
	if (q) {
		int rc = asl_set_query(q, ASL_KEY_SENDER, "c44", ASL_QUERY_OP_EQUAL);
		i("asl.set_query", rc);
		i("asl.count.query", asl_count(q));
		asl_free(q);
	}
	aslclient c = asl_open(NULL, "c44", 0);
	b("asl.open.nonnull", c != NULL);
	if (c) {
		asl_close(c);
		i("asl.close.done", 1);
	}
}

/* ------------------------------------------------------------------ */
/* small libs: export presence                                         */

struct symcheck {
	const char *lib;
	const char *path;
	const char *sym;
};

static const struct symcheck symchecks[] = {
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "___pthread_late_init" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_mutex_enable_legacy_mode" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_qos_class_and_override_decode" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_qos_class_and_override_encode" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_sched_pri_decode" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_sched_pri_encode" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_tsd_shared_cache_first" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_tsd_shared_cache_last" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_workqueue_add_cooperativethreads" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_workqueue_allow_send_signals" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "__pthread_yield_to_enqueuer_4dispatch" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_attr_setworkinterval_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_create_with_workgroup_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_install_workgroup_functions_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_introspection_getspecific_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_introspection_setspecific_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_jit_write_freeze_callbacks_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_jit_write_protect_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_jit_write_with_callback_np" },
	{ "pthread", "/usr/lib/system/libsystem_pthread.dylib", "_pthread_prefer_alternate_cluster_self" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_get_edata" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_get_end" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_get_etext" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_swap_fileset_entry_command" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_swap_i386_thread_state" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_swap_x86_thread_state64" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_swap_x86_exception_state64" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_swap_x86_float_state64" },
	{ "macho", "/usr/lib/system/libmacho.dylib", "_swap_x86_debug_state64" },
	{ "removefile", "/usr/lib/system/libremovefile.dylib", "___removefile_tree_walker_slim" },
	{ "removefile", "/usr/lib/system/libremovefile.dylib", "_removefileat" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_boot_arg_string_to_int" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_enumerate_boot_args" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_enumerate_boot_args_b" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_enumerate_boot_args_from_buffer" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_enumerate_boot_args_from_buffer_b" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_parse_boot_arg_from_buffer_int" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_parse_boot_arg_from_buffer_string" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_variant_allows_security_research" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_variant_copy_description" },
	{ "darwin", "/usr/lib/system/libsystem_darwin.dylib", "_os_variant_init_4launchd" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "_NSStartSearchPathEnumerationPrivate" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "___user_local_dirname" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "___user_relative_dirname" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "___user_relative_dirname_with_hints" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__dirhelper" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__dirhelper_relative" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__dirhelper_relative_with_hints" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__dirhelper_remove_test" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__dirhelper_test" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__get_user_dir_suffix" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__idle_exit" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__libcoreservices_fork_child" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "__set_user_dir_suffix" },
	{ "coreservices", "/usr/lib/system/libsystem_coreservices.dylib", "_sysdir_start_search_path_enumeration_private" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "sandbox_check" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "sandbox_init" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "sandbox_free_error" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "_rootless_allows_task_for_pid" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "_rootless_apply" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "_gpu_bundle_is_path_trusted" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "_kSandboxAppBundleAnySigningId" },
	{ "sandbox", "/usr/lib/system/libsystem_sandbox.dylib", "_kSandboxAppContainerAnySigningId" },
	{ "featureflags", "/usr/lib/system/libsystem_featureflags.dylib", "__os_feature_enabled_impl" },
	{ "featureflags", "/usr/lib/system/libsystem_featureflags.dylib", "__os_feature_enabled_simple_impl" },
};

static void
symbols_section(void)
{
	const char *last_lib = NULL;
	void *handle = NULL;
	for (size_t k = 0; k < sizeof(symchecks) / sizeof(symchecks[0]); k++) {
		const struct symcheck *sc = &symchecks[k];
		if (!last_lib || strcmp(last_lib, sc->lib) != 0) {
			if (handle) {
				dlclose(handle);
			}
			handle = dlopen(sc->path, RTLD_LAZY | RTLD_NOLOAD);
			last_lib = sc->lib;
		}
		const char *name = sc->sym;
		if (name[0] == '_') {
			name++;
		}
		void *sym = handle ? dlsym(handle, name) : NULL;
		if (!sym) {
			sym = dlsym(RTLD_DEFAULT, name);
		}
		char key[160];
		snprintf(key, sizeof(key), "sym.%s.%s", sc->lib, sc->sym);
		b(key, sym != NULL);
	}
	if (handle) {
		dlclose(handle);
	}
}

/* ------------------------------------------------------------------ */
/* golden check                                                        */

static char *
read_file(const char *path, size_t *len_out)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *buf = malloc((size_t)n + 1);
	if (buf && n >= 0 && fread(buf, 1, (size_t)n, f) == (size_t)n) {
		buf[n] = 0;
		if (len_out) {
			*len_out = (size_t)n;
		}
	} else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

static int
split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		if (nl) {
			*nl = 0;
		}
		size_t l = strlen(p);
		if (l && p[l - 1] == '\r') {
			p[l - 1] = 0;
		}
		if (*p) {
			lines[n++] = p;
		}
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int
check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path, NULL);
	if (!gbuf) {
		printf("C44-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	char *vbuf = variants_path ? read_file(variants_path, NULL) : NULL;
	static char *gold[4096];
	static char *got[4096];
	static char *var[1024];
	int ng = split_lines(gbuf, gold, 4096);
	int no = split_lines(outbuf, got, 4096);
	int nv = vbuf ? split_lines(vbuf, var, 1024) : 0;
	for (int x = 0; x < ng; x++) {
		for (int y = 0; y < no; y++) {
			if (gold[x] && got[y] && strcmp(gold[x], got[y]) == 0) {
				gold[x] = got[y] = NULL;
				matched++;
				break;
			}
		}
	}
	for (int y = 0; y < no; y++) {
		if (!got[y]) {
			continue;
		}
		bool is_variant = false;
		for (int k = 0; k < nv; k++) {
			if (var[k][0] != '#' && strcmp(var[k], got[y]) == 0) {
				is_variant = true;
				break;
			}
		}
		if (is_variant) {
			char *eq = strchr(got[y], '=');
			int len = eq ? (int)(eq - got[y]) : (int)strlen(got[y]);
			for (int x = 0; x < ng; x++) {
				if (gold[x] && strncmp(gold[x], got[y],
				    (size_t)len) == 0 && gold[x][len] == '=') {
					gold[x] = NULL;
					break;
				}
			}
			printf("C44-VARIANT %s\n", got[y]);
			variants++;
			continue;
		}
		printf("C44-DIFF extra=%s\n", got[y]);
		diffs++;
	}
	for (int x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C44-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C44-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C44-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched,
	    variants);
	return 0;
}

int
main(int argc, char **argv)
{
	for (int x = 1; x < argc; x++) {
		if (strcmp(argv[x], "--check") == 0 && x + 1 < argc) {
			check_mode = 1;
			golden_path = argv[++x];
			if (x + 1 < argc && strncmp(argv[x + 1], "--", 2) != 0) {
				variants_path = argv[++x];
			}
		} else {
			fprintf(stderr, "usage: %s [--check golden [variants]]\n",
			    argv[0]);
			return 2;
		}
	}
	alarm(120);
	setvbuf(stdout, NULL, _IONBF, 0);
	basics();
	attrs();
	mutex_section();
	cond_section();
	rwlock_section();
	tsd_section();
	cancel_section();
	qos_section();
	misc_section();
	macho_section();
	removefile_section();
	asl_section();
	symbols_section();
	line("end", "1");
	if (!getenv("C44_LIVE")) {
		fputs(outbuf, stdout);
	}
	return check_mode ? check_output() : 0;
}

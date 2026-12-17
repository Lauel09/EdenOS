/*
 * C328: libsystem_pthread breadth 16 - the next differential layer after
 * C324: attr corners, mutex protocol/policy edges, cond edges, rwlock edges,
 * once/key guards, cleanup stack depth and fork inheritance, QoS override/
 * role corners, semaphore matrices, fork/exec inheritance, the cancellation
 * state machine, stack size/guard edges, naming/sigmask and the remaining
 * SPI dlsym surface.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing
 * are printed. Every case runs in a forked child so a crash or deadlock in
 * one area cannot truncate the rest.
 *
 * Usage: C328-probe                 print all checks
 *        C328-probe --check GOLDEN  compare with the host golden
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
#include <sys/qos.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
extern pthread_t pthread_main_thread_np(void);
extern int pthread_cond_signal_thread_np(pthread_cond_t *, pthread_t);
extern int pthread_cond_timedwait_relative_np(pthread_cond_t *,
    pthread_mutex_t *, const struct timespec *);
extern int pthread_set_qos_class_self_np(qos_class_t, int);
extern int pthread_set_fixedpriority_self(void);
extern int pthread_set_timeshare_self(void);
extern int pthread_prefer_alternate_cluster_self(void);
extern int pthread_prefer_alternate_amx_self(void);
extern int pthread_current_stack_contains_np(const void *, size_t);
extern void _pthread_mutex_enable_legacy_mode(void);
extern int pthread_key_init_np(int, void (*)(void *));
extern int pthread_time_constraint_max_parallelism(unsigned long);
extern int pthread_create_from_mach_thread(pthread_t *__restrict,
    const pthread_attr_t *__restrict, void *(*)(void *), void *__restrict);
extern int __is_threaded;
extern int __unix_conforming;
extern int posix_spawnattr_set_qos_class_np(posix_spawnattr_t *,
    qos_class_t);
extern int posix_spawnattr_get_qos_class_np(posix_spawnattr_t *,
    qos_class_t *, int *);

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

/* A bounded sub-case: the child is killed after secs, the status is always
 * printed, so a host deadlock or crash becomes a deterministic pin. */
static int
sub(const char *id, void (*fn)(void), int secs)
{
	fflush(stdout);
	pid_t p = fork();

	if (p == 0) {
		alarm(secs);
		fn();
		_exit(0);
	}
	if (p < 0) {
		P("%s.fork=FAIL", id);
		return -1;
	}
	int st = 0;
	waitpid(p, &st, 0);
	int v = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);

	P("%s.status=%d", id, v);
	return v;
}

static void *
noop_thread(void *a)
{
	(void)a;
	return NULL;
}

static pthread_mutex_t hs_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t hs_c = PTHREAD_COND_INITIALIZER;
static int hs_v;

static void
hs_set(int v)
{
	pthread_mutex_lock(&hs_m);
	hs_v = v;
	pthread_cond_broadcast(&hs_c);
	pthread_mutex_unlock(&hs_m);
}

static void
hs_wait(int v)
{
	pthread_mutex_lock(&hs_m);
	while (hs_v < v)
		pthread_cond_wait(&hs_c, &hs_m);
	pthread_mutex_unlock(&hs_m);
}

static void
spin_stage(volatile int *p, int v)
{
	while (*p != v)
		sched_yield();
}

/* ---- attr corners 16 ------------------------------------------------ */

static void
at16_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct sched_param sp;
	size_t sz, gs;
	void *st;
	int v, pol;
	qos_class_t qc;
	int rp;

	PI("at16.init", pthread_attr_init(&a));
	v = -1;
	PI("at16.g_inherit", pthread_attr_getinheritsched(&a, &v));
	PI("at16.inherit", v);
	v = -1;
	PI("at16.g_scope", pthread_attr_getscope(&a, &v));
	PI("at16.scope", v);
	v = -1;
	PI("at16.g_policy", pthread_attr_getschedpolicy(&a, &v));
	PI("at16.policy", v);
	sp.sched_priority = -1;
	PI("at16.g_param", pthread_attr_getschedparam(&a, &sp));
	PI("at16.param", sp.sched_priority);
	qc = QOS_CLASS_UNSPECIFIED;
	rp = -99;
	PI("at16.g_qos", pthread_attr_get_qos_class_np(&a, &qc, &rp));
	P("at16.qos=%d rp=%d", (int)qc, rp);
	PI("at16.set_min", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	sz = 0;
	PI("at16.g_min", pthread_attr_getstacksize(&a, &sz));
	PI("at16.min", (long long)sz);
	PI("at16.set_minm1", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN - 1));
	sz = 0;
	pthread_attr_getstacksize(&a, &sz);
	PI("at16.minm1_kept", (long long)sz);
	PI("at16.set_guard16385", pthread_attr_setguardsize(&a, 16385));
	gs = 0;
	PI("at16.g_guard16385", pthread_attr_getguardsize(&a, &gs));
	PI("at16.guard16385", (long long)gs);
	PI("at16.set_guard16384", pthread_attr_setguardsize(&a, 16384));
	gs = 0;
	pthread_attr_getguardsize(&a, &gs);
	PI("at16.guard16384", (long long)gs);
	PI("at16.set_stack_null", pthread_attr_setstack(&a, NULL, 32768));
	st = (void *)1;
	sz = 0;
	PI("at16.g_stack_null", pthread_attr_getstack(&a, &st, &sz));
	P("at16.stack_null=%d size=%lld", st == NULL, (long long)sz);
	PI("at16.destroy", pthread_attr_destroy(&a));

	PI("at16.init2", pthread_attr_init(&a));
	PI("at16.detached", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED));
	PI("at16.det_create", pthread_create(&t, &a, noop_thread, NULL));
	PI("at16.det_join", pthread_join(t, NULL));
	PI("at16.det_destroy", pthread_attr_destroy(&a));

	PI("at16.init3", pthread_attr_init(&a));
	PI("at16.ex_inherit", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("at16.ex_policy", pthread_attr_setschedpolicy(&a, SCHED_OTHER));
	sp.sched_priority = 47;
	PI("at16.ex_param", pthread_attr_setschedparam(&a, &sp));
	PI("at16.ex_create", pthread_create(&t, &a, noop_thread, NULL));
	PI("at16.ex_destroy", pthread_attr_destroy(&a));
	pol = -1;
	sp.sched_priority = -1;
	PI("at16.ex_get", pthread_getschedparam(t, &pol, &sp));
	P("at16.ex_pol=%d prio=%d", pol, sp.sched_priority);
	PI("at16.ex_join", pthread_join(t, NULL));

	PI("at16.init4", pthread_attr_init(&a));
	PI("at16.rr_policy", pthread_attr_setschedpolicy(&a, SCHED_RR));
	v = -1;
	PI("at16.rr_get", pthread_attr_getschedpolicy(&a, &v));
	PI("at16.rr_val", v);
	PI("at16.attr_destroy4", pthread_attr_destroy(&a));
}

/* ---- mutex protocol/policy edges 16 --------------------------------- */

static void *
mx16_lock_exit(void *a)
{
	pthread_mutex_lock((pthread_mutex_t *)a);
	return NULL;
}

static void
mx16_legacy_normal(void)
{
	pthread_mutex_t m;

	_pthread_mutex_enable_legacy_mode();
	P("mx16.ln_init=%d", pthread_mutex_init(&m, NULL));
	P("mx16.ln_lock=%d", pthread_mutex_lock(&m));
	P("mx16.ln_relock=%d", pthread_mutex_lock(&m));
	P("mx16.ln_unlock=%d", pthread_mutex_unlock(&m));
	P("mx16.ln_unlock2=%d", pthread_mutex_unlock(&m));
	P("mx16.ln_destroy=%d", pthread_mutex_destroy(&m));
}

static void
mx16_case(void)
{
	pthread_mutex_t m;
	pthread_mutexattr_t a;
	pthread_t t;
	int i, v, sr, gr, old, c;
	static const int ceilv[] = { 0, 20, 63, 64, 99, -1 };
	static const int pol[][2] = {
		{ 0, 0 }, { 0, 2 }, { 1, 2 }, { 2, 1 }, { 2, 2 }, { 3, 1 }, { 4, 0 }
	};

	PI("mx16.attr_init", pthread_mutexattr_init(&a));
	for (i = 0; i < (int)(sizeof ceilv / sizeof ceilv[0]); i++) {
		v = -2;
		sr = pthread_mutexattr_setprioceiling(&a, ceilv[i]);
		gr = pthread_mutexattr_getprioceiling(&a, &v);
		P("mx16.ceil.%d.set=%d get=%d val=%d", ceilv[i], sr, gr, v);
	}
	PI("mx16.attr_destroy", pthread_mutexattr_destroy(&a));

	pthread_mutexattr_init(&a);
	pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_PROTECT);
	pthread_mutexattr_setprioceiling(&a, 20);
	PI("mx16.pp_init", pthread_mutex_init(&m, &a));
	pthread_mutexattr_destroy(&a);
	c = -1;
	PI("mx16.pp_get", pthread_mutex_getprioceiling(&m, &c));
	PI("mx16.pp_val", c);
	PI("mx16.pp_lock", pthread_mutex_lock(&m));
	c = -1;
	PI("mx16.pp_get_locked", pthread_mutex_getprioceiling(&m, &c));
	PI("mx16.pp_locked", c);
	old = -1;
	PI("mx16.pp_set", pthread_mutex_setprioceiling(&m, 30, &old));
	PI("mx16.pp_old", old);
	c = -1;
	PI("mx16.pp_after", pthread_mutex_getprioceiling(&m, &c));
	PI("mx16.pp_after_val", c);
	PI("mx16.pp_unlock", pthread_mutex_unlock(&m));
	PI("mx16.pp_destroy", pthread_mutex_destroy(&m));

	pthread_mutexattr_init(&a);
	pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
	PI("mx16.pi_init", pthread_mutex_init(&m, &a));
	pthread_mutexattr_destroy(&a);
	c = -1;
	PI("mx16.pi_get", pthread_mutex_getprioceiling(&m, &c));
	PI("mx16.pi_val", c);
	old = -1;
	PI("mx16.pi_set", pthread_mutex_setprioceiling(&m, 30, &old));
	PI("mx16.pi_old", old);
	c = -1;
	PI("mx16.pi_get2", pthread_mutex_getprioceiling(&m, &c));
	PI("mx16.pi_val2", c);
	PI("mx16.pi_destroy", pthread_mutex_destroy(&m));

	PI("mx16.pol_attr", pthread_mutexattr_init(&a));
	for (i = 0; i < (int)(sizeof pol / sizeof pol[0]); i++) {
		v = -2;
		sr = pthread_mutexattr_setpolicy_np(&a, pol[i][0]);
		gr = pthread_mutexattr_getpolicy_np(&a, &v);
		P("mx16.pol.%d.set=%d get=%d val=%d", pol[i][0], sr, gr, v);
	}
	PI("mx16.pol_attr_destroy", pthread_mutexattr_destroy(&a));

	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	PI("mx16.r_init", pthread_mutex_init(&m, &a));
	pthread_mutexattr_destroy(&a);
	PI("mx16.r_create", pthread_create(&t, NULL, mx16_lock_exit, &m));
	PI("mx16.r_join", pthread_join(t, NULL));
	PI("mx16.r_try", pthread_mutex_trylock(&m));
	PI("mx16.r_unlock", pthread_mutex_unlock(&m));
	PI("mx16.r_destroy", pthread_mutex_destroy(&m));

	_pthread_mutex_enable_legacy_mode();
	PI("mx16.l_init", pthread_mutex_init(&m, NULL));
	PI("mx16.l_lock", pthread_mutex_lock(&m));
	PI("mx16.l_unlock", pthread_mutex_unlock(&m));
	PI("mx16.l_destroy", pthread_mutex_destroy(&m));
	sub("mx16.legacy_normal", mx16_legacy_normal, 1);
}

/* ---- cond edges 16 -------------------------------------------------- */

static pthread_cond_t cd16_c;
static pthread_cond_t cd16_c2;
static pthread_mutex_t cd16_m;
static volatile int cd16_stage;
static volatile int cd16_woke;

static void *
cd16_waiter2(void *a)
{
	(void)a;
	pthread_mutex_lock(&cd16_m);
	cd16_stage = 1;
	pthread_cond_wait(&cd16_c2, &cd16_m);
	cd16_woke = 1;
	pthread_mutex_unlock(&cd16_m);
	return NULL;
}

static void *
cd16_waiter_c(void *a)
{
	(void)a;
	pthread_mutex_lock(&cd16_m);
	cd16_stage = 1;
	pthread_cond_wait(&cd16_c, &cd16_m);
	cd16_woke = 1;
	pthread_mutex_unlock(&cd16_m);
	return NULL;
}

static void
cd16_nullmutex(void)
{
	pthread_cond_t c;

	pthread_cond_init(&c, NULL);
	pthread_cond_wait(&c, NULL);
	P("cd16.nm_returned=1");
}

static void
cd16_recursive_wait(void)
{
	pthread_mutexattr_t a;
	pthread_mutex_t m;
	pthread_cond_t c;
	struct timespec ts;
	int rc;

	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&m, &a);
	pthread_cond_init(&c, NULL);
	pthread_mutex_lock(&m);
	pthread_mutex_lock(&m);
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_nsec += 50000000;
	if (ts.tv_nsec >= 1000000000) {
		ts.tv_sec++;
		ts.tv_nsec -= 1000000000;
	}
	rc = pthread_cond_timedwait(&c, &m, &ts);
	P("cd16.rec_rc=%d", rc);
	P("cd16.rec_try=%d", pthread_mutex_trylock(&m));
	_exit(0);
}

static void
cd16_case(void)
{
	pthread_cond_t c;
	pthread_mutex_t m;
	pthread_t t;
	struct timespec ts;
	void *res;

	pthread_cond_init(&c, NULL);
	pthread_mutex_init(&m, NULL);
	pthread_mutex_lock(&m);
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000;
	PI("cd16.rel1ms", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	pthread_mutex_unlock(&m);
	PI("cd16.st_self", pthread_cond_signal_thread_np(&c, pthread_self()));
	pthread_cond_destroy(&c);
	pthread_mutex_destroy(&m);

	pthread_cond_init(&cd16_c, NULL);
	pthread_cond_init(&cd16_c2, NULL);
	pthread_mutex_init(&cd16_m, NULL);
	cd16_stage = 0;
	cd16_woke = 0;
	PI("cd16.two_create", pthread_create(&t, NULL, cd16_waiter2, NULL));
	spin_stage(&cd16_stage, 1);
	PI("cd16.two_signal_c", pthread_cond_signal(&cd16_c));
	PI("cd16.two_still", cd16_woke == 0);
	PI("cd16.two_signal_c2", pthread_cond_signal(&cd16_c2));
	PI("cd16.two_join", pthread_join(t, NULL));
	PI("cd16.two_woke", cd16_woke);

	cd16_stage = 0;
	cd16_woke = 0;
	PI("cd16.cw_create", pthread_create(&t, NULL, cd16_waiter_c, NULL));
	spin_stage(&cd16_stage, 1);
	PI("cd16.cw_cancel", pthread_cancel(t));
	PI("cd16.cw_join", pthread_join(t, &res));
	PI("cd16.cw_canceled", res == PTHREAD_CANCELED);
	PI("cd16.cw_broadcast", pthread_cond_broadcast(&cd16_c));
	PI("cd16.cw_signal", pthread_cond_signal(&cd16_c));
	PI("cd16.cw_destroy", pthread_cond_destroy(&cd16_c));
	PI("cd16.cw2_destroy", pthread_cond_destroy(&cd16_c2));
	PI("cd16.cw_mdestroy", pthread_mutex_destroy(&cd16_m));

	sub("cd16.rec", cd16_recursive_wait, 2);
	sub("cd16.null", cd16_nullmutex, 2);
}

/* ---- rwlock edges 16 ------------------------------------------------ */

static pthread_rwlock_t rw16_rw;

static void *
rw16_writer(void *a)
{
	(void)a;
	pthread_rwlock_wrlock(&rw16_rw);
	hs_set(1);
	hs_wait(2);
	pthread_rwlock_unlock(&rw16_rw);
	return NULL;
}

static void
rw16_case(void)
{
	pthread_rwlock_t rw;
	pthread_t t;
	pid_t p;
	int st;

	PI("rw16.init", pthread_rwlock_init(&rw, NULL));
	PI("rw16.tryw", pthread_rwlock_trywrlock(&rw));
	PI("rw16.unlock", pthread_rwlock_unlock(&rw));
	PI("rw16.destroy", pthread_rwlock_destroy(&rw));
	PI("rw16.destroy2", pthread_rwlock_destroy(&rw));

	hs_v = 0;
	PI("rw16.w_init", pthread_rwlock_init(&rw16_rw, NULL));
	PI("rw16.w_create", pthread_create(&t, NULL, rw16_writer, NULL));
	hs_wait(1);
	PI("rw16.w_tryr", pthread_rwlock_tryrdlock(&rw16_rw));
	PI("rw16.w_tryw", pthread_rwlock_trywrlock(&rw16_rw));
	hs_set(2);
	PI("rw16.w_join", pthread_join(t, NULL));
	PI("rw16.w_destroy", pthread_rwlock_destroy(&rw16_rw));

	PI("rw16.f_init", pthread_rwlock_init(&rw16_rw, NULL));
	PI("rw16.f_rd", pthread_rwlock_rdlock(&rw16_rw));
	fflush(stdout);
	p = fork();
	if (p == 0) {
		P("rw16.f_child_tryw=%d", pthread_rwlock_trywrlock(&rw16_rw));
		P("rw16.f_child_unlock=%d", pthread_rwlock_unlock(&rw16_rw));
		_exit(0);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("rw16.f_child_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	PI("rw16.f_unlock", pthread_rwlock_unlock(&rw16_rw));
	PI("rw16.f_destroy", pthread_rwlock_destroy(&rw16_rw));
}

/* ---- once/key guards 16 --------------------------------------------- */

static pthread_once_t ok16_once = PTHREAD_ONCE_INIT;
static pthread_once_t ok16_rec_once = PTHREAD_ONCE_INIT;
static int ok16_once_n;

static void
ok16_once_fn(void)
{
	ok16_once_n++;
}

static void
ok16_rec_fn(void)
{
	pthread_once(&ok16_rec_once, ok16_rec_fn);
}

static void
ok16_rec_case(void)
{
	pid_t p;
	int st = 0;

	fflush(stdout);
	p = fork();
	if (p == 0) {
		alarm(1);
		pthread_once(&ok16_rec_once, ok16_rec_fn);
		_exit(0);
	}
	waitpid(p, &st, 0);
	P("ok16.rec.crashed=%d", WIFSIGNALED(st) ? 1 : 0);
}

static int ok16_kd_n;
static int ok16_kd2_n;

static void
ok16_kd(void *v)
{
	(void)v;
	ok16_kd_n++;
}

static void
ok16_kd2(void *v)
{
	(void)v;
	ok16_kd2_n++;
}

static void
ok16_key_init_case(void)
{
	int r1, r2, ss;
	void *gp;

	ok16_kd_n = 0;
	ok16_kd2_n = 0;
	r1 = pthread_key_init_np(0, ok16_kd);
	r2 = pthread_key_init_np(0, ok16_kd2);
	P("ok16.ki.r1=%d r2=%d", r1, r2);
	ss = pthread_setspecific(0, (void *)1);
	gp = pthread_getspecific(0);
	P("ok16.ki.set=%d got=%d", ss, gp == (void *)1);
}

static pthread_key_t ok16_ka;
static pthread_key_t ok16_kb;
static int ok16_ord[4];
static int ok16_ord_n;

static void
ok16_da(void *v)
{
	(void)v;
	ok16_ord[ok16_ord_n++] = 1;
}

static void
ok16_db(void *v)
{
	(void)v;
	ok16_ord[ok16_ord_n++] = 2;
}

static void *
ok16_ord_thread(void *a)
{
	(void)a;
	pthread_setspecific(ok16_kb, (void *)1);
	pthread_setspecific(ok16_ka, (void *)1);
	return NULL;
}

static void
ok16_case(void)
{
	pthread_t t;
	int i;

	ok16_once_n = 0;
	pthread_once(&ok16_once, ok16_once_fn);
	pthread_once(&ok16_once, ok16_once_fn);
	PI("ok16.once_n", ok16_once_n);

	ok16_rec_case();
	sub("ok16.keyinit", ok16_key_init_case, 2);

	PI("ok16.kb_create", pthread_key_create(&ok16_kb, ok16_db));
	PI("ok16.ka_create", pthread_key_create(&ok16_ka, ok16_da));
	ok16_ord_n = 0;
	PI("ok16.ord_create", pthread_create(&t, NULL, ok16_ord_thread, NULL));
	PI("ok16.ord_join", pthread_join(t, NULL));
	PI("ok16.ord_n", ok16_ord_n);
	for (i = 0; i < ok16_ord_n && i < 4; i++)
		P("ok16.ord_v%d=%d", i, ok16_ord[i]);
	PI("ok16.ka_delete", pthread_key_delete(ok16_ka));
	PI("ok16.kb_delete", pthread_key_delete(ok16_kb));
}

/* ---- cleanup stack depth and fork inheritance 16 -------------------- */

static int cl16_n;

static void
cl16_h(void *a)
{
	cl16_n += (int)(long)a;
	P("cl16.h.%d", (int)(long)a);
}

static void
cl16_pop2(void)
{
	pthread_cleanup_push(cl16_h, (void *)1);
	pthread_cleanup_push(cl16_h, (void *)2);
	pthread_cleanup_pop(2);
	P("cl16.after_pop2=%d", cl16_n);
	pthread_cleanup_pop(0);
}

static int cl16_deep_n;

static void
cl16_hs(void *a)
{
	(void)a;
	cl16_deep_n++;
}

static void
cl16_rec(int d)
{
	pthread_cleanup_push(cl16_hs, NULL);
	if (d > 0)
		cl16_rec(d - 1);
	pthread_cleanup_pop(1);
}

static void
cl16_deep(void)
{
	cl16_deep_n = 0;
	cl16_rec(1500);
	P("cl16.deep_n=%d", cl16_deep_n);
}

static void
cl16_fork_exit(void)
{
	pid_t p;
	int st;

	cl16_n = 0;
	pthread_cleanup_push(cl16_h, (void *)7);
	fflush(stdout);
	p = fork();
	if (p == 0) {
		P("cl16.fx_child_start=1");
		pthread_exit(NULL);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("cl16.fx_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	pthread_cleanup_pop(0);
}

static void
cl16_fork_exit_call(void)
{
	pid_t p;
	int st;

	cl16_n = 0;
	pthread_cleanup_push(cl16_h, (void *)9);
	fflush(stdout);
	p = fork();
	if (p == 0) {
		P("cl16.ex_child_start=1");
		_exit(0);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("cl16.ex_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	pthread_cleanup_pop(0);
}

static void
cl16_case(void)
{
	cl16_n = 0;
	cl16_pop2();
	PI("cl16.pop2_total", cl16_n);
	cl16_deep();
	sub("cl16.fx", cl16_fork_exit, 2);
	sub("cl16.ex", cl16_fork_exit_call, 2);
}

/* ---- QoS override and role corners 16 ------------------------------- */

static void
qo16_end_after_exit(void)
{
	pthread_t t;
	pthread_override_t ov;

	pthread_create(&t, NULL, noop_thread, NULL);
	pthread_join(t, NULL);
	ov = pthread_override_qos_class_start_np(t, QOS_CLASS_UTILITY, 0);
	P("qo16.ea_start_nonnull=%d", ov != NULL);
	if (ov != NULL)
		P("qo16.ea_end=%d", pthread_override_qos_class_end_np(ov));
}

static void
qo16_get_zombie(void)
{
	pthread_t t;
	qos_class_t q = QOS_CLASS_UNSPECIFIED;
	int rp = -99;
	int rc;

	pthread_create(&t, NULL, noop_thread, NULL);
	pthread_join(t, NULL);
	rc = pthread_get_qos_class_np(t, &q, &rp);
	P("qo16.gz_rc=%d q=%d rp=%d", rc, (int)q, rp);
}

static void *
qo16_set_default(void *a)
{
	qos_class_t q = QOS_CLASS_UNSPECIFIED;
	int rp = -99;

	(void)a;
	P("qo16.sd_set=%d", pthread_set_qos_class_self_np(QOS_CLASS_DEFAULT, -7));
	P("qo16.sd_get=%d q=%d rp=%d", pthread_get_qos_class_np(pthread_self(), &q, &rp),
	    (int)q, rp);
	return NULL;
}

static void *
qo16_hold(void *a)
{
	(void)a;
	hs_wait(1);
	return NULL;
}

static void *
qo16_set_unspec(void *a)
{
	(void)a;
	P("qo16.su_set=%d", pthread_set_qos_class_self_np(QOS_CLASS_UNSPECIFIED, 0));
	return NULL;
}

static void
qo16_case(void)
{
	pthread_t t;
	pthread_override_t ov1, ov2;
	qos_class_t q;
	int rp, n;

	hs_v = 0;
	PI("qo16.w_create", pthread_create(&t, NULL, qo16_hold, NULL));
	q = QOS_CLASS_UNSPECIFIED;
	rp = -99;
	PI("qo16.w_get", pthread_get_qos_class_np(t, &q, &rp));
	P("qo16.w_class=%d rp=%d", (int)q, rp);
	ov1 = pthread_override_qos_class_start_np(t, QOS_CLASS_UTILITY, 0);
	P("qo16.ov1_nonnull=%d", ov1 != NULL);
	ov2 = pthread_override_qos_class_start_np(t, QOS_CLASS_USER_INTERACTIVE, 0);
	P("qo16.ov2_nonnull=%d", ov2 != NULL);
	q = QOS_CLASS_UNSPECIFIED;
	rp = -99;
	PI("qo16.ov_get", pthread_get_qos_class_np(t, &q, &rp));
	P("qo16.ov_class=%d rp=%d", (int)q, rp);
	if (ov2 != NULL)
		PI("qo16.ov2_end", pthread_override_qos_class_end_np(ov2));
	if (ov1 != NULL)
		PI("qo16.ov1_end", pthread_override_qos_class_end_np(ov1));
	hs_set(1);
	PI("qo16.w_join", pthread_join(t, NULL));

	{
		pthread_override_t ov;

		ov = pthread_override_qos_class_start_np(pthread_self(),
		    QOS_CLASS_UNSPECIFIED, 0);
		P("qo16.self_unspec_null=%d", ov == NULL);
		if (ov != NULL)
			PI("qo16.self_unspec_end", pthread_override_qos_class_end_np(ov));
	}

	PI("qo16.sd_create", pthread_create(&t, NULL, qo16_set_default, NULL));
	PI("qo16.sd_join", pthread_join(t, NULL));
	PI("qo16.su_create", pthread_create(&t, NULL, qo16_set_unspec, NULL));
	PI("qo16.su_join", pthread_join(t, NULL));

	n = pthread_time_constraint_max_parallelism(0);
	P("qo16.tc_positive=%d", n > 0);

	sub("qo16.ea", qo16_end_after_exit, 2);
	sub("qo16.gz", qo16_get_zombie, 2);
}

/* ---- semaphore matrix 16 -------------------------------------------- */

static volatile sig_atomic_t sm16_alarms;

static void
sm16_alarm(int s)
{
	(void)s;
	sm16_alarms++;
}

static void
sm16_restart_case(void)
{
	sem_t *s = sem_open("/c328r", O_CREAT, 0600, 0);
	struct sigaction sa;
	int rc;

	if (s == SEM_FAILED) {
		P("sm16.rs_open=FAIL");
		return;
	}
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = sm16_alarm;
	sa.sa_flags = SA_RESTART;
	sigaction(SIGALRM, &sa, NULL);
	sm16_alarms = 0;
	ualarm(30000, 0);
	rc = sem_wait(s);
	P("sm16.rs_rc=%d alarms=%d", rc, (int)sm16_alarms);
	sem_unlink("/c328r");
	sem_close(s);
}

static void
sm16_case(void)
{
	char name[64];
	char nm[40];
	sem_t *s1, *s2, *fs;
	pid_t p;
	int st, base;

	snprintf(name, sizeof name, "/c328.%d.a", (int)getpid());
	s1 = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	P("sm16.open=%d", s1 != SEM_FAILED);
	P("sm16.try_empty=%d", sem_trywait(s1));
	s2 = sem_open(name, 0);
	P("sm16.reopen=%d", s2 != SEM_FAILED);
	PI("sm16.post", sem_post(s1));
	PI("sm16.wait2", sem_wait(s2));
	PI("sm16.try2", sem_trywait(s2));
	PI("sm16.close1", sem_close(s1));
	PI("sm16.post2", sem_post(s2));
	PI("sm16.try3", sem_trywait(s2));
	PI("sm16.unlink", sem_unlink(name));
	PI("sm16.close2", sem_close(s2));
	errno = 0;
	P("sm16.reopen_unlinked=%d errno=%d", sem_open(name, 0) == SEM_FAILED, errno);

	snprintf(nm, sizeof nm, "/c328.%d.", (int)getpid());
	base = (int)strlen(nm);
	memset(nm + base, 'x', 30 - base);
	nm[30] = 0;
	s1 = sem_open(nm, O_CREAT, 0600, 0);
	P("sm16.n30=%d", s1 != SEM_FAILED);
	if (s1 != SEM_FAILED) {
		sem_unlink(nm);
		sem_close(s1);
	}
	memset(nm + base, 'y', 31 - base);
	nm[31] = 0;
	errno = 0;
	s1 = sem_open(nm, O_CREAT, 0600, 0);
	P("sm16.n31=%d errno=%d", s1 != SEM_FAILED, errno);
	if (s1 != SEM_FAILED) {
		sem_unlink(nm);
		sem_close(s1);
	}

	snprintf(name, sizeof name, "/c328.%d.f", (int)getpid());
	fs = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	P("sm16.f_open=%d", fs != SEM_FAILED);
	fflush(stdout);
	p = fork();
	if (p == 0) {
		P("sm16.f_child_post=%d", sem_post(fs));
		_exit(0);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("sm16.f_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	P("sm16.f_wait=%d", sem_wait(fs));
	sem_unlink(name);
	sem_close(fs);

	snprintf(name, sizeof name, "/c328.%d.u", (int)getpid());
	s1 = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	P("sm16.u_open=%d", s1 != SEM_FAILED);
	PI("sm16.u_unlink", sem_unlink(name));
	PI("sm16.u_post", sem_post(s1));
	PI("sm16.u_try", sem_trywait(s1));
	PI("sm16.u_close", sem_close(s1));

	sub("sm16.restart", sm16_restart_case, 2);
}

/* ---- fork/exec inheritance 16 --------------------------------------- */

static pthread_once_t fx16_once = PTHREAD_ONCE_INIT;
static int fx16_once_n;

static void
fx16_once_fn(void)
{
	fx16_once_n++;
}

static pthread_key_t fx16_k;
static int fx16_dtor_n;

static void
fx16_dtor(void *v)
{
	(void)v;
	fx16_dtor_n++;
	P("fx16.dtor_run=1");
}

static void
fx16_case(void)
{
	pid_t p;
	int st, o;

	fx16_once_n = 0;
	pthread_once(&fx16_once, fx16_once_fn);
	fflush(stdout);
	p = fork();
	if (p == 0) {
		pthread_once(&fx16_once, fx16_once_fn);
		P("fx16.once_child_n=%d", fx16_once_n);
		_exit(0);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("fx16.once_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	P("fx16.once_parent_n=%d", fx16_once_n);

	o = -1;
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &o);
	o = -1;
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &o);
	fflush(stdout);
	p = fork();
	if (p == 0) {
		o = -1;
		P("fx16.ct_child=%d", pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &o));
		P("fx16.ct_child_old=%d", o);
		o = -1;
		P("fx16.cs_child=%d", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &o));
		P("fx16.cs_child_old=%d", o);
		_exit(0);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("fx16.cancel_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, NULL);

	fx16_dtor_n = 0;
	PI("fx16.key_create", pthread_key_create(&fx16_k, fx16_dtor));
	PI("fx16.setspec", pthread_setspecific(fx16_k, (void *)1));
	fflush(stdout);
	p = fork();
	if (p == 0) {
		P("fx16.tsd_child_get=%d", pthread_getspecific(fx16_k) == (void *)1);
		exit(0);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("fx16.tsd_exit_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	fflush(stdout);
	p = fork();
	if (p == 0) {
		P("fx16.tsd_pexit_start=1");
		pthread_exit(NULL);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("fx16.tsd_pexit_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	PI("fx16.key_delete", pthread_key_delete(fx16_k));
}

/* ---- cancellation state machine 16 ---------------------------------- */

static pthread_cond_t cn16_c;
static pthread_mutex_t cn16_m;
static int cn16_clean;
static volatile int cn16_stage;

static void
cn16_cl(void *a)
{
	(void)a;
	cn16_clean++;
}

static void
cn16_sempost(void *a)
{
	sem_post((sem_t *)a);
}

static void *
cn16_relwait(void *a)
{
	struct timespec ts = { 0, 500000000 };
	int rc;

	(void)a;
	pthread_mutex_lock(&cn16_m);
	pthread_cleanup_push(cn16_cl, NULL);
	cn16_stage = 2;
	rc = pthread_cond_timedwait_relative_np(&cn16_c, &cn16_m, &ts);
	pthread_cleanup_pop(0);
	pthread_mutex_unlock(&cn16_m);
	return (void *)(long)rc;
}

static void *
cn16_semwait(void *a)
{
	sem_t *s = a;

	pthread_cleanup_push(cn16_sempost, s);
	sem_wait(s);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn16_async_spin(void *a)
{
	static volatile unsigned long sink;

	(void)a;
	pthread_cleanup_push(cn16_cl, NULL);
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);
	cn16_stage = 1;
	for (;;)
		sink++;
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn16_exchange(void *a)
{
	int o;

	(void)a;
	o = -1;
	P("cn16.ex.type_async=%d", pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &o));
	P("cn16.ex.type_old=%d", o);
	o = -1;
	P("cn16.ex.state_dis=%d", pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &o));
	P("cn16.ex.state_old=%d", o);
	o = -1;
	P("cn16.ex.type_def=%d", pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &o));
	P("cn16.ex.type_old2=%d", o);
	o = -1;
	P("cn16.ex.state_en=%d", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &o));
	P("cn16.ex.state_old2=%d", o);
	return NULL;
}

static void *
cn16_self_async(void *a)
{
	(void)a;
	pthread_cleanup_push(cn16_cl, NULL);
	pthread_cancel(pthread_self());
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);
	pthread_testcancel();
	P("cn16.sa_after_tc=1");
	pthread_cleanup_pop(0);
	return (void *)0x77;
}

static void
cn16_async_case(void)
{
	pthread_t t;
	void *res;

	cn16_clean = 0;
	cn16_stage = 0;
	P("cn16.as_create=%d", pthread_create(&t, NULL, cn16_async_spin, NULL));
	spin_stage(&cn16_stage, 1);
	P("cn16.as_cancel=%d", pthread_cancel(t));
	P("cn16.as_join=%d", pthread_join(t, &res));
	P("cn16.as_canceled=%d clean=%d", res == PTHREAD_CANCELED, cn16_clean);
}

static void
cn16_case(void)
{
	pthread_t t;
	void *res;
	sem_t *s;
	char name[64];

	pthread_cond_init(&cn16_c, NULL);
	pthread_mutex_init(&cn16_m, NULL);
	cn16_clean = 0;
	cn16_stage = 0;
	PI("cn16.rw_create", pthread_create(&t, NULL, cn16_relwait, NULL));
	spin_stage(&cn16_stage, 2);
	PI("cn16.rw_cancel", pthread_cancel(t));
	PI("cn16.rw_join", pthread_join(t, &res));
	P("cn16.rw_canceled=%d clean=%d", res == PTHREAD_CANCELED, cn16_clean);

	cn16_clean = 0;
	cn16_stage = 0;
	sub("cn16.async", cn16_async_case, 1);

	cn16_clean = 0;
	PI("cn16.sa_create", pthread_create(&t, NULL, cn16_self_async, NULL));
	PI("cn16.sa_join", pthread_join(t, &res));
	P("cn16.sa_canceled=%d clean=%d res77=%d", res == PTHREAD_CANCELED,
	    cn16_clean, res == (void *)0x77);

	PI("cn16.ex_create", pthread_create(&t, NULL, cn16_exchange, NULL));
	PI("cn16.ex_join", pthread_join(t, NULL));

	snprintf(name, sizeof name, "/c328.%d.c", (int)getpid());
	s = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	P("cn16.sw_open=%d", s != SEM_FAILED);
	PI("cn16.sw_create", pthread_create(&t, NULL, cn16_semwait, s));
	usleep(20000);
	PI("cn16.sw_cancel", pthread_cancel(t));
	PI("cn16.sw_join", pthread_join(t, &res));
	P("cn16.sw_canceled=%d", res == PTHREAD_CANCELED);
	PI("cn16.sw_try", sem_trywait(s));
	sem_unlink(name);
	sem_close(s);
	pthread_cond_destroy(&cn16_c);
	pthread_mutex_destroy(&cn16_m);
}

/* ---- stack size/guard edges 16 -------------------------------------- */

static void *
sk16_hold(void *a)
{
	(void)a;
	hs_wait(1);
	return NULL;
}

static void
sk16_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	size_t sz, gs;
	void *st, *base;
	char local;

	PI("sk16.init", pthread_attr_init(&a));
	PI("sk16.g16385_set", pthread_attr_setguardsize(&a, 16385));
	gs = 0;
	PI("sk16.g16385_get", pthread_attr_getguardsize(&a, &gs));
	PI("sk16.g16385_val", (long long)gs);
	PI("sk16.g16384_set", pthread_attr_setguardsize(&a, 16384));
	gs = 0;
	pthread_attr_getguardsize(&a, &gs);
	PI("sk16.g16384_val", (long long)gs);
	PI("sk16.attr_destroy", pthread_attr_destroy(&a));

	hs_v = 0;
	PI("sk16.init2", pthread_attr_init(&a));
	PI("sk16.sz32k_set", pthread_attr_setstacksize(&a, 32768));
	PI("sk16.sz32k_create", pthread_create(&t, &a, sk16_hold, NULL));
	PI("sk16.sz32k_get", (long long)pthread_get_stacksize_np(t));
	hs_set(1);
	PI("sk16.sz32k_join", pthread_join(t, NULL));
	PI("sk16.sz32k_destroy", pthread_attr_destroy(&a));

	hs_v = 0;
	PI("sk16.init3", pthread_attr_init(&a));
	PI("sk16.min_set", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	PI("sk16.min_create", pthread_create(&t, &a, sk16_hold, NULL));
	sz = pthread_get_stacksize_np(t);
	P("sk16.min_get_ge=%d", sz >= PTHREAD_STACK_MIN);
	hs_set(1);
	PI("sk16.min_join", pthread_join(t, NULL));
	PI("sk16.min_destroy", pthread_attr_destroy(&a));

	base = mmap(NULL, 65536, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);
	P("sk16.mmap=%d", base != MAP_FAILED);
	hs_v = 0;
	PI("sk16.init4", pthread_attr_init(&a));
	PI("sk16.custom_set", pthread_attr_setstack(&a, base, 65536));
	PI("sk16.custom_create", pthread_create(&t, &a, sk16_hold, NULL));
	PI("sk16.custom_addr", (long long)((char *)pthread_get_stackaddr_np(t) - (char *)base));
	PI("sk16.custom_size", (long long)pthread_get_stacksize_np(t));
	hs_set(1);
	PI("sk16.custom_join", pthread_join(t, NULL));
	PI("sk16.misaligned", pthread_attr_setstack(&a, (char *)base + 1, 32768));
	PI("sk16.stack_zero", pthread_attr_setstack(&a, base, 0));
	PI("sk16.custom_destroy", pthread_attr_destroy(&a));
	munmap(base, 65536);

	PI("sk16.contains_local", pthread_current_stack_contains_np(&local, sizeof local));
	PI("sk16.contains_null", pthread_current_stack_contains_np(NULL, 0));
	sz = pthread_get_stacksize_np(pthread_self());
	st = pthread_get_stackaddr_np(pthread_self());
	P("sk16.main_size_pos=%d page=%d addr_nonnull=%d", sz > 0,
	    sz % 16384 == 0, st != NULL);
}

/* ---- naming and sigmask 16 ------------------------------------------ */

static volatile sig_atomic_t nm16_got;

static void
nm16_h(int s)
{
	(void)s;
	nm16_got++;
}

static void *
nm16_sigwait_thread(void *a)
{
	(void)a;
	hs_set(1);
	hs_wait(2);
	return NULL;
}

static void *
nm16_name_fork(void *a)
{
	char b[64];
	pid_t p;
	int st;

	(void)a;
	pthread_setname_np("c328w");
	fflush(stdout);
	p = fork();
	if (p == 0) {
		memset(b, 0, sizeof b);
		pthread_getname_np(pthread_self(), b, sizeof b);
		P("nm16.f_child_name=%s", b);
		_exit(0);
	}
	st = 0;
	waitpid(p, &st, 0);
	P("nm16.f_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	memset(b, 0, sizeof b);
	pthread_getname_np(pthread_self(), b, sizeof b);
	P("nm16.f_parent_name=%s", b);
	return NULL;
}

static void
nm16_case(void)
{
	pthread_t t;
	sigset_t s, old;
	struct sigaction sa;

	PI("nm16.kill0", pthread_kill(pthread_self(), 0));

	memset(&sa, 0, sizeof sa);
	sa.sa_handler = nm16_h;
	sigaction(SIGUSR1, &sa, NULL);
	nm16_got = 0;
	hs_v = 0;
	PI("nm16.sw_create", pthread_create(&t, NULL, nm16_sigwait_thread, NULL));
	hs_wait(1);
	PI("nm16.sw_kill", pthread_kill(t, SIGUSR1));
	hs_set(2);
	PI("nm16.sw_join", pthread_join(t, NULL));
	PI("nm16.sw_got", nm16_got);
	signal(SIGUSR1, SIG_DFL);

	sigemptyset(&s);
	sigaddset(&s, SIGUSR1);
	PI("nm16.sm_block", pthread_sigmask(SIG_BLOCK, &s, NULL));
	sigemptyset(&s);
	PI("nm16.sm_query", pthread_sigmask(SIG_BLOCK, NULL, &old));
	PI("nm16.sm_has", sigismember(&old, SIGUSR1));
	PI("nm16.sm_unblock", pthread_sigmask(SIG_UNBLOCK, &s, NULL));

	PI("nm16.mk_create", pthread_create(&t, NULL, nm16_name_fork, NULL));
	PI("nm16.mk_join", pthread_join(t, NULL));

	PI("nm16.self_set", pthread_setname_np("c328main"));
	{
		char b[256];

		memset(b, 0, sizeof b);
		PI("nm16.self_get", pthread_getname_np(pthread_self(), b, sizeof b));
		P("nm16.self_name=%s", b);
	}
}

/* ---- misc SPI and dlsym tranche 10 ---------------------------------- */

static void
dg10_one(const char *n)
{
	if (dlsym(RTLD_DEFAULT, n) != NULL)
		P("dg10.%s=1", n);
}

static void
ms16_case(void)
{
	static const char *names[] = {
		"___chkstk_darwin",
		"_pthread_override_qos_class_end_direct",
		"_pthread_override_qos_class_start_direct",
		"_pthread_qos_class_and_override_decode",
		"_pthread_qos_class_and_override_encode",
		"_pthread_qos_class_encode_workqueue",
		"_pthread_qos_override_end_direct",
		"_pthread_qos_override_start_direct",
		"_pthread_start",
		"_pthread_workqueue_add_cooperativethreads",
		"_pthread_workqueue_addthreads",
		"_pthread_workqueue_allow_send_signals",
		"_pthread_workqueue_asynchronous_override_add",
		"_pthread_workqueue_asynchronous_override_reset_all_self",
		"_pthread_workqueue_asynchronous_override_reset_self",
		"_pthread_workqueue_init",
		"_pthread_workqueue_init_with_kevent",
		"_pthread_workqueue_init_with_workloop",
		"_pthread_workqueue_override_reset",
		"_pthread_workqueue_override_start_direct",
		"_pthread_workqueue_override_start_direct_check_owner",
		"_pthread_workqueue_set_event_manager_priority",
		"_pthread_workqueue_should_narrow",
		"_pthread_wqthread",
		"_pthread_yield_to_enqueuer_4dispatch",
		"cthread_yield",
		"posix_spawnattr_get_qos_class_np",
		"posix_spawnattr_set_qos_class_np",
		"pthread_time_constraint_max_parallelism",
	};
	pthread_t t;
	int *iv;
	void (*yield_fn)(void);
	posix_spawnattr_t pa;
	qos_class_t q;
	int rp, i, rc;

	for (i = 0; i < (int)(sizeof names / sizeof names[0]); i++)
		dg10_one(names[i]);

	iv = (int *)dlsym(RTLD_DEFAULT, "__is_threaded");
	P("ms16.threaded_var0=%d eq0=%d", iv != NULL ? *iv : -1,
	    iv != NULL ? *iv == pthread_is_threaded_np() : 0);
	PI("ms16.create", pthread_create(&t, NULL, noop_thread, NULL));
	P("ms16.threaded_var1=%d eq1=%d", iv != NULL ? *iv : -1,
	    iv != NULL ? *iv == pthread_is_threaded_np() : 0);
	PI("ms16.join", pthread_join(t, NULL));
	iv = (int *)dlsym(RTLD_DEFAULT, "__unix_conforming");
	P("ms16.unix_conforming=%d", iv != NULL ? *iv : -1);

	yield_fn = (void (*)(void))dlsym(RTLD_DEFAULT, "cthread_yield");
	if (yield_fn != NULL) {
		yield_fn();
		P("ms16.cthread_yield=1");
	}

	PI("ms16.spa_init", posix_spawnattr_init(&pa));
	PI("ms16.spa_set_qos", posix_spawnattr_set_qos_class_np(&pa, QOS_CLASS_UTILITY));
	q = QOS_CLASS_UNSPECIFIED;
	rp = -99;
	PI("ms16.spa_get_qos", posix_spawnattr_get_qos_class_np(&pa, &q, &rp));
	P("ms16.spa_qos=%d rp=%d", (int)q, rp);
	PI("ms16.spa_destroy", posix_spawnattr_destroy(&pa));

	PI("ms16.fmt_create", pthread_create_from_mach_thread(&t, NULL, noop_thread, NULL));
	PI("ms16.fmt_join", pthread_join(t, NULL));
	rc = pthread_equal(pthread_self(), pthread_self());
	PI("ms16.equal_self", rc);
	PI("ms16.equal_main", pthread_equal(pthread_self(), pthread_main_thread_np()));
	pthread_yield_np();
	P("ms16.yield=1");
}

static void
run_all(void)
{
	run("at16", at16_case);
	run("mx16", mx16_case);
	run("cd16", cd16_case);
	run("rw16", rw16_case);
	run("ok16", ok16_case);
	run("cl16", cl16_case);
	run("qo16", qo16_case);
	run("sm16", sm16_case);
	run("fx16", fx16_case);
	run("cn16", cn16_case);
	run("sk16", sk16_case);
	run("nm16", nm16_case);
	run("ms16", ms16_case);
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C328-SURVEY golden=missing %s", golden_path);
		P("C328-FAIL");
		return 1;
	}
	rewind(got);
	while (1) {
		char *gr = fgets(g, sizeof g, gold);
		char *or = fgets(o, sizeof o, got);

		if (gr == NULL && or == NULL)
			break;
		n++;
		if (gr == NULL || or == NULL || strcmp(g, o) != 0) {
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
	P("C328-SURVEY lines=%d diffs=%d", n, diffs);
	P("C328-%s", diffs == 0 ? "PASS" : "FAIL");
	return diffs != 0;
}

int
main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc > 2 && strcmp(argv[1], "--check") == 0) {
		FILE *tmp = tmpfile();
		int saved = dup(1);
		int bad;

		if (tmp == NULL || saved < 0 || dup2(fileno(tmp), 1) < 0)
			return 2;
		run_all();
		fflush(stdout);
		dup2(saved, 1);
		close(saved);
		rewind(tmp);
		bad = compare(tmp, argv[2]);
		fclose(tmp);
		return bad ? 1 : 0;
	}
	run_all();
	return 0;
}

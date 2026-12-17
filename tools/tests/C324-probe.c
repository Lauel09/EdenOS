/*
 * C324: libsystem_pthread breadth 15 - the next differential layer after
 * C315: mutex owner-death and legacy mode, cond destroy-with-waiter and
 * relative NULL timeout, rwlock writer preference and deep recursion,
 * $NOCANCEL cancellation variants (cond wait/timedwait, sigwait), QoS
 * self/attr-create/role corners, stack introspection and custom-stack guard,
 * naming/sigmask corners (zombie names, pending-signal order), posix_spawn
 * signal attributes and fork+exec mask inheritance, the cancellation state
 * machine (pending at exit, self-cancel at return, async, sigwait, once),
 * key destructor chains that delete keys, cleanup ordering against TSD
 * destructors, and misc SPI (__pthread_self, encode presence, fork
 * concurrency, mach thread mapping).
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing
 * are printed. Every case runs in a forked child so a crash or deadlock in
 * one area cannot truncate the rest.
 *
 * Usage: C324-probe                 print all checks
 *        C324-probe --check GOLDEN  compare with the host golden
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

static const char *self_path;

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

/* ---- mutex owner death, policies, legacy mode 10 ---------------------- */

static void *
mx10_lock_exit(void *a)
{
	pthread_mutex_lock((pthread_mutex_t *)a);
	return NULL;
}

static void *
mx10_lock_hold(void *a)
{
	pthread_mutex_lock((pthread_mutex_t *)a);
	hs_set(1);
	hs_wait(2);
	pthread_mutex_unlock((pthread_mutex_t *)a);
	return NULL;
}

static void
mx10_case(void)
{
	pthread_mutex_t m;
	pthread_mutexattr_t a;
	pthread_t t;
	int rc, i, got;
	static const int pol[] = { 0, 1, 2, 3, 4, 99 };

	hs_v = 0;
	PI("mx10.n_init", pthread_mutex_init(&m, NULL));
	PI("mx10.n_create", pthread_create(&t, NULL, mx10_lock_exit, &m));
	PI("mx10.n_join", pthread_join(t, NULL));
	PI("mx10.n_try", pthread_mutex_trylock(&m));
	PI("mx10.n_unlock", pthread_mutex_unlock(&m));
	PI("mx10.n_try2", pthread_mutex_trylock(&m));
	PI("mx10.n_unlock2", pthread_mutex_unlock(&m));
	PI("mx10.n_destroy", pthread_mutex_destroy(&m));

	PI("mx10.e_attr", pthread_mutexattr_init(&a));
	PI("mx10.e_settype", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK));
	PI("mx10.e_init", pthread_mutex_init(&m, &a));
	PI("mx10.e_attrdestroy", pthread_mutexattr_destroy(&a));
	PI("mx10.e_create", pthread_create(&t, NULL, mx10_lock_exit, &m));
	PI("mx10.e_join", pthread_join(t, NULL));
	PI("mx10.e_try", pthread_mutex_trylock(&m));
	PI("mx10.e_unlock", pthread_mutex_unlock(&m));
	rc = pthread_mutex_trylock(&m);
	PI("mx10.e_try2", rc);
	if (rc == 0)
		pthread_mutex_unlock(&m);
	PI("mx10.e_destroy", pthread_mutex_destroy(&m));

	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	PI("mx10.r_init", pthread_mutex_init(&m, &a));
	pthread_mutexattr_destroy(&a);
	PI("mx10.r_create", pthread_create(&t, NULL, mx10_lock_hold, &m));
	hs_wait(1);
	PI("mx10.r_try_main", pthread_mutex_trylock(&m));
	hs_set(2);
	PI("mx10.r_join", pthread_join(t, NULL));
	PI("mx10.r_destroy", pthread_mutex_destroy(&m));

	PI("mx10.pol_attr", pthread_mutexattr_init(&a));
	for (i = 0; i < (int)(sizeof pol / sizeof pol[0]); i++) {
		int sr, gr;

		got = -2;
		sr = pthread_mutexattr_setpolicy_np(&a, pol[i]);
		gr = pthread_mutexattr_getpolicy_np(&a, &got);
		P("mx10.pol.%d.set=%d get=%d val=%d", pol[i], sr, gr, got);
	}
	PI("mx10.pol_attrdestroy", pthread_mutexattr_destroy(&a));

	pthread_mutexattr_init(&a);
	PI("mx10.pr_set_inherit", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT));
	got = -1;
	PI("mx10.pr_get_inherit", pthread_mutexattr_getprotocol(&a, &got));
	PI("mx10.pr_val_inherit", got);
	PI("mx10.pr_init", pthread_mutex_init(&m, &a));
	{
		int ceil = -1;

		PI("mx10.pr_getceil", pthread_mutex_getprioceiling(&m, &ceil));
		PI("mx10.pr_ceil", ceil);
	}
	PI("mx10.pr_destroy", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&a);

	_pthread_mutex_enable_legacy_mode();
	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK);
	PI("mx10.l_init", pthread_mutex_init(&m, &a));
	pthread_mutexattr_destroy(&a);
	PI("mx10.l_lock", pthread_mutex_lock(&m));
	PI("mx10.l_relock", pthread_mutex_lock(&m));
	PI("mx10.l_unlock", pthread_mutex_unlock(&m));
	PI("mx10.l_unlock2", pthread_mutex_unlock(&m));
	hs_v = 0;
	PI("mx10.l_create", pthread_create(&t, NULL, mx10_lock_hold, &m));
	hs_wait(1);
	PI("mx10.l_nonowner_unlock", pthread_mutex_unlock(&m));
	hs_set(2);
	PI("mx10.l_join", pthread_join(t, NULL));
	PI("mx10.l_destroy", pthread_mutex_destroy(&m));
}

/* ---- cond edges 10 --------------------------------------------------- */

static pthread_cond_t cd10_c;
static pthread_cond_t cd10_c2;
static pthread_mutex_t cd10_m;
static volatile int cd10_stage;

static void *
cd10_waiter(void *a)
{
	(void)a;
	pthread_mutex_lock(&cd10_m);
	cd10_stage = 1;
	pthread_cond_wait(&cd10_c, &cd10_m);
	pthread_mutex_unlock(&cd10_m);
	return NULL;
}

static void *
cd10_waiter_relnull(void *a)
{
	int rc;

	(void)a;
	pthread_mutex_lock(&cd10_m);
	cd10_stage = 1;
	rc = pthread_cond_timedwait_relative_np(&cd10_c, &cd10_m, NULL);
	pthread_mutex_unlock(&cd10_m);
	return (void *)(long)rc;
}

static void *
cd10_waiter2(void *a)
{
	(void)a;
	pthread_mutex_lock(&cd10_m);
	cd10_stage = 1;
	pthread_cond_wait(&cd10_c2, &cd10_m);
	pthread_mutex_unlock(&cd10_m);
	return NULL;
}

static void
cd10_case(void)
{
	pthread_condattr_t ca;
	pthread_mutexattr_t ma;
	pthread_cond_t c;
	pthread_cond_t c2;
	pthread_mutex_t m;
	pthread_t t;
	int i, rc, gr, got;
	static const int psv[] = { 0, 1, 2, 99, -1 };

	pthread_condattr_init(&ca);
	for (i = 0; i < (int)(sizeof psv / sizeof psv[0]); i++) {
		got = -2;
		rc = pthread_condattr_setpshared(&ca, psv[i]);
		gr = pthread_condattr_getpshared(&ca, &got);
		P("cd10.ps.%d.set=%d get=%d val=%d", psv[i], rc, gr, got);
	}
	pthread_condattr_destroy(&ca);

	pthread_cond_init(&c, NULL);
	pthread_mutex_init(&m, NULL);
	cd10_stage = 0;
	pthread_create(&t, NULL, cd10_waiter, NULL);
	spin_stage(&cd10_stage, 1);
	PI("cd10.d_destroy_busy", pthread_cond_destroy(&c));
	PI("cd10.d_signal", pthread_cond_signal(&c));
	PI("cd10.d_join", pthread_join(t, NULL));
	PI("cd10.d_destroy", pthread_cond_destroy(&c));
	pthread_mutex_destroy(&m);

	pthread_cond_init(&c, NULL);
	pthread_mutex_init(&m, NULL);
	cd10_stage = 0;
	pthread_create(&t, NULL, cd10_waiter_relnull, NULL);
	spin_stage(&cd10_stage, 1);
	usleep(20000);
	PI("cd10.rn_signal", pthread_cond_signal(&c));
	{
		void *res = NULL;

		PI("cd10.rn_join", pthread_join(t, &res));
		PI("cd10.rn_rc", (int)(long)res);
	}
	pthread_cond_destroy(&c);
	pthread_mutex_destroy(&m);

	pthread_cond_init(&c, NULL);
	pthread_cond_init(&c2, NULL);
	pthread_mutex_init(&m, NULL);
	cd10_stage = 0;
	pthread_create(&t, NULL, cd10_waiter2, NULL);
	spin_stage(&cd10_stage, 1);
	PI("cd10.st_signal_other", pthread_cond_signal_thread_np(&c, t));
	PI("cd10.st_still_waiting", cd10_stage);
	PI("cd10.st_broadcast", pthread_cond_broadcast(&c2));
	PI("cd10.st_join", pthread_join(t, NULL));
	pthread_cond_destroy(&c);
	pthread_cond_destroy(&c2);
	pthread_mutex_destroy(&m);

	pthread_mutexattr_init(&ma);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
	pthread_cond_init(&c, NULL);
	pthread_mutex_init(&m, &ma);
	pthread_mutexattr_destroy(&ma);
	cd10_stage = 0;
	pthread_create(&t, NULL, cd10_waiter, NULL);
	spin_stage(&cd10_stage, 1);
	PI("cd10.ec_signal", pthread_cond_signal(&c));
	PI("cd10.ec_join", pthread_join(t, NULL));
	PI("cd10.ec_destroy", pthread_cond_destroy(&c));
	PI("cd10.ec_mdestroy", pthread_mutex_destroy(&m));
}

/* ---- rwlock writer preference, pshared, recursion 10 ----------------- */

static pthread_rwlock_t rw10_l;

static void *
rw10_reader(void *a)
{
	(void)a;
	pthread_rwlock_rdlock(&rw10_l);
	hs_set(1);
	hs_wait(2);
	pthread_rwlock_unlock(&rw10_l);
	return NULL;
}

static void *
rw10_writer(void *a)
{
	(void)a;
	hs_set(3);
	pthread_rwlock_wrlock(&rw10_l);
	hs_set(4);
	pthread_rwlock_unlock(&rw10_l);
	return NULL;
}

static void
rw10_case(void)
{
	pthread_rwlockattr_t ra;
	int i, rc, gr, got, ok;
	static const int psv[] = { 0, 1, 2, 99, -1 };

	pthread_rwlockattr_init(&ra);
	for (i = 0; i < (int)(sizeof psv / sizeof psv[0]); i++) {
		got = -2;
		rc = pthread_rwlockattr_setpshared(&ra, psv[i]);
		gr = pthread_rwlockattr_getpshared(&ra, &got);
		P("rw10.ps.%d.set=%d get=%d val=%d", psv[i], rc, gr, got);
	}
	pthread_rwlockattr_destroy(&ra);

	hs_v = 0;
	{
		int *sh = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_SHARED, -1, 0);
		pid_t c;
		int st = 0;

		memset(sh, 0, 4096);
		fflush(stdout);
		c = fork();
		if (c == 0) {
			pthread_t tr, tw;

			alarm(2);
			pthread_rwlock_init(&rw10_l, NULL);
			pthread_create(&tr, NULL, rw10_reader, NULL);
			hs_wait(1);
			pthread_create(&tw, NULL, rw10_writer, NULL);
			hs_wait(3);
			usleep(50000);
			sh[0] = pthread_rwlock_destroy(&rw10_l);
			_exit(0);
		}
		waitpid(c, &st, 0);
		P("rw10.b_destroy_blocked=%d status=%d", sh[0],
		    WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
		munmap(sh, 4096);
	}

	PI("rw10.r_init", pthread_rwlock_init(&rw10_l, NULL));
	ok = 0;
	for (i = 0; i < 100; i++)
		ok += pthread_rwlock_rdlock(&rw10_l) == 0;
	PI("rw10.r_locked", ok);
	ok = 0;
	for (i = 0; i < 100; i++)
		ok += pthread_rwlock_unlock(&rw10_l) == 0;
	PI("rw10.r_unlocked", ok);
	PI("rw10.r_trywrite", pthread_rwlock_trywrlock(&rw10_l));
	PI("rw10.r_unlock", pthread_rwlock_unlock(&rw10_l));
	PI("rw10.r_destroy", pthread_rwlock_destroy(&rw10_l));
}

/* ---- $NOCANCEL variants 10 ------------------------------------------- */

static pthread_cond_t nx10_c;
static pthread_mutex_t nx10_m;
static sigset_t nx10_set;
static volatile int nx10_stage;
static int nx10_clean, nx10_rc, nx10_sig;
static int (*nx10_cw)(pthread_cond_t *, pthread_mutex_t *);
static int (*nx10_ctw)(pthread_cond_t *, pthread_mutex_t *,
    const struct timespec *);
static int (*nx10_sw)(const sigset_t *, int *);

static void
nx10_cleanfn(void *a)
{
	(void)a;
	nx10_clean++;
}

static void *
nx10_victim(void *a)
{
	int which = *(int *)a;

	pthread_mutex_lock(&nx10_m);
	nx10_stage = 1;
	pthread_cleanup_push(nx10_cleanfn, NULL);
	switch (which) {
	case 0:
		nx10_rc = pthread_cond_wait(&nx10_c, &nx10_m);
		break;
	case 1:
		nx10_rc = nx10_cw(&nx10_c, &nx10_m);
		break;
	case 2: {
		struct timespec ts;

		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_nsec += 100000000;
		if (ts.tv_nsec >= 1000000000) {
			ts.tv_sec++;
			ts.tv_nsec -= 1000000000;
		}
		nx10_rc = nx10_ctw(&nx10_c, &nx10_m, &ts);
		break;
	}
	case 3:
		pthread_sigmask(SIG_BLOCK, &nx10_set, NULL);
		nx10_rc = nx10_sw(&nx10_set, &nx10_sig);
		break;
	}
	pthread_cleanup_pop(0);
	pthread_mutex_unlock(&nx10_m);
	return NULL;
}

static void
nx10_case(void)
{
	int i;
	pthread_t t;

	nx10_cw = (int (*)(pthread_cond_t *, pthread_mutex_t *))
	    dlsym(RTLD_DEFAULT, "pthread_cond_wait$NOCANCEL");
	nx10_ctw = (int (*)(pthread_cond_t *, pthread_mutex_t *,
	    const struct timespec *))dlsym(RTLD_DEFAULT,
	    "pthread_cond_timedwait$NOCANCEL");
	nx10_sw = (int (*)(const sigset_t *, int *))dlsym(RTLD_DEFAULT,
	    "sigwait$NOCANCEL");
	PI("nx10.has_cw", nx10_cw != NULL);
	PI("nx10.has_ctw", nx10_ctw != NULL);
	PI("nx10.has_sw", nx10_sw != NULL);
	sigemptyset(&nx10_set);
	sigaddset(&nx10_set, SIGUSR1);
	for (i = 0; i < 4; i++) {
		void *res = NULL;

		pthread_cond_init(&nx10_c, NULL);
		pthread_mutex_init(&nx10_m, NULL);
		nx10_stage = 0;
		nx10_clean = 0;
		nx10_rc = -1;
		nx10_sig = -1;
		if (i == 3)
			pthread_sigmask(SIG_BLOCK, &nx10_set, NULL);
		pthread_create(&t, NULL, nx10_victim, &i);
		spin_stage(&nx10_stage, 1);
		usleep(20000);
		pthread_cancel(t);
		usleep(20000);
		if (i == 3)
			pthread_kill(t, SIGUSR1);
		else if (i != 2)
			pthread_cond_signal(&nx10_c);
		pthread_join(t, &res);
		P("nx10.%d.canceled=%d rc=%d clean=%d sig=%d", i,
		    res == PTHREAD_CANCELED, nx10_rc, nx10_clean, nx10_sig);
		if (i == 3) {
			sigset_t pend;
			int s;

			sigpending(&pend);
			if (sigismember(&pend, SIGUSR1))
				sigwait(&nx10_set, &s);
			pthread_sigmask(SIG_UNBLOCK, &nx10_set, NULL);
		}
		pthread_mutex_destroy(&nx10_m);
		pthread_cond_destroy(&nx10_c);
	}
}

/* ---- QoS self, attr create, role 10 ---------------------------------- */

static void *
qo10_worker(void *a)
{
	qos_class_t c;
	int rp, rc;

	(void)a;
	c = (qos_class_t)-1;
	rp = -99;
	rc = pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
	PI("qo10.w_set_util", rc);
	PI("qo10.w_get_util", pthread_get_qos_class_np(pthread_self(), &c, &rp));
	P("qo10.w_class_util=%d rp_util=%d", c, rp);
	c = (qos_class_t)-1;
	rp = -99;
	rc = pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, -5);
	PI("qo10.w_set_bg", rc);
	PI("qo10.w_get_bg", pthread_get_qos_class_np(pthread_self(), &c, &rp));
	P("qo10.w_class_bg=%d rp_bg=%d", c, rp);
	PI("qo10.w_self_eq", qos_class_self() == c);
	c = (qos_class_t)-1;
	rp = -99;
	rc = pthread_set_qos_class_self_np((qos_class_t)99, 0);
	PI("qo10.w_set_bad", rc);
	PI("qo10.w_get_bad", pthread_get_qos_class_np(pthread_self(), &c, &rp));
	P("qo10.w_class_bad=%d rp_bad=%d", c, rp);
	return NULL;
}

static void
qo10_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	qos_class_t c;
	int rp;

	pthread_attr_init(&a);
	PI("qo10.a_set_ui", pthread_attr_set_qos_class_np(&a,
	    QOS_CLASS_USER_INITIATED, 0));
	PI("qo10.a_create", pthread_create(&t, &a, noop_thread, NULL));
	pthread_attr_destroy(&a);
	c = (qos_class_t)-1;
	rp = -99;
	PI("qo10.a_get_thread", pthread_get_qos_class_np(t, &c, &rp));
	P("qo10.a_thread_class=%d rp=%d", c, rp);
	PI("qo10.a_join", pthread_join(t, NULL));

	PI("qo10.w_create", pthread_create(&t, NULL, qo10_worker, NULL));
	PI("qo10.w_join", pthread_join(t, NULL));

	PI("qo10.main_fixed", pthread_set_fixedpriority_self());
	PI("qo10.main_timeshare", pthread_set_timeshare_self());
	PI("qo10.main_amx", pthread_prefer_alternate_amx_self());
	PI("qo10.main_cluster", pthread_prefer_alternate_cluster_self());
}

/* ---- stack introspection and edges 10 -------------------------------- */

static void *
sk10_worker(void *a)
{
	int x;
	void *addr = pthread_get_stackaddr_np(pthread_self());
	size_t sz = pthread_get_stacksize_np(pthread_self());

	(void)a;
	P("sk10.w_addr_nonnull=%d size_pos=%d contains=%d", addr != NULL,
	    sz > 0, pthread_current_stack_contains_np(&x, sizeof x));
	return NULL;
}

static void
sk10_case(void)
{
	int local;
	void *addr = pthread_get_stackaddr_np(pthread_self());
	size_t sz = pthread_get_stacksize_np(pthread_self());
	struct rlimit rl;
	pthread_attr_t a;
	pthread_t t;
	void *stk;

	getrlimit(RLIMIT_STACK, &rl);
	P("sk10.main_addr_nonnull=%d size_pos=%d", addr != NULL, sz > 0);
	P("sk10.main_contains_self=%d",
	    pthread_current_stack_contains_np(&local, sizeof local));
	P("sk10.main_le_rlimit=%d", rl.rlim_cur == RLIM_INFINITY ||
	    sz <= (size_t)rl.rlim_cur);
	P("sk10.main_span=%d", (char *)addr - sz <= (char *)&local &&
	    (char *)&local < (char *)addr);
	{
		void *h = malloc(64);

		P("sk10.main_not_heap=%d", !pthread_current_stack_contains_np(h, 1));
		free(h);
	}
	PI("sk10.w_create", pthread_create(&t, NULL, sk10_worker, NULL));
	PI("sk10.w_join", pthread_join(t, NULL));

	pthread_attr_init(&a);
	PI("sk10.min_set", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	PI("sk10.min_create", pthread_create(&t, &a, noop_thread, NULL));
	P("sk10.min_size_ge=%d", pthread_get_stacksize_np(t) >= PTHREAD_STACK_MIN);
	PI("sk10.min_join", pthread_join(t, NULL));
	pthread_attr_destroy(&a);

	stk = mmap(NULL, 8 * 16384, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	PI("sk10.cs_mmap", stk != MAP_FAILED);
	pthread_attr_init(&a);
	PI("sk10.cs_setstack", pthread_attr_setstack(&a, stk, 8 * 16384));
	PI("sk10.cs_setguard", pthread_attr_setguardsize(&a, 16384));
	PI("sk10.cs_create", pthread_create(&t, &a, noop_thread, NULL));
	P("sk10.cs_top=%d", pthread_get_stackaddr_np(t) ==
	    (char *)stk + 8 * 16384);
	PI("sk10.cs_size", pthread_get_stacksize_np(t));
	PI("sk10.cs_join", pthread_join(t, NULL));
	pthread_attr_destroy(&a);
	munmap(stk, 8 * 16384);

	PI("sk10.z_create", pthread_create(&t, NULL, noop_thread, NULL));
	usleep(20000);
	P("sk10.z_addr_nonnull=%d size_pos=%d", pthread_get_stackaddr_np(t) != NULL,
	    pthread_get_stacksize_np(t) > 0);
	PI("sk10.z_join", pthread_join(t, NULL));
}

/* ---- naming and sigmask corners 10 ----------------------------------- */

static volatile int nm10_stage;
static volatile int nm10_busy;

static void *
nm10_zombie(void *a)
{
	(void)a;
	nm10_stage = 1;
	return NULL;
}

static void *
nm10_spinner(void *a)
{
	(void)a;
	while (!nm10_busy)
		sched_yield();
	return NULL;
}

static void
nm10_case(void)
{
	pthread_t t, d;
	pthread_attr_t a;
	char buf[80];
	sigset_t set, cur;
	int sig;

	pthread_create(&t, NULL, nm10_zombie, NULL);
	spin_stage(&nm10_stage, 1);
	PI("nm10.z_setname", pthread_setname_np("zombie"));
	PI("nm10.z_getname_rc", pthread_getname_np(t, buf, sizeof buf));
	P("nm10.z_name=%s", buf);
	PI("nm10.z_join", pthread_join(t, NULL));

	PI("nm10.n_set", pthread_setname_np("abc"));
	memset(buf, 0, sizeof buf);
	PI("nm10.n_get4", pthread_getname_np(pthread_self(), buf, 4));
	P("nm10.n_got4=%s", buf);
	memset(buf, 0, sizeof buf);
	PI("nm10.n_get3", pthread_getname_np(pthread_self(), buf, 3));
	P("nm10.n_got3=%s", buf);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	PI("nm10.sm_block", pthread_sigmask(SIG_BLOCK, &set, NULL));
	PI("nm10.sm_query", pthread_sigmask(SIG_BLOCK, NULL, &cur));
	PI("nm10.sm_query_has", sigismember(&cur, SIGUSR1));
	errno = 0;
	PI("nm10.sm_badhow", pthread_sigmask(99, NULL, NULL));
	PI("nm10.sm_badhow_errno", errno);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	sigaddset(&set, SIGUSR2);
	pthread_sigmask(SIG_BLOCK, &set, NULL);
	raise(SIGUSR1);
	raise(SIGUSR2);
	sig = -1;
	PI("nm10.po_wait1", sigwait(&set, &sig));
	PI("nm10.po_sig1", sig);
	sig = -1;
	PI("nm10.po_wait2", sigwait(&set, &sig));
	PI("nm10.po_sig2", sig);

	sigemptyset(&set);
	sigaddset(&set, SIGKILL);
	sigaddset(&set, SIGUSR1);
	raise(SIGUSR1);
	sig = -1;
	PI("nm10.k_wait", sigwait(&set, &sig));
	PI("nm10.k_sig", sig);
	pthread_sigmask(SIG_UNBLOCK, &set, NULL);

	nm10_busy = 0;
	pthread_attr_init(&a);
	pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
	PI("nm10.d_create", pthread_create(&d, &a, nm10_spinner, NULL));
	pthread_attr_destroy(&a);
	PI("nm10.d_kill0", pthread_kill(d, 0));
	nm10_busy = 1;
	usleep(20000);
}

/* ---- posix_spawn signal attrs, fork+exec mask 10 --------------------- */

static int
fx10_spawn(const char *mode, int flags, const sigset_t *mask,
    const sigset_t *def, int *status)
{
	posix_spawnattr_t a;
	pid_t p;
	char *argv[4];
	int rc;

	posix_spawnattr_init(&a);
	if (flags >= 0) {
		posix_spawnattr_setflags(&a, (short)flags);
		if (mask != NULL)
			posix_spawnattr_setsigmask(&a, mask);
		if (def != NULL)
			posix_spawnattr_setsigdefault(&a, def);
	}
	argv[0] = (char *)self_path;
	argv[1] = "--child-mode";
	argv[2] = (char *)mode;
	argv[3] = NULL;
	rc = posix_spawn(&p, self_path, NULL, &a, argv, environ);
	posix_spawnattr_destroy(&a);
	*status = -1;
	if (rc == 0)
		waitpid(p, status, 0);
	return rc;
}

static void
fx10_report(const char *id, int status)
{
	if (status < 0)
		P("%s=none", id);
	else if (WIFSIGNALED(status))
		P("%s=%d", id, 128 + WTERMSIG(status));
	else
		P("%s=%d", id, WEXITSTATUS(status));
}

static void
fx10_case(void)
{
	sigset_t set, dset;
	int status;
	pid_t c;

	PI("fx10.sp_none_rc", fx10_spawn("mask", -1, NULL, NULL, &status));
	fx10_report("fx10.sp_none", status);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	PI("fx10.sp_mask_rc", fx10_spawn("mask", POSIX_SPAWN_SETSIGMASK, &set,
	    NULL, &status));
	fx10_report("fx10.sp_mask", status);

	signal(SIGUSR1, SIG_IGN);
	PI("fx10.sp_ign_rc", fx10_spawn("raise", -1, NULL, NULL, &status));
	fx10_report("fx10.sp_ign", status);
	sigemptyset(&dset);
	sigaddset(&dset, SIGUSR1);
	PI("fx10.sp_def_rc", fx10_spawn("raise", POSIX_SPAWN_SETSIGDEF, NULL,
	    &dset, &status));
	fx10_report("fx10.sp_def", status);
	signal(SIGUSR1, SIG_DFL);

	fflush(stdout);
	c = fork();
	if (c == 0) {
		sigset_t s;

		sigemptyset(&s);
		sigaddset(&s, SIGUSR1);
		sigprocmask(SIG_BLOCK, &s, NULL);
		execl(self_path, self_path, "--child-mode", "mask", NULL);
		_exit(99);
	}
	waitpid(c, &status, 0);
	fx10_report("fx10.fexec", status);
}

/* ---- cancellation state machine 10 ---------------------------------- */

static volatile int cn10_stage;
static int cn10_inside, cn10_after_once, cn10_after_tc;
static pthread_once_t cn10_once = PTHREAD_ONCE_INIT;
static int cn10_sig, cn10_clean;

static void *
cn10_exit_pending(void *a)
{
	(void)a;
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL);
	hs_set(1);
	hs_wait(2);
	pthread_exit((void *)0x1234);
	return NULL;
}

static void *
cn10_selfcancel(void *a)
{
	(void)a;
	pthread_cancel(pthread_self());
	return (void *)0x5678;
}

static void
cn10_cleanfn(void *a)
{
	(void)a;
	cn10_clean++;
}

static void *
cn10_async(void *a)
{
	int old;

	(void)a;
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &old);
	pthread_cleanup_push(cn10_cleanfn, NULL);
	pthread_cancel(pthread_self());
	cn10_after_tc = 1;
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn10_sigwait_victim(void *a)
{
	sigset_t s;
	int sig = -1;

	(void)a;
	sigemptyset(&s);
	sigaddset(&s, SIGUSR1);
	pthread_sigmask(SIG_BLOCK, &s, NULL);
	cn10_stage = 1;
	pthread_cleanup_push(cn10_cleanfn, NULL);
	sigwait(&s, &sig);
	pthread_cleanup_pop(0);
	cn10_sig = sig;
	return NULL;
}

static volatile int cn10_once_release;

static void
cn10_once_fn(void)
{
	cn10_inside = 1;
	while (!cn10_once_release)
		sched_yield();
}

static void *
cn10_once_victim(void *a)
{
	(void)a;
	pthread_once(&cn10_once, cn10_once_fn);
	cn10_after_once = 1;
	pthread_testcancel();
	cn10_after_tc = 1;
	return NULL;
}

static void
cn10_case(void)
{
	pthread_t t;
	void *res;
	int old;
	sigset_t s;

	hs_v = 0;
	PI("cn10.ep_create", pthread_create(&t, NULL, cn10_exit_pending, NULL));
	hs_wait(1);
	PI("cn10.ep_cancel", pthread_cancel(t));
	hs_set(2);
	PI("cn10.ep_join", pthread_join(t, &res));
	P("cn10.ep_res1234=%d res_canceled=%d", res == (void *)0x1234,
	    res == PTHREAD_CANCELED);

	PI("cn10.sc_create", pthread_create(&t, NULL, cn10_selfcancel, NULL));
	PI("cn10.sc_join", pthread_join(t, &res));
	P("cn10.sc_res5678=%d res_canceled=%d", res == (void *)0x5678,
	    res == PTHREAD_CANCELED);

	cn10_clean = 0;
	cn10_after_tc = 0;
	PI("cn10.as_create", pthread_create(&t, NULL, cn10_async, NULL));
	PI("cn10.as_join", pthread_join(t, &res));
	P("cn10.as_canceled=%d clean=%d reached=%d", res == PTHREAD_CANCELED,
	    cn10_clean, cn10_after_tc);

	sigemptyset(&s);
	sigaddset(&s, SIGUSR1);
	pthread_sigmask(SIG_BLOCK, &s, NULL);
	cn10_clean = 0;
	cn10_sig = -1;
	cn10_stage = 0;
	PI("cn10.sw_create", pthread_create(&t, NULL, cn10_sigwait_victim, NULL));
	spin_stage(&cn10_stage, 1);
	PI("cn10.sw_cancel", pthread_cancel(t));
	usleep(20000);
	PI("cn10.sw_kill", pthread_kill(t, SIGUSR1));
	PI("cn10.sw_join", pthread_join(t, &res));
	P("cn10.sw_canceled=%d sig=%d clean=%d", res == PTHREAD_CANCELED,
	    cn10_sig, cn10_clean);
	{
		sigset_t pend;
		int x;

		sigpending(&pend);
		if (sigismember(&pend, SIGUSR1))
			sigwait(&s, &x);
	}
	pthread_sigmask(SIG_UNBLOCK, &s, NULL);

	hs_v = 0;
	cn10_inside = cn10_after_once = cn10_after_tc = 0;
	cn10_once_release = 0;
	PI("cn10.on_create", pthread_create(&t, NULL, cn10_once_victim, NULL));
	while (!cn10_inside)
		sched_yield();
	PI("cn10.on_cancel", pthread_cancel(t));
	cn10_once_release = 1;
	PI("cn10.on_join", pthread_join(t, &res));
	P("cn10.on_canceled=%d after_once=%d after_tc=%d",
	    res == PTHREAD_CANCELED, cn10_after_once, cn10_after_tc);

	PI("cn10.cs_dis", pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old));
	PI("cn10.cs_dis_old", old);
	PI("cn10.cs_en", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old));
	PI("cn10.cs_en_old", old);
}

/* ---- detach matrix 10 ------------------------------------------------ */

static void *
dt10_sleeper(void *a)
{
	(void)a;
	hs_wait(1);
	return NULL;
}

static void
dt10_case(void)
{
	pthread_t t;

	hs_v = 0;
	PI("dt10.create", pthread_create(&t, NULL, dt10_sleeper, NULL));
	PI("dt10.detach", pthread_detach(t));
	PI("dt10.detach2", pthread_detach(t));
	hs_set(1);
	usleep(20000);

	PI("dt10.detach_self", pthread_detach(pthread_self()));

	PI("dt10.z_create", pthread_create(&t, NULL, noop_thread, NULL));
	usleep(20000);
	PI("dt10.z_detach", pthread_detach(t));

	hs_v = 0;
	PI("dt10.j_create", pthread_create(&t, NULL, dt10_sleeper, NULL));
	PI("dt10.j_detach", pthread_detach(t));
	PI("dt10.j_join", pthread_join(t, NULL));
	hs_set(1);
	usleep(20000);

	PI("dt10.k_create", pthread_create(&t, NULL, noop_thread, NULL));
	PI("dt10.k_join", pthread_join(t, NULL));
	PI("dt10.k_detach_after_join", pthread_detach(t));
}

/* ---- key destructor chains 10 --------------------------------------- */

static pthread_key_t ok10_k;
static int ok10_iters;

static void
ok10_selfdel(void *v)
{
	(void)v;
	ok10_iters++;
	pthread_key_delete(ok10_k);
}

static pthread_key_t ok10_a, ok10_b;
static int ok10_order[4], ok10_n;

static void
ok10_da(void *v)
{
	(void)v;
	ok10_order[ok10_n++] = 1;
}

static void
ok10_db(void *v)
{
	(void)v;
	ok10_order[ok10_n++] = 2;
}

static void *
ok10_worker(void *a)
{
	int which = *(int *)a;

	if (which == 0) {
		pthread_setspecific(ok10_k, (void *)1);
	} else {
		pthread_setspecific(ok10_a, (void *)1);
		pthread_setspecific(ok10_b, (void *)1);
	}
	return NULL;
}

static void
ok10_case(void)
{
	pthread_t t;
	int which, i;

	ok10_iters = 0;
	PI("ok10.sd_key", pthread_key_create(&ok10_k, ok10_selfdel));
	which = 0;
	PI("ok10.sd_create", pthread_create(&t, NULL, ok10_worker, &which));
	PI("ok10.sd_join", pthread_join(t, NULL));
	PI("ok10.sd_iters", ok10_iters);

	ok10_n = 0;
	PI("ok10.oa_key", pthread_key_create(&ok10_a, ok10_da));
	PI("ok10.ob_key", pthread_key_create(&ok10_b, ok10_db));
	which = 1;
	PI("ok10.ord_create", pthread_create(&t, NULL, ok10_worker, &which));
	PI("ok10.ord_join", pthread_join(t, NULL));
	PI("ok10.ord_n", ok10_n);
	for (i = 0; i < ok10_n && i < 4; i++)
		PI("ok10.ord_v", ok10_order[i]);

	fflush(stdout);
	{
		pid_t c = fork();

		if (c == 0) {
			void *v;

			alarm(2);
			v = pthread_getspecific((pthread_key_t)100000);
			P("ok10.gs_invalid_null=%d", v == NULL);
			_exit(0);
		}
		int st = 0;

		waitpid(c, &st, 0);
		if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
			P("ok10.gs_status=%d", WIFSIGNALED(st) ?
			    128 + WTERMSIG(st) : WEXITSTATUS(st));
	}
}

/* ---- cleanup ordering and re-entry 10 -------------------------------- */

static pthread_key_t cl10_k;
static int cl10_seq[8], cl10_n;

static void
cl10_dtor(void *v)
{
	(void)v;
	cl10_seq[cl10_n++] = 7;
}

static void
cl10_h3(void *v)
{
	(void)v;
	cl10_seq[cl10_n++] = 3;
}

static void
cl10_h5(void *v)
{
	(void)v;
	cl10_seq[cl10_n++] = 5;
	pthread_exit(NULL);
}

static void
cl10_h1(void *v)
{
	(void)v;
	cl10_seq[cl10_n++] = 1;
}

static void *
cl10_exit_order(void *a)
{
	(void)a;
	pthread_key_create(&cl10_k, cl10_dtor);
	pthread_setspecific(cl10_k, (void *)1);
	pthread_cleanup_push(cl10_h3, NULL);
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cl10_exit_in_handler(void *a)
{
	(void)a;
	pthread_cleanup_push(cl10_h1, NULL);
	pthread_cleanup_push(cl10_h5, NULL);
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	return NULL;
}

static int cl10_after;

static void *
cl10_pop_pending(void *a)
{
	int old;

	(void)a;
	pthread_cleanup_push(cl10_h1, NULL);
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
	pthread_cancel(pthread_self());
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old);
	pthread_cleanup_pop(0);
	pthread_testcancel();
	cl10_after = 1;
	return NULL;
}

static void
cl10_case(void)
{
	pthread_t t;
	void *res;
	int i;

	cl10_n = 0;
	PI("cl10.eo_create", pthread_create(&t, NULL, cl10_exit_order, NULL));
	PI("cl10.eo_join", pthread_join(t, &res));
	P("cl10.eo_resnull=%d", res == NULL);
	PI("cl10.eo_n", cl10_n);
	for (i = 0; i < cl10_n && i < 8; i++)
		PI("cl10.eo_v", cl10_seq[i]);

	cl10_after = 0;
	PI("cl10.pp_create", pthread_create(&t, NULL, cl10_pop_pending, NULL));
	PI("cl10.pp_join", pthread_join(t, &res));
	P("cl10.pp_canceled=%d after=%d", res == PTHREAD_CANCELED, cl10_after);

	cl10_n = 0;
	fflush(stdout);
	{
		pid_t c = fork();
		int st = 0;

		if (c == 0) {
			pthread_t ct;
			void *cres;

			alarm(6);
			if (pthread_create(&ct, NULL, cl10_exit_in_handler, NULL) != 0)
				_exit(2);
			pthread_join(ct, &cres);
			_exit(0);
		}
		waitpid(c, &st, 0);
		P("cl10.eh_crashed=%d", WIFSIGNALED(st) ? 1 : 0);
	}
}

/* ---- misc SPI 10 ---------------------------------------------------- */

static int ms10_conc_fork;

static void
ms10_case(void)
{
	pthread_t t;
	mach_port_t mt, ms;
	pid_t c;
	int fds[2];

	PI("ms10.main_threaded", pthread_is_threaded_np());
	PI("ms10.equal_self", pthread_equal(pthread_self(), pthread_self()));
	PI("ms10.equal_null", pthread_equal(pthread_self(), (pthread_t)0));
	PI("ms10.main_np", pthread_main_np());
	PI("ms10.main_thread_np", pthread_main_thread_np() == pthread_self());

	mt = pthread_mach_thread_np(pthread_self());
	ms = mach_thread_self();
	PI("ms10.mach_eq", mt == ms);
	mach_port_deallocate(mach_task_self(), ms);

	pthread_yield_np();
	PI("ms10.yield", 1);

	PI("ms10.t_create", pthread_create(&t, NULL, noop_thread, NULL));
	PI("ms10.t_threaded", pthread_is_threaded_np());
	PI("ms10.t_join", pthread_join(t, NULL));

	{
		struct sched_param sp;
		int pol = -1, rc;

		memset(&sp, 0, sizeof sp);
		PI("ms10.getschedparam", pthread_getschedparam(pthread_self(), &pol, &sp));
		P("ms10.main_policy=%d prio=%d", pol, sp.sched_priority);
		memset(&sp, 0, sizeof sp);
		sp.sched_priority = 20;
		rc = pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
		PI("ms10.setschedparam", rc);
		pol = -1;
		pthread_getschedparam(pthread_self(), &pol, &sp);
		P("ms10.after_policy=%d prio=%d", pol, sp.sched_priority);
	}

	ms10_conc_fork = -2;
	fflush(stdout);
	pipe(fds);
	c = fork();
	if (c == 0) {
		int v = pthread_getconcurrency();
		int it = pthread_is_threaded_np();

		write(fds[1], &v, sizeof v);
		write(fds[1], &it, sizeof it);
		_exit(0);
	}
	close(fds[1]);
	{
		int it = -2;

		read(fds[0], &ms10_conc_fork, sizeof ms10_conc_fork);
		read(fds[0], &it, sizeof it);
		PI("ms10.fork_conc", ms10_conc_fork);
		PI("ms10.fork_threaded", it);
	}
	close(fds[0]);
	waitpid(c, NULL, 0);
}

/* ---- driver --------------------------------------------------------- */

static void
run_all(void)
{
	run("mx10", mx10_case);
	run("cd10", cd10_case);
	run("rw10", rw10_case);
	run("nx10", nx10_case);
	run("qo10", qo10_case);
	run("sk10", sk10_case);
	run("nm10", nm10_case);
	run("fx10", fx10_case);
	run("cn10", cn10_case);
	run("dt10", dt10_case);
	run("ok10", ok10_case);
	run("cl10", cl10_case);
	run("ms10", ms10_case);
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C324-SURVEY golden=missing %s", golden_path);
		return 1;
	}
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
	fclose(gold);
	P("C324-SURVEY lines=%d diffs=%d", n, diffs);
	P("C324-%s", diffs == 0 ? "PASS" : "FAIL");
	return diffs != 0;
}

static int
child_mode(const char *mode)
{
	if (strcmp(mode, "mask") == 0) {
		sigset_t s;

		sigprocmask(SIG_SETMASK, NULL, &s);
		_exit(sigismember(&s, SIGUSR1) ? 10 : 20);
	}
	if (strcmp(mode, "raise") == 0) {
		raise(SIGUSR1);
		_exit(0);
	}
	_exit(3);
	return 3;
}

int
main(int argc, char **argv)
{
	self_path = argv[0];
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc > 2 && strcmp(argv[1], "--child-mode") == 0)
		return child_mode(argv[2]);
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

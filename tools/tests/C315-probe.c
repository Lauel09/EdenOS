/*
 * C315: libsystem_pthread breadth 14 - the next differential layer after
 * C310: attr create-time effects and QoS matrix, mutex static initializers,
 * prioceiling and process-shared handshakes, rwlock recursion and shared
 * readers, cond relative timeouts, EINTR, waiter destroy and process-shared
 * timeouts, key exhaustion and destructor chains, 1000-deep cleanup and
 * cleanup re-entry, QoS zombie/main/role corners, semaphore name and value
 * edges, spawn/exec from threads, atfork lock traces, the cancellation point
 * matrix with the $NOCANCEL variants, stack introspection and frame decode,
 * naming buffer sizes, sigwait variants, misc SPI (cpu number, exiting,
 * concurrency, cwd, mach thread) and dlsym tranche 9.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing
 * are printed. Every case runs in a forked child so a crash or deadlock in
 * one area cannot truncate the rest.
 *
 * Usage: C315-probe                 print all checks
 *        C315-probe --check GOLDEN  compare with the host golden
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
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern int pthread_cond_timedwait_monotonic_np(pthread_cond_t *,
    pthread_mutex_t *, const struct timespec *);
extern int pthread_self_is_exiting_np(void);
extern int pthread_create_suspended_np(pthread_t *, const pthread_attr_t *,
    void *(*)(void *), void *);
extern pthread_t pthread_main_thread_np(void);
extern int pthread_set_qos_class_np(pthread_t, qos_class_t, int);
extern int pthread_qos_max_parallelism(qos_class_t, unsigned long);
extern int pthread_time_constraint_max_parallelism(unsigned long);
extern int pthread_set_fixedpriority_self(void);
extern int pthread_set_timeshare_self(void);
extern int pthread_prefer_alternate_cluster_self(void);
extern int pthread_prefer_alternate_amx_self(void);
extern int pthread_current_stack_contains_np(const void *, size_t);
extern int pthread_chdir_np(const char *);
extern int pthread_fchdir_np(int);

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

static int
has(const char *s)
{
	return dlsym(RTLD_DEFAULT, s) != NULL;
}

static void *
noop_thread(void *a)
{
	(void)a;
	return NULL;
}

static void
spin_until(volatile int *p, int v)
{
	while (*p != v)
		sched_yield();
}

/* ---- attr create-time effects and QoS matrix 9 ------------------------ */

static void
at9_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct sched_param sp;
	static const qos_class_t cls[] = {
		QOS_CLASS_USER_INTERACTIVE, QOS_CLASS_USER_INITIATED,
		QOS_CLASS_DEFAULT, QOS_CLASS_UTILITY, QOS_CLASS_BACKGROUND,
		QOS_CLASS_UNSPECIFIED, (qos_class_t)4, (qos_class_t)99,
	};
	size_t sz = 0, i;
	void *sa = (void *)1;
	int v = 0, rc;

	PI("at9.init", pthread_attr_init(&a));
	PI("at9.init_again", pthread_attr_init(&a));
	PI("at9.setinherit_explicit",
	    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("at9.setpolicy_fifo", pthread_attr_setschedpolicy(&a, SCHED_FIFO));
	memset(&sp, 0, sizeof sp);
	sp.sched_priority = 47;
	PI("at9.setparam_47", pthread_attr_setschedparam(&a, &sp));
	rc = pthread_create(&t, &a, noop_thread, NULL);
	PI("at9.create_fifo47", rc);
	if (rc == 0) {
		struct sched_param gp;
		int pol = 0;

		memset(&gp, 0, sizeof gp);
		PI("at9.getschedparam", pthread_getschedparam(t, &pol, &gp));
		PI("at9.created_policy", pol);
		PI("at9.created_prio", gp.sched_priority);
		PI("at9.join", pthread_join(t, NULL));
	}
	pthread_attr_destroy(&a);
	PI("at9.init_fresh", pthread_attr_init(&a));
	PI("at9.setguardsize_max", pthread_attr_setguardsize(&a, SIZE_MAX));
	PI("at9.getguardsize_max", pthread_attr_getguardsize(&a, &sz));
	PI("at9.guardsize_max", (long long)sz);
	PI("at9.setstackaddr_null", pthread_attr_setstackaddr(&a, NULL));
	PI("at9.getstack_null", pthread_attr_getstack(&a, &sa, &sz));
	PI("at9.stack_null_isnull", sa == NULL);
	PI("at9.stack_null_size_pos", sz > 0);
	for (i = 0; i < sizeof cls / sizeof cls[0]; i++) {
		qos_class_t g = (qos_class_t)-1;
		int rp = -99;

		rc = pthread_attr_set_qos_class_np(&a, cls[i], 1);
		v = pthread_attr_get_qos_class_np(&a, &g, &rp);
		P("at9.qosp1.%d.set=%d get=%d class=%d rp=%d",
		    (int)cls[i], rc, v, (int)g, rp);
		g = (qos_class_t)-1;
		rp = -99;
		rc = pthread_attr_set_qos_class_np(&a, cls[i], -1);
		v = pthread_attr_get_qos_class_np(&a, &g, &rp);
		P("at9.qosm1.%d.set=%d get=%d class=%d rp=%d",
		    (int)cls[i], rc, v, (int)g, rp);
	}
	PI("at9.destroy", pthread_attr_destroy(&a));
}

/* ---- mutex static initializers, protect, pshared 9 -------------------- */

static pthread_mutex_t mx9_n = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mx9_r = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static pthread_mutex_t mx9_e = PTHREAD_ERRORCHECK_MUTEX_INITIALIZER;
static pthread_mutex_t mx9_h = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
static pthread_mutex_t mx9_p = PTHREAD_MUTEX_INITIALIZER;
static volatile int mx9_flag;
static int mx9_rc;

static void *
mx9_lock_worker(void *p)
{
	mx9_flag = 1;
	mx9_rc = pthread_mutex_lock((pthread_mutex_t *)p);
	return NULL;
}

static void
mx9_case(void)
{
	pthread_mutex_t *m;
	pthread_mutexattr_t a;
	pthread_t t;
	struct {
		pthread_mutex_t m;
		volatile int seq;
	} *sh;
	int i, rc, all = 0;

	PI("mx9.s_n_try", pthread_mutex_trylock(&mx9_n));
	PI("mx9.s_n_unlock", pthread_mutex_unlock(&mx9_n));
	PI("mx9.s_n_destroy", pthread_mutex_destroy(&mx9_n));
	PI("mx9.s_r_lock1", pthread_mutex_lock(&mx9_r));
	PI("mx9.s_r_lock2", pthread_mutex_lock(&mx9_r));
	PI("mx9.s_r_unlock1", pthread_mutex_unlock(&mx9_r));
	PI("mx9.s_r_unlock2", pthread_mutex_unlock(&mx9_r));
	PI("mx9.s_r_unlock3", pthread_mutex_unlock(&mx9_r));
	PI("mx9.s_e_lock", pthread_mutex_lock(&mx9_e));
	PI("mx9.s_e_relock", pthread_mutex_lock(&mx9_e));
	PI("mx9.s_e_unlock", pthread_mutex_unlock(&mx9_e));
	PI("mx9.s_e_unlock2", pthread_mutex_unlock(&mx9_e));
	PI("mx9.rec_lock50", pthread_mutex_lock(&mx9_h));
	for (i = 0; i < 50; i++)
		all |= pthread_mutex_lock(&mx9_h);
	PI("mx9.rec_relock50_bad", all);
	for (i = 0; i < 50; i++)
		all |= pthread_mutex_unlock(&mx9_h);
	PI("mx9.rec_unlock50_bad", all);
	PI("mx9.rec_unlock_extra", pthread_mutex_unlock(&mx9_h));

	PI("mx9.pa_init", pthread_mutexattr_init(&a));
	PI("mx9.pa_protect", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_PROTECT));
	PI("mx9.pa_ceiling10", pthread_mutexattr_setprioceiling(&a, 10));
	PI("mx9.p_init", pthread_mutex_init(&mx9_p, &a));
	PI("mx9.pa_destroy", pthread_mutexattr_destroy(&a));
	rc = -1;
	PI("mx9.p_getceil", pthread_mutex_getprioceiling(&mx9_p, &rc));
	PI("mx9.p_ceil", rc);
	rc = -1;
	PI("mx9.p_setceil20", pthread_mutex_setprioceiling(&mx9_p, 20, &rc));
	PI("mx9.p_setceil20_old", rc);
	rc = -1;
	PI("mx9.p_getceil20", pthread_mutex_getprioceiling(&mx9_p, &rc));
	PI("mx9.p_ceil20", rc);
	PI("mx9.p_lock", pthread_mutex_lock(&mx9_p));
	rc = -1;
	PI("mx9.p_setceil30_locked", pthread_mutex_setprioceiling(&mx9_p, 30, &rc));
	PI("mx9.p_setceil30_old", rc);
	rc = -1;
	PI("mx9.p_getceil30", pthread_mutex_getprioceiling(&mx9_p, &rc));
	PI("mx9.p_ceil30", rc);
	PI("mx9.p_unlock", pthread_mutex_unlock(&mx9_p));

	mx9_flag = 0;
	PI("mx9.p_lock_main", pthread_mutex_lock(&mx9_p));
	PI("mx9.p_create", pthread_create(&t, NULL, mx9_lock_worker, &mx9_p));
	spin_until(&mx9_flag, 1);
	usleep(20000);
	rc = -1;
	PI("mx9.p_setceil_other", pthread_mutex_setprioceiling(&mx9_p, 40, &rc));
	PI("mx9.p_setceil_other_old", rc);
	rc = -1;
	PI("mx9.p_getceil_other", pthread_mutex_getprioceiling(&mx9_p, &rc));
	PI("mx9.p_ceil_other", rc);
	PI("mx9.p_unlock_main", pthread_mutex_unlock(&mx9_p));
	PI("mx9.p_join", pthread_join(t, NULL));
	PI("mx9.p_worker_lock", mx9_rc);
	PI("mx9.p_worker_unlock", pthread_mutex_unlock(&mx9_p));
	PI("mx9.p_destroy", pthread_mutex_destroy(&mx9_p));

	sh = mmap(NULL, sizeof *sh, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	PI("mx9.sh_mmap", sh != MAP_FAILED);
	memset(sh, 0, sizeof *sh);
	PI("mx9.sh_attr_init", pthread_mutexattr_init(&a));
	PI("mx9.sh_pshared1", pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED));
	PI("mx9.sh_init", pthread_mutex_init(&sh->m, &a));
	PI("mx9.sh_attr_destroy", pthread_mutexattr_destroy(&a));
	PI("mx9.sh_lock", pthread_mutex_lock(&sh->m));
	fflush(stdout);
	{
		pid_t c = fork();

		if (c == 0) {
			int r1 = pthread_mutex_trylock(&sh->m);
			int r2 = pthread_mutex_unlock(&sh->m);
			int r3 = pthread_mutex_lock(&sh->m);
			int r4 = pthread_mutex_unlock(&sh->m);

			sh->seq = r1 * 1000 + r2 * 100 + r3 * 10 + r4;
			_exit(0);
		}
		waitpid(c, NULL, 0);
	}
	PI("mx9.sh_child_seq", sh->seq);
	PI("mx9.sh_unlock", pthread_mutex_unlock(&sh->m));
	PI("mx9.sh_try", pthread_mutex_trylock(&sh->m));
	PI("mx9.sh_try_unlock", pthread_mutex_unlock(&sh->m));
	PI("mx9.sh_destroy", pthread_mutex_destroy(&sh->m));
	munmap(sh, sizeof *sh);

	m = mmap(NULL, sizeof *m, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	PI("mx9.ma_init", pthread_mutex_init(m, NULL));
	PI("mx9.ma_lock", pthread_mutex_lock(m));
	mx9_flag = 0;
	PI("mx9.ma_create", pthread_create(&t, NULL, mx9_lock_worker, m));
	spin_until(&mx9_flag, 1);
	usleep(20000);
	PI("mx9.ma_destroy_waiting", pthread_mutex_destroy(m));
	PI("mx9.ma_unlock", pthread_mutex_unlock(m));
	PI("mx9.ma_join", pthread_join(t, NULL));
	PI("mx9.ma_worker_lock", mx9_rc);
	PI("mx9.ma_worker_unlock", pthread_mutex_unlock(m));
	PI("mx9.ma_destroy", pthread_mutex_destroy(m));
	munmap(m, sizeof *m);
}

/* ---- rwlock recursion and process-shared readers 9 ------------------- */

static pthread_rwlock_t rw9_s = PTHREAD_RWLOCK_INITIALIZER;
static pthread_rwlock_t rw9_w = PTHREAD_RWLOCK_INITIALIZER;
static volatile int rw9_flag;

static void *
rw9_wrlock_worker(void *p)
{
	rw9_flag = 1;
	pthread_rwlock_wrlock((pthread_rwlock_t *)p);
	return NULL;
}

static void
rw9_case(void)
{
	pthread_rwlockattr_t a;
	pthread_rwlock_t *p;
	pthread_t t;
	struct {
		pthread_rwlock_t r;
		volatile int seq;
	} *sh;
	int i, all = 0;

	PI("rw9.s_rdlock", pthread_rwlock_rdlock(&rw9_s));
	PI("rw9.s_trywr_held", pthread_rwlock_trywrlock(&rw9_s));
	PI("rw9.s_unlock", pthread_rwlock_unlock(&rw9_s));
	PI("rw9.s_wrlock", pthread_rwlock_wrlock(&rw9_s));
	PI("rw9.s_tryrd_held", pthread_rwlock_tryrdlock(&rw9_s));
	PI("rw9.s_unlock_w", pthread_rwlock_unlock(&rw9_s));
	for (i = 0; i < 10; i++)
		all |= pthread_rwlock_rdlock(&rw9_w);
	PI("rw9.rd10_bad", all);
	PI("rw9.rd10_trywr", pthread_rwlock_trywrlock(&rw9_w));
	for (i = 0; i < 10; i++)
		all |= pthread_rwlock_unlock(&rw9_w);
	PI("rw9.rd10_unlock_bad", all);

	p = mmap(NULL, sizeof *p, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	PI("rw9.wa_init", pthread_rwlockattr_init(&a));
	PI("rw9.wa_pshared1", pthread_rwlockattr_setpshared(&a, PTHREAD_PROCESS_SHARED));
	PI("rw9.w_init", pthread_rwlock_init(p, &a));
	PI("rw9.wa_destroy", pthread_rwlockattr_destroy(&a));
	PI("rw9.w_wrlock", pthread_rwlock_wrlock(p));
	rw9_flag = 0;
	PI("rw9.w_create", pthread_create(&t, NULL, rw9_wrlock_worker, p));
	spin_until(&rw9_flag, 1);
	usleep(20000);
	PI("rw9.w_destroy_waiting", pthread_rwlock_destroy(p));
	PI("rw9.w_unlock", pthread_rwlock_unlock(p));
	PI("rw9.w_join", pthread_join(t, NULL));
	PI("rw9.w_worker_unlock", pthread_rwlock_unlock(p));
	PI("rw9.w_destroy", pthread_rwlock_destroy(p));
	munmap(p, sizeof *p);

	sh = mmap(NULL, sizeof *sh, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	PI("rw9.sh_mmap", sh != MAP_FAILED);
	memset(sh, 0, sizeof *sh);
	PI("rw9.sh_attr_init", pthread_rwlockattr_init(&a));
	PI("rw9.sh_pshared1", pthread_rwlockattr_setpshared(&a, PTHREAD_PROCESS_SHARED));
	PI("rw9.sh_init", pthread_rwlock_init(&sh->r, &a));
	PI("rw9.sh_attr_destroy", pthread_rwlockattr_destroy(&a));
	PI("rw9.sh_rdlock", pthread_rwlock_rdlock(&sh->r));
	fflush(stdout);
	{
		pid_t c = fork();

		if (c == 0) {
			int r1 = pthread_rwlock_trywrlock(&sh->r);
			int r2 = pthread_rwlock_rdlock(&sh->r);
			int r3 = pthread_rwlock_unlock(&sh->r);
			int r4 = pthread_rwlock_unlock(&sh->r);

			sh->seq = r1 * 1000 + r2 * 100 + r3 * 10 + r4;
			_exit(0);
		}
		waitpid(c, NULL, 0);
	}
	PI("rw9.sh_child_seq", sh->seq);
	PI("rw9.sh_unlock", pthread_rwlock_unlock(&sh->r));
	PI("rw9.sh_destroy", pthread_rwlock_destroy(&sh->r));
	munmap(sh, sizeof *sh);
}

/* ---- cond relative timeouts, EINTR, waiters, pshared 9 --------------- */

static pthread_mutex_t cd9_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cd9_c = PTHREAD_COND_INITIALIZER;
static volatile int cd9_waiting, cd9_woke;

static void *
cd9_waiter(void *p)
{
	(void)p;
	pthread_mutex_lock(&cd9_m);
	cd9_waiting++;
	pthread_cond_wait(&cd9_c, &cd9_m);
	cd9_woke++;
	pthread_mutex_unlock(&cd9_m);
	return NULL;
}

static void *
cd9_sleeper(void *p)
{
	usleep(*(useconds_t *)p);
	return NULL;
}

static void
cd9_alarm_handler(int s)
{
	(void)s;
}

static void
cd9_rel_one(const char *id, const struct timespec *ts)
{
	fflush(stdout);
	pid_t p = fork();

	if (p == 0) {
		pthread_cond_t c;
		pthread_mutex_t m;

		alarm(1);
		pthread_cond_init(&c, NULL);
		pthread_mutex_init(&m, NULL);
		pthread_mutex_lock(&m);
		int rc = pthread_cond_timedwait_relative_np(&c, &m, ts);
		P("%s.rc=%d", id, rc);
		pthread_mutex_unlock(&m);
		_exit(0);
	}
	int st = 0;

	waitpid(p, &st, 0);
	if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
		P("%s.status=%d", id,
		    WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st));
}

static void
cd9_case(void)
{
	pthread_cond_t c;
	pthread_mutex_t m;
	struct timespec ts;
	struct itimerval it;
	struct sigaction sa, old;
	pthread_t t[3], z;
	int i, rc;

	{
		struct timespec rts[5];

		rts[0].tv_sec = 0; rts[0].tv_nsec = 0;
		rts[1].tv_sec = -1; rts[1].tv_nsec = 0;
		rts[2].tv_sec = 0; rts[2].tv_nsec = 1000000000;
		rts[3].tv_sec = 0; rts[3].tv_nsec = -1;
		rts[4].tv_sec = 0; rts[4].tv_nsec = 1000000;
		cd9_rel_one("cd9.rel_zero", &rts[0]);
		cd9_rel_one("cd9.rel_neg_sec", &rts[1]);
		cd9_rel_one("cd9.rel_nsec1e9", &rts[2]);
		cd9_rel_one("cd9.rel_nsec_neg", &rts[3]);
		cd9_rel_one("cd9.rel_1ms", &rts[4]);
	}

	PI("cd9.c_init", pthread_cond_init(&c, NULL));
	PI("cd9.m_init", pthread_mutex_init(&m, NULL));
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = cd9_alarm_handler;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGALRM, &sa, &old);
	memset(&it, 0, sizeof it);
	it.it_value.tv_usec = 200000;
	setitimer(ITIMER_REAL, &it, NULL);
	pthread_mutex_lock(&m);
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec += 2;
	rc = pthread_cond_timedwait(&c, &m, &ts);
	PI("cd9.eintr_rc", rc);
	PI("cd9.eintr_m_unlock", pthread_mutex_unlock(&m));
	memset(&it, 0, sizeof it);
	setitimer(ITIMER_REAL, &it, NULL);
	sigaction(SIGALRM, &old, NULL);
	alarm(6);

	cd9_waiting = 0;
	cd9_woke = 0;
	for (i = 0; i < 3; i++)
		PI("cd9.waiter_create", pthread_create(&t[i], NULL, cd9_waiter, NULL));
	for (i = 0; i < 3; i++)
		while (cd9_waiting < i + 1)
			sched_yield();
	usleep(20000);
	PI("cd9.broadcast", pthread_cond_broadcast(&cd9_c));
	for (i = 0; i < 3; i++)
		PI("cd9.waiter_join", pthread_join(t[i], NULL));
	PI("cd9.woke", cd9_woke);
	PI("cd9.destroy", pthread_cond_destroy(&c));

	PI("cd9.z_create", pthread_create(&z, NULL, cd9_sleeper, &(useconds_t){ 1000 }));

	{
		pthread_condattr_t ca;
		struct {
			pthread_cond_t c;
			pthread_mutex_t m;
			volatile int rc;
		} *sh;

		sh = mmap(NULL, sizeof *sh, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_SHARED, -1, 0);
		PI("cd9.sh_mmap", sh != MAP_FAILED);
		memset(sh, 0, sizeof *sh);
		pthread_condattr_init(&ca);
		pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED);
		PI("cd9.sh_c_init", pthread_cond_init(&sh->c, &ca));
		pthread_condattr_destroy(&ca);
		{
			pthread_mutexattr_t ma;

			pthread_mutexattr_init(&ma);
			pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED);
			PI("cd9.sh_m_init", pthread_mutex_init(&sh->m, &ma));
			pthread_mutexattr_destroy(&ma);
		}
		fflush(stdout);
		{
			pid_t p = fork();

			if (p == 0) {
				struct timespec w;

				pthread_mutex_lock(&sh->m);
				w.tv_sec = 0;
				w.tv_nsec = 1000000;
				sh->rc = pthread_cond_timedwait_relative_np(&sh->c, &sh->m, &w);
				pthread_mutex_unlock(&sh->m);
				_exit(0);
			}
			waitpid(p, NULL, 0);
		}
		PI("cd9.sh_child_rc", sh->rc);
		PI("cd9.sh_m_try", pthread_mutex_trylock(&sh->m));
		PI("cd9.sh_m_unlock", pthread_mutex_unlock(&sh->m));
		PI("cd9.sh_m_destroy", pthread_mutex_destroy(&sh->m));
		PI("cd9.sh_c_destroy", pthread_cond_destroy(&sh->c));
		munmap(sh, sizeof *sh);
	}
	PI("cd9.z_join", pthread_join(z, NULL));
	{
		pthread_t tz;
		int r;

		PI("cd9.tz_create", pthread_create(&tz, NULL, noop_thread, NULL));
		usleep(20000);
		r = pthread_cond_signal_thread_np(&cd9_c, tz);
		PI("cd9.tz_signal_zombie", r);
		PI("cd9.tz_join", pthread_join(tz, NULL));
	}
	PI("cd9.m_destroy", pthread_mutex_destroy(&m));
}

/* ---- once/key exhaustion and destructor chains 9 --------------------- */

static pthread_once_t ok9_o1 = PTHREAD_ONCE_INIT;
static pthread_once_t ok9_o2 = PTHREAD_ONCE_INIT;
static int ok9_o1r, ok9_o2r;
static pthread_key_t ok9_ka, ok9_kb;
static int ok9_na, ok9_nb;

static void ok9_b(void *);
static void
ok9_a(void *v)
{
	(void)v;
	ok9_na++;
	pthread_setspecific(ok9_kb, (void *)1);
}
static void
ok9_b(void *v)
{
	(void)v;
	ok9_nb++;
	if (ok9_nb < 6)
		pthread_setspecific(ok9_ka, (void *)1);
}
static void
ok9_once2(void)
{
	ok9_o2r++;
}
static void
ok9_once1(void)
{
	ok9_o1r++;
	pthread_once(&ok9_o2, ok9_once2);
}

static void *
ok9_dtor_worker(void *a)
{
	(void)a;
	pthread_setspecific(ok9_ka, (void *)1);
	pthread_setspecific(ok9_kb, (void *)1);
	return NULL;
}

static void
ok9_case(void)
{
	pthread_key_t k, k2, keys[PTHREAD_KEYS_MAX];
	int n = 0, rc = 0, i, maxed = 0;

	PI("ok9.once1", pthread_once(&ok9_o1, ok9_once1));
	PI("ok9.once1_runs", ok9_o1r);
	PI("ok9.once2_ran", ok9_o2r);
	PI("ok9.once1_again", pthread_once(&ok9_o1, ok9_once2));
	PI("ok9.once1_runs_after", ok9_o1r);
	PI("ok9.once2_runs_after", ok9_o2r);

	PI("ok9.k_create", pthread_key_create(&k, NULL));
	PI("ok9.k_delete", pthread_key_delete(k));
	PI("ok9.k2_create", pthread_key_create(&k2, NULL));
	PI("ok9.k_reused", k2 == k);
	PI("ok9.k2_delete", pthread_key_delete(k2));

	while (n < PTHREAD_KEYS_MAX && !maxed) {
		rc = pthread_key_create(&keys[n], NULL);
		if (rc == 0)
			n++;
		else
			maxed = 1;
	}
	PI("ok9.exh_err", rc);
	PI("ok9.exh_count_pos", n > 0);
	PI("ok9.exh_count_max", n <= PTHREAD_KEYS_MAX);
	for (i = 0; i < n; i++)
		pthread_key_delete(keys[i]);
	PI("ok9.exh_after_create", pthread_key_create(&k, NULL));
	PI("ok9.exh_after_delete", pthread_key_delete(k));

	PI("ok9.da_create", pthread_key_create(&ok9_ka, ok9_a));
	PI("ok9.db_create", pthread_key_create(&ok9_kb, ok9_b));
	{
		pthread_t t;

		PI("ok9.d_create", pthread_create(&t, NULL, ok9_dtor_worker, NULL));
		PI("ok9.d_join", pthread_join(t, NULL));
	}
	PI("ok9.da_runs", ok9_na);
	PI("ok9.db_runs", ok9_nb);
}

/* ---- cleanup depth and re-entry 9 ------------------------------------ */

static int cl9_count;
static volatile int cl9_ready, cl9_go;

static void
cl9_pop_handler(void *a)
{
	(void)a;
	cl9_count++;
}

static void
cl9_deep(int depth)
{
	pthread_cleanup_push(cl9_pop_handler, NULL);
	if (depth > 0)
		cl9_deep(depth - 1);
	pthread_cleanup_pop(1);
}

static void
cl9_push_handler(void *a)
{
	(void)a;
	cl9_count++;
	pthread_cleanup_push(cl9_pop_handler, NULL);
	pthread_cleanup_pop(1);
}

static void *
cl9_exit_worker(void *a)
{
	(void)a;
	pthread_cleanup_push(cl9_push_handler, NULL);
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cl9_cancel_worker(void *a)
{
	int *n = a;

	pthread_cleanup_push(cl9_pop_handler, NULL);
	pthread_cleanup_push(cl9_push_handler, NULL);
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, n);
	cl9_ready = 1;
	while (!cl9_go)
		sched_yield();
	pthread_testcancel();
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cl9_case(void)
{
	pthread_t t;
	int old = -1;
	void *res;

	cl9_count = 0;
	cl9_deep(1000);
	PI("cl9.deep1000", cl9_count);

	cl9_count = 0;
	pthread_cleanup_push(cl9_pop_handler, NULL);
	pthread_cleanup_pop(0);
	PI("cl9.pop0", cl9_count);

	cl9_count = 0;
	pthread_cleanup_push(cl9_push_handler, NULL);
	pthread_cleanup_pop(1);
	PI("cl9.reentry", cl9_count);

	cl9_count = 0;
	{
		pthread_t tw;

		PI("cl9.ex_create", pthread_create(&tw, NULL, cl9_exit_worker, NULL));
		PI("cl9.ex_join", pthread_join(tw, NULL));
	}
	PI("cl9.exit_handler", cl9_count);

	cl9_count = 0;
	cl9_ready = 0;
	cl9_go = 0;
	PI("cl9.cw_create", pthread_create(&t, NULL, cl9_cancel_worker, &old));
	while (!cl9_ready)
		sched_yield();
	PI("cl9.cw_cancel", pthread_cancel(t));
	cl9_go = 1;
	PI("cl9.cw_join", pthread_join(t, &res));
	PI("cl9.cw_canceled", res == PTHREAD_CANCELED);
	PI("cl9.cw_count", cl9_count);
	PI("cl9.cw_oldstate", old);
}

/* ---- QoS corners 9 --------------------------------------------------- */

static int qo9_role_rc[4];

static void *
qo9_role_worker(void *a)
{
	(void)a;
	qo9_role_rc[0] = pthread_set_fixedpriority_self();
	qo9_role_rc[1] = pthread_set_timeshare_self();
	qo9_role_rc[2] = pthread_prefer_alternate_cluster_self();
	qo9_role_rc[3] = pthread_prefer_alternate_amx_self();
	return NULL;
}

static void *
qo9_override_main(void *a)
{
	pthread_override_t ov = pthread_override_qos_class_start_np(
	    pthread_main_thread_np(), QOS_CLASS_USER_INTERACTIVE, 0);

	*(int *)a = ov != NULL;
	if (ov != NULL)
		*(int *)a += 10 + pthread_override_qos_class_end_np(ov);
	return NULL;
}

static void
qo9_case(void)
{
	pthread_t t;
	qos_class_t mc = QOS_CLASS_UNSPECIFIED, wc = QOS_CLASS_UNSPECIFIED;
	int mr = -1, wr = -1, v = -1, i;
	pthread_override_t ov;

	PI("qo9.main_get", pthread_get_qos_class_np(pthread_main_thread_np(), &mc, &mr));
	PI("qo9.main_class", (int)mc);
	PI("qo9.main_rel", mr);
	PI("qo9.main_qosclass_eq", (int)qos_class_main() == (int)mc);
	PI("qo9.main_qosclass", (int)qos_class_main());
	PI("qo9.self_main", (int)qos_class_self());
	PI("qo9.create_w", pthread_create(&t, NULL, noop_thread, NULL));
	PI("qo9.worker_get", pthread_get_qos_class_np(t, &wc, &wr));
	PI("qo9.worker_class", (int)wc);
	PI("qo9.worker_rel", wr);
	PI("qo9.join_w", pthread_join(t, NULL));

	ov = pthread_override_qos_class_start_np(pthread_self(),
	    QOS_CLASS_UNSPECIFIED, 0);
	PI("qo9.self_unspec_nonnull", ov != NULL);
	if (ov != NULL)
		pthread_override_qos_class_end_np(ov);

	v = -1;
	PI("qo9.om_create", pthread_create(&t, NULL, qo9_override_main, &v));
	PI("qo9.om_join", pthread_join(t, NULL));
	PI("qo9.om_value", v);

	PI("qo9.role_create", pthread_create(&t, NULL, qo9_role_worker, NULL));
	PI("qo9.role_join", pthread_join(t, NULL));
	for (i = 0; i < 4; i++)
		PI("qo9.role_worker_rc", qo9_role_rc[i]);

	{
		static const qos_class_t cls[] = {
			QOS_CLASS_USER_INTERACTIVE, QOS_CLASS_USER_INITIATED,
			QOS_CLASS_DEFAULT, QOS_CLASS_UTILITY, QOS_CLASS_BACKGROUND,
			QOS_CLASS_UNSPECIFIED,
		};
		unsigned long n = 0;

		for (i = 0; i < (int)(sizeof cls / sizeof cls[0]); i++) {
			int mp = pthread_qos_max_parallelism(cls[i], 0);

			P("qo9.maxpar.%d.pos=%d", (int)cls[i], mp > 0);
		}
		PI("qo9.tc_maxpar_pos",
		    pthread_time_constraint_max_parallelism(0) > 0);
		(void)n;
	}
}

static void
qo9b_case(void)
{
	pthread_t z;
	qos_class_t sc = QOS_CLASS_UNSPECIFIED;
	int sr = -1;
	pthread_override_t ov, ov2;

	ov = pthread_override_qos_class_start_np(pthread_self(),
	    QOS_CLASS_USER_INTERACTIVE, 0);
	ov2 = pthread_override_qos_class_start_np(pthread_self(),
	    QOS_CLASS_BACKGROUND, 0);
	PI("qo9b.nest1_nonnull", ov != NULL);
	PI("qo9b.nest2_nonnull", ov2 != NULL);
	if (ov != NULL)
		PI("qo9b.nest_end_out_of_order",
		    pthread_override_qos_class_end_np(ov));
	if (ov2 != NULL)
		PI("qo9b.nest_end2", pthread_override_qos_class_end_np(ov2));

	PI("qo9b.z_create", pthread_create(&z, NULL, noop_thread, NULL));
	usleep(20000);
	PI("qo9b.z_get", pthread_get_qos_class_np(z, &sc, &sr));
	PI("qo9b.z_class", (int)sc);
	PI("qo9b.z_rel", sr);
	PI("qo9b.z_set", pthread_set_qos_class_np(z, QOS_CLASS_DEFAULT, 0));
	ov = pthread_override_qos_class_start_np(z, QOS_CLASS_USER_INTERACTIVE, 0);
	PI("qo9b.z_override_nonnull", ov != NULL);
	if (ov != NULL)
		PI("qo9b.z_override_end", pthread_override_qos_class_end_np(ov));
	PI("qo9b.z_join", pthread_join(z, NULL));
}

/* ---- semaphore name/value/fork edges 9 ------------------------------- */

static void
sm9_case(void)
{
	sem_t *s, *s2;
	char name[300];
	int i, rc, all = 0;

	snprintf(name, sizeof name, "/c315sem%d", (int)getpid());
	s = sem_open(name, O_CREAT, 0666, 0);
	PI("sm9.open_nonnull", s != SEM_FAILED);
	if (s == SEM_FAILED)
		return;
	PI("sm9.try_empty", sem_trywait(s));
	PI("sm9.try_empty_errno", errno);
	for (i = 0; i < 10; i++)
		all |= sem_post(s);
	PI("sm9.post10_bad", all);
	for (i = 0; i < 10; i++)
		all |= sem_wait(s);
	PI("sm9.wait10_bad", all);
	PI("sm9.try_11", sem_trywait(s));
	PI("sm9.try_11_errno", errno);
	PI("sm9.post_fork", sem_post(s));
	fflush(stdout);
	{
		pid_t c = fork();

		if (c == 0) {
			int r1 = sem_wait(s);
			int r2 = sem_post(s);

			_exit(r1 != 0 || r2 != 0);
		}
		waitpid(c, NULL, 0);
	}
	PI("sm9.parent_wait", sem_wait(s));
	PI("sm9.close", sem_close(s));
	PI("sm9.close2", sem_close(s));
	PI("sm9.unlink_open", sem_unlink(name));
	s2 = sem_open(name, 0);
	PI("sm9.reopen_after_unlink_fails", s2 == SEM_FAILED);
	PI("sm9.reopen_errno", errno);
	{
		sem_t *s3 = sem_open(name, O_CREAT, 0666, 0);

		PI("sm9.reopen_new_nonnull", s3 != SEM_FAILED);
		if (s3 != SEM_FAILED) {
			PI("sm9.reopen_new_try", sem_trywait(s3));
			PI("sm9.reopen_new_errno", errno);
			PI("sm9.reopen_new_close", sem_close(s3));
		}
	}
	PI("sm9.unlink2", sem_unlink(name));
	PI("sm9.unlink2_errno", errno);
	{
		char longname[256];

		memset(longname, 'a', sizeof longname);
		longname[0] = '/';
		longname[63] = 0;
		s2 = sem_open(longname, O_CREAT, 0666, 0);
		PI("sm9.name63_fail", s2 == SEM_FAILED);
		PI("sm9.name63_errno", errno);
		if (s2 != SEM_FAILED) {
			sem_close(s2);
			sem_unlink(longname);
		}
		memset(longname, 'a', sizeof longname);
		longname[0] = '/';
		longname[255] = 0;
		s2 = sem_open(longname, O_CREAT, 0666, 0);
		PI("sm9.name255_fail", s2 == SEM_FAILED);
		PI("sm9.name255_errno", errno);
		if (s2 != SEM_FAILED) {
			sem_close(s2);
			sem_unlink(longname);
		}
	}
	{
		sem_t *s4;

		snprintf(name, sizeof name, "/c315semx%d", (int)getpid());
		rc = sem_unlink(name);
		PI("sm9.unlink_missing", rc);
		s4 = sem_open(name, O_EXCL, 0666, 1);
		PI("sm9.excl_without_creat_fails", s4 == SEM_FAILED);
		PI("sm9.excl_errno", errno);
		s4 = sem_open(name, O_CREAT, 0, 1);
		PI("sm9.mode0_nonnull", s4 != SEM_FAILED);
		if (s4 != SEM_FAILED) {
			PI("sm9.mode0_try", sem_trywait(s4));
			PI("sm9.mode0_close", sem_close(s4));
		}
		PI("sm9.mode0_unlink", sem_unlink(name));
	}
}

/* ---- spawn/exec from threads and atfork lock traces 9 ---------------- */

static pthread_mutex_t fx9_l = PTHREAD_MUTEX_INITIALIZER;
static struct {
	int trace[6];
	int tn;
	int child_trace[6];
	int child_tn;
	int child_try;
} *fx9_sh;

static void
fx9_prepare(void)
{
	pthread_mutex_lock(&fx9_l);
	fx9_sh->trace[fx9_sh->tn++] = 1;
}

static void
fx9_parent(void)
{
	fx9_sh->trace[fx9_sh->tn++] = 2;
	pthread_mutex_unlock(&fx9_l);
}

static void
fx9_child(void)
{
	fx9_sh->child_trace[fx9_sh->child_tn++] = 3;
	fx9_sh->child_try = pthread_mutex_trylock(&fx9_l);
	pthread_mutex_unlock(&fx9_l);
}

static void *
fx9_spawn_worker(void *a)
{
	pid_t pid;
	char *argv[4];
	extern char **environ;
	int *st = a;

	argv[0] = "/bin/sh";
	argv[1] = "-c";
	argv[2] = "exit 7";
	argv[3] = NULL;
	*st = posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, environ);
	if (*st == 0)
		waitpid(pid, st, 0);
	return NULL;
}

static void *
fx9_exec_worker(void *a)
{
	int *st = a;
	pid_t p = fork();

	if (p == 0) {
		execl("/bin/sh", "sh", "-c", "exit 5", NULL);
		_exit(99);
	}
	waitpid(p, st, 0);
	return NULL;
}

static void
fx9_case(void)
{
	pthread_t t;
	int st = -1, i;
	extern int __is_threaded;

	fx9_sh = mmap(NULL, sizeof *fx9_sh, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	memset(fx9_sh, 0, sizeof *fx9_sh);
	fx9_sh->child_try = -1;
	PI("fx9.reg", pthread_atfork(fx9_prepare, fx9_parent, fx9_child));
	fflush(stdout);
	{
		pid_t p = fork();

		if (p == 0)
			_exit(0);
		waitpid(p, NULL, 0);
	}
	PI("fx9.trace_n", fx9_sh->tn);
	for (i = 0; i < fx9_sh->tn && i < 6; i++)
		PI("fx9.trace", fx9_sh->trace[i]);
	PI("fx9.child_trace_n", fx9_sh->child_tn);
	for (i = 0; i < fx9_sh->child_tn && i < 6; i++)
		PI("fx9.child_trace", fx9_sh->child_trace[i]);
	PI("fx9.child_try", fx9_sh->child_try);
	PI("fx9.parent_try_after", pthread_mutex_trylock(&fx9_l));
	PI("fx9.parent_unlock_after", pthread_mutex_unlock(&fx9_l));

	st = -1;
	PI("fx9.spawn_create", pthread_create(&t, NULL, fx9_spawn_worker, &st));
	PI("fx9.spawn_join", pthread_join(t, NULL));
	PI("fx9.spawn_rc", st);
	PI("fx9.spawn_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	st = -1;
	PI("fx9.exec_create", pthread_create(&t, NULL, fx9_exec_worker, &st));
	PI("fx9.exec_join", pthread_join(t, NULL));
	PI("fx9.exec_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	fflush(stdout);
	{
		pid_t p = fork();

		if (p == 0) {
			int it = __is_threaded;
			int isp = pthread_is_threaded_np();

			P("fx9.child_is_threaded=%d", it);
			P("fx9.child_is_threaded_np=%d", isp);
			_exit(0);
		}
		waitpid(p, NULL, 0);
	}
	PI("fx9.main_is_threaded", __is_threaded);
	PI("fx9.main_is_threaded_np", pthread_is_threaded_np());
}

/* ---- cancellation point matrix and NOCANCEL variants 9 --------------- */

typedef int (*join_fn)(pthread_t, void **);

static pthread_mutex_t cn9_m;
static pthread_cond_t cn9_c;
static sem_t *cn9_named;
static int cn9_pipe[2];
static pthread_mutex_t cn9_hm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cn9_hc = PTHREAD_COND_INITIALIZER;
static int cn9_entered;
static volatile int cn9_no_point;
static int cn9_cleanup;
static pthread_t cn9_victim;

struct cn9_sh {
	int canceled;
	int cleanup;
	int joined;
};

static void
cn9_cleanup_handler(void *a)
{
	(void)a;
	cn9_cleanup++;
}

static void *
cn9_point_victim(void *a)
{
	int which = *(int *)a;

	pthread_cleanup_push(cn9_cleanup_handler, NULL);
	pthread_mutex_lock(&cn9_hm);
	cn9_entered = which + 1;
	pthread_cond_signal(&cn9_hc);
	pthread_mutex_unlock(&cn9_hm);
	switch (which) {
	case 0: pthread_mutex_lock(&cn9_m); break;
	case 1: pthread_cond_wait(&cn9_c, &cn9_m); break;
	case 2: sem_wait(cn9_named); break;
	case 3: { char ch; read(cn9_pipe[0], &ch, 1); } break;
	case 4: { struct timespec ts = { 5, 0 }; nanosleep(&ts, NULL); } break;
	}
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cn9_one_point(int which)
{
	struct cn9_sh *sh = mmap(NULL, sizeof *sh, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	pid_t p;

	memset(sh, 0, sizeof *sh);
	fflush(stdout);
	p = fork();
	if (p == 0) {
		pthread_t t;
		void *res;

		char sname[64];

		alarm(1);
		pthread_mutex_init(&cn9_m, NULL);
		pthread_cond_init(&cn9_c, NULL);
		snprintf(sname, sizeof sname, "/c315cn%d", (int)getpid());
		cn9_named = sem_open(sname, O_CREAT, 0666, 0);
		pipe(cn9_pipe);
		cn9_entered = 0;
		cn9_cleanup = 0;
		if (which == 0)
			pthread_mutex_lock(&cn9_m);
		pthread_create(&t, NULL, cn9_point_victim, &which);
		pthread_mutex_lock(&cn9_hm);
		while (cn9_entered != which + 1)
			pthread_cond_wait(&cn9_hc, &cn9_hm);
		pthread_mutex_unlock(&cn9_hm);
		usleep(20000);
		pthread_cancel(t);
		if (which == 0)
			pthread_mutex_unlock(&cn9_m);
		pthread_join(t, &res);
		sh->joined = 1;
		sh->canceled = res == PTHREAD_CANCELED;
		sh->cleanup = cn9_cleanup;
		sem_close(cn9_named);
		sem_unlink(sname);
		_exit(0);
	}
	if (p > 0) {
		int st = 0;

		waitpid(p, &st, 0);
		P("cn9.pt%d.status=%d joined=%d canceled=%d cleanup=%d", which,
		    WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st),
		    sh->joined, sh->canceled, sh->cleanup);
	}
	munmap(sh, sizeof *sh);
}

static void *
cn9_loop_victim(void *a)
{
	(void)a;
	pthread_cleanup_push(cn9_cleanup_handler, NULL);
	while (!cn9_no_point)
		;
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn9_async_victim(void *a)
{
	(void)a;
	pthread_cleanup_push(cn9_cleanup_handler, NULL);
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);
	while (!cn9_no_point)
		usleep(1000);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn9_victim_sleeper(void *a)
{
	usleep(*(useconds_t *)a);
	return NULL;
}

static void *
cn9_nocancel_joiner(void *a)
{
	join_fn f = *(join_fn *)a;

	cn9_no_point = f(cn9_victim, NULL) + 100;
	return NULL;
}

static void *
cn9_plain_joiner(void *a)
{
	(void)a;
	cn9_no_point = pthread_join(cn9_victim, NULL) + 100;
	return NULL;
}

static void
cn9_case(void)
{
	pthread_t t, joiner;
	useconds_t us;
	void *res;
	join_fn jn;
	int which;

	alarm(30);
	for (which = 0; which < 5; which++)
		cn9_one_point(which);

	cn9_no_point = 0;
	cn9_cleanup = 0;
	PI("cn9.def_create", pthread_create(&t, NULL, cn9_loop_victim, NULL));
	usleep(20000);
	PI("cn9.def_cancel", pthread_cancel(t));
	usleep(20000);
	cn9_no_point = 1;
	PI("cn9.def_join", pthread_join(t, &res));
	PI("cn9.def_canceled", res == PTHREAD_CANCELED);
	PI("cn9.def_cleanup", cn9_cleanup);

	cn9_no_point = 0;
	cn9_cleanup = 0;
	PI("cn9.as_create", pthread_create(&t, NULL, cn9_async_victim, NULL));
	usleep(20000);
	PI("cn9.as_cancel", pthread_cancel(t));
	usleep(20000);
	cn9_no_point = 1;
	PI("cn9.as_join", pthread_join(t, &res));
	PI("cn9.as_canceled", res == PTHREAD_CANCELED);
	PI("cn9.as_cleanup", cn9_cleanup);
	cn9_no_point = 1;

	jn = (join_fn)dlsym(RTLD_DEFAULT, "pthread_join$NOCANCEL");
	PI("cn9.jn_sym", jn != NULL);
	if (jn != NULL) {
		us = 100000;
		PI("cn9.jn_victim_create", pthread_create(&cn9_victim, NULL, cn9_victim_sleeper, &us));
		cn9_no_point = 0;
		PI("cn9.jn_joiner_create", pthread_create(&joiner, NULL, cn9_nocancel_joiner, &jn));
		usleep(20000);
		PI("cn9.jn_cancel", pthread_cancel(joiner));
		PI("cn9.jn_joiner_join", pthread_join(joiner, &res));
		PI("cn9.jn_joiner_canceled", res == PTHREAD_CANCELED);
		PI("cn9.jn_rc", cn9_no_point);
		PI("cn9.jn_victim_join", pthread_join(cn9_victim, NULL));
	}

	us = 100000;
	PI("cn9.pj_victim_create", pthread_create(&cn9_victim, NULL, cn9_victim_sleeper, &us));
	cn9_no_point = 0;
	PI("cn9.pj_joiner_create", pthread_create(&joiner, NULL, cn9_plain_joiner, NULL));
	usleep(20000);
	PI("cn9.pj_cancel", pthread_cancel(joiner));
	PI("cn9.pj_joiner_join", pthread_join(joiner, &res));
	PI("cn9.pj_joiner_canceled", res == PTHREAD_CANCELED);
	PI("cn9.pj_victim_join", pthread_join(cn9_victim, NULL));
}

/* ---- stack introspection and frame decode 9 ------------------------- */

static uintptr_t sk9_frames[4];

static void
sk9_depth3(void)
{
	sk9_frames[2] = (uintptr_t)__builtin_frame_address(0);
}

static void
sk9_depth2(void)
{
	sk9_frames[1] = (uintptr_t)__builtin_frame_address(0);
	sk9_depth3();
}

static void
sk9_depth1(void)
{
	sk9_frames[0] = (uintptr_t)__builtin_frame_address(0);
	sk9_depth2();
}

static void
sk9_case(void)
{
	pthread_t m = pthread_main_thread_np();
	void *base;
	size_t size;
	const size_t pgsz = (size_t)getpagesize();
	uintptr_t ra = 0, next;
	char *stk;
	pthread_attr_t a;
	pthread_t t;

	base = pthread_get_stackaddr_np(m);
	size = pthread_get_stacksize_np(m);
	PI("sk9.main_base_nonnull", base != NULL);
	PI("sk9.main_size_pos", size > 0);
	PI("sk9.main_top_page_aligned", ((uintptr_t)base % pgsz) == 0);
	PI("sk9.main_contains_top", pthread_current_stack_contains_np(
	    (char *)base - 1, 1));
	PI("sk9.main_contains_all", pthread_current_stack_contains_np(
	    (char *)base - size, size));
	PI("sk9.main_contains_below", pthread_current_stack_contains_np(
	    (char *)base - size - 1, 1));
	PI("sk9.main_contains_heap", pthread_current_stack_contains_np(
	    (void *)sk9_frames, 1));

	sk9_depth1();
	PI("sk9.f0_pos", sk9_frames[0] != 0);
	next = pthread_stack_frame_decode_np(sk9_frames[0], &ra);
	PI("sk9.f0_next_pos", next != 0);
	PI("sk9.f0_ret_pos", ra != 0);
	next = pthread_stack_frame_decode_np(sk9_frames[1], &ra);
	PI("sk9.f1_next_pos", next != 0);
	PI("sk9.f1_ret_pos", ra != 0);
	{
		uintptr_t nora = 0;

		next = pthread_stack_frame_decode_np(sk9_frames[2], &nora);
		PI("sk9.f2_next_pos", next != 0);
	}

	stk = mmap(NULL, 8 * pgsz, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	PI("sk9.mmap", stk != MAP_FAILED);
	PI("sk9.attr_init", pthread_attr_init(&a));
	PI("sk9.attr_setstack", pthread_attr_setstack(&a, stk, 8 * pgsz));
	PI("sk9.create", pthread_create(&t, &a, noop_thread, NULL));
	PI("sk9.custom_top", pthread_get_stackaddr_np(t) == stk + 8 * pgsz);
	PI("sk9.custom_size", pthread_get_stacksize_np(t) >= 8 * pgsz);
	PI("sk9.join", pthread_join(t, NULL));
	PI("sk9.attr_destroy", pthread_attr_destroy(&a));
	munmap(stk, 8 * pgsz);

	{
		pthread_t z;

		PI("sk9.z_create", pthread_create(&z, NULL, noop_thread, NULL));
		usleep(20000);
		PI("sk9.z_base_nonnull", pthread_get_stackaddr_np(z) != NULL);
		PI("sk9.z_size_pos", pthread_get_stacksize_np(z) > 0);
		PI("sk9.z_join", pthread_join(z, NULL));
	}
}

/* ---- naming buffers and sigwait variants 9 -------------------------- */

static void *
nm9_signaled(void *a)
{
	sigset_t s;
	int sig = 0;

	sigemptyset(&s);
	sigaddset(&s, SIGUSR1);
	*(int *)a = sigwait(&s, &sig);
	((int *)a)[1] = sig;
	return NULL;
}

static void
nm9_case(void)
{
	pthread_t t;
	char buf[128];
	int r[2] = { -1, -1 }, sig = 0;
	sigset_t s;

	PI("nm9.create", pthread_create(&t, NULL, noop_thread, NULL));
	memset(buf, 0, sizeof buf);
	PI("nm9.worker_get", pthread_getname_np(t, buf, sizeof buf));
	PI("nm9.worker_name_empty", buf[0] == 0);
	PI("nm9.setname", pthread_setname_np("abcdef"));
	memset(buf, 0, sizeof buf);
	PI("nm9.getname0", pthread_getname_np(pthread_self(), buf, 0));
	PI("nm9.getname1", pthread_getname_np(pthread_self(), buf, 1));
	PI("nm9.name1_empty", buf[0] == 0);
	PI("nm9.getname2", pthread_getname_np(pthread_self(), buf, 2));
	PI("nm9.name2_a", strcmp(buf, "a") == 0);
	PI("nm9.getname_full", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm9.name_full", strcmp(buf, "abcdef") == 0);
	PI("nm9.setname_utf8", pthread_setname_np("h\xc3\xa9llo"));
	memset(buf, 0, sizeof buf);
	PI("nm9.getname_utf8", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm9.name_utf8", strcmp(buf, "h\xc3\xa9llo") == 0);
	PI("nm9.setname_second", pthread_setname_np("second"));
	memset(buf, 0, sizeof buf);
	pthread_getname_np(pthread_self(), buf, sizeof buf);
	PI("nm9.name_second", strcmp(buf, "second") == 0);
	PI("nm9.join", pthread_join(t, NULL));

	sigemptyset(&s);
	PI("nm9.sigwait_empty", sigwait(&s, &sig));
	sigemptyset(&s);
	sigaddset(&s, SIGUSR1);
	PI("nm9.block_usr1", pthread_sigmask(SIG_BLOCK, &s, NULL));
	PI("nm9.create_signaled", pthread_create(&t, NULL, nm9_signaled, r));
	usleep(20000);
	kill(getpid(), SIGUSR1);
	PI("nm9.join_signaled", pthread_join(t, NULL));
	PI("nm9.sigwait_rc", r[0]);
	PI("nm9.sigwait_sig", r[1]);
	{
		pthread_t z;

		PI("nm9.z_create", pthread_create(&z, NULL, noop_thread, NULL));
		usleep(20000);
		PI("nm9.z_kill", pthread_kill(z, SIGUSR1));
		PI("nm9.z_join", pthread_join(z, NULL));
	}
	{
		/* pthread_join$NOCANCEL not exported anywhere: dlsym name is $ */
		int (*jn)(pthread_t, void **) =
		    (int (*)(pthread_t, void **))dlsym(RTLD_DEFAULT, "pthread_join$NOCANCEL");

		PI("nm9.jn_sym", jn != NULL);
	}
	{
		int (*sn)(const sigset_t *, int *) =
		    (int (*)(const sigset_t *, int *))dlsym(RTLD_DEFAULT, "sigwait$NOCANCEL");

		PI("nm9.sn_sym", sn != NULL);
	}
	PI("nm9.unblock_usr1", pthread_sigmask(SIG_UNBLOCK, &s, NULL));
}

/* ---- misc SPI 9 ------------------------------------------------------ */

static int ms9_exiting;

static void
ms9_exit_handler(void *a)
{
	(void)a;
	ms9_exiting = pthread_self_is_exiting_np();
}

static void *
ms9_exiting_worker(void *a)
{
	(void)a;
	pthread_cleanup_push(ms9_exit_handler, NULL);
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
ms9_case(void)
{
	pthread_t t, z;
	size_t cpu = (size_t)-1;
	long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
	uint64_t tid = 0;
	mach_port_t mt;
	int c, fd;

	PI("ms9.cpu_rc", pthread_cpu_number_np(&cpu));
	PI("ms9.cpu_in_range", cpu < (size_t)ncpu);
	PI("ms9.exiting_normal", pthread_self_is_exiting_np());
	ms9_exiting = -1;
	PI("ms9.ex_create", pthread_create(&t, NULL, ms9_exiting_worker, NULL));
	PI("ms9.ex_join", pthread_join(t, NULL));
	PI("ms9.exiting_in_handler", ms9_exiting);

	c = pthread_getconcurrency();
	PI("ms9.conc_default_ge0", c >= 0);
	PI("ms9.conc_set0", pthread_setconcurrency(0));
	PI("ms9.conc_set3", pthread_setconcurrency(3));
	PI("ms9.conc_get3", pthread_getconcurrency());
	PI("ms9.conc_set_neg", pthread_setconcurrency(-2));
	PI("ms9.conc_get_neg", pthread_getconcurrency());

	PI("ms9.chdir_empty", pthread_chdir_np(""));
	PI("ms9.chdir_empty_errno", errno);
	fd = open("/tmp", O_RDONLY | O_DIRECTORY);
	PI("ms9.open_tmp", fd >= 0);
	PI("ms9.fchdir_tmp", pthread_fchdir_np(fd));
	if (fd >= 0)
		close(fd);
	PI("ms9.chdir_root", pthread_chdir_np("/"));
	fd = open("/etc/hosts", O_RDONLY);
	PI("ms9.chdir_file", fd >= 0 ? pthread_chdir_np("/etc/hosts") : -2);
	if (fd >= 0)
		close(fd);

	PI("ms9.z_create", pthread_create(&z, NULL, noop_thread, NULL));
	usleep(20000);
	mt = pthread_mach_thread_np(z);
	PI("ms9.z_mach_port", mt != 0);
	PI("ms9.z_from_mach", pthread_from_mach_thread_np(mt) == z);
	PI("ms9.z_threadid", pthread_threadid_np(z, &tid));
	PI("ms9.z_threadid_pos", tid > 0);
	PI("ms9.z_join", pthread_join(z, NULL));
}

static void
ms9b_case(void)
{
	PI("ms9b.cpu_null", pthread_cpu_number_np(NULL));
}

/* ---- dlsym tranche 9 ------------------------------------------------- */

static void
dg9_case(void)
{
	static const char *names[] = {
		"_pthread_atfork_prepare",
		"_pthread_atfork_parent",
		"_pthread_atfork_child",
		"_pthread_atfork_prepare_handlers",
		"_pthread_atfork_parent_handlers",
		"_pthread_atfork_child_handlers",
		"_pthread_fork_prepare",
		"_pthread_fork_parent",
		"_pthread_fork_child",
		"_pthread_fork_child_postinit",
		"pthread_cpu_number_np",
		"pthread_self_is_exiting_np",
		"pthread_stack_frame_decode_np",
		"qos_class_main",
		"pthread_cond_wait$NOCANCEL",
		"pthread_cond_timedwait$NOCANCEL",
		"pthread_join$NOCANCEL",
		"sigwait$NOCANCEL",
		"__pthread_init",
		"__pthread_late_init",
		"start_wqthread",
		"thread_chkstk_darwin",
		"_pthread_set_self",
		"_pthread_mutex_enable_legacy_mode",
		"pthread_time_constraint_max_parallelism",
		"pthread_yield_np",
		"sched_get_priority_min",
		"sched_get_priority_max",
		"_pthread_workloop_create",
		"_pthread_workloop_destroy",
		"_pthread_set_properties_self",
		"_pthread_tsd_shared_cache_first",
		"_pthread_tsd_shared_cache_last",
		"_pthread_setspecific_static",
		"_pthread_qos_class_decode",
		"_pthread_qos_class_encode",
		"_pthread_sched_pri_decode",
		"_pthread_sched_pri_encode",
		"_pthread_exit_if_canceled",
		"_pthread_clear_qos_tsd",
		"_pthread_main_np",
		"_pthread_is_threaded",
		"_pthread_workqueue_supported",
		"pthread_layout_offsets",
		"__is_threaded",
		"__unix_conforming",
	};
	size_t i;

	for (i = 0; i < sizeof names / sizeof names[0]; i++) {
		char id[160];

		snprintf(id, sizeof id, "dg9.%s", names[i]);
		P("%s=%d", id, has(names[i]));
	}
}

static void
run_all(void)
{
	run("at9", at9_case);
	run("mx9", mx9_case);
	run("rw9", rw9_case);
	run("cd9", cd9_case);
	run("ok9", ok9_case);
	run("cl9", cl9_case);
	run("qo9", qo9_case);
	run("qo9b", qo9b_case);
	run("sm9", sm9_case);
	run("fx9", fx9_case);
	run("cn9", cn9_case);
	run("sk9", sk9_case);
	run("nm9", nm9_case);
	run("ms9", ms9_case);
	run("ms9b", ms9b_case);
	run("dg9", dg9_case);
}

static int
guest_extra_symbol(const char *g, const char *o)
{
	const char *ge, *oe;

	if (strncmp(g, "dg9.", 4) != 0 || strncmp(o, "dg9.", 4) != 0)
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
		P("C315-SURVEY golden=missing %s", golden_path);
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
		P("C315-KNOWN guest-extra=%d", known);
	P("C315-SURVEY lines=%d diffs=%d", n, diffs);
	P("C315-%s", diffs == 0 ? "PASS" : "FAIL");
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

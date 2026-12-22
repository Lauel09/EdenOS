/*
 * C310: libsystem_pthread breadth 13 - differential probe for the layer C303
 * left unpinned: attr matrix edges, mutex protocol/ownership, rwlock recursion
 * and destroy, cond attrs/timeouts/broadcast, once/key guards, key exhaustion,
 * TSD destructor iterations, 300-deep cleanup split between pop and exit, QoS
 * attr/override/role corners, semaphore names and timeouts, fork (atfork
 * traces, TSD at exit vs _exit, read lock across fork, pending cancel), the
 * cancellation state machine, stack edges, naming/sigmask, misc SPI and the
 * next dlsym tranche.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing are
 * printed. Every case runs in a forked child so a crash or deadlock in one
 * area cannot truncate the rest.
 *
 * Usage: C310-probe                 print all checks
 *        C310-probe --check GOLDEN  compare with the host golden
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
extern int pthread_current_stack_contains_np(const void *, size_t);
extern int sem_timedwait(sem_t * __restrict, const struct timespec * __restrict);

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

/* ---- attr matrix edges 8 ---------------------------------------------- */

static void
at8_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct sched_param sp;
	int v;
	size_t sz;
	void *sa;
	void *mbuf;
	const size_t pgsz = (size_t)getpagesize();


	PI("at8.stack_min", PTHREAD_STACK_MIN);
	PI("at8.keys_max", PTHREAD_KEYS_MAX);
	PI("at8.dtor_iters", PTHREAD_DESTRUCTOR_ITERATIONS);
	PI("at8.page_size_16k", pgsz == 16384);
	PI("at8.init", pthread_attr_init(&a));
	PI("at8.getdetach_default", pthread_attr_getdetachstate(&a, &v));
	PI("at8.detach_default", v);
	PI("at8.setdetach_detached", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED));
	PI("at8.getdetach_detached", pthread_attr_getdetachstate(&a, &v));
	PI("at8.detach_detached", v);
	PI("at8.setdetach_bad", pthread_attr_setdetachstate(&a, 42));
	PI("at8.getdetach_bad", pthread_attr_getdetachstate(&a, &v));
	PI("at8.detach_bad", v);
	PI("at8.setinherit_explicit", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("at8.getinherit_explicit", pthread_attr_getinheritsched(&a, &v));
	PI("at8.inherit_explicit", v);
	PI("at8.setinherit_bad", pthread_attr_setinheritsched(&a, 7));
	PI("at8.getinherit_bad", pthread_attr_getinheritsched(&a, &v));
	PI("at8.inherit_bad", v);
	PI("at8.getscope_default", pthread_attr_getscope(&a, &v));
	PI("at8.scope_default", v);
	PI("at8.setscope_process", pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS));
	PI("at8.getscope_process", pthread_attr_getscope(&a, &v));
	PI("at8.scope_process", v);
	PI("at8.setscope_system", pthread_attr_setscope(&a, PTHREAD_SCOPE_SYSTEM));
	PI("at8.getscope_system", pthread_attr_getscope(&a, &v));
	PI("at8.scope_system", v);
	PI("at8.setscope_bad", pthread_attr_setscope(&a, 9));
	PI("at8.getschedpolicy_default", pthread_attr_getschedpolicy(&a, &v));
	PI("at8.policy_default", v);
	PI("at8.setschedpolicy_other", pthread_attr_setschedpolicy(&a, SCHED_OTHER));
	PI("at8.getschedpolicy_other", pthread_attr_getschedpolicy(&a, &v));
	PI("at8.policy_other", v);
	PI("at8.setschedpolicy_rr", pthread_attr_setschedpolicy(&a, SCHED_RR));
	PI("at8.getschedpolicy_rr", pthread_attr_getschedpolicy(&a, &v));
	PI("at8.policy_rr", v);
	PI("at8.setschedpolicy_fifo", pthread_attr_setschedpolicy(&a, SCHED_FIFO));
	PI("at8.getschedpolicy_fifo", pthread_attr_getschedpolicy(&a, &v));
	PI("at8.policy_fifo", v);
	PI("at8.setschedpolicy_bad", pthread_attr_setschedpolicy(&a, 99));
	PI("at8.getschedpolicy_bad", pthread_attr_getschedpolicy(&a, &v));
	PI("at8.policy_bad", v);
	memset(&sp, 0, sizeof sp);
	PI("at8.getparam_default", pthread_attr_getschedparam(&a, &sp));
	PI("at8.param_default", sp.sched_priority);
	sp.sched_priority = 1;
	PI("at8.setparam_1", pthread_attr_setschedparam(&a, &sp));
	PI("at8.getparam_1", pthread_attr_getschedparam(&a, &sp));
	PI("at8.param_1", sp.sched_priority);
	sp.sched_priority = 99;
	PI("at8.setparam_99", pthread_attr_setschedparam(&a, &sp));
	PI("at8.getparam_99", pthread_attr_getschedparam(&a, &sp));
	PI("at8.param_99", sp.sched_priority);
	PI("at8.getstack_default", pthread_attr_getstack(&a, &sa, &sz));
	PI("at8.stack_default_null", sa == NULL);
	PI("at8.stack_default_pos", sz > 0);
	PI("at8.getstacksize_default", pthread_attr_getstacksize(&a, &sz));
	PI("at8.stacksize_default", (long long)sz);
	PI("at8.setstacksize_min", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	PI("at8.getstacksize_min", pthread_attr_getstacksize(&a, &sz));
	PI("at8.stacksize_min", (long long)sz);
	PI("at8.setstacksize_minminus", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN - 1));
	PI("at8.getstacksize_minminus", pthread_attr_getstacksize(&a, &sz));
	PI("at8.stacksize_minminus", (long long)sz);
	PI("at8.setstacksize_64k", pthread_attr_setstacksize(&a, 65536));
	PI("at8.getstacksize_64k", pthread_attr_getstacksize(&a, &sz));
	PI("at8.stacksize_64k", (long long)sz);
	PI("at8.setstacksize_64k1", pthread_attr_setstacksize(&a, 65537));
	PI("at8.getstacksize_64k1", pthread_attr_getstacksize(&a, &sz));
	PI("at8.stacksize_64k1", (long long)sz);
	PI("at8.setguardsize_0", pthread_attr_setguardsize(&a, 0));
	PI("at8.getguardsize_0", pthread_attr_getguardsize(&a, &sz));
	PI("at8.guardsize_0", (long long)sz);
	PI("at8.setguardsize_1", pthread_attr_setguardsize(&a, 1));
	PI("at8.getguardsize_1", pthread_attr_getguardsize(&a, &sz));
	PI("at8.guardsize_1", (long long)sz);
	PI("at8.setguardsize_pg", pthread_attr_setguardsize(&a, pgsz));
	PI("at8.getguardsize_pg", pthread_attr_getguardsize(&a, &sz));
	PI("at8.guardsize_pg", (long long)sz);
	mbuf = mmap(NULL, 2 * pgsz, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	PI("at8.mmap", mbuf != MAP_FAILED);
	PI("at8.setstackaddr", pthread_attr_setstackaddr(&a, mbuf));
	PI("at8.getstack_addr", pthread_attr_getstack(&a, &sa, &sz));
	PI("at8.stack_addr_is_mbuf", sa == mbuf);
	PI("at8.stack_size_after_addr", (long long)sz);
	PI("at8.setstack", pthread_attr_setstack(&a, mbuf, 2 * pgsz));
	PI("at8.getstack_set", pthread_attr_getstack(&a, &sa, &sz));
	PI("at8.stack_set_addr", sa == mbuf);
	PI("at8.stack_set_size", (long long)sz);
	PI("at8.setdetach_joinable", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_JOINABLE));
	PI("at8.create_custom", pthread_create(&t, &a, noop_thread, NULL));
	PI("at8.get_stacksize_custom", pthread_get_stacksize_np(t) >= 2 * pgsz);
	PI("at8.get_stackaddr_custom_top", pthread_get_stackaddr_np(t) == (char *)mbuf + 2 * pgsz);
	PI("at8.join_custom", pthread_join(t, NULL));
	PI("at8.destroy", pthread_attr_destroy(&a));
	munmap(mbuf, 2 * pgsz);
}

/* ---- mutex protocol / ownership 8 ------------------------------------- */

static pthread_mutex_t mx8_m;
static int mx8_rc;

static void *
mx8_lock(void *p)
{
	(void)p;
	mx8_rc = pthread_mutex_lock(&mx8_m);
	return NULL;
}

static void *
mx8_unlock(void *p)
{
	(void)p;
	mx8_rc = pthread_mutex_unlock(&mx8_m);
	return NULL;
}

static void *
mx8_trylock(void *p)
{
	(void)p;
	mx8_rc = pthread_mutex_trylock(&mx8_m);
	return NULL;
}

static int
mx8_run(void *(*fn)(void *))
{
	pthread_t t;
	int rc = pthread_create(&t, NULL, fn, NULL);

	if (rc != 0)
		return -rc;
	pthread_join(t, NULL);
	return mx8_rc;
}

static void
mx8_case(void)
{
	pthread_mutexattr_t a;
	int v;

	PI("mx8.attr_init", pthread_mutexattr_init(&a));
	PI("mx8.gettype", pthread_mutexattr_gettype(&a, &v));
	PI("mx8.type_default", v);
	PI("mx8.getprotocol", pthread_mutexattr_getprotocol(&a, &v));
	PI("mx8.protocol_default", v);
	PI("mx8.getpolicy", pthread_mutexattr_getpolicy_np(&a, &v));
	PI("mx8.policy_default", v);
	PI("mx8.getpshared", pthread_mutexattr_getpshared(&a, &v));
	PI("mx8.pshared_default", v);
	PI("mx8.getprio", pthread_mutexattr_getprioceiling(&a, &v));
	PI("mx8.prio_default", v);
	PI("mx8.setprotocol_inherit", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT));
	PI("mx8.getprotocol_inherit", pthread_mutexattr_getprotocol(&a, &v));
	PI("mx8.protocol_inherit", v);
	PI("mx8.setprotocol_protect", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_PROTECT));
	PI("mx8.getprotocol_protect", pthread_mutexattr_getprotocol(&a, &v));
	PI("mx8.protocol_protect", v);
	PI("mx8.setprotocol_bad", pthread_mutexattr_setprotocol(&a, 77));
	PI("mx8.getprotocol_bad", pthread_mutexattr_getprotocol(&a, &v));
	PI("mx8.protocol_bad", v);
	PI("mx8.setpolicy_fair", pthread_mutexattr_setpolicy_np(&a, PTHREAD_MUTEX_POLICY_FAIRSHARE_NP));
	PI("mx8.getpolicy_fair", pthread_mutexattr_getpolicy_np(&a, &v));
	PI("mx8.policy_fair", v);
	PI("mx8.setpolicy_first", pthread_mutexattr_setpolicy_np(&a, PTHREAD_MUTEX_POLICY_FIRSTFIT_NP));
	PI("mx8.getpolicy_first", pthread_mutexattr_getpolicy_np(&a, &v));
	PI("mx8.policy_first", v);
	PI("mx8.setpolicy_bad", pthread_mutexattr_setpolicy_np(&a, 99));
	PI("mx8.getpolicy_bad", pthread_mutexattr_getpolicy_np(&a, &v));
	PI("mx8.policy_bad", v);
	PI("mx8.setpshared_shared", pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED));
	PI("mx8.getpshared_shared", pthread_mutexattr_getpshared(&a, &v));
	PI("mx8.pshared_shared", v);
	PI("mx8.setpshared_bad", pthread_mutexattr_setpshared(&a, 3));
	PI("mx8.getpshared_bad", pthread_mutexattr_getpshared(&a, &v));
	PI("mx8.pshared_bad", v);
	PI("mx8.setpshared_priv", pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_PRIVATE));
	PI("mx8.setprio_20", pthread_mutexattr_setprioceiling(&a, 20));
	PI("mx8.getprio_20", pthread_mutexattr_getprioceiling(&a, &v));
	PI("mx8.prio_20", v);
	PI("mx8.setprio_64", pthread_mutexattr_setprioceiling(&a, 64));
	PI("mx8.getprio_64", pthread_mutexattr_getprioceiling(&a, &v));
	PI("mx8.prio_64", v);
	PI("mx8.init_protect", pthread_mutex_init(&mx8_m, &a));
	PI("mx8.mx_getprio", pthread_mutex_getprioceiling(&mx8_m, &v));
	PI("mx8.mx_prio", v);
	v = -1;
	PI("mx8.mx_setprio", pthread_mutex_setprioceiling(&mx8_m, 15, &v));
	PI("mx8.mx_setprio_old", v);
	PI("mx8.mx_getprio2", pthread_mutex_getprioceiling(&mx8_m, &v));
	PI("mx8.mx_prio2", v);
	PI("mx8.mx_destroy_protect", pthread_mutex_destroy(&mx8_m));

	PI("mx8.init_plain", pthread_mutex_init(&mx8_m, NULL));
	PI("mx8.lock_main", pthread_mutex_lock(&mx8_m));
	PI("mx8.worker_trylock_held", mx8_run(mx8_trylock));
	PI("mx8.worker_unlock_nonowner", mx8_run(mx8_unlock));
	PI("mx8.unlock_main", pthread_mutex_unlock(&mx8_m));
	PI("mx8.trylock_self_free", pthread_mutex_trylock(&mx8_m));
	PI("mx8.trylock_self_held", pthread_mutex_trylock(&mx8_m));
	PI("mx8.unlock_self", pthread_mutex_unlock(&mx8_m));
	PI("mx8.unlock_extra", pthread_mutex_unlock(&mx8_m));
	PI("mx8.destroy_plain", pthread_mutex_destroy(&mx8_m));
	PI("mx8.destroy_again", pthread_mutex_destroy(&mx8_m));

	PI("mx8.settype_errorcheck", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK));
	PI("mx8.gettype_errorcheck", pthread_mutexattr_gettype(&a, &v));
	PI("mx8.type_errorcheck", v);
	PI("mx8.init_ec", pthread_mutex_init(&mx8_m, &a));
	PI("mx8.ec_lock", pthread_mutex_lock(&mx8_m));
	PI("mx8.ec_relock", pthread_mutex_lock(&mx8_m));
	PI("mx8.ec_trylock_self", pthread_mutex_trylock(&mx8_m));
	PI("mx8.ec_worker_try", mx8_run(mx8_trylock));
	PI("mx8.ec_worker_unlock", mx8_run(mx8_unlock));
	PI("mx8.ec_unlock", pthread_mutex_unlock(&mx8_m));
	PI("mx8.ec_unlock_extra", pthread_mutex_unlock(&mx8_m));
	PI("mx8.ec_destroy", pthread_mutex_destroy(&mx8_m));

	PI("mx8.settype_recursive", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE));
	PI("mx8.gettype_recursive", pthread_mutexattr_gettype(&a, &v));
	PI("mx8.type_recursive", v);
	PI("mx8.init_rec", pthread_mutex_init(&mx8_m, &a));
	PI("mx8.rec_lock1", pthread_mutex_lock(&mx8_m));
	PI("mx8.rec_lock2", pthread_mutex_lock(&mx8_m));
	PI("mx8.rec_trylock_self", pthread_mutex_trylock(&mx8_m));
	PI("mx8.rec_worker_try", mx8_run(mx8_trylock));
	PI("mx8.rec_unlock1", pthread_mutex_unlock(&mx8_m));
	PI("mx8.rec_unlock2", pthread_mutex_unlock(&mx8_m));
	PI("mx8.rec_unlock3", pthread_mutex_unlock(&mx8_m));
	PI("mx8.rec_unlock4", pthread_mutex_unlock(&mx8_m));
	PI("mx8.rec_destroy", pthread_mutex_destroy(&mx8_m));

	PI("mx8.settype_bad", pthread_mutexattr_settype(&a, 42));
	PI("mx8.gettype_bad", pthread_mutexattr_gettype(&a, &v));
	PI("mx8.type_bad", v);
	PI("mx8.attr_destroy", pthread_mutexattr_destroy(&a));

	PI("mx8.init_lock_destroy", pthread_mutex_init(&mx8_m, NULL));
	PI("mx8.lock_for_destroy", pthread_mutex_lock(&mx8_m));
	PI("mx8.destroy_locked", pthread_mutex_destroy(&mx8_m));
	PI("mx8.unlock_for_destroy", pthread_mutex_unlock(&mx8_m));
	PI("mx8.destroy_unlocked", pthread_mutex_destroy(&mx8_m));
}

/* ---- rwlock recursion / destroy 8 ------------------------------------ */

static pthread_rwlock_t rw8_rw;
static pthread_mutex_t rw8_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t rw8_c = PTHREAD_COND_INITIALIZER;
static int rw8_stage;

static void
rw8_wait_stage(int s)
{
	pthread_mutex_lock(&rw8_m);
	while (rw8_stage < s)
		pthread_cond_wait(&rw8_c, &rw8_m);
	pthread_mutex_unlock(&rw8_m);
}

static void
rw8_set_stage(int s)
{
	pthread_mutex_lock(&rw8_m);
	rw8_stage = s;
	pthread_cond_broadcast(&rw8_c);
	pthread_mutex_unlock(&rw8_m);
}

static void *
rw8_reader(void *p)
{
	(void)p;
	pthread_rwlock_rdlock(&rw8_rw);
	rw8_set_stage(1);
	rw8_wait_stage(2);
	pthread_rwlock_unlock(&rw8_rw);
	return NULL;
}

static void
rw8_case(void)
{
	pthread_rwlockattr_t ra;
	pthread_rwlock_t rw;
	pthread_t t;
	int v;

	PI("rw8.attr_init", pthread_rwlockattr_init(&ra));
	PI("rw8.attr_getpshared", pthread_rwlockattr_getpshared(&ra, &v));
	PI("rw8.pshared_default", v);
	PI("rw8.attr_setpshared", pthread_rwlockattr_setpshared(&ra, PTHREAD_PROCESS_SHARED));
	PI("rw8.attr_getpshared2", pthread_rwlockattr_getpshared(&ra, &v));
	PI("rw8.pshared_shared", v);
	PI("rw8.attr_setpshared_bad", pthread_rwlockattr_setpshared(&ra, 42));
	PI("rw8.attr_getpshared3", pthread_rwlockattr_getpshared(&ra, &v));
	PI("rw8.pshared_bad", v);
	PI("rw8.attr_setpshared_priv", pthread_rwlockattr_setpshared(&ra, PTHREAD_PROCESS_PRIVATE));
	PI("rw8.init_attr", pthread_rwlock_init(&rw, &ra));
	PI("rw8.attr_destroy", pthread_rwlockattr_destroy(&ra));

	PI("rw8.rd1", pthread_rwlock_rdlock(&rw));
	PI("rw8.rd2", pthread_rwlock_rdlock(&rw));
	PI("rw8.rd3", pthread_rwlock_rdlock(&rw));
	PI("rw8.un1", pthread_rwlock_unlock(&rw));
	PI("rw8.un2", pthread_rwlock_unlock(&rw));
	PI("rw8.un3", pthread_rwlock_unlock(&rw));
	PI("rw8.un_extra", pthread_rwlock_unlock(&rw));

	PI("rw8.wr", pthread_rwlock_wrlock(&rw));
	PI("rw8.tryrd_while_wr", pthread_rwlock_tryrdlock(&rw));
	PI("rw8.trywr_while_wr", pthread_rwlock_trywrlock(&rw));
	PI("rw8.un_wr", pthread_rwlock_unlock(&rw));
	PI("rw8.destroy", pthread_rwlock_destroy(&rw));
	PI("rw8.destroy_again", pthread_rwlock_destroy(&rw));

	PI("rw8.init2", pthread_rwlock_init(&rw8_rw, NULL));
	PI("rw8.create_reader", pthread_create(&t, NULL, rw8_reader, NULL));
	rw8_wait_stage(1);
	PI("rw8.trywr_reader", pthread_rwlock_trywrlock(&rw8_rw));
	PI("rw8.rd_reader", pthread_rwlock_rdlock(&rw8_rw));
	PI("rw8.un_reader", pthread_rwlock_unlock(&rw8_rw));
	PI("rw8.destroy_held", pthread_rwlock_destroy(&rw8_rw));
	rw8_set_stage(2);
	PI("rw8.join_reader", pthread_join(t, NULL));
	PI("rw8.destroy_after", pthread_rwlock_destroy(&rw8_rw));
	PI("rw8.timedrd_absent", has("pthread_rwlock_timedrdlock"));
	PI("rw8.timedwr_absent", has("pthread_rwlock_timedwrlock"));
}

/* ---- cond attrs / timeouts / broadcast 8 ------------------------------ */

static pthread_mutex_t cd8_m;
static pthread_cond_t cd8_c;
static int cd8_done, cd8_waiting, cd8_woke;

static void *
cd8_waiter(void *p)
{
	(void)p;
	pthread_mutex_lock(&cd8_m);
	cd8_waiting++;
	while (!cd8_done)
		pthread_cond_wait(&cd8_c, &cd8_m);
	cd8_woke++;
	pthread_mutex_unlock(&cd8_m);
	return NULL;
}

static void
cd8_case(void)
{
	pthread_condattr_t ca;
	pthread_cond_t c;
	pthread_mutex_t m;
	pthread_t t1, t2;
	struct timespec ts;
	int v;

	PI("cd8.attr_init", pthread_condattr_init(&ca));
	PI("cd8.attr_getpshared", pthread_condattr_getpshared(&ca, &v));
	PI("cd8.pshared_default", v);
	PI("cd8.attr_setpshared", pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED));
	PI("cd8.attr_getpshared2", pthread_condattr_getpshared(&ca, &v));
	PI("cd8.pshared_shared", v);
	PI("cd8.attr_setpshared_bad", pthread_condattr_setpshared(&ca, 42));
	PI("cd8.attr_getpshared3", pthread_condattr_getpshared(&ca, &v));
	PI("cd8.pshared_bad", v);
	PI("cd8.clock_set_absent", has("pthread_condattr_setclock"));
	PI("cd8.clock_get_absent", has("pthread_condattr_getclock"));
	PI("cd8.init_attr", pthread_cond_init(&c, &ca));
	PI("cd8.mutex_init", pthread_mutex_init(&m, NULL));

	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	pthread_mutex_lock(&m);
	PI("cd8.timedwait_past", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	PI("cd8.timedwait_nsec_bad", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	PI("cd8.timedwait_rel_zero", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	PI("cd8.timedwait_rel_bad", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	PI("cd8.timedwait_mono_absent", has("pthread_cond_timedwait_monotonic_np"));
	pthread_mutex_unlock(&m);
	PI("cd8.signal_none", pthread_cond_signal(&c));
	PI("cd8.broadcast_none", pthread_cond_broadcast(&c));
	PI("cd8.destroy", pthread_cond_destroy(&c));
	PI("cd8.mutex_destroy", pthread_mutex_destroy(&m));
	PI("cd8.attr_destroy", pthread_condattr_destroy(&ca));
	PI("cd8.destroy_again", pthread_cond_destroy(&c));

	PI("cd8.m_init", pthread_mutex_init(&cd8_m, NULL));
	PI("cd8.c_init", pthread_cond_init(&cd8_c, NULL));
	cd8_done = cd8_waiting = cd8_woke = 0;
	PI("cd8.create1", pthread_create(&t1, NULL, cd8_waiter, NULL));
	PI("cd8.create2", pthread_create(&t2, NULL, cd8_waiter, NULL));
	for (;;) {
		pthread_mutex_lock(&cd8_m);
		if (cd8_waiting == 2) {
			cd8_done = 1;
			pthread_cond_broadcast(&cd8_c);
			pthread_mutex_unlock(&cd8_m);
			break;
		}
		pthread_mutex_unlock(&cd8_m);
		sched_yield();
	}
	PI("cd8.join1", pthread_join(t1, NULL));
	PI("cd8.join2", pthread_join(t2, NULL));
	PI("cd8.broadcast_woke", cd8_woke);
	PI("cd8.c_destroy", pthread_cond_destroy(&cd8_c));
	PI("cd8.m_destroy", pthread_mutex_destroy(&cd8_m));
}

/* ---- once / key guards 8 ---------------------------------------------- */

static pthread_once_t ok8_once = PTHREAD_ONCE_INIT;
static pthread_once_t ok8_once2 = PTHREAD_ONCE_INIT;
static int ok8_n, ok8_n2;

static void
ok8_init(void)
{
	ok8_n++;
}

static void
ok8_init2(void)
{
	ok8_n2++;
}

static void *
ok8_once_thread(void *p)
{
	(void)p;
	pthread_once(&ok8_once2, ok8_init2);
	return NULL;
}

static void
ok8_case(void)
{
	pthread_key_t k;
	pthread_t t;
	int i;

	ok8_n = 0;
	PI("ok8.once1", pthread_once(&ok8_once, ok8_init));
	PI("ok8.once2", pthread_once(&ok8_once, ok8_init));
	PI("ok8.once_cnt", ok8_n);
	ok8_n2 = 0;
	for (i = 0; i < 5; i++) {
		PI("ok8.create_once", pthread_create(&t, NULL, ok8_once_thread, NULL));
		PI("ok8.join_once", pthread_join(t, NULL));
	}
	PI("ok8.once2_cnt", ok8_n2);

	PI("ok8.key_create", pthread_key_create(&k, NULL));
	PI("ok8.key_get_null", pthread_getspecific(k) == NULL);
	PI("ok8.key_set", pthread_setspecific(k, &ok8_n));
	PI("ok8.key_get_same", pthread_getspecific(k) == &ok8_n);
	PI("ok8.key_set_big", pthread_setspecific((pthread_key_t)100000, &ok8_n));
	PI("ok8.key_get_big_null", pthread_getspecific((pthread_key_t)100000) == NULL);
	PI("ok8.key_delete", pthread_key_delete(k));
	PI("ok8.key_get_deleted_null", pthread_getspecific(k) == NULL);
	PI("ok8.key_delete_again", pthread_key_delete(k));
	PI("ok8.key_init_0", pthread_key_init_np(0, NULL));
	PI("ok8.key_init_1", pthread_key_init_np(1, NULL));
	PI("ok8.key_init_511", pthread_key_init_np(511, NULL));
	PI("ok8.key_init_512", pthread_key_init_np(512, NULL));
	PI("ok8.key_init_neg", pthread_key_init_np(-1, NULL));
}

/* ---- key exhaustion / TSD destructor iterations 8 -------------------- */

static pthread_key_t ok8b_k, ok8b_k2;
static int ok8b_iters, ok8b_iters2;

static void
ok8b_dtor(void *v)
{
	ok8b_iters++;
	pthread_setspecific(ok8b_k, v);
}

static void
ok8b_dtor2(void *v)
{
	(void)v;
	ok8b_iters2++;
}

static void *
ok8b_thread(void *p)
{
	(void)p;
	pthread_setspecific(ok8b_k, (void *)1);
	pthread_setspecific(ok8b_k2, (void *)2);
	return NULL;
}

static void
ok8b_case(void)
{
	pthread_t t;
	pthread_key_t kk;
	int n = 0, rc = 0;

	PI("ok8b.create_k", pthread_key_create(&ok8b_k, ok8b_dtor));
	PI("ok8b.create_k2", pthread_key_create(&ok8b_k2, ok8b_dtor2));
	PI("ok8b.create_t", pthread_create(&t, NULL, ok8b_thread, NULL));
	PI("ok8b.join_t", pthread_join(t, NULL));
	PI("ok8b.rearm_iters", ok8b_iters);
	PI("ok8b.once_iters", ok8b_iters2);

	while (n < 1000) {
		rc = pthread_key_create(&kk, NULL);
		if (rc != 0)
			break;
		n++;
	}
	PI("ok8b.exhaust_rc", rc);
	PI("ok8b.exhaust_at_least_128", n >= 128);
	PI("ok8b.exhaust_max", n == PTHREAD_KEYS_MAX);
}

/* ---- cleanup depth 300 split pop / exit 8 ---------------------------- */

static int cl8_cnt, cl8_first, cl8_last;

static void
cl8_h(void *a)
{
	int v = (int)(intptr_t)a;

	if (cl8_cnt == 0)
		cl8_first = v;
	cl8_last = v;
	cl8_cnt++;
}

static void
cl8_deep(int n, int live)
{
	pthread_cleanup_push(cl8_h, (void *)(intptr_t)n);
	if (n > 1)
		cl8_deep(n - 1, live);
	pthread_cleanup_pop(n <= live ? 1 : 0);
}

static void *
cl8_exit_thread(void *a)
{
	(void)a;
	cl8_deep(300, 50);
	pthread_exit(NULL);
	return NULL;
}

static void
cl8_case(void)
{
	pthread_t t;

	cl8_cnt = cl8_first = cl8_last = 0;
	cl8_deep(300, 300);
	PI("cl8.pop_all_cnt", cl8_cnt);
	PI("cl8.pop_all_first", cl8_first);
	PI("cl8.pop_all_last", cl8_last);

	cl8_cnt = cl8_first = cl8_last = 0;
	PI("cl8.create", pthread_create(&t, NULL, cl8_exit_thread, NULL));
	PI("cl8.join", pthread_join(t, NULL));
	PI("cl8.exit_cnt", cl8_cnt);
	PI("cl8.exit_first", cl8_first);
	PI("cl8.exit_last", cl8_last);
}

/* ---- QoS attr / on-thread / override 8 ------------------------------- */

static qos_class_t qo8_w_class;
static int qo8_w_rp;

static void *
qo8_worker(void *p)
{
	(void)p;
	pthread_get_qos_class_np(pthread_self(), &qo8_w_class, &qo8_w_rp);
	return NULL;
}

static void
qo8_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	qos_class_t q;
	int rp, rc;

	PI("qo8.class_ui", QOS_CLASS_USER_INTERACTIVE);
	PI("qo8.class_ui_init", QOS_CLASS_USER_INITIATED);
	PI("qo8.class_def", QOS_CLASS_DEFAULT);
	PI("qo8.class_util", QOS_CLASS_UTILITY);
	PI("qo8.class_bg", QOS_CLASS_BACKGROUND);
	PI("qo8.class_unspec", QOS_CLASS_UNSPECIFIED);
	PI("qo8.attr_init", pthread_attr_init(&a));
	q = (qos_class_t)-1;
	rp = -1;
	PI("qo8.attr_get_default", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_default_class", q);
	PI("qo8.attr_default_rp", rp);
	PI("qo8.attr_set_ui", pthread_attr_set_qos_class_np(&a, QOS_CLASS_USER_INTERACTIVE, 0));
	PI("qo8.attr_get_ui", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_ui_class", q);
	PI("qo8.attr_ui_rp", rp);
	PI("qo8.attr_set_bg", pthread_attr_set_qos_class_np(&a, QOS_CLASS_BACKGROUND, 0));
	PI("qo8.attr_get_bg", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_bg_class", q);
	PI("qo8.attr_set_unspec", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UNSPECIFIED, 0));
	PI("qo8.attr_get_unspec", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_unspec_class", q);
	PI("qo8.attr_set_rp16", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 16));
	PI("qo8.attr_get_rp16", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_rp16_class", q);
	PI("qo8.attr_rp16_rp", rp);
	PI("qo8.attr_set_rpn16", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, -16));
	PI("qo8.attr_get_rpn16", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_rpn16_class", q);
	PI("qo8.attr_rpn16_rp", rp);
	PI("qo8.attr_set_rp15", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 15));
	PI("qo8.attr_get_rp15", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_rp15_rp", rp);
	PI("qo8.attr_set_rpn15", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, -15));
	PI("qo8.attr_get_rpn15", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_rpn15_rp", rp);
	PI("qo8.attr_set_badclass", pthread_attr_set_qos_class_np(&a, (qos_class_t)2, 0));
	PI("qo8.attr_get_badclass", pthread_attr_get_qos_class_np(&a, &q, &rp));
	PI("qo8.attr_badclass_class", q);
	PI("qo8.attr_set_util", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 0));
	qo8_w_class = QOS_CLASS_UNSPECIFIED;
	qo8_w_rp = -1;
	PI("qo8.create_util", pthread_create(&t, &a, qo8_worker, NULL));
	PI("qo8.join_util", pthread_join(t, NULL));
	PI("qo8.w_util_class", qo8_w_class);
	PI("qo8.w_util_rp", qo8_w_rp);
	PI("qo8.attr_destroy", pthread_attr_destroy(&a));
	qo8_w_class = QOS_CLASS_UNSPECIFIED;
	PI("qo8.create_def", pthread_create(&t, NULL, qo8_worker, NULL));
	PI("qo8.join_def", pthread_join(t, NULL));
	PI("qo8.w_def_class", qo8_w_class);
	PI("qo8.get_self", pthread_get_qos_class_np(pthread_self(), &q, &rp));
	PI("qo8.self_class", q);
	PI("qo8.self_rp", rp);
	PI("qo8.self_class_fn", qos_class_self());
	rc = pthread_qos_max_parallelism(QOS_CLASS_DEFAULT, 0);
	PI("qo8.max_par_pos", rc > 0);
}

/* ---- QoS override / role / double end 8 ------------------------------ */

static pthread_mutex_t qo8b_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t qo8b_c = PTHREAD_COND_INITIALIZER;
static int qo8b_done;

static void *
qo8b_waiter(void *p)
{
	(void)p;
	pthread_mutex_lock(&qo8b_m);
	while (!qo8b_done)
		pthread_cond_wait(&qo8b_c, &qo8b_m);
	pthread_mutex_unlock(&qo8b_m);
	return NULL;
}

static int qo8r_fp, qo8r_ts, qo8r_ac, qo8r_amx;

static void *
qo8r_worker(void *p)
{
	(void)p;
	qo8r_fp = pthread_set_fixedpriority_self();
	qo8r_ts = pthread_set_timeshare_self();
	qo8r_ac = pthread_prefer_alternate_cluster_self();
	qo8r_amx = pthread_prefer_alternate_amx_self();
	return NULL;
}

static void
qo8b_case(void)
{
	pthread_t t;
	qos_class_t q;
	int rp;
	pthread_override_t ov1, ov2;

	PI("qo8b.create", pthread_create(&t, NULL, qo8b_waiter, NULL));
	PI("qo8b.get", pthread_get_qos_class_np(t, &q, &rp));
	PI("qo8b.get_class", q);
	PI("qo8b.set_util", pthread_set_qos_class_np(t, QOS_CLASS_UTILITY, 0));
	PI("qo8b.get_util", pthread_get_qos_class_np(t, &q, &rp));
	PI("qo8b.util_class", q);
	ov1 = pthread_override_qos_class_start_np(t, QOS_CLASS_USER_INTERACTIVE, 0);
	PI("qo8b.ov1_nonnull", ov1 != NULL);
	PI("qo8b.get_ov1", pthread_get_qos_class_np(t, &q, &rp));
	PI("qo8b.ov1_class", q);
	ov2 = pthread_override_qos_class_start_np(t, QOS_CLASS_USER_INITIATED, 0);
	PI("qo8b.ov2_nonnull", ov2 != NULL);
	PI("qo8b.end_ov2", pthread_override_qos_class_end_np(ov2));
	PI("qo8b.end_ov1", pthread_override_qos_class_end_np(ov1));
	PI("qo8b.set_badclass", pthread_set_qos_class_np(t, (qos_class_t)2, 0));
	PI("qo8b.set_rp16", pthread_set_qos_class_np(t, QOS_CLASS_UTILITY, 16));
	PI("qo8b.set_rpn16", pthread_set_qos_class_np(t, QOS_CLASS_UTILITY, -16));
	PI("qo8b.get_after", pthread_get_qos_class_np(t, &q, &rp));
	PI("qo8b.after_class", q);
	PI("qo8b.after_rp", rp);
	pthread_mutex_lock(&qo8b_m);
	qo8b_done = 1;
	pthread_cond_broadcast(&qo8b_c);
	pthread_mutex_unlock(&qo8b_m);
	PI("qo8b.join", pthread_join(t, NULL));
}

static void
qo8c_case(void)
{
	pthread_t t = pthread_self();
	pthread_override_t ov = pthread_override_qos_class_start_np(t, QOS_CLASS_UTILITY, 0);

	PI("qo8c.ov_nonnull", ov != NULL);
	PI("qo8c.end", pthread_override_qos_class_end_np(ov));
	PI("qo8c.end_again", pthread_override_qos_class_end_np(ov));
}

static void
qo8r_case(void)
{
	pthread_t t;

	PI("qo8r.create", pthread_create(&t, NULL, qo8r_worker, NULL));
	PI("qo8r.join", pthread_join(t, NULL));
	PI("qo8r.fixedpriority", qo8r_fp);
	PI("qo8r.timeshare", qo8r_ts);
	PI("qo8r.alt_cluster", qo8r_ac);
	PI("qo8r.alt_amx", qo8r_amx);
}

/* ---- semaphore names / timeouts 8 ------------------------------------ */

static void
sm8_case(void)
{
	sem_t *s, *s2;
	char name[300];
	int i;
	static const int lens[] = { 30, 31, 32, 63, 64, 255 };
	const char *nm = "/c310-sm8";

	sem_unlink(nm);
	errno = 0;
	s = sem_open("c310-noslash", O_CREAT | O_EXCL, 0600, 1);
	PI("sm8.noslash_failed", s == SEM_FAILED);
	PI("sm8.noslash_errno", errno);
	if (s != SEM_FAILED) {
		sem_close(s);
		sem_unlink("c310-noslash");
	}
	errno = 0;
	s = sem_open("/c310/a", O_CREAT | O_EXCL, 0600, 1);
	PI("sm8.embedded_failed", s == SEM_FAILED);
	PI("sm8.embedded_errno", errno);
	if (s != SEM_FAILED) {
		sem_close(s);
		sem_unlink("/c310/a");
	}
	for (i = 0; i < (int)(sizeof lens / sizeof lens[0]); i++) {
		int len = lens[i];
		int j;

		name[0] = '/';
		for (j = 1; j < len; j++)
			name[j] = 'a';
		name[len] = 0;
		sem_unlink(name);
		errno = 0;
		s = sem_open(name, O_CREAT | O_EXCL, 0600, 1);
		PI("sm8.len_failed", s == SEM_FAILED);
		PI("sm8.len_errno", errno);
		PI("sm8.len", len);
		if (s != SEM_FAILED) {
			sem_close(s);
			sem_unlink(name);
		}
	}

	s = sem_open(nm, O_CREAT | O_EXCL, 0600, 0);
	PI("sm8.open", s != SEM_FAILED);
	if (s == SEM_FAILED)
		return;
	errno = 0;
	PI("sm8.trywait_empty", sem_trywait(s));
	PI("sm8.trywait_empty_errno", errno);
	PI("sm8.post", sem_post(s));
	PI("sm8.trywait_full", sem_trywait(s));
	PI("sm8.timedwait_absent", has("sem_timedwait"));
	PI("sm8.close", sem_close(s));
	PI("sm8.unlink", sem_unlink(nm));
	errno = 0;
	s = sem_open(nm, 0);
	PI("sm8.reopen_gone_failed", s == SEM_FAILED);
	PI("sm8.reopen_gone_errno", errno);
	errno = 0;
	PI("sm8.unlink_gone", sem_unlink(nm));
	PI("sm8.unlink_gone_errno", errno);
	s = sem_open(nm, O_CREAT, 0600, 1);
	s2 = sem_open(nm, 0);
	PI("sm8.two_ok", s != SEM_FAILED && s2 != SEM_FAILED);
	PI("sm8.two_same", s == s2);
	if (s != SEM_FAILED)
		sem_close(s);
	if (s2 != SEM_FAILED)
		sem_close(s2);
	sem_unlink(nm);
}

/* ---- fork interactions 8 --------------------------------------------- */

static int fx8_trace[64], fx8_nt;

static void fx8_p1(void) { fx8_trace[fx8_nt++] = 11; }
static void fx8_pp1(void) { fx8_trace[fx8_nt++] = 21; }
static void fx8_c1(void) { fx8_trace[fx8_nt++] = 31; }
static void fx8_p2(void) { fx8_trace[fx8_nt++] = 12; }
static void fx8_pp2(void) { fx8_trace[fx8_nt++] = 22; }
static void fx8_c2(void) { fx8_trace[fx8_nt++] = 32; }
static void fx8_p3(void) { fx8_trace[fx8_nt++] = 13; }
static void fx8_pp3(void) { fx8_trace[fx8_nt++] = 23; }
static void fx8_c3(void) { fx8_trace[fx8_nt++] = 33; }

static void
fx8_dump(const char *id)
{
	char b[256];
	int i, n = 0;

	n += snprintf(b + n, sizeof b - n, "%s=", id);
	for (i = 0; i < fx8_nt && n < (int)sizeof b - 8; i++)
		n += snprintf(b + n, sizeof b - n, "%d,", fx8_trace[i]);
	P("%s", b);
}

static void *
fx8_forker(void *p)
{
	(void)p;
	fx8_nt = 0;
	pid_t pid = fork();

	if (pid == 0) {
		fx8_dump("fx8.wchild_trace");
		_exit(0);
	}
	if (pid > 0) {
		int st = 0;
		waitpid(pid, &st, 0);
	}
	return NULL;
}

static pthread_key_t fx8_key;
static int fx8_dt;

static void
fx8_dtor(void *v)
{
	(void)v;
	fx8_dt++;
	P("fx8.dtor_run=%d", fx8_dt);
}

static void
fx8_case(void)
{
	pthread_t t;
	pid_t pid;
	int st;
	pthread_rwlock_t rw;

	fx8_nt = 0;
	PI("fx8.atfork1", pthread_atfork(fx8_p1, fx8_pp1, fx8_c1));
	PI("fx8.atfork2", pthread_atfork(fx8_p2, fx8_pp2, fx8_c2));
	PI("fx8.atfork3", pthread_atfork(fx8_p3, fx8_pp3, fx8_c3));
	pid = fork();
	if (pid == 0) {
		fx8_dump("fx8.child_trace");
		_exit(0);
	}
	waitpid(pid, &st, 0);
	fx8_dump("fx8.parent_trace");
	fx8_nt = 0;
	PI("fx8.create_forker", pthread_create(&t, NULL, fx8_forker, NULL));
	PI("fx8.join_forker", pthread_join(t, NULL));

	PI("fx8.key_create", pthread_key_create(&fx8_key, fx8_dtor));
	fx8_dt = 0;
	fx8_nt = 0;
	pid = fork();
	if (pid == 0) {
		pthread_setspecific(fx8_key, (void *)1);
		exit(0);
	}
	waitpid(pid, &st, 0);
	P("fx8.exit_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	fx8_dt = 0;
	fx8_nt = 0;
	pid = fork();
	if (pid == 0) {
		pthread_setspecific(fx8_key, (void *)1);
		_exit(0);
	}
	waitpid(pid, &st, 0);
	P("fx8._exit_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));

	PI("fx8.rw_init", pthread_rwlock_init(&rw, NULL));
	PI("fx8.rw_rdlock", pthread_rwlock_rdlock(&rw));
	fx8_nt = 0;
	pid = fork();
	if (pid == 0) {
		P("fx8.child_rw_trywr=%d", pthread_rwlock_trywrlock(&rw));
		P("fx8.child_rw_unlock=%d", pthread_rwlock_unlock(&rw));
		_exit(0);
	}
	waitpid(pid, &st, 0);
	PI("fx8.rw_unlock", pthread_rwlock_unlock(&rw));
	PI("fx8.rw_destroy", pthread_rwlock_destroy(&rw));
}

/* ---- fork with pending cancel 8b ------------------------------------- */

static void
fx8b_case(void)
{
	pid_t pid;
	int st;
	int old = -1;

	PI("fx8b.disable", pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL));
	PI("fx8b.cancel_self", pthread_cancel(pthread_self()));
	pid = fork();
	if (pid == 0) {
		P("fx8b.child_enable=%d", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old));
		P("fx8b.child_oldstate=%d", old);
		pthread_testcancel();
		P("fx8b.child_survived=1");
		_exit(0);
	}
	waitpid(pid, &st, 0);
	P("fx8b.child_status=%d", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st));
	PI("fx8b.reenable", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL));
}

/* ---- cancellation state machine 8 ------------------------------------ */

static pthread_mutex_t cn8_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cn8_c = PTHREAD_COND_INITIALIZER;
static volatile int cn8_stage;
static int cn8_hits;
static int cn8_old, cn8_pending_noop, cn8_after_enable, cn8_tc_done;

static void
cn8_cleanup(void *a)
{
	(void)a;
	cn8_hits++;
}

static void *
cn8_disabled_worker(void *p)
{
	(void)p;
	pthread_cleanup_push(cn8_cleanup, NULL);
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &cn8_old);
	cn8_stage = 1;
	pthread_mutex_lock(&cn8_m);
	while (cn8_stage == 1)
		pthread_cond_wait(&cn8_c, &cn8_m);
	pthread_mutex_unlock(&cn8_m);
	pthread_testcancel();
	cn8_pending_noop = 1;
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	cn8_after_enable = 1;
	pthread_testcancel();
	cn8_tc_done = 1;
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cn8_case(void)
{
	pthread_t t;
	void *v = NULL;

	cn8_old = cn8_pending_noop = cn8_after_enable = cn8_tc_done = 0;
	cn8_hits = 0;
	cn8_stage = 0;
	PI("cn8.create", pthread_create(&t, NULL, cn8_disabled_worker, NULL));
	spin_until(&cn8_stage, 1);
	PI("cn8.cancel", pthread_cancel(t));
	pthread_mutex_lock(&cn8_m);
	cn8_stage = 2;
	pthread_cond_broadcast(&cn8_c);
	pthread_mutex_unlock(&cn8_m);
	PI("cn8.join", pthread_join(t, &v));
	PI("cn8.join_canceled", v == PTHREAD_CANCELED);
	PI("cn8.old_state", cn8_old);
	PI("cn8.pending_noop", cn8_pending_noop);
	PI("cn8.after_enable", cn8_after_enable);
	PI("cn8.tc_done", cn8_tc_done);
	PI("cn8.cleanup_hits", cn8_hits);
}

/* ---- cancellation: async / sem / read / exit 8b ----------------------- */

static volatile int cn8b_done;
static sem_t *cn8b_sem;
static int cn8b_pipe[2];

static void *
cn8b_async(void *p)
{
	volatile unsigned long i;

	(void)p;
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);
	cn8_stage = 2;
	for (i = 0; i < 20000000UL; i++) {
		if ((i & 0xfffff) == 0)
			sched_yield();
	}
	cn8b_done = 1;
	return NULL;
}

static void *
cn8b_semwait(void *p)
{
	(void)p;
	pthread_cleanup_push(cn8_cleanup, NULL);
	cn8_stage = 3;
	sem_wait(cn8b_sem);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn8b_read(void *p)
{
	char c;

	(void)p;
	pthread_cleanup_push(cn8_cleanup, NULL);
	cn8_stage = 4;
	if (read(cn8b_pipe[0], &c, 1) < 0)
		c = 0;
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cn8b_exit_canceled(void *p)
{
	(void)p;
	pthread_exit(PTHREAD_CANCELED);
	return NULL;
}

static void *
cn8b_exit_null(void *p)
{
	(void)p;
	pthread_exit(NULL);
	return NULL;
}

static void
cn8b_case(void)
{
	pthread_t t;
	void *v = NULL;
	int rc;

	cn8b_done = 0;
	cn8_stage = 0;
	PI("cn8b.create_async", pthread_create(&t, NULL, cn8b_async, NULL));
	spin_until(&cn8_stage, 2);
	PI("cn8b.cancel_async", pthread_cancel(t));
	PI("cn8b.join_async", pthread_join(t, &v));
	PI("cn8b.async_canceled", v == PTHREAD_CANCELED);
	PI("cn8b.async_done", cn8b_done);

	cn8_hits = 0;
	sem_unlink("/c310-cn8");
	cn8b_sem = sem_open("/c310-cn8", O_CREAT | O_EXCL, 0600, 0);
	PI("cn8b.sem_open", cn8b_sem != SEM_FAILED);
	cn8_stage = 0;
	PI("cn8b.create_sem", pthread_create(&t, NULL, cn8b_semwait, NULL));
	spin_until(&cn8_stage, 3);
	PI("cn8b.cancel_sem", pthread_cancel(t));
	v = NULL;
	PI("cn8b.join_sem", pthread_join(t, &v));
	PI("cn8b.sem_canceled", v == PTHREAD_CANCELED);
	PI("cn8b.sem_hits", cn8_hits);
	sem_close(cn8b_sem);
	sem_unlink("/c310-cn8");

	PI("cn8b.pipe", pipe(cn8b_pipe));
	cn8_hits = 0;
	cn8_stage = 0;
	PI("cn8b.create_read", pthread_create(&t, NULL, cn8b_read, NULL));
	spin_until(&cn8_stage, 4);
	PI("cn8b.cancel_read", pthread_cancel(t));
	v = NULL;
	PI("cn8b.join_read", pthread_join(t, &v));
	PI("cn8b.read_canceled", v == PTHREAD_CANCELED);
	PI("cn8b.read_hits", cn8_hits);
	close(cn8b_pipe[0]);
	close(cn8b_pipe[1]);

	PI("cn8b.create_exit_c", pthread_create(&t, NULL, cn8b_exit_canceled, NULL));
	rc = pthread_join(t, &v);
	PI("cn8b.join_exit_c", rc);
	PI("cn8b.exit_c_is_canceled", v == PTHREAD_CANCELED);
	PI("cn8b.create_exit_n", pthread_create(&t, NULL, cn8b_exit_null, NULL));
	rc = pthread_join(t, &v);
	PI("cn8b.join_exit_n", rc);
	PI("cn8b.exit_n_null", v == NULL);
}

/* ---- cancel at cond wait / joiner 8c --------------------------------- */

static int cn8c_hits;

static void
cn8c_cleanup(void *a)
{
	(void)a;
	cn8c_hits++;
}

static void *
cn8c_condwait(void *p)
{
	(void)p;
	pthread_cleanup_push(cn8c_cleanup, NULL);
	pthread_mutex_lock(&cn8_m);
	cn8_stage = 5;
	pthread_cond_wait(&cn8_c, &cn8_m);
	pthread_mutex_unlock(&cn8_m);
	pthread_cleanup_pop(0);
	return NULL;
}

static sem_t *cn8c_sem;
static pthread_t cn8c_vt;

static void *
cn8c_victim(void *p)
{
	(void)p;
	sem_wait(cn8c_sem);
	return NULL;
}

static void *
cn8c_joiner(void *p)
{
	(void)p;
	pthread_join(cn8c_vt, NULL);
	return NULL;
}

static void
cn8c_case(void)
{
	pthread_t t;
	void *v = NULL;

	cn8c_hits = 0;
	cn8_stage = 0;
	PI("cn8c.create_cond", pthread_create(&t, NULL, cn8c_condwait, NULL));
	spin_until(&cn8_stage, 5);
	PI("cn8c.cancel_cond", pthread_cancel(t));
	PI("cn8c.join_cond", pthread_join(t, &v));
	PI("cn8c.cond_canceled", v == PTHREAD_CANCELED);
	PI("cn8c.cond_hits", cn8c_hits);
	PI("cn8c.mutex_unlock_after", pthread_mutex_unlock(&cn8_m));
	PI("cn8c.mutex_destroy_after", pthread_mutex_destroy(&cn8_m));

	sem_unlink("/c310-cn8c");
	cn8c_sem = sem_open("/c310-cn8c", O_CREAT | O_EXCL, 0600, 0);
	PI("cn8c.sem_open", cn8c_sem != SEM_FAILED);
	PI("cn8c.create_victim", pthread_create(&cn8c_vt, NULL, cn8c_victim, NULL));
	PI("cn8c.create_joiner", pthread_create(&t, NULL, cn8c_joiner, NULL));
	PI("cn8c.cancel_joiner", pthread_cancel(t));
	v = NULL;
	PI("cn8c.join_joiner", pthread_join(t, &v));
	PI("cn8c.joiner_canceled", v == PTHREAD_CANCELED);
	PI("cn8c.post_victim", sem_post(cn8c_sem));
	v = NULL;
	PI("cn8c.join_victim", pthread_join(cn8c_vt, &v));
	PI("cn8c.victim_rc", v == NULL);
	sem_close(cn8c_sem);
	sem_unlink("/c310-cn8c");
}

/* ---- stack edges 8 --------------------------------------------------- */

static volatile int sk8_hold;

static void *
sk8_holder(void *p)
{
	(void)p;
	while (!sk8_hold)
		sched_yield();
	return NULL;
}

static void
sk8_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	size_t sz;
	void *sa;
	void *base;
	int local;
	static int heap;
	const size_t pgsz = (size_t)getpagesize();

	PI("sk8.page_size_16k", pgsz == 16384);
	PI("sk8.stack_min", PTHREAD_STACK_MIN);
	PI("sk8.init", pthread_attr_init(&a));
	PI("sk8.setstacksize_min", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	PI("sk8.getstacksize_min", pthread_attr_getstacksize(&a, &sz));
	PI("sk8.stacksize_min", (long long)sz);
	PI("sk8.create_min", pthread_create(&t, &a, noop_thread, NULL));
	PI("sk8.thread_stacksize_min", (long long)pthread_get_stacksize_np(t));
	PI("sk8.thread_stackaddr_nonnull", pthread_get_stackaddr_np(t) != NULL);
	PI("sk8.join_min", pthread_join(t, NULL));
	PI("sk8.setstacksize_minminus", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN - 1));
	PI("sk8.getstacksize_minminus", pthread_attr_getstacksize(&a, &sz));
	PI("sk8.stacksize_minminus", (long long)sz);
	PI("sk8.setstacksize_pg1", pthread_attr_setstacksize(&a, pgsz + 1));
	PI("sk8.getstacksize_pg1", pthread_attr_getstacksize(&a, &sz));
	PI("sk8.stacksize_pg1", (long long)sz);
	PI("sk8.setguardsize_0", pthread_attr_setguardsize(&a, 0));
	PI("sk8.create_guard0", pthread_create(&t, &a, noop_thread, NULL));
	PI("sk8.thread_stacksize_guard0", (long long)pthread_get_stacksize_np(t));
	PI("sk8.join_guard0", pthread_join(t, NULL));
	base = mmap(NULL, 4 * pgsz, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	PI("sk8.mmap", base != MAP_FAILED);
	PI("sk8.setstack", pthread_attr_setstack(&a, base, 4 * pgsz));
	PI("sk8.getstack", pthread_attr_getstack(&a, &sa, &sz));
	PI("sk8.stack_addr", sa == base);
	PI("sk8.stack_size", (long long)sz);
	PI("sk8.create_custom", pthread_create(&t, &a, noop_thread, NULL));
	PI("sk8.thread_stackaddr_top", pthread_get_stackaddr_np(t) == (char *)base + 4 * pgsz);
	PI("sk8.thread_stacksize_custom", (long long)pthread_get_stacksize_np(t));
	PI("sk8.join_custom", pthread_join(t, NULL));
	munmap(base, 4 * pgsz);
	PI("sk8.destroy", pthread_attr_destroy(&a));

	PI("sk8.main_stackaddr_nonnull", pthread_get_stackaddr_np(pthread_self()) != NULL);
	PI("sk8.main_stacksize_pos", pthread_get_stacksize_np(pthread_self()) > 0);
	PI("sk8.contains_local", pthread_current_stack_contains_np(&local, 1));
	PI("sk8.contains_heap", pthread_current_stack_contains_np(&heap, 1));
	PI("sk8.main_np_main", pthread_main_np());
	sk8_hold = 0;
	PI("sk8.create_detached_attrless", pthread_create(&t, NULL, sk8_holder, NULL));
	PI("sk8.detach", pthread_detach(t));
	PI("sk8.join_detached", pthread_join(t, NULL));
	sk8_hold = 1;
	PI("sk8.join_self", pthread_join(pthread_self(), NULL));
}

/* ---- naming / sigmask 8 ---------------------------------------------- */

static char nm8_wname[80];
static int nm8_winherit;

static void *
nm8_worker(void *p)
{
	sigset_t cur;

	(void)p;
	pthread_getname_np(pthread_self(), nm8_wname, sizeof nm8_wname);
	pthread_sigmask(SIG_BLOCK, NULL, &cur);
	nm8_winherit = sigismember(&cur, SIGUSR1);
	return NULL;
}

static void
nm8_case(void)
{
	pthread_t t;
	sigset_t set, old, cur, kset;
	char name[80], buf[80];
	int sig = 0;

	PI("nm8.set_empty", pthread_setname_np(""));
	memset(buf, 0, sizeof buf);
	PI("nm8.get_empty", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm8.empty_len", (long long)strlen(buf));
	memset(name, 'a', 63);
	name[63] = 0;
	PI("nm8.set_63", pthread_setname_np(name));
	memset(buf, 0, sizeof buf);
	PI("nm8.get_63", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm8.len_63", (long long)strlen(buf));
	name[63] = 'a';
	name[64] = 0;
	PI("nm8.set_64", pthread_setname_np(name));
	memset(buf, 0, sizeof buf);
	PI("nm8.get_after64", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm8.len_after64", (long long)strlen(buf));
	PI("nm8.set_null", pthread_setname_np(NULL));
	PI("nm8.set_main", pthread_setname_np("c310-main"));
	memset(nm8_wname, 0, sizeof nm8_wname);
	PI("nm8.create_name", pthread_create(&t, NULL, nm8_worker, NULL));
	PI("nm8.join_name", pthread_join(t, NULL));
	P("nm8.worker_name=%s", nm8_wname);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	PI("nm8.block_usr1", pthread_sigmask(SIG_BLOCK, &set, &old));
	PI("nm8.old_usr1", sigismember(&old, SIGUSR1));
	PI("nm8.get_mask", pthread_sigmask(SIG_BLOCK, NULL, &cur));
	PI("nm8.cur_usr1", sigismember(&cur, SIGUSR1));
	nm8_winherit = -1;
	PI("nm8.create_mask", pthread_create(&t, NULL, nm8_worker, NULL));
	PI("nm8.join_mask", pthread_join(t, NULL));
	PI("nm8.worker_inherits", nm8_winherit);
	PI("nm8.kill_usr1", pthread_kill(pthread_self(), SIGUSR1));
	PI("nm8.sigwait", sigwait(&set, &sig));
	PI("nm8.sigwait_sig", sig);
	sigemptyset(&kset);
	sigaddset(&kset, SIGKILL);
	PI("nm8.block_kill", pthread_sigmask(SIG_BLOCK, &kset, NULL));
	PI("nm8.get_mask2", pthread_sigmask(SIG_BLOCK, NULL, &cur));
	PI("nm8.cur_kill", sigismember(&cur, SIGKILL));
	PI("nm8.kill_bad", pthread_kill(pthread_self(), -1));
	PI("nm8.kill_zero", pthread_kill(pthread_self(), 0));
	PI("nm8.restore", pthread_sigmask(SIG_SETMASK, &old, NULL));
}

/* ---- misc SPI 8 ------------------------------------------------------ */

static size_t ms8_cpu;
static int ms8_w_main_np, ms8_w_equal_main, ms8_w_from_mach, ms8_w_mach_nonnull;

static void *
ms8_worker(void *p)
{
	(void)p;
	ms8_w_main_np = pthread_main_np();
	ms8_w_equal_main = pthread_equal(pthread_self(), pthread_main_thread_np());
	ms8_w_mach_nonnull = pthread_mach_thread_np(pthread_self()) != MACH_PORT_NULL;
	ms8_w_from_mach = pthread_equal(pthread_from_mach_thread_np(
	    pthread_mach_thread_np(pthread_self())), pthread_self());
	return NULL;
}

static void
ms8_case(void)
{
	pthread_t t, self_t;
	uint64_t tid = 0;
	int fd;

	ms8_cpu = 99;
	PI("ms8.cpu_number", pthread_cpu_number_np(&ms8_cpu));
	PI("ms8.cpu_valid", ms8_cpu < 64);
	PI("ms8.qos_par_pos", pthread_qos_max_parallelism(QOS_CLASS_DEFAULT, 0) > 0);
	PI("ms8.tc_par_pos", pthread_time_constraint_max_parallelism(0) > 0);
	pthread_yield_np();
	PI("ms8.yield", 1);
	PI("ms8.jit_supported", pthread_jit_write_protect_supported_np());
	PI("ms8.main_np", pthread_main_np());
	PI("ms8.is_threaded", pthread_is_threaded_np());
	PI("ms8.getconcurrency", pthread_getconcurrency());
	PI("ms8.setconcurrency_1", pthread_setconcurrency(1));
	PI("ms8.getconcurrency_1", pthread_getconcurrency());
	PI("ms8.setconcurrency_neg", pthread_setconcurrency(-1));
	PI("ms8.getconcurrency_neg", pthread_getconcurrency());
	PI("ms8.setconcurrency_0", pthread_setconcurrency(0));
	PI("ms8.getconcurrency_0", pthread_getconcurrency());
	PI("ms8.chdir_root", pthread_chdir_np("/"));
	PI("ms8.chdir_bad", pthread_chdir_np("/c310-nonexistent-dir"));
	fd = open("/", O_RDONLY);
	PI("ms8.fchdir_fd", pthread_fchdir_np(fd));
	close(fd);
	PI("ms8.fchdir_bad", pthread_fchdir_np(-1));
	self_t = pthread_self();
	PI("ms8.threadid", pthread_threadid_np(self_t, &tid));
	PI("ms8.threadid_pos", tid > 0);
	PI("ms8.threadid_mach", pthread_mach_thread_np(self_t) != MACH_PORT_NULL);
	PI("ms8.create", pthread_create(&t, NULL, ms8_worker, NULL));
	PI("ms8.join", pthread_join(t, NULL));
	PI("ms8.w_main_np", ms8_w_main_np);
	PI("ms8.w_equal_main", ms8_w_equal_main);
	PI("ms8.w_mach_nonnull", ms8_w_mach_nonnull);
	PI("ms8.w_from_mach", ms8_w_from_mach);
	PI("ms8.max_par_badclass", pthread_qos_max_parallelism((qos_class_t)2, 0));
	PI("ms8.max_par_badclass_errno", errno);
}

/* ---- dlsym tranche 8 ------------------------------------------------- */

static void
dg8_case(void)
{
	static const char *names[] = {
		"__pthread_override_qos_class_end_direct",
		"__pthread_override_qos_class_start_direct",
		"__pthread_qos_class_and_override_decode",
		"__pthread_qos_class_and_override_encode",
		"__pthread_qos_class_encode_workqueue",
		"__pthread_qos_override_end_direct",
		"__pthread_qos_override_start_direct",
		"__pthread_workqueue_asynchronous_override_add",
		"__pthread_workqueue_asynchronous_override_reset_all_self",
		"__pthread_workqueue_asynchronous_override_reset_self",
		"__pthread_workqueue_override_reset",
		"__pthread_workqueue_override_start_direct",
		"__pthread_workqueue_override_start_direct_check_owner",
		"__pthread_workqueue_set_event_manager_priority",
		"__pthread_workqueue_should_narrow",
		"__pthread_workqueue_add_cooperativethreads",
		"__pthread_workqueue_addthreads",
		"__pthread_workqueue_allow_send_signals",
		"__pthread_workqueue_init",
		"__pthread_workqueue_init_with_kevent",
		"__pthread_workqueue_init_with_workloop",
		"__pthread_workqueue_setkill",
		"__pthread_workqueue_supported",
		"__pthread_yield_to_enqueuer_4dispatch",
		"__pthread_tsd_shared_cache_first",
		"_pthread_create_from_mach_thread",
		"_pthread_getschedparam",
		"_pthread_setschedparam",
		"_pthread_layout_offsets",
		"_pthread_introspection_hook_install",
		"_pthread_introspection_getspecific_np",
		"_pthread_introspection_setspecific_np",
		"_pthread_jit_write_freeze_callbacks_np",
		"_pthread_jit_write_with_callback_np",
		"_pthread_workqueue_setdispatch_np",
		"_pthread_workqueue_setdispatchoffset_np",
		"_pthread_workqueue_setup",
		"_pthread_dependency_init_np",
		"_pthread_dependency_wait_np",
		"_pthread_dependency_fulfill_np",
		"_pthread_install_workgroup_functions_np",
		"_cthread_yield",
		"_sched_yield",
		"_sigwait",
		"_posix_spawnattr_get_qos_class_np",
		"_posix_spawnattr_set_qos_class_np",
		"pthread_condattr_setclock",
		"pthread_mutex_timedlock",
		"pthread_rwlock_timedrdlock",
		"pthread_rwlock_timedwrlock",
		"pthread_mutex_consistent_np",
	};
	size_t i;

	for (i = 0; i < sizeof names / sizeof names[0]; i++) {
		char id[160];

		snprintf(id, sizeof id, "dg8.%s", names[i]);
		P("%s=%d", id, has(names[i]));
	}
}

static void
run_all(void)
{
	run("at8", at8_case);
	run("mx8", mx8_case);
	run("rw8", rw8_case);
	run("cd8", cd8_case);
	run("ok8", ok8_case);
	run("ok8b", ok8b_case);
	run("cl8", cl8_case);
	run("qo8", qo8_case);
	run("qo8b", qo8b_case);
	run("qo8c", qo8c_case);
	run("qo8r", qo8r_case);
	run("sm8", sm8_case);
	run("fx8", fx8_case);
	run("fx8b", fx8b_case);
	run("cn8", cn8_case);
	run("cn8b", cn8b_case);
	run("cn8c", cn8c_case);
	run("sk8", sk8_case);
	run("nm8", nm8_case);
	run("ms8", ms8_case);
	run("dg8", dg8_case);
}

static int
guest_extra_symbol(const char *g, const char *o)
{
	const char *ge, *oe;

	if (strncmp(g, "dg8.", 4) != 0 || strncmp(o, "dg8.", 4) != 0)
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
		P("C310-SURVEY golden=missing %s", golden_path);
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
		P("C310-KNOWN guest-extra=%d", known);
	P("C310-SURVEY lines=%d diffs=%d", n, diffs);
	P("C310-%s", diffs == 0 ? "PASS" : "FAIL");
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

/*
 * C291: libsystem_pthread breadth 10 - differential probe for the families
 * C286 left unpinned: attr/cond/mutex/rwlock/once/key/cleanup edges, the QoS
 * matrix, semaphore edges, fork/exec interactions, cancellation corners,
 * stack guard pages, naming/signal masks, misc SPI and the remaining dlsym
 * surface.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing are
 * printed. Every case runs in a forked child so a crash or deadlock in one
 * area cannot truncate the rest.
 *
 * Usage: C291-probe                 print all checks
 *        C291-probe --check GOLDEN  compare with the host golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach/mach.h>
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

extern int pthread_key_init_np(int, void (*)(void *));
extern int pthread_mutex_timedlock(pthread_mutex_t *, const struct timespec *);
extern int pthread_mutex_reltimedlock_np(pthread_mutex_t *, const struct timespec *);
extern int pthread_rwlock_timedrdlock(pthread_rwlock_t *, const struct timespec *);
extern int pthread_rwlock_timedwrlock(pthread_rwlock_t *, const struct timespec *);
extern int pthread_rwlock_reltimedrdlock_np(pthread_rwlock_t *, const struct timespec *);
extern int pthread_rwlock_reltimedwrlock_np(pthread_rwlock_t *, const struct timespec *);
extern int pthread_cond_timedwait_monotonic_np(pthread_cond_t *, pthread_mutex_t *,
    const struct timespec *);
extern int pthread_condattr_setclock(pthread_condattr_t *, clockid_t);
extern int pthread_gettid_np(pthread_t, uint64_t *);
extern int pthread_getschedprio(pthread_t, int *);
extern int pthread_setschedprio(pthread_t, int);
extern int pthread_timedjoin_np(pthread_t, void **, const struct timespec *);
extern int pthread_set_qos_class_np(pthread_t, qos_class_t, int);
extern int pthread_set_fixedpriority_self(void);
extern int pthread_set_timeshare_self(void);
extern int pthread_prefer_alternate_cluster_self(void);
extern int pthread_prefer_alternate_amx_self(void);
extern qos_class_t qos_class_self(void);
extern qos_class_t qos_class_main(void);
extern int pthread_qos_max_parallelism(qos_class_t, unsigned long);
extern int pthread_time_constraint_max_parallelism(unsigned long);
extern int pthread_current_stack_contains_np(const void *, size_t);
extern pthread_t pthread_main_thread_np(void);
extern int pthread_self_is_exiting_np(void);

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

/* stdio takes locks; a fork child of a thread must not use it. */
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

/* ---- attr edges 3 ----------------------------------------------------- */

static void
attr_edges4_case(void)
{
	pthread_attr_t a;
	int v, rel;
	size_t sz;
	void *addr, *buf;
	qos_class_t q;

	PI("ae4.init", pthread_attr_init(&a));
	v = -1;
	PI("ae4.detach_default_rc", pthread_attr_getdetachstate(&a, &v));
	PI("ae4.detach_default", v);
	PI("ae4.detach_2_set", pthread_attr_setdetachstate(&a, 2));
	v = -1;
	pthread_attr_getdetachstate(&a, &v);
	PI("ae4.detach_after_2", v);
	PI("ae4.detach_m1_set", pthread_attr_setdetachstate(&a, -1));
	v = -1;
	pthread_attr_getdetachstate(&a, &v);
	PI("ae4.detach_after_m1", v);

	PI("ae4.inherit_explicit_set", pthread_attr_setinheritsched(&a, 0));
	v = -1;
	PI("ae4.inherit_get_rc", pthread_attr_getinheritsched(&a, &v));
	PI("ae4.inherit_get", v);
	PI("ae4.inherit_7_set", pthread_attr_setinheritsched(&a, 7));
	v = -1;
	pthread_attr_getinheritsched(&a, &v);
	PI("ae4.inherit_after_7", v);

	v = -1;
	PI("ae4.scope_default_rc", pthread_attr_getscope(&a, &v));
	PI("ae4.scope_default", v);
	PI("ae4.scope_system_set", pthread_attr_setscope(&a, 1));
	PI("ae4.scope_0_set", pthread_attr_setscope(&a, 0));
	v = -1;
	pthread_attr_getscope(&a, &v);
	PI("ae4.scope_after_0", v);

	q = QOS_CLASS_DEFAULT;
	rel = 99;
	PI("ae4.qos_default_rc", pthread_attr_get_qos_class_np(&a, &q, &rel));
	PI("ae4.qos_default_class", q);
	PI("ae4.qos_default_rel", rel);
	PI("ae4.qos_ui15_set", pthread_attr_set_qos_class_np(&a, QOS_CLASS_USER_INTERACTIVE, 15));
	q = 0;
	rel = 99;
	pthread_attr_get_qos_class_np(&a, &q, &rel);
	PI("ae4.qos_ui15_class", q);
	PI("ae4.qos_ui15_rel", rel);
	PI("ae4.qos_utilm15_set", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, -15));
	q = 0;
	rel = 0;
	pthread_attr_get_qos_class_np(&a, &q, &rel);
	PI("ae4.qos_utilm15_class", q);
	PI("ae4.qos_utilm15_rel", rel);
	PI("ae4.qos_rel16_set", pthread_attr_set_qos_class_np(&a, QOS_CLASS_DEFAULT, 16));
	q = 0;
	rel = 0;
	pthread_attr_get_qos_class_np(&a, &q, &rel);
	PI("ae4.qos_rel16_class", q);
	PI("ae4.qos_rel16_rel", rel);

	PI("ae4.stack_128k_set", pthread_attr_setstacksize(&a, 131072));
	sz = 0;
	PI("ae4.getstacksize_rc", pthread_attr_getstacksize(&a, &sz));
	PI("ae4.getstacksize", sz);
	buf = mmap(NULL, 262144, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	PI("ae4.mmap_ok", buf != MAP_FAILED);
	if (buf != MAP_FAILED) {
		PI("ae4.stackaddr_set", pthread_attr_setstackaddr(&a, buf));
		addr = NULL;
		sz = 0;
		PI("ae4.getstack_rc", pthread_attr_getstack(&a, &addr, &sz));
		PI("ae4.getstack_addr_eq", addr == buf);
		PI("ae4.getstack_addr_delta_pages",
		    (int)(((char *)buf - (char *)addr) / getpagesize()));
		PI("ae4.getstack_size", sz);
		sz = 0;
		pthread_attr_getstacksize(&a, &sz);
		PI("ae4.getstacksize_after_addr", sz);
		PI("ae4.setstack_size0", pthread_attr_setstack(&a, buf, 0));
		addr = (void *)1;
		sz = 1;
		pthread_attr_getstack(&a, &addr, &sz);
		PI("ae4.getstack_after_0_addr_null", addr == NULL);
		PI("ae4.getstack_after_0_size", sz);
		PI("ae4.setstack_null", pthread_attr_setstack(&a, NULL, 65536));
		addr = (void *)1;
		sz = 1;
		pthread_attr_getstack(&a, &addr, &sz);
		PI("ae4.getstack_after_null_addr_null", addr == NULL);
		PI("ae4.getstack_after_null_size", sz);
		munmap(buf, 262144);
	}
	PI("ae4.destroy", pthread_attr_destroy(&a));
	PI("ae4.destroy_twice", pthread_attr_destroy(&a));
}

/* ---- cond edges 3 ----------------------------------------------------- */

static void
cond_edges3_case(void)
{
	pthread_cond_t c = PTHREAD_COND_INITIALIZER;
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	pthread_cond_t c2;
	pthread_condattr_t ca;
	struct timespec ts;
	int ps;

	PI("ce3.signal_fresh", pthread_cond_signal(&c));
	PI("ce3.broadcast_fresh", pthread_cond_broadcast(&c));
	PI("ce3.signal_thread_fresh_self", pthread_cond_signal_thread_np(&c, pthread_self()));
	PI("ce3.destroy_static", pthread_cond_destroy(&c));
	PI("ce3.destroy_static_twice", pthread_cond_destroy(&c));

	PI("ce3.init_null", pthread_cond_init(&c2, NULL));
	PI("ce3.mutex_lock", pthread_mutex_lock(&m));
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	PI("ce3.timedwait_past", pthread_cond_timedwait(&c2, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = -1;
	PI("ce3.timedwait_nsec_m1", pthread_cond_timedwait(&c2, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	PI("ce3.timedwait_nsec_1e9", pthread_cond_timedwait(&c2, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	PI("ce3.relwait_nsec_1e9", pthread_cond_timedwait_relative_np(&c2, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	PI("ce3.relwait_zero", pthread_cond_timedwait_relative_np(&c2, &m, &ts));
	ts.tv_sec = -1;
	ts.tv_nsec = 0;
	PI("ce3.timedwait_neg_abs", pthread_cond_timedwait(&c2, &m, &ts));
	PI("ce3.mutex_unlock", pthread_mutex_unlock(&m));
	PI("ce3.destroy2", pthread_cond_destroy(&c2));
	PI("ce3.destroy2_twice", pthread_cond_destroy(&c2));

	PI("ce3.attr_init", pthread_condattr_init(&ca));
	ps = -1;
	PI("ce3.attr_get_rc", pthread_condattr_getpshared(&ca, &ps));
	PI("ce3.attr_ps", ps);
	PI("ce3.attr_set_mono", ((int (*)(pthread_condattr_t *, clockid_t))
	    dlsym(RTLD_DEFAULT, "pthread_condattr_setclock"))
	    ? ((int (*)(pthread_condattr_t *, clockid_t))
	    dlsym(RTLD_DEFAULT, "pthread_condattr_setclock"))(&ca, CLOCK_MONOTONIC) : -2);
	PI("ce3.attr_destroy", pthread_condattr_destroy(&ca));
	PI("ce3.attr_destroy_twice", pthread_condattr_destroy(&ca));
	PI("ce3.mutex_destroy", pthread_mutex_destroy(&m));
}

/* ---- mutex edges 3 ---------------------------------------------------- */

static pthread_mutex_t me4_m = PTHREAD_MUTEX_INITIALIZER;
static int me4_res[4];
static int (*me4_tl)(pthread_mutex_t *, const struct timespec *);
static int (*me4_rtl)(pthread_mutex_t *, const struct timespec *);

static void *
me4_timed_worker(void *a)
{
	struct timespec past = { 1, 0 }, zero = { 0, 0 };
	(void)a;
	me4_res[0] = me4_tl ? me4_tl(&me4_m, &past) : -2;
	me4_res[1] = me4_rtl ? me4_rtl(&me4_m, &zero) : -2;
	return NULL;
}

static void
mutex_edges3_case(void)
{
	pthread_mutex_t n = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_t r = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;
	pthread_mutex_t e = PTHREAD_ERRORCHECK_MUTEX_INITIALIZER;
	pthread_mutexattr_t ma;
	pthread_t t;
	struct timespec past = { 1, 0 };
	int ty, oldc;

	PI("me4.static_lock", pthread_mutex_lock(&n));
	PI("me4.static_trylock", pthread_mutex_trylock(&n));
	PI("me4.static_unlock", pthread_mutex_unlock(&n));
	PI("me4.static_unlock_again", pthread_mutex_unlock(&n));
	PI("me4.static_destroy", pthread_mutex_destroy(&n));

	PI("me4.rec_lock1", pthread_mutex_lock(&r));
	PI("me4.rec_lock2", pthread_mutex_lock(&r));
	PI("me4.rec_trylock", pthread_mutex_trylock(&r));
	PI("me4.rec_unlock1", pthread_mutex_unlock(&r));
	PI("me4.rec_unlock2", pthread_mutex_unlock(&r));
	PI("me4.rec_unlock3", pthread_mutex_unlock(&r));
	PI("me4.rec_unlock4", pthread_mutex_unlock(&r));

	PI("me4.err_lock", pthread_mutex_lock(&e));
	PI("me4.err_lock2", pthread_mutex_lock(&e));
	PI("me4.err_unlock", pthread_mutex_unlock(&e));
	PI("me4.err_unlock2", pthread_mutex_unlock(&e));

	PI("me4.timed_mutex_init", pthread_mutex_init(&me4_m, NULL));
	me4_tl = (int (*)(pthread_mutex_t *, const struct timespec *))
	    dlsym(RTLD_DEFAULT, "pthread_mutex_timedlock");
	me4_rtl = (int (*)(pthread_mutex_t *, const struct timespec *))
	    dlsym(RTLD_DEFAULT, "pthread_mutex_reltimedlock_np");
	PI("me4.has_timedlock", me4_tl != NULL);
	PI("me4.has_reltimedlock", me4_rtl != NULL);
	PI("me4.timed_mutex_lock", pthread_mutex_lock(&me4_m));
	me4_res[0] = me4_res[1] = -1;
	PI("me4.timed_create", pthread_create(&t, NULL, me4_timed_worker, NULL));
	PI("me4.timed_join", pthread_join(t, NULL));
	PI("me4.timedlock_past", me4_res[0]);
	PI("me4.reltimedlock_zero", me4_res[1]);
	PI("me4.timed_unlock", pthread_mutex_unlock(&me4_m));
	PI("me4.timedlock_free", me4_tl ? me4_tl(&me4_m, &past) : -2);
	PI("me4.timedlock_free_unlock", pthread_mutex_unlock(&me4_m));
	PI("me4.timed_destroy", pthread_mutex_destroy(&me4_m));

	PI("me4.ceil_init", pthread_mutex_init(&me4_m, NULL));
	PI("me4.ceil_lock", pthread_mutex_lock(&me4_m));
	oldc = -1;
	PI("me4.setceil_locked", pthread_mutex_setprioceiling(&me4_m, 10, &oldc));
	PI("me4.ceil_unlock", pthread_mutex_unlock(&me4_m));
	PI("me4.ceil_destroy", pthread_mutex_destroy(&me4_m));

	PI("me4.attr_init", pthread_mutexattr_init(&ma));
	ty = -1;
	pthread_mutexattr_gettype(&ma, &ty);
	PI("me4.attr_type_default", ty);
	PI("me4.attr_type_99", pthread_mutexattr_settype(&ma, 99));
	ty = -1;
	pthread_mutexattr_gettype(&ma, &ty);
	PI("me4.attr_type_after_99", ty);
	PI("me4.attr_destroy", pthread_mutexattr_destroy(&ma));
	PI("me4.attr_destroy_twice", pthread_mutexattr_destroy(&ma));
}

/* ---- rwlock edges 3 --------------------------------------------------- */

static pthread_rwlock_t re4_rw = PTHREAD_RWLOCK_INITIALIZER;
static int re4_res[6];
static int (*re4_trd)(pthread_rwlock_t *, const struct timespec *);
static int (*re4_twr)(pthread_rwlock_t *, const struct timespec *);
static int (*re4_rrd)(pthread_rwlock_t *, const struct timespec *);
static int (*re4_rwr)(pthread_rwlock_t *, const struct timespec *);

static void *
re4_timed_worker(void *a)
{
	struct timespec past = { 1, 0 }, zero = { 0, 0 };
	(void)a;
	re4_res[0] = re4_trd ? re4_trd(&re4_rw, &past) : -2;
	re4_res[1] = re4_twr ? re4_twr(&re4_rw, &past) : -2;
	re4_res[2] = re4_rrd ? re4_rrd(&re4_rw, &zero) : -2;
	re4_res[3] = re4_rwr ? re4_rwr(&re4_rw, &zero) : -2;
	re4_res[4] = pthread_rwlock_tryrdlock(&re4_rw);
	re4_res[5] = pthread_rwlock_trywrlock(&re4_rw);
	return NULL;
}

static void
rwlock_edges3_case(void)
{
	pthread_rwlock_t w = PTHREAD_RWLOCK_INITIALIZER;
	pthread_rwlockattr_t ra;
	pthread_t t;
	int ps;

	PI("re4.static_rdlock", pthread_rwlock_rdlock(&w));
	PI("re4.static_tryrdlock", pthread_rwlock_tryrdlock(&w));
	PI("re4.static_unlock1", pthread_rwlock_unlock(&w));
	PI("re4.static_unlock2", pthread_rwlock_unlock(&w));
	PI("re4.static_unlock3", pthread_rwlock_unlock(&w));
	PI("re4.static_trywrlock", pthread_rwlock_trywrlock(&w));
	PI("re4.static_tryrd_wrheld", pthread_rwlock_tryrdlock(&w));
	PI("re4.static_trywr_wrheld", pthread_rwlock_trywrlock(&w));
	PI("re4.static_unlock4", pthread_rwlock_unlock(&w));
	PI("re4.static_destroy", pthread_rwlock_destroy(&w));

	PI("re4.init_null", pthread_rwlock_init(&re4_rw, NULL));
	re4_trd = (int (*)(pthread_rwlock_t *, const struct timespec *))
	    dlsym(RTLD_DEFAULT, "pthread_rwlock_timedrdlock");
	re4_twr = (int (*)(pthread_rwlock_t *, const struct timespec *))
	    dlsym(RTLD_DEFAULT, "pthread_rwlock_timedwrlock");
	re4_rrd = (int (*)(pthread_rwlock_t *, const struct timespec *))
	    dlsym(RTLD_DEFAULT, "pthread_rwlock_reltimedrdlock_np");
	re4_rwr = (int (*)(pthread_rwlock_t *, const struct timespec *))
	    dlsym(RTLD_DEFAULT, "pthread_rwlock_reltimedwrlock_np");
	PI("re4.has_timedrdlock", re4_trd != NULL);
	PI("re4.has_timedwrlock", re4_twr != NULL);
	PI("re4.has_reltimedrdlock", re4_rrd != NULL);
	PI("re4.has_reltimedwrlock", re4_rwr != NULL);
	PI("re4.wrlock", pthread_rwlock_wrlock(&re4_rw));
	re4_res[0] = re4_res[1] = re4_res[2] = re4_res[3] = re4_res[4] = re4_res[5] = -1;
	PI("re4.create", pthread_create(&t, NULL, re4_timed_worker, NULL));
	PI("re4.join", pthread_join(t, NULL));
	PI("re4.timedrd_past", re4_res[0]);
	PI("re4.timedwr_past", re4_res[1]);
	PI("re4.reltimedrd_zero", re4_res[2]);
	PI("re4.reltimedwr_zero", re4_res[3]);
	PI("re4.tryrd_wrheld", re4_res[4]);
	PI("re4.trywr_wrheld", re4_res[5]);
	PI("re4.unlock", pthread_rwlock_unlock(&re4_rw));
	PI("re4.destroy", pthread_rwlock_destroy(&re4_rw));
	PI("re4.destroy_twice", pthread_rwlock_destroy(&re4_rw));

	PI("re4.attr_init", pthread_rwlockattr_init(&ra));
	ps = -1;
	PI("re4.attr_get_rc", pthread_rwlockattr_getpshared(&ra, &ps));
	PI("re4.attr_ps", ps);
	PI("re4.attr_set_shared", pthread_rwlockattr_setpshared(&ra, 1));
	ps = -1;
	pthread_rwlockattr_getpshared(&ra, &ps);
	PI("re4.attr_ps_after", ps);
	PI("re4.attr_destroy", pthread_rwlockattr_destroy(&ra));
	PI("re4.attr_destroy_twice", pthread_rwlockattr_destroy(&ra));
}

/* ---- once edges 3 ----------------------------------------------------- */

static pthread_once_t oe3_once = PTHREAD_ONCE_INIT;
static pthread_once_t oe3_once2 = PTHREAD_ONCE_INIT;
static int oe3_cnt;
static volatile int oe3_entered, oe3_release, oe3_done;

static void
oe3_fn(void)
{
	oe3_cnt++;
}

static void
oe3_fn2(void)
{
	oe3_cnt += 10;
}

static void
oe3_blocking_fn(void)
{
	oe3_entered = 1;
	while (!oe3_release)
		sched_yield();
}

static void *
oe3_worker(void *a)
{
	(void)a;
	pthread_once(&oe3_once2, oe3_blocking_fn);
	oe3_done = 1;
	return NULL;
}

static void
once_edges3_case(void)
{
	pthread_t t;
	pid_t p;
	int st = 0;

	oe3_cnt = 0;
	pthread_once(&oe3_once, oe3_fn);
	PI("oe3.cnt1", oe3_cnt);
	pthread_once(&oe3_once, oe3_fn2);
	PI("oe3.cnt2", oe3_cnt);

	p = fork();
	if (p == 0) {
		pthread_once(&oe3_once, oe3_fn2);
		raw_int("oe3.child_cnt", oe3_cnt);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("oe3.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	oe3_entered = oe3_release = oe3_done = 0;
	PI("oe3.block_create", pthread_create(&t, NULL, oe3_worker, NULL));
	while (!oe3_entered)
		sched_yield();
	PI("oe3.done_before_release", oe3_done);
	oe3_release = 1;
	PI("oe3.block_join", pthread_join(t, NULL));
	PI("oe3.done_after", oe3_done);
}

/* ---- key edges 3 ------------------------------------------------------ */

static pthread_key_t ke3_k;
static int ke3_destr_cnt;
static void *ke3_destr_arg;

static void
ke3_destr(void *a)
{
	ke3_destr_cnt++;
	ke3_destr_arg = a;
}

static void *
ke3_worker(void *a)
{
	pthread_setspecific(ke3_k, a);
	return NULL;
}

static void
key_edges3_case(void)
{
	pthread_key_t k2;
	pthread_t t;
	int val;

	PI("ke3.create_null", pthread_key_create(&ke3_k, NULL));
	PI("ke3.get_unset_null", pthread_getspecific(ke3_k) == NULL);
	PI("ke3.set", pthread_setspecific(ke3_k, &val));
	PI("ke3.get_eq", pthread_getspecific(ke3_k) == &val);
	PI("ke3.delete", pthread_key_delete(ke3_k));
	PI("ke3.get_after_delete_null", pthread_getspecific(ke3_k) == NULL);
	PI("ke3.delete_twice", pthread_key_delete(ke3_k));
	PI("ke3.set_after_delete", pthread_setspecific(ke3_k, &val));

	ke3_destr_cnt = 0;
	ke3_destr_arg = NULL;
	PI("ke3.create_destr", pthread_key_create(&ke3_k, ke3_destr));
	PI("ke3.worker", pthread_create(&t, NULL, ke3_worker, &val));
	PI("ke3.join", pthread_join(t, NULL));
	PI("ke3.destr_cnt", ke3_destr_cnt);
	PI("ke3.destr_arg_eq", ke3_destr_arg == &val);
	PI("ke3.delete2", pthread_key_delete(ke3_k));

	PI("ke3.create2", pthread_key_create(&k2, NULL));
	PI("ke3.set2", pthread_setspecific(k2, &val));
	PI("ke3.set2_null", pthread_setspecific(k2, NULL));
	PI("ke3.after_null", pthread_getspecific(k2) == NULL);
	PI("ke3.delete_k2", pthread_key_delete(k2));
}

/* ---- cleanup edges 4 -------------------------------------------------- */

static char cl4_log[64];
static volatile int cl4_stage, cl4_release;

static void
cl4_h(void *a)
{
	strlcat(cl4_log, (const char *)a, sizeof cl4_log);
}

static void
cl4_hp(void *a)
{
	raw_str("cl4.cancel_pop", (const char *)a);
}

static void *
cl4_worker(void *a)
{
	(void)a;
	pthread_cleanup_push(cl4_h, "a");
	pthread_cleanup_push(cl4_h, "b");
	pthread_exit((void *)7);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
cl4_cancel_worker(void *a)
{
	(void)a;
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	pthread_cleanup_push(cl4_h, "x");
	pthread_cleanup_push(cl4_h, "y");
	cl4_stage = 1;
	while (!cl4_release)
		sched_yield();
	pthread_testcancel();
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cleanup_edges4_case(void)
{
	pthread_t t;
	void *v;

	cl4_log[0] = 0;
	pthread_cleanup_push(cl4_h, "1");
	pthread_cleanup_push(cl4_h, "2");
	pthread_cleanup_pop(0);
	P("cl4.after_pop0=%s", cl4_log);
	pthread_cleanup_pop(1);
	P("cl4.after_pop1=%s", cl4_log);

	cl4_log[0] = 0;
	PI("cl4.worker_create", pthread_create(&t, NULL, cl4_worker, NULL));
	v = NULL;
	PI("cl4.worker_join", pthread_join(t, &v));
	P("cl4.worker_log=%s", cl4_log);
	PI("cl4.worker_value7", v == (void *)7);

	cl4_log[0] = 0;
	cl4_stage = 0;
	cl4_release = 0;
	PI("cl4.cancel_create", pthread_create(&t, NULL, cl4_cancel_worker, NULL));
	while (!cl4_stage)
		sched_yield();
	PI("cl4.cancel", pthread_cancel(t));
	cl4_release = 1;
	PI("cl4.cancel_join", pthread_join(t, &v));
	PI("cl4.cancel_canceled", v == PTHREAD_CANCELED);
	P("cl4.cancel_log=%s", cl4_log);
}

/* Runs last: it ends the child by cancellation. */
static void
cleanup_self_cancel_case(void)
{
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, NULL);
	pthread_cleanup_push(cl4_hp, "p");
	pthread_cleanup_push(cl4_hp, "q");
	pthread_cancel(pthread_self());
	P("cl4.before_testcancel=1");
	pthread_testcancel();
	P("cl4.after_testcancel=1");
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
}

static void
cleanup_pending_disabled_case(void)
{
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL);
	pthread_cleanup_push(cl4_hp, "d");
	pthread_cancel(pthread_self());
	pthread_testcancel();
	P("cl4.disabled_survived=1");
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	P("cl4.after_enable=1");
	pthread_testcancel();
	P("cl4.after_testcancel2=1");
	pthread_cleanup_pop(0);
}

static void
cleanup_async_cancel_case(void)
{
	pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);
	pthread_cleanup_push(cl4_hp, "r");
	pthread_cancel(pthread_self());
	pthread_testcancel();
	P("cl4.after_async=1");
	pthread_cleanup_pop(0);
}

/* ---- QoS matrix 3 ----------------------------------------------------- */

static qos_class_t qo4_wq;
static int qo4_wrel;

static void *
qo4_worker(void *a)
{
	qos_class_t q;
	int r;
	(void)a;
	pthread_get_qos_class_np(pthread_self(), &q, &r);
	qo4_wq = q;
	qo4_wrel = r;
	return NULL;
}

static void
qos_matrix3_case(void)
{
	static const qos_class_t classes[] = {
		QOS_CLASS_USER_INTERACTIVE, QOS_CLASS_USER_INITIATED, QOS_CLASS_DEFAULT,
		QOS_CLASS_UTILITY, QOS_CLASS_BACKGROUND, QOS_CLASS_UNSPECIFIED,
	};
	pthread_attr_t a;
	pthread_t t;
	posix_spawnattr_t sa;
	qos_class_t q;
	int rel;

	PI("qo4.attr_init", pthread_attr_init(&a));
	for (size_t i = 0; i < sizeof classes / sizeof classes[0]; i++) {
		q = 0;
		rel = 99;
		PI("qo4.set", pthread_attr_set_qos_class_np(&a, classes[i], (int)i - 2));
		pthread_attr_get_qos_class_np(&a, &q, &rel);
		P("qo4.get_%zu=%d,%d", i, (int)q, rel);
	}

	PI("qo4.attr_util_set", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 3));
	qo4_wq = 0;
	qo4_wrel = 99;
	PI("qo4.create", pthread_create(&t, &a, qo4_worker, NULL));
	PI("qo4.join", pthread_join(t, NULL));
	P("qo4.worker_class=%d", (int)qo4_wq);
	PI("qo4.worker_class_eq", qo4_wq == QOS_CLASS_UTILITY);
	PI("qo4.worker_rel", qo4_wrel);
	PI("qo4.attr_util0_set", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 0));
	qo4_wq = 0;
	qo4_wrel = 99;
	PI("qo4.create2", pthread_create(&t, &a, qo4_worker, NULL));
	PI("qo4.join2", pthread_join(t, NULL));
	P("qo4.worker2_class=%d", (int)qo4_wq);
	PI("qo4.worker2_rel", qo4_wrel);
	PI("qo4.attr_destroy", pthread_attr_destroy(&a));

	PI("qo4.set_np_self", pthread_set_qos_class_np(pthread_self(), QOS_CLASS_BACKGROUND, 0));
	PI("qo4.get_self_rc", pthread_get_qos_class_np(pthread_self(), &q, &rel));
	PI("qo4.self_class", q);
	PI("qo4.self_rel", rel);
	P("qo4.qos_class_self=%d", (int)qos_class_self());
	P("qo4.qos_class_main=%d", (int)qos_class_main());

	PI("qo4.set_fixed", pthread_set_fixedpriority_self());
	PI("qo4.set_timeshare", pthread_set_timeshare_self());
	PI("qo4.prefer_cluster", pthread_prefer_alternate_cluster_self());
	PI("qo4.prefer_amx", pthread_prefer_alternate_amx_self());
	PI("qo4.max_default_gt0", pthread_qos_max_parallelism(QOS_CLASS_DEFAULT, 0) > 0);
	PI("qo4.max_invalid_eq0", pthread_qos_max_parallelism((qos_class_t)99, 0) == 0);
	PI("qo4.tc_max_flags0_ge0", pthread_time_constraint_max_parallelism(0) >= 0);

	PI("qo4.spawn_init", posix_spawnattr_init(&sa));
	q = 0;
	PI("qo4.spawn_get_default_rc", posix_spawnattr_get_qos_class_np(&sa, &q));
	PI("qo4.spawn_default_class", q);
	PI("qo4.spawn_set_util", posix_spawnattr_set_qos_class_np(&sa, QOS_CLASS_UTILITY));
	q = 0;
	posix_spawnattr_get_qos_class_np(&sa, &q);
	PI("qo4.spawn_util_class", q);
	PI("qo4.spawn_set_default", posix_spawnattr_set_qos_class_np(&sa, QOS_CLASS_DEFAULT));
	PI("qo4.spawn_set_unspec", posix_spawnattr_set_qos_class_np(&sa, QOS_CLASS_UNSPECIFIED));
	PI("qo4.spawn_destroy", posix_spawnattr_destroy(&sa));

	{
		pthread_override_t tok = pthread_override_qos_class_start_np(
		    pthread_self(), QOS_CLASS_UTILITY, 0);
		PI("qo4.ov_nonnull", tok != NULL);
		PI("qo4.ov_end_first", pthread_override_qos_class_end_np(tok));
	}
}

/* ---- semaphore edges 3 ------------------------------------------------ */

static void
sem_edges3_case(void)
{
	sem_t *s, *e;
	struct timespec past = { 1, 0 };
	int v = 0;

	sem_unlink("/c291-sem");
	s = sem_open("/c291-sem", O_CREAT | O_EXCL, 0600, 1);
	PI("se4.open", s != SEM_FAILED);
	if (s == SEM_FAILED)
		return;
	errno = 0;
	e = sem_open("/c291-sem", O_CREAT | O_EXCL, 0600, 1);
	PI("se4.excl_failed", e == SEM_FAILED);
	PI("se4.excl_errno", errno);
	if (e != SEM_FAILED)
		sem_close(e);

	errno = 0;
	e = sem_open("c291-noslash", O_CREAT | O_EXCL, 0600, 0);
	PI("se4.noslash_failed", e == SEM_FAILED);
	PI("se4.noslash_errno", errno);
	if (e != SEM_FAILED) {
		sem_close(e);
		sem_unlink("c291-noslash");
	}

	errno = 0;
	e = sem_open("/c291-mode0", O_CREAT | O_EXCL, 0, 0);
	PI("se4.mode0_failed", e == SEM_FAILED);
	PI("se4.mode0_errno", errno);
	if (e != SEM_FAILED) {
		sem_close(e);
		sem_unlink("/c291-mode0");
	}

	errno = 0;
	PI("se4.unlink_missing", sem_unlink("/c291-missing"));
	PI("se4.unlink_missing_errno", errno);

	{
		int (*sem_timedwait_fn)(sem_t *, const struct timespec *) =
		    (int (*)(sem_t *, const struct timespec *))dlsym(RTLD_DEFAULT, "sem_timedwait");
		PI("se4.has_timedwait", sem_timedwait_fn != NULL);
		if (sem_timedwait_fn) {
			errno = 0;
			PI("se4.timedwait_past", sem_timedwait_fn(s, &past));
			PI("se4.timedwait_past_errno", errno);
		}
	}
	PI("se4.trywait1", sem_trywait(s));
	errno = 0;
	PI("se4.trywait0", sem_trywait(s));
	PI("se4.trywait0_errno", errno);
	PI("se4.post", sem_post(s));
	PI("se4.trywait_after_post", sem_trywait(s));
	PI("se4.getvalue", sem_getvalue(s, &v));

	{
		sem_t *o;
		sem_unlink("/c291-max");
		o = sem_open("/c291-max", O_CREAT | O_EXCL, 0600, SEM_VALUE_MAX);
		PI("se4.max_open", o != SEM_FAILED);
		if (o != SEM_FAILED) {
			errno = 0;
			PI("se4.max_post", sem_post(o));
			PI("se4.max_post_errno", errno);
			sem_close(o);
		}
		sem_unlink("/c291-max");
	}

	PI("se4.close", sem_close(s));
	errno = 0;
	PI("se4.close_twice", sem_close(s));
	PI("se4.close_twice_errno", errno);
	PI("se4.unlink", sem_unlink("/c291-sem"));
}

/* ---- fork / exec interactions 3 --------------------------------------- */

static char fx3_prep[16], fx3_par[16], fx3_chi[16];
static void fx3_p1(void) { strlcat(fx3_prep, "A", sizeof fx3_prep); }
static void fx3_p3(void) { strlcat(fx3_prep, "C", sizeof fx3_prep); }
static void fx3_a2(void) { strlcat(fx3_par, "b", sizeof fx3_par); }
static void fx3_a3(void) { strlcat(fx3_par, "c", sizeof fx3_par); }
static void fx3_c1(void) { strlcat(fx3_chi, "x", sizeof fx3_chi); }
static void fx3_c3(void) { strlcat(fx3_chi, "z", sizeof fx3_chi); }

static pthread_key_t fx3_key;
static int fx3_val;

static void
fork_exec3_case(void)
{
	pthread_rwlock_t rw;
	pthread_mutex_t m;
	pthread_t t;
	pid_t p;
	int st = 0;

	fx3_prep[0] = fx3_par[0] = fx3_chi[0] = 0;
	PI("fx3.atfork1", pthread_atfork(fx3_p1, NULL, fx3_c1));
	PI("fx3.atfork2", pthread_atfork(NULL, fx3_a2, NULL));
	PI("fx3.atfork3", pthread_atfork(fx3_p3, fx3_a3, fx3_c3));
	p = fork();
	if (p == 0) {
		raw_str("fx3.child_prep", fx3_prep);
		raw_str("fx3.child_handlers", fx3_chi);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx3.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	P("fx3.parent_prep=%s", fx3_prep);
	P("fx3.parent_handlers=%s", fx3_par);

	PI("fx3.rw_init", pthread_rwlock_init(&rw, NULL));
	PI("fx3.rw_rdlock", pthread_rwlock_rdlock(&rw));
	p = fork();
	if (p == 0) {
		raw_int("fx3.child_trywrlock", pthread_rwlock_trywrlock(&rw));
		raw_int("fx3.child_tryrdlock", pthread_rwlock_tryrdlock(&rw));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx3.rw_child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx3.rw_unlock", pthread_rwlock_unlock(&rw));
	PI("fx3.rw_destroy", pthread_rwlock_destroy(&rw));

	PI("fx3.m_init", pthread_mutex_init(&m, NULL));
	PI("fx3.m_lock", pthread_mutex_lock(&m));
	p = fork();
	if (p == 0) {
		raw_int("fx3.child_mutex_unlock", pthread_mutex_unlock(&m));
		raw_int("fx3.child_mutex_trylock", pthread_mutex_trylock(&m));
		raw_int("fx3.child_mutex_unlock2", pthread_mutex_unlock(&m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx3.m_child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx3.m_trylock_parent", pthread_mutex_trylock(&m));
	PI("fx3.m_unlock", pthread_mutex_unlock(&m));
	PI("fx3.m_destroy", pthread_mutex_destroy(&m));

	{
		posix_spawnattr_t sa;
		char *argv[] = { (char *)"/usr/bin/true", NULL };
		extern char **environ;
		pid_t sp = -1;
		int rc = -1;
		PI("fx3.true_access", access("/usr/bin/true", X_OK));
		PI("fx3.spawn_init", posix_spawnattr_init(&sa));
		PI("fx3.spawn_qos", posix_spawnattr_set_qos_class_np(&sa, QOS_CLASS_UTILITY));
		rc = posix_spawn(&sp, "/usr/bin/true", NULL, &sa, argv, environ);
		PI("fx3.spawn_rc", rc);
		PI("fx3.spawn_pid_gt0", sp > 0);
		if (rc == 0) {
			int sst = 0;
			waitpid(sp, &sst, 0);
			PI("fx3.spawn_exit", WIFEXITED(sst) ? WEXITSTATUS(sst) : -1);
		}
		PI("fx3.spawn_destroy", posix_spawnattr_destroy(&sa));
	}

	{
		int v2 = 1234;
		PI("fx3.key_create", pthread_key_create(&fx3_key, NULL));
		PI("fx3.key_set", pthread_setspecific(fx3_key, &v2));
		p = fork();
		if (p == 0) {
			raw_int("fx3.child_key_eq", pthread_getspecific(fx3_key) == &v2);
			_exit(0);
		}
		waitpid(p, &st, 0);
		PI("fx3.child_key_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		PI("fx3.key_delete", pthread_key_delete(fx3_key));
	}

	p = fork();
	if (p == 0) {
		int crc = pthread_create(&t, NULL, (void *(*)(void *))qo4_worker, NULL);
		raw_int("fx3.child_create", crc);
		if (crc == 0)
			pthread_join(t, NULL);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx3.child_create_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	(void)fx3_val;
}

/* ---- cancellation corners 3 ------------------------------------------ */

static void
cancel_corners3_case(void)
{
	pthread_t t;
	void *v;
	int old;

	old = -1;
	PI("cc4.setstate_99", pthread_setcancelstate(99, &old));
	PI("cc4.old_after_99", old);
	old = -1;
	PI("cc4.settype_99", pthread_setcanceltype(99, &old));
	PI("cc4.old_type_after_99", old);

	{
		pthread_attr_t a;
		pthread_attr_init(&a);
		pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
		PI("cc4.detach_create", pthread_create(&t, &a, cl4_cancel_worker, NULL));
		pthread_attr_destroy(&a);
	}
	PI("cc4.detach_cancel", pthread_cancel(t));
	v = (void *)1;
	PI("cc4.detach_join", pthread_join(t, &v));
}

/* ---- stack guard pages 3 ---------------------------------------------- */

static size_t sg3_size;
static void *sg3_top;
static int sg3_contains_base, sg3_contains_top, sg3_contains_last, sg3_contains_local;

static void *
sg3_thread(void *a)
{
	char local;
	(void)a;
	sg3_top = pthread_get_stackaddr_np(pthread_self());
	sg3_size = pthread_get_stacksize_np(pthread_self());
	sg3_contains_base = pthread_current_stack_contains_np((char *)sg3_top - sg3_size, 1);
	sg3_contains_top = pthread_current_stack_contains_np((char *)sg3_top + sg3_size, 1);
	sg3_contains_last = pthread_current_stack_contains_np((char *)sg3_top + sg3_size - 1, 1);
	sg3_contains_local = pthread_current_stack_contains_np(&local, 1);
	return NULL;
}

static void
stack_guard3_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	void *buf;
	size_t ps = (size_t)getpagesize();

	PI("sg3.init0", pthread_attr_init(&a));
	PI("sg3.guard0", pthread_attr_setguardsize(&a, 0));
	PI("sg3.stack64k", pthread_attr_setstacksize(&a, 65536));
	sg3_size = 0;
	PI("sg3.create0", pthread_create(&t, &a, sg3_thread, NULL));
	PI("sg3.join0", pthread_join(t, NULL));
	PI("sg3.size_guard0", sg3_size);
	PI("sg3.destroy0", pthread_attr_destroy(&a));

	PI("sg3.init1", pthread_attr_init(&a));
	sg3_size = 0;
	sg3_top = NULL;
	PI("sg3.create1", pthread_create(&t, &a, sg3_thread, NULL));
	PI("sg3.join1", pthread_join(t, NULL));
	PI("sg3.top_page_aligned", ((uintptr_t)sg3_top % ps) == 0);
	PI("sg3.size_page_multiple", (sg3_size % ps) == 0);
	PI("sg3.size_gt_min", sg3_size > (size_t)PTHREAD_STACK_MIN);
	PI("sg3.destroy1", pthread_attr_destroy(&a));

	buf = mmap(NULL, 262144, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	PI("sg3.mmap_ok", buf != MAP_FAILED);
	if (buf != MAP_FAILED) {
		PI("sg3.init2", pthread_attr_init(&a));
		PI("sg3.custom_set", pthread_attr_setstack(&a, buf, 262144));
		PI("sg3.custom_guard0", pthread_attr_setguardsize(&a, 0));
		sg3_size = 0;
		sg3_top = NULL;
		PI("sg3.create2", pthread_create(&t, &a, sg3_thread, NULL));
		PI("sg3.join2", pthread_join(t, NULL));
		PI("sg3.custom_top_eq_end", sg3_top == (char *)buf + 262144);
		PI("sg3.custom_size", sg3_size);
		PI("sg3.worker_contains_base", sg3_contains_base);
		PI("sg3.worker_contains_top", sg3_contains_top);
		PI("sg3.worker_contains_last", sg3_contains_last);
		PI("sg3.worker_contains_local", sg3_contains_local);
		PI("sg3.contains_null", pthread_current_stack_contains_np(NULL, 0));
		PI("sg3.destroy2", pthread_attr_destroy(&a));
		munmap(buf, 262144);
	}

	PI("sg3.init3", pthread_attr_init(&a));
	PI("sg3.stack32k", pthread_attr_setstacksize(&a, 32768));
	PI("sg3.guard64k", pthread_attr_setguardsize(&a, 65536));
	sg3_size = 0;
	PI("sg3.create3", pthread_create(&t, &a, sg3_thread, NULL));
	PI("sg3.join3", pthread_join(t, NULL));
	PI("sg3.size_32k_guard64k", sg3_size);
	PI("sg3.destroy3", pthread_attr_destroy(&a));

	PI("sg3.main_stacksize_gt0", pthread_get_stacksize_np(pthread_self()) > 0);
	PI("sg3.main_top_page_aligned",
	    ((uintptr_t)pthread_get_stackaddr_np(pthread_self()) % ps) == 0);
}

/* ---- naming and signal masks 3 --------------------------------------- */

static void
name_mask3_case(void)
{
	char buf[64], tiny[1];
	sigset_t set, old, cur;
	int r;

	PI("nm4.set_empty", pthread_setname_np(""));
	buf[0] = 'X';
	PI("nm4.get_empty_rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm4.get_empty_first", buf[0]);
	PI("nm4.set_weird", pthread_setname_np("a b\tc"));
	buf[0] = 0;
	pthread_getname_np(pthread_self(), buf, sizeof buf);
	P("nm4.get_weird=%s", buf);
	PI("nm4.get_weird_eq", strcmp(buf, "a b\tc") == 0);
	PI("nm4.get_len0_rc", pthread_getname_np(pthread_self(), buf, 0));
	PI("nm4.get_len1_rc", pthread_getname_np(pthread_self(), tiny, 1));
	PI("nm4.get_len1_first", (unsigned char)tiny[0]);
	PI("nm4.reset", pthread_setname_np(""));

	PI("nm4.mask_block_null_set", pthread_sigmask(SIG_BLOCK, NULL, &old));
	PI("nm4.mask_cur_rc", sigprocmask(SIG_SETMASK, NULL, &cur));
	PI("nm4.mask_eq_cur", memcmp(&old, &cur, sizeof old) == 0);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	PI("nm4.mask_set", pthread_sigmask(SIG_SETMASK, &set, NULL));
	PI("nm4.mask_unblock", pthread_sigmask(SIG_UNBLOCK, &set, NULL));
	PI("nm4.mask_restore", pthread_sigmask(SIG_SETMASK, &old, NULL));
	PI("nm4.mask_invalid_how", pthread_sigmask(99, &set, NULL));
	PI("nm4.kill_zero", pthread_kill(pthread_self(), 0));
	PI("nm4.kill_invalid", pthread_kill(pthread_self(), 999));
	PI("nm4.from_mach_null_null", pthread_from_mach_thread_np(MACH_PORT_NULL) == NULL);
	PI("nm4.mach_self_nonnull", pthread_mach_thread_np(pthread_self()) != MACH_PORT_NULL);
	r = -1;
	{
		uint64_t tid = 0;
		int (*gettid_fn)(pthread_t, uint64_t *) =
		    (int (*)(pthread_t, uint64_t *))dlsym(RTLD_DEFAULT, "pthread_gettid_np");
		PI("nm4.has_gettid", gettid_fn != NULL);
		if (gettid_fn) {
			r = gettid_fn(pthread_self(), &tid);
			PI("nm4.gettid_rc", r);
			PI("nm4.gettid_gt0", tid > 0);
		}
	}
}

/* ---- misc SPI 3 ------------------------------------------------------- */

static void
misc3_case(void)
{
	static const int pols[] = { SCHED_OTHER, SCHED_FIFO, SCHED_RR, 99 };
	sigset_t set, old;
	int got, sup;
	pthread_introspection_hook_t oldh;

	for (size_t i = 0; i < sizeof pols / sizeof pols[0]; i++) {
		P("mi3.min_%d=%d", pols[i], sched_get_priority_min(pols[i]));
		P("mi3.max_%d=%d", pols[i], sched_get_priority_max(pols[i]));
	}
	PI("mi3.yield", sched_yield());

	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	PI("mi3.sig_block", pthread_sigmask(SIG_BLOCK, &set, &old));
	PI("mi3.raise", raise(SIGUSR2));
	got = -1;
	PI("mi3.sigwait", sigwait(&set, &got));
	PI("mi3.sigwait_got", got);
	PI("mi3.sig_restore", pthread_sigmask(SIG_SETMASK, &old, NULL));

	sup = pthread_jit_write_protect_supported_np();
	PI("mi3.jit_supported", sup);
	if (sup) {
		pthread_jit_write_protect_np(0);
		pthread_jit_write_protect_np(1);
	}
	oldh = pthread_introspection_hook_install(NULL);
	PI("mi3.intro_old_nonnull", oldh != NULL);
	PI("mi3.intro_restore_rc", pthread_introspection_hook_install(oldh) == NULL);

	PI("mi3.is_threaded", pthread_is_threaded_np());
	PI("mi3.main_np", pthread_main_np());
	PI("mi3.main_eq_self", pthread_main_thread_np() == pthread_self());
	PI("mi3.self_exiting", pthread_self_is_exiting_np());
	{
		size_t cpu = (size_t)-1;
		PI("mi3.cpu_rc", pthread_cpu_number_np(&cpu));
		PI("mi3.cpu_lt_256", cpu < 256);
	}
}

/* ---- dlsym surface 3 -------------------------------------------------- */

static void
symbol_gaps3_case(void)
{
	static const char *syms[] = {
		"pthread_jit_write_with_callback_np", "sched_get_priority_max",
		"sched_get_priority_min", "sched_yield", "sigwait", "qos_class_main",
		"qos_class_self", "pthread_attr_setworkinterval_np",
		"pthread_mutex_timedlock", "pthread_mutex_reltimedlock_np",
		"pthread_rwlock_timedrdlock", "pthread_rwlock_timedwrlock",
		"pthread_rwlock_reltimedrdlock_np", "pthread_rwlock_reltimedwrlock_np",
		"pthread_timedjoin_np", "pthread_getschedprio", "pthread_setschedprio",
		"pthread_gettid_np", "pthread_cond_timedwait_monotonic_np",
		"pthread_condattr_setclock", "__pthread_mutex_enable_legacy_mode",
		"__pthread_self", "__pthread_is_threaded", "__is_threaded",
		"__unix_conforming", "pthread", "pthread_set_qos_class_np",
		"pthread_create_from_mach_thread", "pthread_create_with_workgroup_np",
		"pthread_dependency_init_np", "pthread_dependency_wait_np",
		"pthread_dependency_fulfill_np", "pthread_install_workgroup_functions_np",
		"pthread_introspection_getspecific_np",
		"pthread_introspection_setspecific_np", "pthread_layout_offsets",
		"pthread_stack_frame_decode_np", "pthread_workqueue_setup",
		"pthread_workqueue_addthreads_np", "pthread_workqueue_setdispatch_np",
		"pthread_workqueue_setdispatchoffset_np",
	};
	for (size_t i = 0; i < sizeof syms / sizeof syms[0]; i++)
		P("dg5.%s=%d", syms[i], has(syms[i]));
}

static void
run_all(void)
{
	run("attr_edges4", attr_edges4_case);
	run("cond_edges3", cond_edges3_case);
	run("mutex_edges3", mutex_edges3_case);
	run("rwlock_edges3", rwlock_edges3_case);
	run("once_edges3", once_edges3_case);
	run("key_edges3", key_edges3_case);
	run("cleanup_edges4", cleanup_edges4_case);
	run("cleanup_pending_disabled", cleanup_pending_disabled_case);
	run("cleanup_self_cancel", cleanup_self_cancel_case);
	run("cleanup_async_cancel", cleanup_async_cancel_case);
	run("qos_matrix3", qos_matrix3_case);
	run("sem_edges3", sem_edges3_case);
	run("fork_exec3", fork_exec3_case);
	run("cancel_corners3", cancel_corners3_case);
	run("stack_guard3", stack_guard3_case);
	run("name_mask3", name_mask3_case);
	run("misc3", misc3_case);
	run("symbol_gaps3", symbol_gaps3_case);
}

static int
guest_extra_symbol(const char *g, const char *o)
{
	const char *ge, *oe;

	if (strncmp(g, "dg5.", 4) != 0 || strncmp(o, "dg5.", 4) != 0)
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
		P("C291-SURVEY golden=missing %s", golden_path);
		return 1;
	}
	while (1) {
		char *gr = fgets(g, sizeof g, gold);
		char *or = fgets(o, sizeof o, got);
		if (gr == NULL && or == NULL)
			break;
		n++;
		if (gr == NULL || or == NULL || strcmp(g, o) != 0) {
			/* dlsym surface is one-directional: a symbol the
			 * host has and the guest lacks is a bug, a guest
			 * extra is permitted (freedom policy). */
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
		P("C291-KNOWN guest-extra=%d", known);
	P("C291-SURVEY lines=%d diffs=%d", n, diffs);
	P("C291-%s", diffs == 0 ? "PASS" : "FAIL");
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

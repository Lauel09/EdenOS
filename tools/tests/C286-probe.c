/*
 * C286: libsystem_pthread breadth 9 - differential probe for the families the
 * earlier pthread surveys (C161/C163/C166/C262/C264/C275/C280) left unpinned:
 * attr/cond/mutex/rwlock/once/key/cleanup edges, the QoS override matrix,
 * semaphore edges, fork/exec interactions, cancellation corners, stack guard
 * pages, thread naming and signal masks, and the dlsym surface the host .tbd
 * lists beyond C280's table.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings,
 * fixed enum values); no addresses, pids, thread ids, CPU counts or timing are
 * printed. Every case runs in a forked child so a crash or deadlock in one
 * area cannot truncate the rest.
 *
 * Usage: C286-probe                 print all checks
 *        C286-probe --check GOLDEN  compare with the host golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach/mach.h>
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
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern int pthread_attr_setcpupercent_np(pthread_attr_t *, int, unsigned long);
extern int pthread_current_stack_contains_np(const void *, size_t);
extern pthread_t pthread_main_thread_np(void);

#define P(...) do { printf(__VA_ARGS__); printf("\n"); } while (0)
#define PI(id, v) P(id "=%lld", (long long)(v))

static void
run(const char *name, void (*fn)(void))
{
	fflush(stdout);
	pid_t p = fork();
	if (p == 0) {
		alarm(4);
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

/* ---- attr edges 2 ------------------------------------------------------ */

static void
attr_edges2_case(void)
{
	pthread_attr_t a, b;
	size_t v;
	struct sched_param sp;
	int pol, inh, rc;
	qos_class_t qc;
	int rel;
	void *addr, *min;

	PI("ae2.init", pthread_attr_init(&a));
	PI("ae2.guard_8k_set", pthread_attr_setguardsize(&a, 8192));
	v = 0;
	PI("ae2.guard_8k_get_rc", pthread_attr_getguardsize(&a, &v));
	PI("ae2.guard_8k_get", v);
	PI("ae2.guard_16k1_set", pthread_attr_setguardsize(&a, 16385));
	v = 0;
	PI("ae2.guard_16k1_get_rc", pthread_attr_getguardsize(&a, &v));
	PI("ae2.guard_16k1_get", v);
	PI("ae2.guard_64k_set", pthread_attr_setguardsize(&a, 65536));
	v = 0;
	PI("ae2.guard_64k_get_rc", pthread_attr_getguardsize(&a, &v));
	PI("ae2.guard_64k_get", v);
	PI("ae2.guard_neg_set", pthread_attr_setguardsize(&a, (size_t)-1));
	PI("ae2.stack_minm1_set", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN - 1));
	PI("ae2.stack_min_set", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	v = 0;
	PI("ae2.stack_min_get_rc", pthread_attr_getstacksize(&a, &v));
	PI("ae2.stack_min_get_eq_min", v == PTHREAD_STACK_MIN);
	PI("ae2.inherit_set", pthread_attr_setinheritsched(&a, PTHREAD_INHERIT_SCHED));
	inh = -1;
	PI("ae2.inherit_get_rc", pthread_attr_getinheritsched(&a, &inh));
	PI("ae2.inherit_get", inh);
	PI("ae2.policy_fifo_set", pthread_attr_setschedpolicy(&a, SCHED_FIFO));
	pol = -1;
	PI("ae2.policy_get_rc", pthread_attr_getschedpolicy(&a, &pol));
	PI("ae2.policy_get", pol);
	PI("ae2.policy_invalid_set", pthread_attr_setschedpolicy(&a, 99));
	pol = -1;
	pthread_attr_getschedpolicy(&a, &pol);
	PI("ae2.policy_after_invalid", pol);
	memset(&sp, 0, sizeof sp);
	sp.sched_priority = 0;
	PI("ae2.param_fifo0_set", pthread_attr_setschedparam(&a, &sp));
	sp.sched_priority = 63;
	PI("ae2.param_fifo63_set", pthread_attr_setschedparam(&a, &sp));
	sp.sched_priority = 64;
	PI("ae2.param_fifo64_set", pthread_attr_setschedparam(&a, &sp));
	PI("ae2.destroy", pthread_attr_destroy(&a));

	PI("ae2.init_b", pthread_attr_init(&b));
	PI("ae2.cpupercent_50_0", pthread_attr_setcpupercent_np(&b, 50, 0));
	PI("ae2.cpupercent_50_10", pthread_attr_setcpupercent_np(&b, 50, 10));
	PI("ae2.cpupercent_100_10", pthread_attr_setcpupercent_np(&b, 100, 10));
	PI("ae2.cpupercent_255_10", pthread_attr_setcpupercent_np(&b, 255, 10));
	PI("ae2.qos_set_maint", pthread_attr_set_qos_class_np(&b, QOS_CLASS_DEFAULT, 0));
	qc = (qos_class_t)-1;
	rel = -1;
	PI("ae2.qos_get_maint_rc", pthread_attr_get_qos_class_np(&b, &qc, &rel));
	PI("ae2.qos_get_maint_class", qc);
	PI("ae2.qos_get_maint_rel", rel);
	PI("ae2.qos_set_ui5", pthread_attr_set_qos_class_np(&b, QOS_CLASS_USER_INTERACTIVE, 5));
	qc = (qos_class_t)-1;
	rel = -1;
	pthread_attr_get_qos_class_np(&b, &qc, &rel);
	PI("ae2.qos_get_ui_class", qc);
	PI("ae2.qos_get_ui_rel", rel);
	PI("ae2.qos_set_defm5", pthread_attr_set_qos_class_np(&b, QOS_CLASS_DEFAULT, -5));
	qc = (qos_class_t)-1;
	rel = -1;
	pthread_attr_get_qos_class_np(&b, &qc, &rel);
	PI("ae2.qos_get_def_class", qc);
	PI("ae2.qos_get_def_rel", rel);
	PI("ae2.qos_set_bg100", pthread_attr_set_qos_class_np(&b, QOS_CLASS_BACKGROUND, 100));
	qc = (qos_class_t)-1;
	rel = -1;
	pthread_attr_get_qos_class_np(&b, &qc, &rel);
	PI("ae2.qos_get_bg_class", qc);
	PI("ae2.qos_get_bg_rel", rel);
	PI("ae2.qos_set_invalid", pthread_attr_set_qos_class_np(&b, (qos_class_t)123, 0));
	qc = (qos_class_t)-1;
	rel = -1;
	pthread_attr_get_qos_class_np(&b, &qc, &rel);
	PI("ae2.qos_get_invalid_class", qc);

	PI("ae2.stack_size_256k_set", pthread_attr_setstacksize(&b, 262144));
	addr = NULL;
	v = 0;
	PI("ae2.getstack_rc", pthread_attr_getstack(&b, &addr, &v));
	PI("ae2.getstack_addr_null", addr == NULL);
	PI("ae2.getstack_size", v);
	min = mmap(NULL, 524288, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);
	PI("ae2.stackaddr_set", pthread_attr_setstackaddr(&b, min));
	addr = NULL;
	v = 0;
	pthread_attr_getstack(&b, &addr, &v);
	PI("ae2.getstack_addr_set", addr == min);
	PI("ae2.getstack_size_after_addr", v);
	PI("ae2.stack_size_128k_set", pthread_attr_setstacksize(&b, 131072));
	addr = NULL;
	v = 0;
	pthread_attr_getstack(&b, &addr, &v);
	PI("ae2.getstack_size_after_128k", v);
	rc = pthread_attr_setstack(&b, min, 4096);
	PI("ae2.setstack_tiny", rc);
	PI("ae2.destroy_b", pthread_attr_destroy(&b));
	munmap(min, 524288);
}

/* ---- cond edges 2 ----------------------------------------------------- */

static pthread_cond_t ce2_c;
static pthread_mutex_t ce2_m;
static volatile int ce2_stage, ce2_wake;

static void *
ce2_waiter(void *a)
{
	(void)a;
	pthread_mutex_lock(&ce2_m);
	ce2_stage = 1;
	while (!ce2_wake)
		pthread_cond_wait(&ce2_c, &ce2_m);
	pthread_mutex_unlock(&ce2_m);
	return NULL;
}

static void
cond_edges2_case(void)
{
	pthread_cond_t c;
	pthread_condattr_t ca;
	pthread_mutex_t m;
	struct timespec ts;
	pthread_t t;
	int ps;

	PI("ce2.attr_init", pthread_condattr_init(&ca));
	ps = -1;
	PI("ce2.attr_get_default_rc", pthread_condattr_getpshared(&ca, &ps));
	PI("ce2.attr_default", ps);
	PI("ce2.attr_set_shared", pthread_condattr_setpshared(&ca, 1));
	ps = -1;
	PI("ce2.attr_get_shared_rc", pthread_condattr_getpshared(&ca, &ps));
	PI("ce2.attr_shared", ps);
	PI("ce2.attr_set_zero", pthread_condattr_setpshared(&ca, 0));
	ps = -1;
	pthread_condattr_getpshared(&ca, &ps);
	PI("ce2.attr_after_zero", ps);
	PI("ce2.attr_destroy", pthread_condattr_destroy(&ca));

	PI("ce2.init", pthread_cond_init(&c, NULL));
	PI("ce2.signal_none", pthread_cond_signal(&c));
	PI("ce2.broadcast_none", pthread_cond_broadcast(&c));
	PI("ce2.mutex_init", pthread_mutex_init(&m, NULL));
	PI("ce2.mutex_lock", pthread_mutex_lock(&m));
	ts.tv_sec = 0;
	ts.tv_nsec = 1;
	PI("ce2.relwait_1ns", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	PI("ce2.relwait_0", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec -= 10;
	ts.tv_nsec = 0;
	PI("ce2.timedwait_past", pthread_cond_timedwait(&c, &m, &ts));
	PI("ce2.mutex_unlock", pthread_mutex_unlock(&m));
	PI("ce2.destroy", pthread_cond_destroy(&c));
	PI("ce2.mutex_destroy", pthread_mutex_destroy(&m));

	PI("ce2.shared_cond_init", pthread_cond_init(&ce2_c, NULL));
	PI("ce2.shared_mutex_init", pthread_mutex_init(&ce2_m, NULL));
	ce2_stage = 0;
	ce2_wake = 0;
	PI("ce2.waiter_create", pthread_create(&t, NULL, ce2_waiter, NULL));
	while (ce2_stage < 1)
		sched_yield();
	PI("ce2.waiter_signal", pthread_cond_signal(&ce2_c));
	ce2_wake = 1;
	PI("ce2.waiter_signal2", pthread_cond_signal(&ce2_c));
	PI("ce2.waiter_join", pthread_join(t, NULL));
	PI("ce2.shared_cond_destroy", pthread_cond_destroy(&ce2_c));
	PI("ce2.shared_mutex_destroy", pthread_mutex_destroy(&ce2_m));
}

/* ---- mutex edges 2 ---------------------------------------------------- */

static pthread_mutex_t me2_m = PTHREAD_MUTEX_INITIALIZER;
static volatile int me2_stage;

static void *
me2_locker(void *a)
{
	(void)a;
	pthread_mutex_lock(&me2_m);
	me2_stage = 1;
	while (me2_stage < 2)
		sched_yield();
	pthread_mutex_unlock(&me2_m);
	return NULL;
}

static void
mutex_edges2_case(void)
{
	pthread_mutexattr_t ma, ra, pa;
	pthread_mutex_t m, rm, pm;
	pthread_t t;
	pid_t p;
	int v, ceil, rc, st = 0, i;

	PI("me2.attr_init", pthread_mutexattr_init(&ma));
	PI("me2.attr_setpshared_1", pthread_mutexattr_setpshared(&ma, 1));
	v = -1;
	PI("me2.attr_getpshared_rc", pthread_mutexattr_getpshared(&ma, &v));
	PI("me2.attr_getpshared", v);
	PI("me2.attr_setprotocol_protect", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_PROTECT));
	PI("me2.attr_setprioceiling_11", pthread_mutexattr_setprioceiling(&ma, 11));
	rc = pthread_mutex_init(&m, &ma);
	PI("me2.init", rc);
	PI("me2.attr_destroy_early", pthread_mutexattr_destroy(&ma));
	if (rc == 0) {
		ceil = -1;
		PI("me2.getceil_rc", pthread_mutex_getprioceiling(&m, &ceil));
		PI("me2.getceil", ceil);
		PI("me2.lock", pthread_mutex_lock(&m));
		PI("me2.unlock", pthread_mutex_unlock(&m));
		PI("me2.destroy", pthread_mutex_destroy(&m));
		PI("me2.destroy_twice", pthread_mutex_destroy(&m));
	}

	PI("me2.rec_attr_init", pthread_mutexattr_init(&ra));
	PI("me2.rec_attr_settype", pthread_mutexattr_settype(&ra, PTHREAD_MUTEX_RECURSIVE));
	PI("me2.rec_init", pthread_mutex_init(&rm, &ra));
	PI("me2.rec_attr_destroy", pthread_mutexattr_destroy(&ra));
	PI("me2.rec_lock1", pthread_mutex_lock(&rm));
	PI("me2.rec_lock2", pthread_mutex_lock(&rm));
	PI("me2.rec_unlock1", pthread_mutex_unlock(&rm));
	PI("me2.rec_unlock2", pthread_mutex_unlock(&rm));
	PI("me2.rec_unlock3", pthread_mutex_unlock(&rm));
	PI("me2.rec_destroy", pthread_mutex_destroy(&rm));

	me2_stage = 0;
	PI("me2.other_create", pthread_create(&t, NULL, me2_locker, NULL));
	while (me2_stage < 1)
		sched_yield();
	PI("me2.trylock_other_held", pthread_mutex_trylock(&me2_m));
	me2_stage = 2;
	PI("me2.other_join", pthread_join(t, NULL));

	PI("me2.fork_lock", pthread_mutex_lock(&me2_m));
	p = fork();
	if (p == 0) {
		raw_int("me2.child_trylock_parent_held", pthread_mutex_trylock(&me2_m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("me2.fork_child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("me2.fork_unlock", pthread_mutex_unlock(&me2_m));

	PI("me2.pshared_attr_init", pthread_mutexattr_init(&pa));
	PI("me2.pshared_attr_set", pthread_mutexattr_setpshared(&pa, PTHREAD_PROCESS_SHARED));
	rc = pthread_mutex_init(&pm, &pa);
	PI("me2.pshared_init", rc);
	PI("me2.pshared_attr_destroy", pthread_mutexattr_destroy(&pa));
	if (rc == 0) {
		PI("me2.pshared_lock", pthread_mutex_lock(&pm));
		PI("me2.pshared_unlock", pthread_mutex_unlock(&pm));
		PI("me2.pshared_destroy", pthread_mutex_destroy(&pm));
	}

	/* repeated init/destroy cycles must leave the mutex reusable */
	for (i = 0; i < 3; i++) {
		PI("me2.cycle_init", pthread_mutex_init(&m, NULL));
		PI("me2.cycle_lock", pthread_mutex_lock(&m));
		PI("me2.cycle_unlock", pthread_mutex_unlock(&m));
		PI("me2.cycle_destroy", pthread_mutex_destroy(&m));
	}
}

/* ---- rwlock edges 2 --------------------------------------------------- */

static pthread_rwlock_t re2_rw;
static volatile int re2_stage;

static void *
re2_holder(void *a)
{
	(void)a;
	pthread_rwlock_wrlock(&re2_rw);
	re2_stage = 1;
	while (re2_stage < 2)
		sched_yield();
	pthread_rwlock_unlock(&re2_rw);
	return NULL;
}

static void
rwlock_edges2_case(void)
{
	pthread_rwlock_t rw, prw;
	pthread_rwlockattr_t ra;
	pthread_t t;
	int v, rc;

	PI("re2.attr_init", pthread_rwlockattr_init(&ra));
	v = -1;
	PI("re2.attr_get_default_rc", pthread_rwlockattr_getpshared(&ra, &v));
	PI("re2.attr_default", v);
	PI("re2.attr_set_shared", pthread_rwlockattr_setpshared(&ra, 1));
	v = -1;
	PI("re2.attr_get_shared_rc", pthread_rwlockattr_getpshared(&ra, &v));
	PI("re2.attr_shared", v);
	PI("re2.attr_set_zero", pthread_rwlockattr_setpshared(&ra, 0));
	v = -1;
	pthread_rwlockattr_getpshared(&ra, &v);
	PI("re2.attr_after_zero", v);
	PI("re2.attr_destroy", pthread_rwlockattr_destroy(&ra));

	PI("re2.init", pthread_rwlock_init(&rw, NULL));
	PI("re2.rdlock", pthread_rwlock_rdlock(&rw));
	PI("re2.tryrdlock_readheld", pthread_rwlock_tryrdlock(&rw));
	PI("re2.unlock1", pthread_rwlock_unlock(&rw));
	PI("re2.unlock2", pthread_rwlock_unlock(&rw));
	PI("re2.trywrlock_free", pthread_rwlock_trywrlock(&rw));
	PI("re2.unlock3", pthread_rwlock_unlock(&rw));
	PI("re2.rdlock2", pthread_rwlock_rdlock(&rw));
	PI("re2.trywrlock_readheld", pthread_rwlock_trywrlock(&rw));
	PI("re2.unlock4", pthread_rwlock_unlock(&rw));
	PI("re2.wrlock", pthread_rwlock_wrlock(&rw));
	PI("re2.tryrdlock_writeheld", pthread_rwlock_tryrdlock(&rw));
	PI("re2.trywrlock_writeheld", pthread_rwlock_trywrlock(&rw));
	PI("re2.unlock5", pthread_rwlock_unlock(&rw));
	PI("re2.destroy", pthread_rwlock_destroy(&rw));
	PI("re2.tryrdlock_destroyed", pthread_rwlock_tryrdlock(&rw));
	PI("re2.destroy_twice", pthread_rwlock_destroy(&rw));

	PI("re2.init2", pthread_rwlock_init(&re2_rw, NULL));
	re2_stage = 0;
	PI("re2.holder_create", pthread_create(&t, NULL, re2_holder, NULL));
	while (re2_stage < 1)
		sched_yield();
	PI("re2.tryrdlock_other_wheld", pthread_rwlock_tryrdlock(&re2_rw));
	re2_stage = 2;
	PI("re2.rdlock_after_unlock", pthread_rwlock_rdlock(&re2_rw));
	PI("re2.holder_join", pthread_join(t, NULL));
	PI("re2.unlock6", pthread_rwlock_unlock(&re2_rw));
	PI("re2.destroy2", pthread_rwlock_destroy(&re2_rw));

	pthread_rwlockattr_t pa;
	PI("re2.pshared_attr_init", pthread_rwlockattr_init(&pa));
	PI("re2.pshared_attr_set", pthread_rwlockattr_setpshared(&pa, PTHREAD_PROCESS_SHARED));
	rc = pthread_rwlock_init(&prw, &pa);
	PI("re2.pshared_init", rc);
	PI("re2.pshared_attr_destroy", pthread_rwlockattr_destroy(&pa));
	if (rc == 0) {
		PI("re2.pshared_wrlock", pthread_rwlock_wrlock(&prw));
		PI("re2.pshared_unlock", pthread_rwlock_unlock(&prw));
		PI("re2.pshared_destroy", pthread_rwlock_destroy(&prw));
	}
}

/* ---- once edges 2 ----------------------------------------------------- */

static pthread_once_t oe2_once = PTHREAD_ONCE_INIT;
static int oe2_count;
static void oe2_fn(void) { oe2_count++; }

static pthread_once_t oe2_once3 = PTHREAD_ONCE_INIT;
static volatile int oe2_n3;
static void oe2_slow(void)
{
	oe2_n3++;
	for (volatile int i = 0; i < 200000; i++)
		;
}
static void *oe2_thr(void *a) { (void)a; pthread_once(&oe2_once3, oe2_slow); return NULL; }

static void
once_edges2_case(void)
{
	pthread_t ts[4];
	pid_t p;
	int st = 0;

	PI("oe2.parent_once", pthread_once(&oe2_once, oe2_fn));
	PI("oe2.parent_count", oe2_count);
	p = fork();
	if (p == 0) {
		pthread_once(&oe2_once, oe2_fn);
		raw_int("oe2.child_count", oe2_count);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("oe2.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("oe2.after_count", oe2_count);

	oe2_n3 = 0;
	for (int i = 0; i < 4; i++)
		PI("oe2.contend_create", pthread_create(&ts[i], NULL, oe2_thr, NULL));
	for (int i = 0; i < 4; i++)
		PI("oe2.contend_join", pthread_join(ts[i], NULL));
	PI("oe2.contention_count", oe2_n3);
}

/* ---- key edges 2 ------------------------------------------------------ */

static pthread_key_t ke2_key;
static volatile int ke2_dtors;
static void ke2_dtor(void *v) { (void)v; ke2_dtors++; }
static void *ke2_worker(void *a)
{
	(void)a;
	pthread_setspecific(ke2_key, (void *)7);
	return NULL;
}

static void
key_edges2_case(void)
{
	pthread_key_t k2;
	pthread_t t;
	pid_t p;
	int st = 0;

	PI("ke2.create", pthread_key_create(&ke2_key, ke2_dtor));
	PI("ke2.get_unset_null", pthread_getspecific(ke2_key) == NULL);
	PI("ke2.set", pthread_setspecific(ke2_key, (void *)5));
	PI("ke2.get", (int)(intptr_t)pthread_getspecific(ke2_key));
	p = fork();
	if (p == 0) {
		raw_int("ke2.child_value", (int)(intptr_t)pthread_getspecific(ke2_key));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("ke2.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	ke2_dtors = 0;
	PI("ke2.worker_create", pthread_create(&t, NULL, ke2_worker, NULL));
	PI("ke2.worker_join", pthread_join(t, NULL));
	PI("ke2.dtor_after_worker", ke2_dtors);
	PI("ke2.main_value_still", (int)(intptr_t)pthread_getspecific(ke2_key));
	PI("ke2.delete", pthread_key_delete(ke2_key));
	PI("ke2.get_after_delete_null", pthread_getspecific(ke2_key) == NULL);
	PI("ke2.create_nodtor", pthread_key_create(&k2, NULL));
	PI("ke2.set_nodtor", pthread_setspecific(k2, (void *)9));
	PI("ke2.get_nodtor", (int)(intptr_t)pthread_getspecific(k2));
	PI("ke2.delete_nodtor", pthread_key_delete(k2));
}

/* ---- cleanup edges 2 -------------------------------------------------- */

static char cl3_log[16];
static pthread_mutex_t cl3_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cl3_c = PTHREAD_COND_INITIALIZER;

static void
cl3_append(void *arg)
{
	strlcat(cl3_log, (const char *)arg, sizeof cl3_log);
}

static void *
cl3_cancel_thread(void *a)
{
	(void)a;
	pthread_mutex_lock(&cl3_m);
	pthread_cleanup_push(cl3_append, "A");
	pthread_cleanup_push(cl3_append, "B");
	pthread_cond_wait(&cl3_c, &cl3_m);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	pthread_mutex_unlock(&cl3_m);
	return NULL;
}

static void *
cl3_exit_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(cl3_append, "E");
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cleanup_edges3_case(void)
{
	pthread_t t;
	void *v;

	cl3_log[0] = 0;
	pthread_cleanup_push(cl3_append, "A");
	pthread_cleanup_push(cl3_append, "B");
	pthread_cleanup_pop(1);
	pthread_cleanup_pop(1);
	P("cl3.nested_order=%s", cl3_log);

	cl3_log[0] = 0;
	pthread_cleanup_push(cl3_append, "C");
	pthread_cleanup_pop(0);
	PI("cl3.discard_empty", cl3_log[0] == 0);

	cl3_log[0] = 0;
	PI("cl3.cancel_create", pthread_create(&t, NULL, cl3_cancel_thread, NULL));
	usleep(1000);
	PI("cl3.cancel", pthread_cancel(t));
	PI("cl3.cancel_join", pthread_join(t, &v));
	P("cl3.cancel_log=%s", cl3_log);
	PI("cl3.canceled", v == PTHREAD_CANCELED);

	cl3_log[0] = 0;
	PI("cl3.exit_create", pthread_create(&t, NULL, cl3_exit_thread, NULL));
	PI("cl3.exit_join", pthread_join(t, NULL));
	P("cl3.exit_log=%s", cl3_log);
}

/* ---- QoS override matrix 2 -------------------------------------------- */

static volatile int qo3_stage;
static qos_class_t qo3_w_base, qo3_w_during, qo3_w_after;
static int qo3_w_base_rel, qo3_w_rel_during, qo3_w_rel_after;

static void *
qo3_worker(void *a)
{
	qos_class_t q;
	int r;

	(void)a;
	pthread_get_qos_class_np(pthread_self(), &qo3_w_base, &qo3_w_base_rel);
	qo3_stage = 1;
	while (qo3_stage < 2)
		sched_yield();
	pthread_get_qos_class_np(pthread_self(), &q, &r);
	qo3_w_during = q;
	qo3_w_rel_during = r;
	qo3_stage = 3;
	while (qo3_stage < 4)
		sched_yield();
	pthread_get_qos_class_np(pthread_self(), &q, &r);
	qo3_w_after = q;
	qo3_w_rel_after = r;
	return NULL;
}

static void
qo_matrix2_case(void)
{
	qos_class_t base, q;
	int brel, r;
	pthread_override_t tok, tok2;
	pthread_t t;

	PI("qo3.get_base_rc", pthread_get_qos_class_np(pthread_self(), &base, &brel));
	tok = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UTILITY, 0);
	PI("qo3.ov_util_nonnull", tok != NULL);
	PI("qo3.ov_get_rc", pthread_get_qos_class_np(pthread_self(), &q, &r));
	PI("qo3.ov_eq_base", q == base);
	PI("qo3.ov_rel_eq_base", r == brel);
	PI("qo3.ov_self_eq_base", qos_class_self() == base);
	PI("qo3.ov_end", pthread_override_qos_class_end_np(tok));
	tok = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_BACKGROUND, -15);
	PI("qo3.ov_neg_nonnull", tok != NULL);
	if (tok)
		PI("qo3.ov_neg_end", pthread_override_qos_class_end_np(tok));
	tok = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_USER_INTERACTIVE, 15);
	PI("qo3.ov_pos_nonnull", tok != NULL);
	if (tok)
		PI("qo3.ov_pos_end", pthread_override_qos_class_end_np(tok));
	tok = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UTILITY, 1);
	PI("qo3.ov_one_nonnull", tok != NULL);
	if (tok)
		PI("qo3.ov_one_end", pthread_override_qos_class_end_np(tok));
	tok = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UTILITY, -1);
	PI("qo3.ov_neg1_nonnull", tok != NULL);
	if (tok)
		PI("qo3.ov_neg1_end", pthread_override_qos_class_end_np(tok));
	PI("qo3.unspec_null", pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UNSPECIFIED, 0) == NULL);
	PI("qo3.invalid_null", pthread_override_qos_class_start_np(pthread_self(), (qos_class_t)99, 0) == NULL);

	tok = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UTILITY, 0);
	tok2 = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_BACKGROUND, 0);
	PI("qo3.nest1_nonnull", tok != NULL);
	PI("qo3.nest2_nonnull", tok2 != NULL);
	pthread_get_qos_class_np(pthread_self(), &q, &r);
	PI("qo3.nest_eq_base", q == base);
	PI("qo3.nest_end2", pthread_override_qos_class_end_np(tok2));
	pthread_get_qos_class_np(pthread_self(), &q, &r);
	PI("qo3.nest_mid_eq_base", q == base);
	PI("qo3.nest_end1", pthread_override_qos_class_end_np(tok));

	qo3_stage = 0;
	PI("qo3.worker_create", pthread_create(&t, NULL, qo3_worker, NULL));
	while (qo3_stage < 1)
		sched_yield();
	tok = pthread_override_qos_class_start_np(t, QOS_CLASS_USER_INITIATED, 0);
	PI("qo3.other_nonnull", tok != NULL);
	PI("qo3.other_get_rc", pthread_get_qos_class_np(t, &q, &r));
	PI("qo3.other_during_eq_base", q == qo3_w_base);
	PI("qo3.other_during_rel_eq_base", r == qo3_w_base_rel);
	qo3_stage = 2;
	while (qo3_stage < 3)
		sched_yield();
	PI("qo3.other_end", pthread_override_qos_class_end_np(tok));
	qo3_stage = 4;
	PI("qo3.worker_join", pthread_join(t, NULL));
	PI("qo3.worker_during_eq_base", qo3_w_during == qo3_w_base);
	PI("qo3.worker_during_rel_eq_base", qo3_w_rel_during == qo3_w_base_rel);
	PI("qo3.worker_after_eq_base", qo3_w_after == qo3_w_base);
	PI("qo3.worker_after_rel_eq_base", qo3_w_rel_after == qo3_w_base_rel);
}

/* ---- semaphore edges 2 ------------------------------------------------ */

static void
sem_edges2_case(void)
{
	sem_t *s, *s2, *e;
	char name[64];
	int val;

	sem_unlink("/c286-sem");
	s = sem_open("/c286-sem", O_CREAT | O_EXCL, 0600, 1);
	PI("se3.open", s != SEM_FAILED);
	if (s == SEM_FAILED)
		return;
	s2 = sem_open("/c286-sem", 0);
	PI("se3.reopen", s2 != SEM_FAILED);
	PI("se3.trywait_s2", sem_trywait(s2));
	PI("se3.trywait_s2_again", sem_trywait(s2));
	PI("se3.trywait_errno", errno);
	PI("se3.post_s", sem_post(s));
	PI("se3.trywait_s2_after_post", sem_trywait(s2));
	PI("se3.close_s2", sem_close(s2));
	PI("se3.close_s2_twice", sem_close(s2));
	errno = 0;
	PI("se3.getvalue_s", sem_getvalue(s, &val));
	PI("se3.getvalue_errno", errno);

	errno = 0;
	e = sem_open("", O_CREAT, 0600, 0);
	PI("se3.empty_failed", e == SEM_FAILED);
	PI("se3.empty_errno", errno);
	if (e != SEM_FAILED)
		sem_close(e);
	errno = 0;
	e = sem_open("/", O_CREAT, 0600, 0);
	PI("se3.slash_failed", e == SEM_FAILED);
	PI("se3.slash_errno", errno);
	if (e != SEM_FAILED)
		sem_close(e);

	memset(name, 'a', sizeof name);
	name[0] = '/';
	name[31] = 0;
	errno = 0;
	e = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	PI("se3.name31_failed", e == SEM_FAILED);
	PI("se3.name31_errno", errno);
	if (e != SEM_FAILED) {
		PI("se3.name31_close", sem_close(e));
		PI("se3.name31_unlink", sem_unlink(name));
	}
	name[32] = 0;
	errno = 0;
	e = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	PI("se3.name32_failed", e == SEM_FAILED);
	PI("se3.name32_errno", errno);
	if (e != SEM_FAILED) {
		sem_close(e);
		sem_unlink(name);
	}

	PI("se3.post_before_fork", sem_post(s));
	{
		pid_t p = fork();
		int st = 0;
		if (p == 0) {
			raw_int("se3.child_trywait", sem_trywait(s));
			_exit(0);
		}
		waitpid(p, &st, 0);
		PI("se3.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	PI("se3.close", sem_close(s));
	PI("se3.unlink", sem_unlink("/c286-sem"));
}

/* ---- fork / exec interactions 2 --------------------------------------- */

static char fx2_prep[16], fx2_par[16], fx2_chi[16];
static void fx2_p1(void) { strlcat(fx2_prep, "A", sizeof fx2_prep); }
static void fx2_p2(void) { strlcat(fx2_prep, "B", sizeof fx2_prep); }
static void fx2_p3(void) { strlcat(fx2_prep, "C", sizeof fx2_prep); }
static void fx2_a1(void) { strlcat(fx2_par, "a", sizeof fx2_par); }
static void fx2_a2(void) { strlcat(fx2_par, "b", sizeof fx2_par); }
static void fx2_a3(void) { strlcat(fx2_par, "c", sizeof fx2_par); }
static void fx2_c1(void) { strlcat(fx2_chi, "x", sizeof fx2_chi); }
static void fx2_c2(void) { strlcat(fx2_chi, "y", sizeof fx2_chi); }
static void fx2_c3(void) { strlcat(fx2_chi, "z", sizeof fx2_chi); }

static void
fork_exec2_case(void)
{
	pthread_rwlock_t rw;
	pthread_mutex_t m;
	pid_t p;
	int st = 0;

	fx2_prep[0] = fx2_par[0] = fx2_chi[0] = 0;
	PI("fx2.atfork1", pthread_atfork(fx2_p1, fx2_a1, fx2_c1));
	PI("fx2.atfork2", pthread_atfork(fx2_p2, fx2_a2, fx2_c2));
	PI("fx2.atfork3", pthread_atfork(fx2_p3, fx2_a3, fx2_c3));
	p = fork();
	if (p == 0) {
		raw_str("fx2.child_prep", fx2_prep);
		raw_str("fx2.child_handlers", fx2_chi);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx2.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	P("fx2.parent_prep=%s", fx2_prep);
	P("fx2.parent_handlers=%s", fx2_par);
	PI("fx2.atfork_null", pthread_atfork(NULL, NULL, NULL));

	PI("fx2.rw_init", pthread_rwlock_init(&rw, NULL));
	PI("fx2.rw_wrlock", pthread_rwlock_wrlock(&rw));
	p = fork();
	if (p == 0) {
		raw_int("fx2.child_trywrlock", pthread_rwlock_trywrlock(&rw));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx2.rw_child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx2.rw_unlock", pthread_rwlock_unlock(&rw));
	PI("fx2.rw_destroy", pthread_rwlock_destroy(&rw));

	PI("fx2.m_init", pthread_mutex_init(&m, NULL));
	PI("fx2.m_lock", pthread_mutex_lock(&m));
	p = fork();
	if (p == 0) {
		raw_int("fx2.child_mutex_trylock", pthread_mutex_trylock(&m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fx2.m_child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx2.m_unlock", pthread_mutex_unlock(&m));
	PI("fx2.m_destroy", pthread_mutex_destroy(&m));
}

/* ---- cancellation corners 2 ------------------------------------------- */

static pthread_mutex_t cc3_m = PTHREAD_MUTEX_INITIALIZER;
static volatile int cc3_cleanup;

static void
cc3_cl(void *a)
{
	(void)a;
	cc3_cleanup = 1;
}

static void *
cc3_mutex_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(cc3_cl, NULL);
	pthread_mutex_lock(&cc3_m);
	pthread_cleanup_pop(0);
	pthread_mutex_unlock(&cc3_m);
	return NULL;
}

static pthread_once_t cc3_once = PTHREAD_ONCE_INIT;
static volatile int cc3_entered, cc3_release;
static void
cc3_once_fn(void)
{
	cc3_entered = 1;
	while (!cc3_release)
		sched_yield();
}
static void *
cc3_once_thread(void *a)
{
	(void)a;
	pthread_once(&cc3_once, cc3_once_fn);
	return NULL;
}

static void
cancel_mutex_case(void)
{
	pthread_t t;
	void *v;

	PI("cc3.mutex_lock", pthread_mutex_lock(&cc3_m));
	cc3_cleanup = 0;
	PI("cc3.mutex_create", pthread_create(&t, NULL, cc3_mutex_thread, NULL));
	usleep(1000);
	PI("cc3.mutex_cancel", pthread_cancel(t));
	PI("cc3.mutex_unlock", pthread_mutex_unlock(&cc3_m));
	PI("cc3.mutex_join", pthread_join(t, &v));
	PI("cc3.mutex_cleanup", cc3_cleanup);
	PI("cc3.mutex_canceled", v == PTHREAD_CANCELED);
}

static void
cancel_once_case(void)
{
	pthread_t t;
	void *v;

	cc3_entered = 0;
	cc3_release = 0;
	PI("cc3.once_create", pthread_create(&t, NULL, cc3_once_thread, NULL));
	while (!cc3_entered)
		sched_yield();
	PI("cc3.once_cancel", pthread_cancel(t));
	cc3_release = 1;
	PI("cc3.once_join", pthread_join(t, &v));
	PI("cc3.once_canceled", v == PTHREAD_CANCELED);
}

static void
cancel_state_case(void)
{
	int old;

	old = -1;
	PI("cc3.setstate_disable", pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old));
	PI("cc3.old_enable", old);
	old = -1;
	PI("cc3.setstate_enable", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old));
	PI("cc3.old_disable", old);
	old = -1;
	PI("cc3.settype_async", pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &old));
	PI("cc3.old_deferred", old);
	PI("cc3.settype_deferred", pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, NULL));
}

/* ---- stack guard pages ------------------------------------------------ */

static size_t sg2_size;
static void *sg2_top;

static void *
sg2_thread(void *a)
{
	(void)a;
	sg2_top = pthread_get_stackaddr_np(pthread_self());
	sg2_size = pthread_get_stacksize_np(pthread_self());
	return NULL;
}

static void
stack_guard2_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	size_t g;
	void *buf;

	PI("sg2.init", pthread_attr_init(&a));
	PI("sg2.guard_32k_set", pthread_attr_setguardsize(&a, 32768));
	PI("sg2.stack_128k_set", pthread_attr_setstacksize(&a, 131072));
	sg2_size = 0;
	sg2_top = NULL;
	PI("sg2.create1", pthread_create(&t, &a, sg2_thread, NULL));
	PI("sg2.join1", pthread_join(t, NULL));
	PI("sg2.size_128k_guard32k", sg2_size);
	PI("sg2.top_page_aligned", ((uintptr_t)sg2_top % (uintptr_t)getpagesize()) == 0);
	PI("sg2.bottom_page_aligned", (((uintptr_t)sg2_top - sg2_size) % (uintptr_t)getpagesize()) == 0);
	g = 0;
	PI("sg2.getguard_rc", pthread_attr_getguardsize(&a, &g));
	PI("sg2.getguard", g);
	PI("sg2.guard_0_set", pthread_attr_setguardsize(&a, 0));
	sg2_size = 0;
	PI("sg2.create2", pthread_create(&t, &a, sg2_thread, NULL));
	PI("sg2.join2", pthread_join(t, NULL));
	PI("sg2.size_128k_guard0", sg2_size);
	PI("sg2.attr_destroy", pthread_attr_destroy(&a));

	PI("sg2.init_default", pthread_attr_init(&a));
	sg2_size = 0;
	PI("sg2.create3", pthread_create(&t, &a, sg2_thread, NULL));
	PI("sg2.join3", pthread_join(t, NULL));
	PI("sg2.size_default", sg2_size);
	PI("sg2.destroy_default", pthread_attr_destroy(&a));

	buf = mmap(NULL, 524288, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
	PI("sg2.init_custom", pthread_attr_init(&a));
	PI("sg2.custom_stack_set", pthread_attr_setstack(&a, buf, 524288));
	PI("sg2.custom_guard_set", pthread_attr_setguardsize(&a, 16384));
	sg2_size = 0;
	sg2_top = NULL;
	PI("sg2.create_custom", pthread_create(&t, &a, sg2_thread, NULL));
	PI("sg2.join_custom", pthread_join(t, NULL));
	PI("sg2.custom_size", sg2_size);
	PI("sg2.custom_top_eq_end", sg2_top == (char *)buf + 524288);
	PI("sg2.destroy_custom", pthread_attr_destroy(&a));
	munmap(buf, 524288);

	PI("sg2.init_min", pthread_attr_init(&a));
	PI("sg2.stack_min_set", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	sg2_size = 0;
	PI("sg2.create_min", pthread_create(&t, &a, sg2_thread, NULL));
	PI("sg2.join_min", pthread_join(t, NULL));
	PI("sg2.size_min", sg2_size);
	PI("sg2.destroy_min", pthread_attr_destroy(&a));
}

/* ---- naming and signal masks 2 ---------------------------------------- */

static char nm3_name[64];
static volatile int nm3_stage;

static void *
nm3_worker(void *a)
{
	(void)a;
	pthread_setname_np("c286wrk");
	pthread_getname_np(pthread_self(), nm3_name, sizeof nm3_name);
	nm3_stage = 1;
	while (nm3_stage < 2)
		sched_yield();
	return NULL;
}

static void
name_mask2_case(void)
{
	pthread_t t;
	char buf[64], n63[64], n64[65], tiny[2];
	sigset_t set, old, cur;
	int sig;
	uint64_t tid = 0;
	pid_t p;
	int st = 0;

	nm3_stage = 0;
	memset(nm3_name, 0, sizeof nm3_name);
	PI("nm3.create", pthread_create(&t, NULL, nm3_worker, NULL));
	while (nm3_stage < 1)
		sched_yield();
	PI("nm3.getname_worker_rc", pthread_getname_np(t, buf, sizeof buf));
	PI("nm3.worker_name_eq", strcmp(buf, "c286wrk") == 0);
	PI("nm3.worker_self_name_eq", strcmp(nm3_name, "c286wrk") == 0);
	nm3_stage = 2;
	PI("nm3.join", pthread_join(t, NULL));
	PI("nm3.getname_joined_rc", pthread_getname_np(t, buf, sizeof buf));
	PI("nm3.threadid_joined_rc", pthread_threadid_np(t, &tid));
	PI("nm3.threadid_joined_zero", tid == 0);

	memset(n63, 'a', 63);
	n63[63] = 0;
	memset(n64, 'b', 64);
	n64[64] = 0;
	PI("nm3.set63", pthread_setname_np(n63));
	buf[0] = 0;
	PI("nm3.get63_rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm3.get63_eq", strcmp(buf, n63) == 0);
	PI("nm3.set64", pthread_setname_np(n64));
	buf[0] = 0;
	pthread_getname_np(pthread_self(), buf, sizeof buf);
	PI("nm3.after64_still63", strcmp(buf, n63) == 0);
	tiny[0] = tiny[1] = 'X';
	PI("nm3.getname_2byte_rc", pthread_getname_np(pthread_self(), tiny, 2));
	PI("nm3.getname_2byte_first", (unsigned char)tiny[0]);
	PI("nm3.reset", pthread_setname_np(""));

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	PI("nm3.block", pthread_sigmask(SIG_BLOCK, &set, &old));
	PI("nm3.kill_self", pthread_kill(pthread_self(), SIGUSR1));
	PI("nm3.pending_rc", sigpending(&cur));
	PI("nm3.pending_has", sigismember(&cur, SIGUSR1));
	sig = 0;
	PI("nm3.sigwait_rc", sigwait(&set, &sig));
	PI("nm3.sigwait_sig", sig);
	PI("nm3.restore", pthread_sigmask(SIG_SETMASK, &old, NULL));

	PI("nm3.block2", pthread_sigmask(SIG_BLOCK, &set, NULL));
	p = fork();
	if (p == 0) {
		sigset_t c;
		sigprocmask(SIG_SETMASK, NULL, &c);
		raw_int("nm3.child_inherited_blocked", sigismember(&c, SIGUSR1));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("nm3.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("nm3.unblock", pthread_sigmask(SIG_UNBLOCK, &set, NULL));
}

/* ---- misc SPI corners 2 ----------------------------------------------- */

static volatile int mi2_stage;
static int mi2_worker_main_np;
static qos_class_t mi2_main_q;
static int mi2_main_rel;
static char mi2_main_name[64];

static void *
mi2_worker(void *a)
{
	(void)a;
	mi2_worker_main_np = pthread_main_np();
	pthread_get_qos_class_np(pthread_main_thread_np(), &mi2_main_q, &mi2_main_rel);
	pthread_getname_np(pthread_main_thread_np(), mi2_main_name, sizeof mi2_main_name);
	mi2_stage = 1;
	return NULL;
}

static void
misc2_case(void)
{
	void *addr = pthread_get_stackaddr_np(pthread_self());
	size_t size = pthread_get_stacksize_np(pthread_self());
	int pol = -1, ps = getpagesize();
	struct sched_param sp;
	pthread_t t;
	mach_port_t mp;
	uint64_t tid = 0, tid2 = 0;
	qos_class_t q, mq;
	int r, mr;

	PI("mi2.main_top_page_aligned", ((uintptr_t)addr % (uintptr_t)ps) == 0);
	PI("mi2.main_size_page_aligned", (size % (size_t)ps) == 0);
	PI("mi2.main_np", pthread_main_np());
	memset(&sp, 0, sizeof sp);
	PI("mi2.getsched_rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("mi2.getsched_policy", pol);
	sp.sched_priority = 0;
	PI("mi2.setsched_other", pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp));
	mp = pthread_mach_thread_np(pthread_self());
	PI("mi2.mach_nonnull", mp != MACH_PORT_NULL);
	PI("mi2.from_mach_self", pthread_from_mach_thread_np(mp) == pthread_self());
	PI("mi2.threadid_null_rc", pthread_threadid_np(NULL, &tid));
	PI("mi2.threadid_self_rc", pthread_threadid_np(pthread_self(), &tid2));
	PI("mi2.threadid_eq", tid == tid2);
	PI("mi2.set_qos_self", pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0));
	q = QOS_CLASS_DEFAULT;
	r = -1;
	PI("mi2.get_qos_self_rc", pthread_get_qos_class_np(pthread_self(), &q, &r));
	PI("mi2.qos_self_eq_unspec", q == QOS_CLASS_UNSPECIFIED);
	PI("mi2.qos_self_rel_zero", r == 0);
	mq = QOS_CLASS_DEFAULT;
	mr = -1;
	pthread_get_qos_class_np(pthread_self(), &mq, &mr);
	mi2_stage = 0;
	PI("mi2.worker_create", pthread_create(&t, NULL, mi2_worker, NULL));
	PI("mi2.worker_join", pthread_join(t, NULL));
	PI("mi2.worker_main_np", mi2_worker_main_np);
	PI("mi2.worker_sees_main_class_eq", mi2_main_q == mq);
	PI("mi2.worker_sees_main_rel_eq", mi2_main_rel == mr);
	PI("mi2.worker_sees_main_name_empty", mi2_main_name[0] == 0);
}

/* ---- dlsym surface 2 -------------------------------------------------- */

static void
symbol_gaps_case(void)
{
	static const char *syms[] = {
		"pthread_atfork", "pthread_attr_destroy", "pthread_attr_get_qos_class_np",
		"pthread_attr_getdetachstate", "pthread_attr_getguardsize",
		"pthread_attr_getinheritsched", "pthread_attr_getschedparam",
		"pthread_attr_getschedpolicy", "pthread_attr_getscope",
		"pthread_attr_getstack", "pthread_attr_getstackaddr",
		"pthread_attr_getstacksize", "pthread_attr_init",
		"pthread_attr_set_qos_class_np", "pthread_attr_setdetachstate",
		"pthread_attr_setguardsize", "pthread_attr_setinheritsched",
		"pthread_attr_setschedparam", "pthread_attr_setschedpolicy",
		"pthread_attr_setscope", "pthread_attr_setstack",
		"pthread_attr_setstackaddr", "pthread_attr_setstacksize",
		"pthread_cancel", "pthread_chdir_np", "pthread_cond_broadcast",
		"pthread_cond_destroy", "pthread_cond_init", "pthread_cond_signal",
		"pthread_cond_signal_thread_np", "pthread_cond_timedwait",
		"pthread_cond_timedwait_relative_np", "pthread_cond_wait",
		"pthread_condattr_destroy", "pthread_condattr_getpshared",
		"pthread_condattr_init", "pthread_condattr_setpshared",
		"pthread_create", "pthread_create_suspended_np",
		"pthread_current_stack_contains_np", "pthread_detach",
		"pthread_equal", "pthread_exit", "pthread_fchdir_np",
		"pthread_from_mach_thread_np", "pthread_get_qos_class_np",
		"pthread_get_stackaddr_np", "pthread_get_stacksize_np",
		"pthread_getconcurrency", "pthread_getname_np",
		"pthread_getschedparam", "pthread_getspecific",
		"pthread_is_threaded_np", "pthread_jit_write_freeze_callbacks_np",
		"pthread_jit_write_protect_np",
		"pthread_jit_write_protect_supported_np", "pthread_join",
		"pthread_key_create", "pthread_key_delete", "pthread_key_init_np",
		"pthread_kill", "pthread_mach_thread_np", "pthread_main_np",
		"pthread_main_thread_np", "pthread_mutex_destroy",
		"pthread_mutex_getprioceiling", "pthread_mutex_init",
		"pthread_mutex_lock", "pthread_mutex_setprioceiling",
		"pthread_mutex_trylock", "pthread_mutex_unlock",
		"pthread_mutexattr_destroy", "pthread_mutexattr_getpolicy_np",
		"pthread_mutexattr_getprioceiling", "pthread_mutexattr_getprotocol",
		"pthread_mutexattr_getpshared", "pthread_mutexattr_gettype",
		"pthread_mutexattr_init", "pthread_mutexattr_setpolicy_np",
		"pthread_mutexattr_setprioceiling", "pthread_mutexattr_setprotocol",
		"pthread_mutexattr_setpshared", "pthread_mutexattr_settype",
		"pthread_once", "pthread_override_qos_class_end_np",
		"pthread_override_qos_class_start_np", "pthread_rwlock_destroy",
		"pthread_rwlock_init", "pthread_rwlock_rdlock",
		"pthread_rwlock_tryrdlock", "pthread_rwlock_trywrlock",
		"pthread_rwlock_unlock", "pthread_rwlock_wrlock",
		"pthread_rwlockattr_destroy", "pthread_rwlockattr_getpshared",
		"pthread_rwlockattr_init", "pthread_rwlockattr_setpshared",
		"pthread_self", "pthread_set_qos_class_self_np",
		"pthread_setcancelstate", "pthread_setcanceltype",
		"pthread_setconcurrency", "pthread_setname_np",
		"pthread_setschedparam", "pthread_setspecific", "pthread_sigmask",
		"pthread_testcancel", "pthread_threadid_np", "pthread_yield_np",
	};
	for (size_t i = 0; i < sizeof syms / sizeof syms[0]; i++)
		P("dg4.%s=%d", syms[i], has(syms[i]));
}

static void
run_all(void)
{
	run("attr_edges2", attr_edges2_case);
	run("cond_edges2", cond_edges2_case);
	run("mutex_edges2", mutex_edges2_case);
	run("rwlock_edges2", rwlock_edges2_case);
	run("once_edges2", once_edges2_case);
	run("key_edges2", key_edges2_case);
	run("cleanup_edges3", cleanup_edges3_case);
	run("qo_matrix2", qo_matrix2_case);
	run("sem_edges2", sem_edges2_case);
	run("fork_exec2", fork_exec2_case);
	run("cancel_mutex", cancel_mutex_case);
	run("cancel_once", cancel_once_case);
	run("cancel_state", cancel_state_case);
	run("stack_guard2", stack_guard2_case);
	run("name_mask2", name_mask2_case);
	run("misc2", misc2_case);
	run("symbol_gaps", symbol_gaps_case);
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C286-SURVEY golden=missing %s", golden_path);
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
	P("C286-SURVEY lines=%d diffs=%d", n, diffs);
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

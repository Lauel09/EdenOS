/*
 * C280: libsystem_pthread breadth 8 - differential probe for the families the
 * earlier pthread surveys (C161/C163/C166/C262/C264/C275) left unpinned:
 * pthread_layout_offsets, attr getter/setter edges, cond/mutex/rwlock/once/key
 * and cleanup edges, the QoS override matrix, max-parallelism, named semaphore
 * edges, fork/exec and posix_spawn interactions, cancellation corners beyond
 * C264's, stack/guard bounds, naming and signal masks, and the remaining
 * dlsym surface.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings);
 * no addresses, pids, thread ids, CPU counts or timing are printed. Every case
 * runs in a forked child so a crash or deadlock in one area cannot truncate
 * the rest.
 *
 * Usage: C280-probe                 print all checks
 *        C280-probe --check GOLDEN  compare with the host golden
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

extern int pthread_qos_max_parallelism(qos_class_t, unsigned long);
extern int pthread_time_constraint_max_parallelism(unsigned long);
extern int pthread_set_qos_class_np(pthread_t, qos_class_t, int);
extern int pthread_attr_setcpupercent_np(pthread_attr_t *, int, unsigned long);
extern int pthread_cpu_number_np(size_t *);
extern int pthread_self_is_exiting_np(void);
extern int pthread_current_stack_contains_np(const void *, size_t);

#define P(...) printf(__VA_ARGS__), printf("\n")
#define PI(id, v) printf(id "=%lld\n", (long long)(v))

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

static int
wait_flag(volatile int *p, int want)
{
	for (int i = 0; i < 400000; i++) {
		if (*p >= want)
			return 1;
		sched_yield();
	}
	return 0;
}

static int
has(const char *s)
{
	return dlsym(RTLD_DEFAULT, s) != NULL;
}

static int
ok_or_eperm(int rc)
{
	return rc == 0 || rc == EPERM;
}

/* ---- pthread_layout_offsets (ABI for CoreSymbolication) ---------------- */

struct c280_plo {
	uint16_t version;
	uint16_t tsd_base_offset;
	uint16_t tsd_base_address_offset;
	uint16_t tsd_entry_size;
};

static void
layout_case(void)
{
	const struct c280_plo *p =
	    (const struct c280_plo *)dlsym(RTLD_DEFAULT, "pthread_layout_offsets");

	PI("lo.found", p != NULL);
	if (p != NULL) {
		PI("lo.version", p->version);
		PI("lo.tsd_base_offset", p->tsd_base_offset);
		PI("lo.tsd_base_addr_offset", p->tsd_base_address_offset);
		PI("lo.tsd_entry_size", p->tsd_entry_size);
	}
}

/* ---- attribute edges -------------------------------------------------- */

static void
attr_edges_case(void)
{
	pthread_attr_t a;
	int v = -1, pol = -1;
	size_t z = 0;
	struct sched_param sp;
	qos_class_t qc = QOS_CLASS_UNSPECIFIED;
	void *sa = (void *)1;

	PI("ae.init.rc", pthread_attr_init(&a));

	PI("ae.detach.get_default_rc", pthread_attr_getdetachstate(&a, &v));
	PI("ae.detach.default", v);
	PI("ae.detach.set_detached", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED));
	PI("ae.detach.get_detached_rc", pthread_attr_getdetachstate(&a, &v));
	PI("ae.detach.get_detached", v);
	PI("ae.detach.set_invalid", pthread_attr_setdetachstate(&a, 99));
	PI("ae.detach.get_after_invalid", pthread_attr_getdetachstate(&a, &v));
	PI("ae.detach.get_after_invalid_v", v);

	v = -1;
	PI("ae.inherit.get_default_rc", pthread_attr_getinheritsched(&a, &v));
	PI("ae.inherit.default", v);
	PI("ae.inherit.set_explicit", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("ae.inherit.get_explicit_rc", pthread_attr_getinheritsched(&a, &v));
	PI("ae.inherit.get_explicit", v);
	PI("ae.inherit.set_invalid", pthread_attr_setinheritsched(&a, 99));
	PI("ae.inherit.get_after_invalid", pthread_attr_getinheritsched(&a, &v));
	PI("ae.inherit.get_after_invalid_v", v);

	v = -1;
	PI("ae.scope.get_default_rc", pthread_attr_getscope(&a, &v));
	PI("ae.scope.default", v);
	PI("ae.scope.set_system", pthread_attr_setscope(&a, PTHREAD_SCOPE_SYSTEM));
	PI("ae.scope.get_system_rc", pthread_attr_getscope(&a, &v));
	PI("ae.scope.get_system", v);
	PI("ae.scope.set_process", pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS));
	PI("ae.scope.get_process_rc", pthread_attr_getscope(&a, &v));
	PI("ae.scope.get_process", v);
	PI("ae.scope.set_invalid", pthread_attr_setscope(&a, 99));

	pol = -1;
	PI("ae.policy.get_default_rc", pthread_attr_getschedpolicy(&a, &pol));
	PI("ae.policy.default", pol);
	PI("ae.policy.set_rr", pthread_attr_setschedpolicy(&a, SCHED_RR));
	PI("ae.policy.get_rr_rc", pthread_attr_getschedpolicy(&a, &pol));
	PI("ae.policy.get_rr", pol);
	PI("ae.policy.set_invalid", pthread_attr_setschedpolicy(&a, 99));
	PI("ae.policy.get_after_invalid", pthread_attr_getschedpolicy(&a, &pol));
	PI("ae.policy.get_after_invalid_v", pol);

	memset(&sp, 0, sizeof sp);
	PI("ae.param.get_default_rc", pthread_attr_getschedparam(&a, &sp));
	PI("ae.param.default_prio", sp.sched_priority);
	sp.sched_priority = 10;
	PI("ae.param.set_rr_10", pthread_attr_setschedparam(&a, &sp));
	PI("ae.param.get_rr_rc", pthread_attr_getschedparam(&a, &sp));
	PI("ae.param.get_rr_prio", sp.sched_priority);
	PI("ae.param.get_rr_policy_rc", pthread_attr_getschedpolicy(&a, &pol));
	PI("ae.param.get_rr_policy", pol);

	z = 0;
	PI("ae.guard.get_default_rc", pthread_attr_getguardsize(&a, &z));
	PI("ae.guard.default_is_page_mult", z > 0 && (z % 4096) == 0);
	PI("ae.guard.set0", pthread_attr_setguardsize(&a, 0));
	PI("ae.guard.get0_rc", pthread_attr_getguardsize(&a, &z));
	PI("ae.guard.get0", z);
	PI("ae.guard.set_page", pthread_attr_setguardsize(&a, 16384));
	PI("ae.guard.get_page_rc", pthread_attr_getguardsize(&a, &z));
	PI("ae.guard.get_page", z);

	z = 0;
	PI("ae.stacksize.get_default_rc", pthread_attr_getstacksize(&a, &z));
	PI("ae.stacksize.default_ge_min", z >= PTHREAD_STACK_MIN);
	PI("ae.stacksize.set_64k", pthread_attr_setstacksize(&a, 65536));
	PI("ae.stacksize.get_64k_rc", pthread_attr_getstacksize(&a, &z));
	PI("ae.stacksize.get_64k", z);
	PI("ae.stacksize.set0", pthread_attr_setstacksize(&a, 0));
	PI("ae.stacksize.get_after0_rc", pthread_attr_getstacksize(&a, &z));
	PI("ae.stacksize.get_after0", z);

	PI("ae.stack.get_default_rc", pthread_attr_getstack(&a, &sa, &z));
	PI("ae.stack.default_addr_null", sa == NULL);
	PI("ae.stack.default_size_zero", z == 0);
	PI("ae.stack.set_null_64k", pthread_attr_setstack(&a, NULL, 65536));
	PI("ae.stack.get_rc", pthread_attr_getstack(&a, &sa, &z));
	PI("ae.stack.get_addr_null", sa == NULL);
	PI("ae.stack.get_size", z);
	PI("ae.stackaddr.set_null", pthread_attr_setstackaddr(&a, NULL));
	PI("ae.stackaddr.get_null_rc", pthread_attr_getstackaddr(&a, &sa));
	PI("ae.stackaddr.get_null", sa == NULL);

	PI("ae.qos.get_default_rc", pthread_attr_get_qos_class_np(&a, &qc, &v));
	PI("ae.qos.default_class", qc);
	PI("ae.qos.default_rel", v);
	PI("ae.qos.set_unspec", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UNSPECIFIED, 0));
	PI("ae.qos.get_unspec_rc", pthread_attr_get_qos_class_np(&a, &qc, &v));
	PI("ae.qos.get_unspec_class", qc);
	PI("ae.qos.set_utility", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, -2));
	PI("ae.qos.get_utility_rc", pthread_attr_get_qos_class_np(&a, &qc, &v));
	PI("ae.qos.get_utility_class", qc);
	PI("ae.qos.get_utility_rel", v);

	PI("ae.cpupercent.fresh", pthread_attr_setcpupercent_np(&a, 50, 10));
	PI("ae.policy.set_rr2", pthread_attr_setschedpolicy(&a, SCHED_RR));
	PI("ae.cpupercent.rr", pthread_attr_setcpupercent_np(&a, 50, 10));
	PI("ae.cpupercent.too_big", pthread_attr_setcpupercent_np(&a, 255, 10));

	PI("ae.destroy", pthread_attr_destroy(&a));
}

/* ---- cond edges ------------------------------------------------------- */

static void
cond_edges_case(void)
{
	pthread_cond_t c;
	pthread_condattr_t ca;
	pthread_mutex_t m;
	struct timespec ts;

	PI("ce.attr_init", pthread_condattr_init(&ca));
	int ps = -1;
	PI("ce.attr_getpshared_rc", pthread_condattr_getpshared(&ca, &ps));
	PI("ce.attr_getpshared", ps);
	PI("ce.attr_setpshared_private", pthread_condattr_setpshared(&ca, 0));
	PI("ce.attr_getpshared_private_rc", pthread_condattr_getpshared(&ca, &ps));
	PI("ce.attr_getpshared_private", ps);
	PI("ce.attr_setpshared_invalid", pthread_condattr_setpshared(&ca, 9));
	PI("ce.attr_destroy", pthread_condattr_destroy(&ca));

	PI("ce.init", pthread_cond_init(&c, NULL));
	PI("ce.init_mutex", pthread_mutex_init(&m, NULL));
	PI("ce.mutex_lock", pthread_mutex_lock(&m));
	ts.tv_sec = 0; ts.tv_nsec = -1;
	PI("ce.timedwait_nsec_neg", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_sec = 0; ts.tv_nsec = 1000000001;
	PI("ce.timedwait_nsec_big", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_sec = 0; ts.tv_nsec = 0;
	PI("ce.timedwait_zero", pthread_cond_timedwait(&c, &m, &ts));
	PI("ce.mutex_unlock", pthread_mutex_unlock(&m));
	ts.tv_sec = 0; ts.tv_nsec = -1;
	PI("ce.relwait_nsec_neg", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	PI("ce.signal_thread_self", pthread_cond_signal_thread_np(&c, pthread_self()));
	PI("ce.destroy", pthread_cond_destroy(&c));
	PI("ce.destroy_again", pthread_cond_destroy(&c));
	PI("ce.mutex_destroy", pthread_mutex_destroy(&m));
}

/* ---- mutex edges ------------------------------------------------------ */

static pthread_mutex_t *me_mp;
static int me_try, me_unlock;

static void *
me_worker(void *a)
{
	(void)a;
	me_try = pthread_mutex_trylock(me_mp);
	me_unlock = pthread_mutex_unlock(me_mp);
	return NULL;
}

static void
mutex_edges_case(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	pthread_t t;
	int v = -1, old = -1;

	PI("me.attr_init", pthread_mutexattr_init(&ma));
	PI("me.attr_settype_5", pthread_mutexattr_settype(&ma, 5));
	PI("me.attr_gettype_after5_rc", pthread_mutexattr_gettype(&ma, &v));
	PI("me.attr_gettype_after5", v);
	PI("me.attr_settype_neg", pthread_mutexattr_settype(&ma, -1));
	PI("me.attr_setprotocol_99", pthread_mutexattr_setprotocol(&ma, 99));
	PI("me.attr_getprotocol_after99_rc", pthread_mutexattr_getprotocol(&ma, &v));
	PI("me.attr_getprotocol_after99", v);
	PI("me.attr_setprotocol_inherit", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT));
	PI("me.attr_getprotocol_inherit_rc", pthread_mutexattr_getprotocol(&ma, &v));
	PI("me.attr_getprotocol_inherit", v);
	PI("me.attr_destroy", pthread_mutexattr_destroy(&ma));

	PI("me.plain_init", pthread_mutex_init(&m, NULL));
	PI("me.plain_getceil_rc", pthread_mutex_getprioceiling(&m, &old));
	PI("me.plain_getceil", old);
	PI("me.plain_setceil", pthread_mutex_setprioceiling(&m, 11, &old));
	PI("me.plain_getceil2_rc", pthread_mutex_getprioceiling(&m, &old));
	PI("me.plain_getceil2", old);

	me_mp = &m;
	me_try = -1; me_unlock = -1;
	PI("me.rec_create", pthread_create(&t, NULL, me_worker, NULL));
	PI("me.rec_join", pthread_join(t, NULL));
	PI("me.worker_trylock", me_try);
	PI("me.worker_unlock", me_unlock);
	PI("me.plain_destroy", pthread_mutex_destroy(&m));

	{
		pthread_mutex_t rm;
		pthread_mutexattr_t ra;
		PI("me.rec_attr_init", pthread_mutexattr_init(&ra));
		PI("me.rec_attr_settype", pthread_mutexattr_settype(&ra, PTHREAD_MUTEX_RECURSIVE));
		PI("me.rec_init", pthread_mutex_init(&rm, &ra));
		PI("me.rec_lock", pthread_mutex_lock(&rm));
		me_mp = &rm;
		me_try = -1; me_unlock = -1;
		PI("me.rec2_create", pthread_create(&t, NULL, me_worker, NULL));
		PI("me.rec2_join", pthread_join(t, NULL));
		PI("me.rec2_worker_trylock", me_try);
		PI("me.rec2_worker_unlock", me_unlock);
		PI("me.rec_unlock", pthread_mutex_unlock(&rm));
		PI("me.rec_destroy", pthread_mutex_destroy(&rm));
		PI("me.rec_attr_destroy", pthread_mutexattr_destroy(&ra));
	}

	{
		pthread_mutex_t im;
		pthread_mutexattr_t ia;
		PI("me.inh_attr_init", pthread_mutexattr_init(&ia));
		PI("me.inh_attr_setproto", pthread_mutexattr_setprotocol(&ia, PTHREAD_PRIO_INHERIT));
		PI("me.inh_init", pthread_mutex_init(&im, &ia));
		PI("me.inh_lock", pthread_mutex_lock(&im));
		PI("me.inh_unlock", pthread_mutex_unlock(&im));
		PI("me.inh_destroy", pthread_mutex_destroy(&im));
		PI("me.inh_attr_destroy", pthread_mutexattr_destroy(&ia));
	}

	{
		pthread_mutex_t sm = PTHREAD_MUTEX_INITIALIZER;
		PI("me.static_getceil", pthread_mutex_getprioceiling(&sm, &old));
		PI("me.static_setceil", pthread_mutex_setprioceiling(&sm, 5, &old));
		PI("me.static_lock", pthread_mutex_lock(&sm));
		PI("me.static_unlock", pthread_mutex_unlock(&sm));
	}
}

/* ---- rwlock edges ----------------------------------------------------- */

static pthread_rwlock_t *re_rwp;
static int re_unlock_rc;

static void *
re_worker(void *a)
{
	(void)a;
	re_unlock_rc = pthread_rwlock_unlock(re_rwp);
	return NULL;
}

static void
rwlock_edges_case(void)
{
	pthread_rwlock_t rw;
	pthread_rwlockattr_t ra;
	pthread_t t;

	PI("re.init", pthread_rwlock_init(&rw, NULL));
	PI("re.wrlock", pthread_rwlock_wrlock(&rw));
	PI("re.trywr_self", pthread_rwlock_trywrlock(&rw));
	PI("re.tryrd_self", pthread_rwlock_tryrdlock(&rw));
	re_rwp = &rw; re_unlock_rc = -1;
	PI("re.worker_create", pthread_create(&t, NULL, re_worker, NULL));
	PI("re.worker_join", pthread_join(t, NULL));
	PI("re.worker_unlock", re_unlock_rc);
	PI("re.unlock_after", pthread_rwlock_unlock(&rw));
	PI("re.destroy", pthread_rwlock_destroy(&rw));

	PI("re.attr_init", pthread_rwlockattr_init(&ra));
	int ps = -1;
	PI("re.attr_getpshared_rc", pthread_rwlockattr_getpshared(&ra, &ps));
	PI("re.attr_getpshared", ps);
	PI("re.attr_setpshared_private", pthread_rwlockattr_setpshared(&ra, 0));
	PI("re.attr_getpshared_private_rc", pthread_rwlockattr_getpshared(&ra, &ps));
	PI("re.attr_getpshared_private", ps);
	PI("re.attr_destroy", pthread_rwlockattr_destroy(&ra));

	PI("re.init2", pthread_rwlock_init(&rw, NULL));
	PI("re.destroy2", pthread_rwlock_destroy(&rw));
	PI("re.relock_after_destroy", pthread_rwlock_rdlock(&rw));
}

/* ---- once edges ------------------------------------------------------- */

static pthread_once_t oe_once = PTHREAD_ONCE_INIT;
static volatile int oe_count;

static void
oe_init(void)
{
	oe_count++;
}

static void *
oe_thread(void *a)
{
	(void)a;
	pthread_once(&oe_once, oe_init);
	return NULL;
}

static void
once_edges_case(void)
{
	pthread_t t[4];
	int rc[4];

	oe_count = 0;
	for (int i = 0; i < 4; i++)
		rc[i] = pthread_create(&t[i], NULL, oe_thread, NULL);
	for (int i = 0; i < 4; i++)
		pthread_join(t[i], NULL);
	PI("oe.create_rcs_zero", rc[0] == 0 && rc[1] == 0 && rc[2] == 0 && rc[3] == 0);
	PI("oe.count", oe_count);

	fflush(stdout);
	pid_t p = fork();
	if (p == 0) {
		int before = oe_count;
		pthread_once(&oe_once, oe_init);
		raw_int("oe.child_count_delta", oe_count - before);
		_exit(0);
	}
	int st = 0;
	waitpid(p, &st, 0);
	PI("oe.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("oe.parent_count", oe_count);
}

/* ---- key edges -------------------------------------------------------- */

static void
key_edges_case(void)
{
	pthread_key_t k;
	void *v;

	PI("ke.create", pthread_key_create(&k, NULL));
	PI("ke.set", pthread_setspecific(k, (void *)7));
	PI("ke.get", (int)(intptr_t)pthread_getspecific(k));
	PI("ke.delete", pthread_key_delete(k));
	PI("ke.set_after_delete", pthread_setspecific(k, (void *)8));
	PI("ke.get_after_delete_null", pthread_getspecific(k) == NULL);
	PI("ke.set_invalid", pthread_setspecific((pthread_key_t)(PTHREAD_KEYS_MAX + 10), (void *)1));
	v = pthread_getspecific((pthread_key_t)(PTHREAD_KEYS_MAX + 10));
	PI("ke.get_invalid_null", v == NULL);
	{
		pthread_key_t k2;
		PI("ke.create2", pthread_key_create(&k2, NULL));
		PI("ke.delete_unused", pthread_key_delete(k2));
	}
}

/* ---- cleanup edges ---------------------------------------------------- */

static char cl2_log[32];

static void
cl2_add(void *x)
{
	const char *s = x ? (const char *)x : "-";
	strlcat(cl2_log, s, sizeof cl2_log);
}

static void
cleanup_edges_case(void)
{
	cl2_log[0] = 0;
	pthread_cleanup_push(cl2_add, "A");
	pthread_cleanup_pop(0);
	P("cl2.pop0=%s", cl2_log);

	cl2_log[0] = 0;
	pthread_cleanup_push(cl2_add, "A");
	pthread_cleanup_push(cl2_add, "B");
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(1);
	P("cl2.nested_pop0=%s", cl2_log);

	cl2_log[0] = 0;
	pthread_cleanup_push(cl2_add, NULL);
	pthread_cleanup_pop(1);
	P("cl2.null_arg=%s", cl2_log);
}

/* ---- self is exiting -------------------------------------------------- */

static volatile int ex_in_cleanup, ex_in_tsd;
static pthread_key_t ex_key = (pthread_key_t)-1;

static void
ex_cleanup(void *a)
{
	(void)a;
	ex_in_cleanup = pthread_self_is_exiting_np();
}

static void
ex_tsd_dtor(void *a)
{
	(void)a;
	ex_in_tsd = pthread_self_is_exiting_np();
}

static void *
ex_exit_thread(void *a)
{
	(void)a;
	if (ex_key != (pthread_key_t)-1)
		pthread_setspecific(ex_key, (void *)1);
	pthread_cleanup_push(ex_cleanup, NULL);
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
	return NULL;
}

static void *
ex_loop_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(ex_cleanup, NULL);
	for (;;)
		pause();
	pthread_cleanup_pop(0);
	return NULL;
}

static void
self_exiting_case(void)
{
	pthread_t t;
	void *v = NULL;

	PI("ex.main", pthread_self_is_exiting_np());
	ex_in_cleanup = -1;
	PI("ex.exit_create", pthread_create(&t, NULL, ex_exit_thread, NULL));
	PI("ex.exit_join", pthread_join(t, NULL));
	PI("ex.in_cleanup_exit", ex_in_cleanup);

	ex_in_cleanup = -1;
	PI("ex.cancel_create", pthread_create(&t, NULL, ex_loop_thread, NULL));
	usleep(1000);
	PI("ex.cancel", pthread_cancel(t));
	PI("ex.cancel_join", pthread_join(t, &v));
	PI("ex.in_cleanup_cancel", ex_in_cleanup);
	PI("ex.cancel_canceled", v == PTHREAD_CANCELED);

	ex_in_tsd = -1;
	PI("ex.key_create", pthread_key_create(&ex_key, ex_tsd_dtor));
	{
		/* TSD destructors run during this thread's exit. */
		pthread_t st;
		PI("ex.tsd_create", pthread_create(&st, NULL, ex_exit_thread, NULL));
		PI("ex.tsd_join", pthread_join(st, NULL));
	}
	PI("ex.in_tsd_dtor", ex_in_tsd);
	PI("ex.key_delete", pthread_key_delete(ex_key));
	ex_key = (pthread_key_t)-1;
}

/* ---- QoS override matrix ---------------------------------------------- */

static pthread_override_t qo_token[8];

static void
qo_matrix_case(void)
{
	static const qos_class_t classes[] = {
		QOS_CLASS_USER_INTERACTIVE, QOS_CLASS_USER_INITIATED,
		QOS_CLASS_DEFAULT, QOS_CLASS_UTILITY, QOS_CLASS_BACKGROUND,
	};
	pthread_t self = pthread_self();
	qos_class_t base = QOS_CLASS_UNSPECIFIED, got = QOS_CLASS_UNSPECIFIED;
	int rel = 0;

	PI("qo.get_base_rc", pthread_get_qos_class_np(self, &base, &rel));
	for (int i = 0; i < 5; i++) {
		qo_token[i] = pthread_override_qos_class_start_np(self, classes[i], 0);
		P("qo.%d.start_nonnull=%d", i, qo_token[i] != NULL);
		P("qo.%d.during_eq_base=%d", i,
		    pthread_get_qos_class_np(self, &got, &rel) == 0 && got == base);
		P("qo.%d.end_rc=%d", i, pthread_override_qos_class_end_np(qo_token[i]));
	}
	PI("qo.after_eq_base", pthread_get_qos_class_np(self, &got, &rel) == 0 && got == base);

	qo_token[5] = pthread_override_qos_class_start_np(self, QOS_CLASS_UNSPECIFIED, 0);
	PI("qo.unspec_null", qo_token[5] == NULL);
	if (qo_token[5] != NULL)
		PI("qo.unspec_end", pthread_override_qos_class_end_np(qo_token[5]));
	qo_token[6] = pthread_override_qos_class_start_np(self, (qos_class_t)99, 0);
	PI("qo.invalid_null", qo_token[6] == NULL);
	if (qo_token[6] != NULL)
		PI("qo.invalid_end", pthread_override_qos_class_end_np(qo_token[6]));

	qo_token[0] = pthread_override_qos_class_start_np(self, QOS_CLASS_UTILITY, 0);
	qo_token[1] = pthread_override_qos_class_start_np(self, QOS_CLASS_UTILITY, 0);
	PI("qo.nested1_nonnull", qo_token[0] != NULL);
	PI("qo.nested2_nonnull", qo_token[1] != NULL);
	PI("qo.nested_end2", pthread_override_qos_class_end_np(qo_token[1]));
	PI("qo.nested_end1", pthread_override_qos_class_end_np(qo_token[0]));
}

static volatile int qo2_ready;
static qos_class_t qo2_seen = QOS_CLASS_UNSPECIFIED;
static int qo2_set_rc;

static void *
qo2_worker(void *a)
{
	(void)a;
	qos_class_t qc = QOS_CLASS_UNSPECIFIED;
	int rel = 0;
	pthread_get_qos_class_np(pthread_self(), &qc, &rel);
	qo2_seen = qc;
	qo2_ready = 1;
	while (qo2_ready < 2)
		sched_yield();
	return NULL;
}

static void
qo_set_other_case(void)
{
	pthread_t t;
	qos_class_t qc = QOS_CLASS_UNSPECIFIED;
	int rel = 0;

	qo2_ready = 0;
	qo2_seen = QOS_CLASS_UNSPECIFIED;
	qo2_set_rc = -1;
	PI("qo2.create", pthread_create(&t, NULL, qo2_worker, NULL));
	while (qo2_ready < 1)
		sched_yield();
	qo2_set_rc = pthread_set_qos_class_np(t, QOS_CLASS_UTILITY, -2);
	PI("qo2.set_other_rc", qo2_set_rc);
	PI("qo2.get_other_rc", pthread_get_qos_class_np(t, &qc, &rel));
	PI("qo2.get_other_eq_utility", qc == QOS_CLASS_UTILITY);
	PI("qo2.get_other_rel", rel);
	qo2_ready = 2;
	PI("qo2.join", pthread_join(t, NULL));
	PI("qo2.worker_seen_eq_utility_or_own", qo2_seen == QOS_CLASS_UTILITY);
}

static void
qo_attr_unspec_case(void)
{
	pthread_attr_t a;
	qos_class_t qc = QOS_CLASS_DEFAULT;
	int rel = 7;

	PI("qa.init", pthread_attr_init(&a));
	PI("qa.get_default_rc", pthread_attr_get_qos_class_np(&a, &qc, &rel));
	PI("qa.default_class", qc);
	PI("qa.default_rel", rel);
	PI("qa.set_unspec", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UNSPECIFIED, 0));
	PI("qa.get_unspec_rc", pthread_attr_get_qos_class_np(&a, &qc, &rel));
	PI("qa.get_unspec_class", qc);
	PI("qa.set_background", pthread_attr_set_qos_class_np(&a, QOS_CLASS_BACKGROUND, -5));
	PI("qa.get_background_rc", pthread_attr_get_qos_class_np(&a, &qc, &rel));
	PI("qa.get_background_class", qc);
	PI("qa.get_background_rel", rel);
	PI("qa.destroy", pthread_attr_destroy(&a));
}

/* ---- max parallelism (documented flags only) -------------------------- */

static void
max_parallelism_case(void)
{
	static const qos_class_t classes[] = {
		QOS_CLASS_UNSPECIFIED, QOS_CLASS_BACKGROUND, QOS_CLASS_UTILITY,
		QOS_CLASS_DEFAULT, QOS_CLASS_USER_INITIATED,
		QOS_CLASS_USER_INTERACTIVE, (qos_class_t)99,
	};
	for (int i = 0; i < 7; i++) {
		errno = 0;
		int rc = pthread_qos_max_parallelism(classes[i], 0);
		PI("qp.logical_pos_or_einval", rc > 0 || (rc == -1 && errno == EINVAL));
		errno = 0;
		rc = pthread_qos_max_parallelism(classes[i], 1);
		PI("qp.physical_pos_or_einval", rc > 0 || (rc == -1 && errno == EINVAL));
	}
	errno = 0;
	PI("qp.tc_pos", pthread_time_constraint_max_parallelism(0) > 0);
	errno = 0;
	PI("qp.tc_physical_pos", pthread_time_constraint_max_parallelism(1) > 0);
}

/* ---- semaphore edges -------------------------------------------------- */

static void
sem_edges_case(void)
{
	sem_t *s, *s2;
	char longname[80];
	int err;

	sem_unlink("/c280-sem");
	s = sem_open("/c280-sem", O_CREAT, 0600, 2);
	PI("se2.open_nonnull", s != SEM_FAILED);
	errno = 0;
	s2 = sem_open("/c280-sem", O_CREAT | O_EXCL, 0600, 2);
	PI("se2.excl_failed", s2 == SEM_FAILED);
	PI("se2.excl_errno", errno);
	PI("se2.trywait1", sem_trywait(s));
	PI("se2.trywait2", sem_trywait(s));
	errno = 0;
	PI("se2.trywait3", sem_trywait(s));
	PI("se2.trywait3_errno", errno);
	PI("se2.post", sem_post(s));
	PI("se2.getvalue_rc", sem_getvalue(s, &err));
	PI("se2.close", sem_close(s));
	PI("se2.unlink", sem_unlink("/c280-sem"));
	errno = 0;
	s2 = sem_open("/c280-sem", 0);
	PI("se2.reopen_after_unlink_failed", s2 == SEM_FAILED);
	PI("se2.reopen_after_unlink_errno", errno);
	errno = 0;
	PI("se2.unlink_missing", sem_unlink("/c280-nope"));
	PI("se2.unlink_missing_errno", errno);

	s2 = sem_open("c280-noslash", O_CREAT, 0600, 1);
	PI("se2.noslash_nonnull", s2 != SEM_FAILED);
	if (s2 != SEM_FAILED) {
		PI("se2.noslash_close", sem_close(s2));
		PI("se2.noslash_unlink", sem_unlink("c280-noslash"));
	}

	strcpy(longname, "/");
	memset(longname + 1, 'a', 70);
	longname[71] = 0;
	errno = 0;
	s2 = sem_open(longname, O_CREAT, 0600, 1);
	PI("se2.long_failed", s2 == SEM_FAILED);
	PI("se2.long_errno", errno);
	if (s2 != SEM_FAILED)
		sem_unlink(longname);

	errno = 0;
	s2 = sem_open("/c280-big", O_CREAT, 0600, 32768);
	PI("se2.big_nonnull_or_einval", s2 != SEM_FAILED || errno == EINVAL);
	if (s2 != SEM_FAILED) {
		sem_close(s2);
		sem_unlink("/c280-big");
	}
}

/* ---- fork / exec interactions ----------------------------------------- */

static char fx_log[16];
static void fx_prep(void) { strlcat(fx_log, "P", sizeof fx_log); }
static void fx_parent(void) { strlcat(fx_log, "p", sizeof fx_log); }
static void fx_child(void) { strlcat(fx_log, "c", sizeof fx_log); }

static void
fork_exec_case(void)
{
	int fds[2];
	char buf[16];
	ssize_t n;
	pid_t p;
	int st = 0;
	posix_spawnattr_t sa;
	posix_spawn_file_actions_t fa;
	char *argv[] = { "/usr/bin/true", NULL };

	PI("fx.pipe", pipe(fds));
	PI("fx.reg", pthread_atfork(fx_prep, fx_parent, fx_child));
	fx_log[0] = 0;
	p = fork();
	if (p == 0) {
		close(fds[0]);
		if (fx_log[0])
			write(fds[1], fx_log, strlen(fx_log));
		execl("/usr/bin/true", "true", (char *)NULL);
		_exit(127);
	}
	close(fds[1]);
	waitpid(p, &st, 0);
	n = read(fds[0], buf, sizeof buf);
	close(fds[0]);
	buf[n > 0 ? n : 0] = 0;
	PI("fx.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx.parent_handler_ran", strchr(fx_log, 'p') != NULL);
	PI("fx.child_handler_ran", strchr(buf, 'c') != NULL);
	PI("fx.prep_ran", strchr(fx_log, 'P') != NULL);

	PI("fx.spawnattr_init", posix_spawnattr_init(&sa));
	PI("fx.spawnfa_init", posix_spawn_file_actions_init(&fa));
	fx_log[0] = 0;
	PI("fx.spawn", posix_spawn(&p, "/usr/bin/true", &fa, &sa, argv, NULL));
	waitpid(p, &st, 0);
	PI("fx.spawn_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fx.spawn_atfork_ran", fx_log[0] != 0);
	posix_spawnattr_destroy(&sa);
	posix_spawn_file_actions_destroy(&fa);
}

static void
fork_state_case(void)
{
	pid_t p;
	int st = 0;

	PI("fs.is_threaded_before", pthread_is_threaded_np());
	{
		pthread_t t;
		pthread_create(&t, NULL, (void *(*)(void *))ex_exit_thread, NULL);
		pthread_join(t, NULL);
	}
	PI("fs.is_threaded_after", pthread_is_threaded_np());
	p = fork();
	if (p == 0) {
		raw_int("fs.child_is_threaded", pthread_is_threaded_np());
		raw_int("fs.child_main_np", pthread_main_np());
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fs.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

/* ---- cancellation corners --------------------------------------------- */

static volatile int cc2_cleanup;
static pthread_mutex_t cc2_mutex = PTHREAD_MUTEX_INITIALIZER;
static sem_t *cc2_sem;

static void
cc2_sem_cleanup(void *a)
{
	(void)a;
	cc2_cleanup = 1;
}

static void *
cc2_sem_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(cc2_sem_cleanup, NULL);
	sem_wait(cc2_sem);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cc2_mutex_cleanup(void *a)
{
	(void)a;
	cc2_cleanup = 1;
	pthread_mutex_unlock(&cc2_mutex);
}

static void *
cc2_cond_thread(void *a)
{
	struct timespec ts;
	(void)a;
	pthread_mutex_lock(&cc2_mutex);
	pthread_cleanup_push(cc2_mutex_cleanup, NULL);
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec += 60;
	pthread_cond_timedwait((pthread_cond_t *)a, &cc2_mutex, &ts);
	pthread_cleanup_pop(0);
	pthread_mutex_unlock(&cc2_mutex);
	return NULL;
}

static pthread_rwlock_t cc2_rw;
static void *
cc2_rw_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(cc2_sem_cleanup, NULL);
	pthread_rwlock_rdlock(&cc2_rw);
	pthread_cleanup_pop(0);
	pthread_rwlock_unlock(&cc2_rw);
	return NULL;
}

static void
cancel_corners_case(void)
{
	pthread_t t;
	void *v = NULL;
	pthread_cond_t c;

	sem_unlink("/c280-cancel");
	cc2_sem = sem_open("/c280-cancel", O_CREAT, 0600, 0);
	cc2_cleanup = 0;
	PI("cc2.sem_create", pthread_create(&t, NULL, cc2_sem_thread, NULL));
	usleep(1000);
	PI("cc2.sem_cancel", pthread_cancel(t));
	PI("cc2.sem_post", sem_post(cc2_sem));
	PI("cc2.sem_join", pthread_join(t, &v));
	PI("cc2.sem_cleanup", cc2_cleanup);
	PI("cc2.sem_canceled", v == PTHREAD_CANCELED);
	sem_close(cc2_sem);
	sem_unlink("/c280-cancel");

	PI("cc2.cond_init", pthread_cond_init(&c, NULL));
	cc2_cleanup = 0;
	PI("cc2.cond_create", pthread_create(&t, NULL, cc2_cond_thread, &c));
	usleep(1000);
	PI("cc2.cond_cancel", pthread_cancel(t));
	PI("cc2.cond_join", pthread_join(t, &v));
	PI("cc2.cond_cleanup", cc2_cleanup);
	PI("cc2.cond_canceled", v == PTHREAD_CANCELED);
	PI("cc2.cond_mutex_trylock", pthread_mutex_trylock(&cc2_mutex));
	PI("cc2.cond_mutex_unlock", pthread_mutex_unlock(&cc2_mutex));
	PI("cc2.cond_destroy", pthread_cond_destroy(&c));

	PI("cc2.rw_init", pthread_rwlock_init(&cc2_rw, NULL));
	PI("cc2.rw_wrlock", pthread_rwlock_wrlock(&cc2_rw));
	cc2_cleanup = 0;
	PI("cc2.rw_create", pthread_create(&t, NULL, cc2_rw_thread, NULL));
	usleep(1000);
	PI("cc2.rw_cancel", pthread_cancel(t));
	PI("cc2.rw_unlock", pthread_rwlock_unlock(&cc2_rw));
	PI("cc2.rw_join", pthread_join(t, &v));
	PI("cc2.rw_cleanup", cc2_cleanup);
	PI("cc2.rw_canceled", v == PTHREAD_CANCELED);
	PI("cc2.rw_destroy", pthread_rwlock_destroy(&cc2_rw));
}

/* ---- stack / guard bounds --------------------------------------------- */

static size_t sg_size;
static int sg_contains[6];

static void *
sg_thread(void *a)
{
	(void)a;
	void *addr = pthread_get_stackaddr_np(pthread_self());
	sg_size = pthread_get_stacksize_np(pthread_self());
	sg_contains[0] = pthread_current_stack_contains_np(addr, 1);
	sg_contains[1] = pthread_current_stack_contains_np((char *)addr - 1, 1);
	sg_contains[2] = pthread_current_stack_contains_np((char *)addr - sg_size, 1);
	sg_contains[3] = pthread_current_stack_contains_np((char *)addr - sg_size - 1, 1);
	sg_contains[4] = pthread_current_stack_contains_np((char *)addr - sg_size + 1, 1);
	sg_contains[5] = pthread_current_stack_contains_np(addr, sg_size);
	return NULL;
}

static void
stack_guard_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	size_t g = 123;

	PI("sg.attr_init", pthread_attr_init(&a));
	PI("sg.setguard0", pthread_attr_setguardsize(&a, 0));
	PI("sg.setstack_128k", pthread_attr_setstacksize(&a, 131072));
	PI("sg.create", pthread_create(&t, NULL, sg_thread, NULL));
	PI("sg.join", pthread_join(t, NULL));
	PI("sg.thread_stack_ge_min", sg_size >= PTHREAD_STACK_MIN);
	PI("sg.contains_top", sg_contains[0]);
	PI("sg.contains_top_plus1", sg_contains[1]);
	PI("sg.contains_bottom", sg_contains[2]);
	PI("sg.contains_below_bottom", sg_contains[3]);
	PI("sg.contains_bottom_plus1", sg_contains[4]);
	PI("sg.contains_whole", sg_contains[5]);
	PI("sg.attr_getguard_rc", pthread_attr_getguardsize(&a, &g));
	PI("sg.attr_getguard", g);

	{
		void *addr = pthread_get_stackaddr_np(pthread_self());
		size_t size = pthread_get_stacksize_np(pthread_self());
		PI("sg.main_size_ge_1m", size >= (1u << 20));
		PI("sg.main_contains_self", pthread_current_stack_contains_np(&a, sizeof a));
		PI("sg.main_contains_addr_top", pthread_current_stack_contains_np(addr, 1));
		PI("sg.main_contains_addr_top_plus1", pthread_current_stack_contains_np((char *)addr + 1, 1));
		PI("sg.main_contains_below_bottom", pthread_current_stack_contains_np((char *)addr - size - 1, 1));
	}
	PI("sg.attr_destroy", pthread_attr_destroy(&a));
}

/* ---- naming and signal masks ------------------------------------------ */

static volatile int nm2_stage;
static char nm2_self[64];
static sigset_t nm2_mask;

static void *
nm2_worker(void *a)
{
	(void)a;
	pthread_getname_np(pthread_self(), nm2_self, sizeof nm2_self);
	pthread_sigmask(SIG_SETMASK, NULL, &nm2_mask);
	nm2_stage = 1;
	while (nm2_stage < 2)
		sched_yield();
	return NULL;
}

static void
name_mask_case(void)
{
	pthread_t t;
	char buf[64];
	sigset_t set, old, cur;

	nm2_stage = 0;
	memset(nm2_self, 0, sizeof nm2_self);
	PI("nm2.create", pthread_create(&t, NULL, nm2_worker, NULL));
	while (nm2_stage < 1)
		sched_yield();
	PI("nm2.getname_worker_rc", pthread_getname_np(t, buf, sizeof buf));
	PI("nm2.worker_name_empty", buf[0] == 0);
	nm2_stage = 2;
	PI("nm2.join", pthread_join(t, NULL));
	PI("nm2.getname_joined_rc", pthread_getname_np(t, buf, sizeof buf));
	PI("nm2.kill_joined", pthread_kill(t, 0));

	PI("nm2.kill_self0", pthread_kill(pthread_self(), 0));
	PI("nm2.setname_empty", pthread_setname_np(""));
	PI("nm2.getname_self_rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm2.getname_self_empty", buf[0] == 0);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	PI("nm2.sigmask_block", pthread_sigmask(SIG_BLOCK, &set, &old));
	PI("nm2.sigmask_get", pthread_sigmask(SIG_SETMASK, NULL, &cur));
	PI("nm2.sigmask_blocked", sigismember(&cur, SIGUSR1));
	PI("nm2.sigmask_unblock", pthread_sigmask(SIG_UNBLOCK, &set, NULL));
	PI("nm2.sigmask_get2", pthread_sigmask(SIG_SETMASK, NULL, &cur));
	PI("nm2.sigmask_unblocked", sigismember(&cur, SIGUSR1) == 0);
	errno = 0;
	PI("nm2.sigmask_null_set", pthread_sigmask(SIG_SETMASK, NULL, NULL));
	PI("nm2.sigmask_null_set_errno", errno);
	PI("nm2.sigmask_restore", pthread_sigmask(SIG_SETMASK, &old, NULL));

	{
		pthread_t ct;
		nm2_stage = 0;
		sigemptyset(&set);
		sigaddset(&set, SIGUSR1);
		pthread_sigmask(SIG_BLOCK, &set, NULL);
		PI("nm2.inherit_create", pthread_create(&ct, NULL, nm2_worker, NULL));
		while (nm2_stage < 1)
			sched_yield();
		PI("nm2.inherit_worker_saw_blocked", sigismember(&nm2_mask, SIGUSR1));
		nm2_stage = 2;
		pthread_join(ct, NULL);
		pthread_sigmask(SIG_UNBLOCK, &set, NULL);
	}
}

/* ---- dlsym surface ---------------------------------------------------- */

static void
symbol_more_case(void)
{
	static const char *syms[] = {
		"posix_spawnattr_get_qos_class_np",
		"posix_spawnattr_set_qos_class_np",
		"pthread_attr_setworkinterval_np",
		"pthread_attr_setcpupercent_np",
		"pthread_create_from_mach_thread",
		"pthread_create_with_workgroup_np",
		"pthread_dependency_init_np",
		"pthread_dependency_wait_np",
		"pthread_dependency_fulfill_np",
		"pthread_install_workgroup_functions_np",
		"pthread_introspection_getspecific_np",
		"pthread_introspection_setspecific_np",
		"pthread_introspection_hook_install",
		/* pthread_jit_write_with_callback_np: exported by the dylib but not
		 * found by dlsym(RTLD_DEFAULT) on the host (C275 note), so not pinned. */
		"pthread_layout_offsets",
		"pthread_prefer_alternate_amx_self",
		"pthread_prefer_alternate_cluster_self",
		"pthread_self_is_exiting_np",
		"pthread_set_fixedpriority_self",
		"pthread_set_timeshare_self",
		"pthread_stack_frame_decode_np",
		"pthread_time_constraint_max_parallelism",
		"pthread_workqueue_addthreads_np",
		"pthread_workqueue_setdispatch_np",
		"pthread_workqueue_setdispatchoffset_np",
		"pthread_workqueue_setup",
		"pthread_cpu_number_np",
		"pthread_gettid_np",
		"pthread_timedjoin_np",
		"pthread_condattr_setclock",
		"pthread_mutex_timedlock",
		"pthread_mutex_reltimedlock_np",
		"pthread_rwlock_timedrdlock",
		"pthread_rwlock_timedwrlock",
		"pthread_rwlock_reltimedrdlock_np",
		"pthread_rwlock_reltimedwrlock_np",
		"pthread_cond_timedwait_monotonic_np",
		"pthread_getschedprio",
		"pthread_setschedprio",
		"pthread_set_qos_class_np",
		"pthread_qos_max_parallelism",
	};
	for (size_t i = 0; i < sizeof syms / sizeof syms[0]; i++)
		P("dg3.%s=%d", syms[i], has(syms[i]));
}

/* ---- misc SPI corners ------------------------------------------------- */

static void
misc_case(void)
{
	pthread_t t;

	PI("mi.getconcurrency_ge0", pthread_getconcurrency() >= 0);
	PI("mi.setconcurrency_neg", pthread_setconcurrency(-1));
	PI("mi.setconcurrency_2", pthread_setconcurrency(2));
	PI("mi.getconcurrency_2", pthread_getconcurrency());
	PI("mi.setconcurrency_0", pthread_setconcurrency(0));

	PI("mi.create_suspended", pthread_create_suspended_np(&t, NULL, sg_thread, NULL));
	PI("mi.suspended_not_started", sg_size == 0);
	mach_port_t mp = pthread_mach_thread_np(t);
	PI("mi.mach_port_nonnull", mp != MACH_PORT_NULL);
	PI("mi.resume", thread_resume(mp));
	PI("mi.suspended_join", pthread_join(t, NULL));
	PI("mi.suspended_started", sg_size >= PTHREAD_STACK_MIN);

	{
		uintptr_t ra = 0;
		uintptr_t fa = (uintptr_t)__builtin_frame_address(0);
		uintptr_t next = pthread_stack_frame_decode_np(fa, &ra);
		PI("mi.frame_decode_next_nonzero", next != 0);
		PI("mi.frame_decode_ra_nonzero", ra != 0);
	}

	{
		size_t cpu = (size_t)-1;
		int rc = pthread_cpu_number_np(&cpu);
		PI("mi.cpu_rc", rc);
		PI("mi.cpu_lt_ncpu", cpu < 64);
		PI("mi.cpu_null", pthread_cpu_number_np(NULL));
	}
	PI("mi.self_is_exiting", pthread_self_is_exiting_np());
}

static void
run_all(void)
{
	run("layout", layout_case);
	run("attr_edges", attr_edges_case);
	run("cond_edges", cond_edges_case);
	run("mutex_edges", mutex_edges_case);
	run("rwlock_edges", rwlock_edges_case);
	run("once_edges", once_edges_case);
	run("key_edges", key_edges_case);
	run("cleanup_edges", cleanup_edges_case);
	run("self_exiting", self_exiting_case);
	run("qo_matrix", qo_matrix_case);
	run("qo_set_other", qo_set_other_case);
	run("qo_attr_unspec", qo_attr_unspec_case);
	run("max_parallelism", max_parallelism_case);
	run("sem_edges", sem_edges_case);
	run("fork_exec", fork_exec_case);
	run("fork_state", fork_state_case);
	run("cancel_corners", cancel_corners_case);
	run("stack_guard", stack_guard_case);
	run("name_mask", name_mask_case);
	run("misc", misc_case);
	run("symbol_more", symbol_more_case);
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C280-SURVEY golden=missing %s", golden_path);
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
	P("C280-SURVEY lines=%d diffs=%d", n, diffs);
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

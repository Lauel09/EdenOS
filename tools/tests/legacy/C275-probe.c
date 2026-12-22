/*
 * C275: libsystem_pthread breadth 7 - differential probe for the families the
 * earlier pthread surveys (C161/C163/C166/C262/C264) left unpinned: atfork
 * handler ordering, mutex type/attribute matrices, rwlock reader/writer edges,
 * cond broadcast/signal/relative-timeout edges, recursive once, key exhaustion
 * and multi-key destructors, cleanup pop ordering, QoS class matrices, named
 * semaphores, fork with locks held by other threads, cancellation corners,
 * stack introspection, thread naming and signal masks, and the remaining
 * dlsym symbol gaps.
 *
 * Deterministic values only (return codes, booleans, counts, fixed strings);
 * no addresses, pids, thread ids or timing are printed. Every case runs in a
 * forked child so a crash or deadlock in one area cannot truncate the rest.
 *
 * Usage: C275-probe                 print all checks
 *        C275-probe --check GOLDEN  compare with the host golden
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
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern pthread_t pthread_main_thread_np(void);
extern int pthread_current_stack_contains_np(const void *, size_t);
extern int pthread_key_init_np(pthread_key_t, void (*)(void *));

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

/* ---- pthread_atfork ordering ------------------------------------------ */

static char af_seq[256];

static void
af_add(const char *s)
{
	size_t n = strlen(af_seq);
	snprintf(af_seq + n, sizeof af_seq - n, "%s", s);
}

static void af_prep1(void) { af_add("P1"); }
static void af_par1(void) { af_add("p1"); }
static void af_chi1(void) { af_add("c1"); }
static void af_prep2(void) { af_add("P2"); }
static void af_par2(void) { af_add("p2"); }
static void af_chi2(void) { af_add("c2"); }

static void
atfork_order_case(void)
{
	int st = 0;
	pid_t p;

	af_seq[0] = 0;
	PI("af.reg1.rc", pthread_atfork(af_prep1, af_par1, af_chi1));
	PI("af.reg2.rc", pthread_atfork(af_prep2, af_par2, af_chi2));
	p = fork();
	if (p == 0) {
		P("af.child.seq=%s", af_seq);
		_exit(0);
	}
	waitpid(p, &st, 0);
	P("af.parent.seq=%s", af_seq);
	PI("af.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

static void
atfork_null_case(void)
{
	int st = 0;
	pid_t p;

	af_seq[0] = 0;
	PI("afn.null.rc", pthread_atfork(NULL, NULL, NULL));
	PI("afn.prep_only.rc", pthread_atfork(af_prep1, NULL, NULL));
	p = fork();
	if (p == 0) {
		P("afn.child.seq=%s", af_seq);
		_exit(0);
	}
	waitpid(p, &st, 0);
	P("afn.parent.seq=%s", af_seq);
	af_seq[0] = 0;
	p = fork();
	if (p == 0) {
		P("afn.child2.seq=%s", af_seq);
		_exit(0);
	}
	waitpid(p, &st, 0);
	P("afn.parent2.seq=%s", af_seq);
}

static void *
af_fork_thread(void *a)
{
	int st = 0;
	(void)a;
	pid_t p = fork();
	if (p == 0) {
		raw_int("aft.child.seq_is_prep_child",
		    strcmp(af_seq, "P2P1c1c2") == 0);
		_exit(0);
	}
	waitpid(p, &st, 0);
	return NULL;
}

static void
atfork_thread_case(void)
{
	pthread_t t;

	af_seq[0] = 0;
	PI("aft.reg1.rc", pthread_atfork(af_prep1, af_par1, af_chi1));
	PI("aft.reg2.rc", pthread_atfork(af_prep2, af_par2, af_chi2));
	PI("aft.create.rc", pthread_create(&t, NULL, af_fork_thread, NULL));
	PI("aft.join.rc", pthread_join(t, NULL));
	P("aft.parent.seq=%s", af_seq);
}

/* ---- mutex types and attributes --------------------------------------- */

static pthread_mutex_t mt_m;
static int mt_nonowner_rc;

static void *
mt_unlocker(void *a)
{
	(void)a;
	mt_nonowner_rc = pthread_mutex_unlock(&mt_m);
	return NULL;
}

static void
mutex_types_case(void)
{
	pthread_mutex_t m;
	pthread_mutexattr_t a;
	pthread_t t;
	int v = -1;

	PI("mt.attr_init.rc", pthread_mutexattr_init(&a));
	PI("mt.type_default_rc", pthread_mutexattr_gettype(&a, &v));
	PI("mt.type_default", v);

	PI("mt.normal_set_rc", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_NORMAL));
	PI("mt.normal_init.rc", pthread_mutex_init(&m, &a));
	PI("mt.normal.try1", pthread_mutex_trylock(&m));
	PI("mt.normal.try_self", pthread_mutex_trylock(&m));
	PI("mt.normal.unlock1", pthread_mutex_unlock(&m));
	PI("mt.normal.destroy", pthread_mutex_destroy(&m));

	PI("mt.rec_set_rc", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE));
	PI("mt.rec_init.rc", pthread_mutex_init(&m, &a));
	PI("mt.rec.lock1", pthread_mutex_lock(&m));
	PI("mt.rec.lock2", pthread_mutex_lock(&m));
	PI("mt.rec.try3", pthread_mutex_trylock(&m));
	PI("mt.rec.unlock1", pthread_mutex_unlock(&m));
	PI("mt.rec.unlock2", pthread_mutex_unlock(&m));
	PI("mt.rec.unlock3", pthread_mutex_unlock(&m));
	PI("mt.rec.destroy", pthread_mutex_destroy(&m));

	PI("mt.err_set_rc", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK));
	PI("mt.err_init.rc", pthread_mutex_init(&m, &a));
	PI("mt.err.lock1", pthread_mutex_lock(&m));
	PI("mt.err.try_self", pthread_mutex_trylock(&m));
	mt_nonowner_rc = -2;
	PI("mt.err.create", pthread_create(&t, NULL, mt_unlocker, NULL));
	PI("mt.err.join", pthread_join(t, NULL));
	PI("mt.err.nonowner_unlock", mt_nonowner_rc);
	PI("mt.err.unlock1", pthread_mutex_unlock(&m));
	PI("mt.err.destroy", pthread_mutex_destroy(&m));

	PI("mt.settype_invalid", pthread_mutexattr_settype(&a, 12345));
	PI("mt.gettype_after_invalid_rc", pthread_mutexattr_gettype(&a, &v));
	PI("mt.gettype_after_invalid", v);
	PI("mt.attr_destroy", pthread_mutexattr_destroy(&a));

	PI("mt.null_init.rc", pthread_mutex_init(&m, NULL));
	PI("mt.null.lock", pthread_mutex_lock(&m));
	PI("mt.null.unlock", pthread_mutex_unlock(&m));
	PI("mt.null.destroy", pthread_mutex_destroy(&m));
}

static void
mutex_attr_case(void)
{
	pthread_mutexattr_t a;
	int v = -1;

	PI("ma.init.rc", pthread_mutexattr_init(&a));
	PI("ma.type_get_rc", pthread_mutexattr_gettype(&a, &v));
	PI("ma.type_get", v);
	PI("ma.protocol_get_rc", pthread_mutexattr_getprotocol(&a, &v));
	PI("ma.protocol_get", v);
	PI("ma.pshared_get_rc", pthread_mutexattr_getpshared(&a, &v));
	PI("ma.pshared_get", v);
	PI("ma.prioceiling_get_rc", pthread_mutexattr_getprioceiling(&a, &v));
	PI("ma.prioceiling_get", v);
	PI("ma.policy_get_rc", pthread_mutexattr_getpolicy_np(&a, &v));
	PI("ma.policy_get", v);
	PI("ma.setprotocol_inherit", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT));
	PI("ma.getprotocol_inherit_rc", pthread_mutexattr_getprotocol(&a, &v));
	PI("ma.getprotocol_inherit", v);
	PI("ma.setprotocol_protect", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_PROTECT));
	PI("ma.getprotocol_protect_rc", pthread_mutexattr_getprotocol(&a, &v));
	PI("ma.getprotocol_protect", v);
	PI("ma.setprioceiling_31", pthread_mutexattr_setprioceiling(&a, 31));
	PI("ma.getprioceiling_rc", pthread_mutexattr_getprioceiling(&a, &v));
	PI("ma.getprioceiling", v);
	PI("ma.setprioceiling_neg", pthread_mutexattr_setprioceiling(&a, -1));
	PI("ma.setpshared_shared", pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED));
	PI("ma.getpshared_shared_rc", pthread_mutexattr_getpshared(&a, &v));
	PI("ma.getpshared_shared", v);
	PI("ma.setpshared_invalid", pthread_mutexattr_setpshared(&a, 42));
	PI("ma.setpolicy_fairshare", pthread_mutexattr_setpolicy_np(&a, PTHREAD_MUTEX_POLICY_FAIRSHARE_NP));
	PI("ma.getpolicy_fairshare_rc", pthread_mutexattr_getpolicy_np(&a, &v));
	PI("ma.getpolicy_fairshare", v);
	PI("ma.setpolicy_firstfit", pthread_mutexattr_setpolicy_np(&a, PTHREAD_MUTEX_POLICY_FIRSTFIT_NP));
	PI("ma.getpolicy_firstfit_rc", pthread_mutexattr_getpolicy_np(&a, &v));
	PI("ma.getpolicy_firstfit", v);
	PI("ma.setpolicy_invalid", pthread_mutexattr_setpolicy_np(&a, 99));
	PI("ma.destroy", pthread_mutexattr_destroy(&a));
}

/* ---- rwlocks ---------------------------------------------------------- */

static pthread_rwlock_t rw_l;
static volatile int rw_go, rw_done;
static int rw_rc;

static void *
rw_reader(void *a)
{
	(void)a;
	rw_go = 1;
	rw_rc = pthread_rwlock_rdlock(&rw_l);
	pthread_rwlock_unlock(&rw_l);
	rw_done = 1;
	return NULL;
}

static void
rwlock_more_case(void)
{
	pthread_rwlock_t l;
	pthread_rwlockattr_t a;
	pthread_t t;
	int v = -1;

	PI("rwm.init_null.rc", pthread_rwlock_init(&l, NULL));
	PI("rwm.rd1", pthread_rwlock_rdlock(&l));
	PI("rwm.rd2_same_thread", pthread_rwlock_rdlock(&l));
	PI("rwm.tryrd_while_rd", pthread_rwlock_tryrdlock(&l));
	PI("rwm.trywr_while_rd", pthread_rwlock_trywrlock(&l));
	PI("rwm.unlock1", pthread_rwlock_unlock(&l));
	PI("rwm.unlock2", pthread_rwlock_unlock(&l));
	PI("rwm.unlock3", pthread_rwlock_unlock(&l));
	PI("rwm.destroy", pthread_rwlock_destroy(&l));
	PI("rwm.destroy_again", pthread_rwlock_destroy(&l));

	PI("rwm.attr_init", pthread_rwlockattr_init(&a));
	PI("rwm.pshared_default_rc", pthread_rwlockattr_getpshared(&a, &v));
	PI("rwm.pshared_default", v);
	PI("rwm.setpshared_shared", pthread_rwlockattr_setpshared(&a, PTHREAD_PROCESS_SHARED));
	PI("rwm.getpshared_shared_rc", pthread_rwlockattr_getpshared(&a, &v));
	PI("rwm.getpshared_shared", v);
	PI("rwm.setpshared_invalid", pthread_rwlockattr_setpshared(&a, 42));
	PI("rwm.attr_destroy", pthread_rwlockattr_destroy(&a));

	PI("rwm.init2", pthread_rwlock_init(&rw_l, NULL));
	PI("rwm.wrlock", pthread_rwlock_wrlock(&rw_l));
	rw_go = 0;
	rw_done = 0;
	rw_rc = -99;
	PI("rwm.reader_create", pthread_create(&t, NULL, rw_reader, NULL));
	PI("rwm.reader_started", wait_flag(&rw_go, 1));
	PI("rwm.reader_blocked", rw_done == 0);
	PI("rwm.unlock_wr", pthread_rwlock_unlock(&rw_l));
	PI("rwm.reader_join", pthread_join(t, NULL));
	PI("rwm.reader_rc", rw_rc);
	PI("rwm.reader_done", rw_done);
	PI("rwm.destroy2", pthread_rwlock_destroy(&rw_l));
}

/* ---- condition variables ---------------------------------------------- */

static pthread_mutex_t cd_m;
static pthread_cond_t cd_c;
static volatile int cd_ready;
static volatile int cd_wrc[2];

static void *
cd_waiter(void *a)
{
	int i = (int)(intptr_t)a;
	pthread_mutex_lock(&cd_m);
	__sync_fetch_and_add(&cd_ready, 1);
	cd_wrc[i] = pthread_cond_wait(&cd_c, &cd_m);
	pthread_mutex_unlock(&cd_m);
	return NULL;
}

static void *
cd_signaler(void *a)
{
	struct timespec ts = { 0, 20000000 };
	(void)a;
	nanosleep(&ts, NULL);
	pthread_cond_signal(&cd_c);
	return NULL;
}

static void
cond_more_case(void)
{
	pthread_t t1, t2, ts;
	pthread_condattr_t ca;
	struct timespec rel;
	int pv = -1;

	PI("cd.mutex_init", pthread_mutex_init(&cd_m, NULL));
	PI("cd.cond_init", pthread_cond_init(&cd_c, NULL));
	PI("cd.attr_init", pthread_condattr_init(&ca));
	PI("cd.attr_pshared_default_rc", pthread_condattr_getpshared(&ca, &pv));
	PI("cd.attr_pshared_default", pv);
	PI("cd.attr_setpshared", pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED));
	PI("cd.attr_getpshared_rc", pthread_condattr_getpshared(&ca, &pv));
	PI("cd.attr_getpshared", pv);
	PI("cd.attr_setpshared_invalid", pthread_condattr_setpshared(&ca, 42));
	PI("cd.attr_destroy", pthread_condattr_destroy(&ca));

	/* broadcast wakes both waiters */
	cd_ready = 0;
	cd_wrc[0] = cd_wrc[1] = -1;
	PI("cd.bc.create1", pthread_create(&t1, NULL, cd_waiter, (void *)0));
	PI("cd.bc.create2", pthread_create(&t2, NULL, cd_waiter, (void *)1));
	PI("cd.bc.both_ready", wait_flag(&cd_ready, 2));
	PI("cd.bc.broadcast", pthread_cond_broadcast(&cd_c));
	PI("cd.bc.join1", pthread_join(t1, NULL));
	PI("cd.bc.join2", pthread_join(t2, NULL));
	PI("cd.bc.rc0", cd_wrc[0]);
	PI("cd.bc.rc1", cd_wrc[1]);

	/* signal wakes exactly one */
	cd_ready = 0;
	cd_wrc[0] = cd_wrc[1] = -1;
	PI("cd.sg.create1", pthread_create(&t1, NULL, cd_waiter, (void *)0));
	PI("cd.sg.create2", pthread_create(&t2, NULL, cd_waiter, (void *)1));
	PI("cd.sg.both_ready", wait_flag(&cd_ready, 2));
	PI("cd.sg.signal", pthread_cond_signal(&cd_c));
	int woke = 0;
	for (int i = 0; i < 400000 && woke == 0; i++) {
		woke = (cd_wrc[0] == 0) + (cd_wrc[1] == 0);
		sched_yield();
	}
	PI("cd.sg.woke_exactly_one", woke == 1);
	PI("cd.sg.other_waiting", cd_wrc[0] == -1 || cd_wrc[1] == -1);
	PI("cd.sg.broadcast", pthread_cond_broadcast(&cd_c));
	PI("cd.sg.join1", pthread_join(t1, NULL));
	PI("cd.sg.join2", pthread_join(t2, NULL));

	/* signal a specific thread */
	cd_ready = 0;
	cd_wrc[0] = cd_wrc[1] = -1;
	PI("cd.st.create1", pthread_create(&t1, NULL, cd_waiter, (void *)0));
	PI("cd.st.create2", pthread_create(&t2, NULL, cd_waiter, (void *)1));
	PI("cd.st.both_ready", wait_flag(&cd_ready, 2));
	PI("cd.st.signal_t1", pthread_cond_signal_thread_np(&cd_c, t1));
	woke = 0;
	for (int i = 0; i < 400000 && woke == 0; i++) {
		woke = (cd_wrc[0] == 0) + (cd_wrc[1] == 0);
		sched_yield();
	}
	PI("cd.st.target_woke", cd_wrc[0] == 0);
	PI("cd.st.other_waiting", cd_wrc[1] == -1);
	PI("cd.st.broadcast", pthread_cond_broadcast(&cd_c));
	PI("cd.st.join1", pthread_join(t1, NULL));
	PI("cd.st.join2", pthread_join(t2, NULL));

	PI("cd.no_waiters.signal", pthread_cond_signal(&cd_c));
	PI("cd.no_waiters.broadcast", pthread_cond_broadcast(&cd_c));

	/* relative timeouts */
	rel.tv_sec = 0;
	rel.tv_nsec = 50000000;
	pthread_mutex_lock(&cd_m);
	PI("cd.rel.future_rc", pthread_cond_timedwait_relative_np(&cd_c, &cd_m, &rel));
	pthread_mutex_unlock(&cd_m);
	rel.tv_sec = 0;
	rel.tv_nsec = 1;
	pthread_mutex_lock(&cd_m);
	PI("cd.rel.past_rc", pthread_cond_timedwait_relative_np(&cd_c, &cd_m, &rel));
	pthread_mutex_unlock(&cd_m);
	rel.tv_sec = 5;
	rel.tv_nsec = 0;
	PI("cd.rel.signal_create", pthread_create(&ts, NULL, cd_signaler, NULL));
	pthread_mutex_lock(&cd_m);
	PI("cd.rel.signaled_rc", pthread_cond_timedwait_relative_np(&cd_c, &cd_m, &rel));
	pthread_mutex_unlock(&cd_m);
	PI("cd.rel.signal_join", pthread_join(ts, NULL));

	/* destroy after waiters are gone */
	PI("cd.dst.mutex_destroy", pthread_mutex_destroy(&cd_m));
	PI("cd.dst.cond_destroy", pthread_cond_destroy(&cd_c));
}

/* ---- pthread_once recursion ------------------------------------------ */

static pthread_once_t on1 = PTHREAD_ONCE_INIT;
static int on_count;

static void
on_body(void)
{
	on_count++;
}

static void
on_body2(void)
{
	on_count += 10;
}

static void
once_more_case(void)
{
	on_count = 0;
	PI("on.first_rc", pthread_once(&on1, on_body));
	PI("on.count1", on_count);
	PI("on.second_rc", pthread_once(&on1, on_body2));
	PI("on.count2", on_count);
}

/* ---- keys and destructors --------------------------------------------- */

static int kk_dtor_val;

static void
kk_dtor(void *v)
{
	kk_dtor_val = (int)(intptr_t)v;
}

static pthread_key_t kd1, kd2;
static int kd1_n, kd2_n;

static void
kd1_dtor(void *v)
{
	(void)v;
	kd1_n++;
	pthread_setspecific(kd2, (void *)1);
}

static void
kd2_dtor(void *v)
{
	(void)v;
	kd2_n++;
}

static void *
kd_thread(void *a)
{
	(void)a;
	pthread_setspecific(kd1, (void *)1);
	return NULL;
}

static void
keys_more_case(void)
{
	pthread_key_t k, k2;
	pthread_t t;
	int rc = 0, count = 0;

	kk_dtor_val = 0;
	PI("km.create_null_dtor", pthread_key_create(&k, NULL));
	PI("km.set", pthread_setspecific(k, (void *)7));
	PI("km.get", (int)(intptr_t)pthread_getspecific(k));
	PI("km.set_null", pthread_setspecific(k, NULL));
	PI("km.get_null_is_null", pthread_getspecific(k) == NULL);
	PI("km.delete", pthread_key_delete(k));

	PI("km.dtor_create", pthread_key_create(&k2, kk_dtor));
	PI("km.dtor_set", pthread_setspecific(k2, (void *)42));
	PI("km.dtor_delete", pthread_key_delete(k2));
	PI("km.dtor_after_delete", kk_dtor_val);

	PI("kd.k1_create", pthread_key_create(&kd1, kd1_dtor));
	PI("kd.k2_create", pthread_key_create(&kd2, kd2_dtor));
	kd1_n = kd2_n = 0;
	PI("kd.thread_create", pthread_create(&t, NULL, kd_thread, NULL));
	PI("kd.thread_join", pthread_join(t, NULL));
	PI("kd.d1_calls", kd1_n);
	PI("kd.d2_calls", kd2_n);
	PI("kd.k1_delete", pthread_key_delete(kd1));
	PI("kd.k2_delete", pthread_key_delete(kd2));

	while ((rc = pthread_key_create(&k, NULL)) == 0)
		count++;
	PI("km.exhaust_count_eq_max", count == PTHREAD_KEYS_MAX);
	PI("km.exhaust_rc_is_eagain", rc == EAGAIN);
}

/* ---- cleanup push/pop ordering ---------------------------------------- */

static char cl_log[64];

static void
cl_add(void *x)
{
	strlcat(cl_log, (const char *)x, sizeof cl_log);
}

static void
cleanup_more_case(void)
{
	cl_log[0] = 0;
	pthread_cleanup_push(cl_add, "A");
	pthread_cleanup_pop(1);
	P("cl.pop_exec=%s", cl_log);

	cl_log[0] = 0;
	pthread_cleanup_push(cl_add, "A");
	pthread_cleanup_push(cl_add, "B");
	pthread_cleanup_pop(1);
	pthread_cleanup_pop(1);
	P("cl.nested=%s", cl_log);

	cl_log[0] = 0;
	pthread_cleanup_push(cl_add, "A");
	pthread_cleanup_push(cl_add, "B");
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(1);
	P("cl.pop0=%s", cl_log);
}

static int cp_handler;

static void
cp_h(void *x)
{
	(void)x;
	cp_handler = 1;
}

static void *
cp_thread(void *a)
{
	int old;
	(void)a;
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
	pthread_cleanup_push(cp_h, NULL);
	pthread_cancel(pthread_self());
	pthread_cleanup_pop(1);
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old);
	pthread_testcancel();
	return NULL;
}

static void
cleanup_pending_case(void)
{
	pthread_t t;
	void *v = NULL;

	cp_handler = 0;
	PI("cp.create", pthread_create(&t, NULL, cp_thread, NULL));
	PI("cp.join", pthread_join(t, &v));
	PI("cp.handler_ran", cp_handler);
	PI("cp.join_canceled", v == PTHREAD_CANCELED);
}

static volatile int cme_handler;

static void
cme_h(void *x)
{
	(void)x;
	cme_handler = 1;
}

static void *
cme_worker(void *a)
{
	(void)a;
	while (!cme_handler)
		sched_yield();
	P("cme.worker_after_handler=1");
	fflush(stdout);
	_exit(0);
}

static void
cleanup_main_exit2_case(void)
{
	pthread_t t;

	cme_handler = 0;
	PI("cme.create", pthread_create(&t, NULL, cme_worker, NULL));
	pthread_cleanup_push(cme_h, NULL);
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
}

/* ---- QoS class matrix ------------------------------------------------- */

static void
qos_more_case(void)
{
	static const qos_class_t classes[] = {
		QOS_CLASS_USER_INTERACTIVE, QOS_CLASS_USER_INITIATED,
		QOS_CLASS_DEFAULT, QOS_CLASS_UTILITY, QOS_CLASS_BACKGROUND
	};
	static const char *const names[] = { "ui", "uin", "def", "util", "bg" };
	pthread_attr_t a;
	qos_class_t c = QOS_CLASS_UNSPECIFIED;
	int rp = -99;

	PI("qm.self_eq_main", qos_class_self() == qos_class_main());
	PI("qm.get_main_rc", pthread_get_qos_class_np(pthread_self(), &c, &rp));
	PI("qm.get_main_eq", c == qos_class_main());
	PI("qm.get_main_rel", rp);
	PI("qm.set_utility", pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, -5));
	PI("qm.get_utility_rc", pthread_get_qos_class_np(pthread_self(), &c, &rp));
	PI("qm.get_utility_eq", c == QOS_CLASS_UTILITY);
	PI("qm.get_utility_rel", rp);
	PI("qm.set_invalid", pthread_set_qos_class_self_np((qos_class_t)99, 0));
	PI("qm.set_rel_invalid", pthread_set_qos_class_self_np(QOS_CLASS_DEFAULT, 100));
	PI("qm.get_after_invalid_rc", pthread_get_qos_class_np(pthread_self(), &c, &rp));
	PI("qm.get_after_invalid_eq_utility", c == QOS_CLASS_UTILITY);

	PI("qm.attr_init", pthread_attr_init(&a));
	for (int i = 0; i < 5; i++) {
		c = QOS_CLASS_UNSPECIFIED;
		rp = 0;
		P("qm.attr_%s_set=%d", names[i],
		    pthread_attr_set_qos_class_np(&a, classes[i], -3));
		P("qm.attr_%s_get_rc=%d", names[i],
		    pthread_attr_get_qos_class_np(&a, &c, &rp));
		P("qm.attr_%s_get_eq=%d", names[i], c == classes[i]);
		P("qm.attr_%s_rel=%d", names[i], rp);
	}
	c = QOS_CLASS_DEFAULT;
	PI("qm.attr_set_invalid", pthread_attr_set_qos_class_np(&a, (qos_class_t)99, 0));
	PI("qm.attr_get_after_invalid_rc", pthread_attr_get_qos_class_np(&a, &c, &rp));
	PI("qm.attr_get_after_invalid_eq_bg", c == QOS_CLASS_BACKGROUND);
	PI("qm.attr_destroy", pthread_attr_destroy(&a));
}

static int qo_start1, qo_start2, qo_during_eq, qo_nested_eq, qo_after_eq;
static int qo_end1, qo_end2;

static void *
qo_thread(void *a)
{
	pthread_t self = pthread_self();
	qos_class_t base = QOS_CLASS_UNSPECIFIED, c = QOS_CLASS_UNSPECIFIED;
	int rp;
	pthread_override_t o1, o2;
	(void)a;

	pthread_get_qos_class_np(self, &base, &rp);
	o1 = pthread_override_qos_class_start_np(self, QOS_CLASS_BACKGROUND, 0);
	qo_start1 = o1 != NULL;
	pthread_get_qos_class_np(self, &c, &rp);
	qo_during_eq = c == base;
	o2 = pthread_override_qos_class_start_np(self, QOS_CLASS_USER_INTERACTIVE, 0);
	qo_start2 = o2 != NULL;
	pthread_get_qos_class_np(self, &c, &rp);
	qo_nested_eq = c == base;
	qo_end2 = pthread_override_qos_class_end_np(o2);
	qo_end1 = pthread_override_qos_class_end_np(o1);
	pthread_get_qos_class_np(self, &c, &rp);
	qo_after_eq = c == base;
	return NULL;
}

static void
qos_override_more_case(void)
{
	pthread_t t;

	qo_start1 = qo_start2 = qo_during_eq = qo_nested_eq = qo_after_eq = -1;
	qo_end1 = qo_end2 = -1;
	PI("qo.create", pthread_create(&t, NULL, qo_thread, NULL));
	PI("qo.join", pthread_join(t, NULL));
	PI("qo.start1_nonnull", qo_start1);
	PI("qo.start2_nonnull", qo_start2);
	PI("qo.during_eq_base", qo_during_eq);
	PI("qo.nested_eq_base", qo_nested_eq);
	PI("qo.end2", qo_end2);
	PI("qo.end1", qo_end1);
	PI("qo.after_eq_base", qo_after_eq);
}

/* ---- named semaphores -------------------------------------------------- */

static void
sem_named_case(void)
{
	char name[64];
	sem_t *s;
	int v = -1;

	snprintf(name, sizeof name, "/C275sem.%d", (int)getpid());
	sem_unlink(name);
	s = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	PI("sn.open_nonnull", s != SEM_FAILED);
	PI("sn.getvalue0_rc", s == SEM_FAILED ? -1 : sem_getvalue(s, &v));
	PI("sn.getvalue0", v);
	PI("sn.post", s == SEM_FAILED ? -1 : sem_post(s));
	v = -1;
	PI("sn.getvalue1_rc", sem_getvalue(s, &v));
	PI("sn.getvalue1", v);
	PI("sn.trywait", s == SEM_FAILED ? -1 : sem_trywait(s));
	v = -1;
	PI("sn.getvalue2_rc", sem_getvalue(s, &v));
	PI("sn.getvalue2", v);
	errno = 0;
	PI("sn.trywait_empty", s == SEM_FAILED ? -1 : sem_trywait(s));
	PI("sn.trywait_empty_errno", errno);
	PI("sn.close", s == SEM_FAILED ? -1 : sem_close(s));
	PI("sn.unlink", sem_unlink(name));
	errno = 0;
	s = sem_open(name, 0);
	PI("sn.open_after_unlink_failed", s == SEM_FAILED);
	PI("sn.open_after_unlink_errno", errno);

	snprintf(name, sizeof name, "/C275sem2.%d", (int)getpid());
	sem_unlink(name);
	s = sem_open(name, O_CREAT, 0600, 2);
	PI("sn.open2_nonnull", s != SEM_FAILED);
	PI("sn.getvalue_2", (sem_getvalue(s, &v), v));
	PI("sn.wait", s == SEM_FAILED ? -1 : sem_wait(s));
	PI("sn.getvalue_1", (sem_getvalue(s, &v), v));
	PI("sn.close2", s == SEM_FAILED ? -1 : sem_close(s));
	PI("sn.unlink2", sem_unlink(name));
}

/* ---- fork with locks held by another thread ---------------------------- */

static pthread_mutex_t fl_m;
static volatile int fl_ready, fl_hold;

static void *
fl_holder(void *a)
{
	(void)a;
	pthread_mutex_lock(&fl_m);
	fl_ready = 1;
	while (!fl_hold)
		sched_yield();
	pthread_mutex_unlock(&fl_m);
	return NULL;
}

static void
fork_locks_case(void)
{
	pthread_t t;
	int st = 0;

	PI("fl.mutex_init", pthread_mutex_init(&fl_m, NULL));
	fl_ready = 0;
	fl_hold = 0;
	PI("fl.holder_create", pthread_create(&t, NULL, fl_holder, NULL));
	PI("fl.holder_started", wait_flag(&fl_ready, 1));
	pid_t p = fork();
	if (p == 0) {
		raw_int("fl.child.trylock", pthread_mutex_trylock(&fl_m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	fl_hold = 1;
	PI("fl.holder_join", pthread_join(t, NULL));
	PI("fl.parent.trylock", pthread_mutex_trylock(&fl_m));
	PI("fl.parent_unlock", pthread_mutex_unlock(&fl_m));
	PI("fl.mutex_destroy", pthread_mutex_destroy(&fl_m));
}

static pthread_key_t fk_key;
static int fk_pipe = -1;

static void
fk_dtor(void *v)
{
	(void)v;
	if (fk_pipe >= 0)
		write(fk_pipe, "x", 1);
}

static void
fork_tsd_case(void)
{
	int fds[2], st = 0;
	char c = 0;

	PI("fk.pipe", pipe(fds));
	PI("fk.key_create", pthread_key_create(&fk_key, fk_dtor));
	PI("fk.set", pthread_setspecific(fk_key, (void *)1));
	pid_t p = fork();
	if (p == 0) {
		close(fds[0]);
		fk_pipe = fds[1];
		_exit(0);
	}
	close(fds[1]);
	fk_pipe = -1;
	waitpid(p, &st, 0);
	ssize_t n = read(fds[0], &c, 1);
	close(fds[0]);
	PI("fk.child_exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fk.child_dtor_in_exit", n == 1);
	PI("fk.set_null", pthread_setspecific(fk_key, NULL));
	PI("fk.key_delete", pthread_key_delete(fk_key));
}

/* ---- cancellation corners --------------------------------------------- */

static void *
ct_quick(void *a)
{
	return a;
}

static void
cancel_types_case(void)
{
	pthread_t t;
	int old = -1;

	PI("ct.settype_async", pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &old));
	PI("ct.old_type", old);
	PI("ct.settype_deferred", pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &old));
	PI("ct.prev_type", old);
	PI("ct.settype_invalid", pthread_setcanceltype(99, &old));
	PI("ct.setstate_invalid", pthread_setcancelstate(99, &old));
	PI("cc.quick_create", pthread_create(&t, NULL, ct_quick, NULL));
	PI("cc.quick_join", pthread_join(t, NULL));
	errno = 0;
	PI("cc.cancel_joined", pthread_cancel(t));
	PI("cc.cancel_joined_errno", errno);
}

static pthread_rwlock_t cn_rw;
static volatile int cn_stage;

static void *
cn_block_rw(void *a)
{
	(void)a;
	cn_stage = 1;
	pthread_rwlock_rdlock(&cn_rw);
	pthread_rwlock_unlock(&cn_rw);
	return NULL;
}

static void
cancel_rwlock_case(void)
{
	pthread_t t;
	void *v = NULL;

	PI("cr.rw_init", pthread_rwlock_init(&cn_rw, NULL));
	PI("cr.rw_wrlock", pthread_rwlock_wrlock(&cn_rw));
	cn_stage = 0;
	PI("cr.create", pthread_create(&t, NULL, cn_block_rw, NULL));
	PI("cr.reader_started", wait_flag(&cn_stage, 1));
	PI("cr.cancel", pthread_cancel(t));
	PI("cr.unlock", pthread_rwlock_unlock(&cn_rw));
	PI("cr.join", pthread_join(t, &v));
	PI("cr.join_canceled", v == PTHREAD_CANCELED);
	PI("cr.destroy", pthread_rwlock_destroy(&cn_rw));
}

/* ---- stack introspection ---------------------------------------------- */

static void *
sm_thread(void *a)
{
	size_t *out = a;
	int local = 0;

	out[0] = pthread_get_stacksize_np(pthread_self());
	out[1] = (size_t)(uintptr_t)pthread_get_stackaddr_np(pthread_self());
	out[2] = (size_t)pthread_current_stack_contains_np(&local, 1);
	return NULL;
}

static void
stack_more_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	size_t ss = 0, gs = 0, res[3] = { 0, 0, 0 };
	int local = 0;
	void *heap = malloc(64);
	uintptr_t sa = (uintptr_t)pthread_get_stackaddr_np(pthread_self());
	uintptr_t la = (uintptr_t)&local;

	PI("sm.attr_init", pthread_attr_init(&a));
	PI("sm.getstacksize_default_rc", pthread_attr_getstacksize(&a, &ss));
	P("sm.getstacksize_default_ge_min=%d", ss >= PTHREAD_STACK_MIN);
	PI("sm.getguardsize_default_rc", pthread_attr_getguardsize(&a, &gs));
	P("sm.getguardsize_default_page_mult=%d", gs % 16384 == 0);
	PI("sm.setstacksize_min_rc", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	PI("sm.getstacksize_min_rc", pthread_attr_getstacksize(&a, &ss));
	PI("sm.getstacksize_eq_min", ss == PTHREAD_STACK_MIN);
	PI("sm.create_min_rc", pthread_create(&t, &a, sm_thread, res));
	PI("sm.join_min_rc", pthread_join(t, NULL));
	P("sm.thread_size_ge_min=%d", res[0] >= PTHREAD_STACK_MIN);
	PI("sm.thread_contains", res[2]);
	PI("sm.attr_destroy", pthread_attr_destroy(&a));

	PI("sm.main_contains_local", pthread_current_stack_contains_np(&local, 1));
	PI("sm.main_contains_heap", pthread_current_stack_contains_np(heap, 1));
	P("sm.main_addr_above_local=%d", sa > la);
	P("sm.main_size_ge_1m=%d", pthread_get_stacksize_np(pthread_self()) >= 1024 * 1024);
	free(heap);
}

/* ---- thread naming and signal masks ------------------------------------ */

static volatile int nm_go;
static char nm_seen[64];

static void *
nm_thread(void *a)
{
	char b[64] = { 0 };
	(void)a;
	pthread_setname_np("worker-thread");
	pthread_getname_np(pthread_self(), b, sizeof b);
	snprintf(nm_seen, sizeof nm_seen, "%s", b);
	nm_go = 1;
	while (nm_go == 1)
		sched_yield();
	return NULL;
}

static void
name_mask_case(void)
{
	pthread_t t, self = pthread_self();
	char b[64], longname[65];
	sigset_t set, old, cur, pend;
	uint64_t tid = 0, tid2 = 0;
	int sig = -1;

	PI("nm.set_main", pthread_setname_np("c275-main"));
	memset(b, 0, sizeof b);
	PI("nm.get_main_rc", pthread_getname_np(self, b, sizeof b));
	P("nm.get_main=%s", b);
	memset(longname, 'x', sizeof longname);
	longname[63] = 0;
	PI("nm.set_63", pthread_setname_np(longname));
	memset(longname, 'y', sizeof longname);
	longname[64] = 0;
	PI("nm.set_64", pthread_setname_np(longname));
	memset(b, 0, sizeof b);
	PI("nm.get_after64_rc", pthread_getname_np(self, b, sizeof b));
	PI("nm.len_after64", (int)strlen(b));

	nm_go = 0;
	nm_seen[0] = 0;
	PI("nm.create", pthread_create(&t, NULL, nm_thread, NULL));
	PI("nm.worker_started", wait_flag(&nm_go, 1));
	memset(b, 0, sizeof b);
	PI("nm.get_worker_rc", pthread_getname_np(t, b, sizeof b));
	P("nm.get_worker=%s", b);
	P("nm.worker_self=%s", nm_seen);
	nm_go = 2;
	PI("nm.join", pthread_join(t, NULL));

	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	PI("nm.sigmask_block", pthread_sigmask(SIG_BLOCK, &set, &old));
	sigemptyset(&cur);
	PI("nm.sigmask_get", sigprocmask(SIG_SETMASK, NULL, &cur));
	PI("nm.sigmask_blocked", sigismember(&cur, SIGUSR2));
	PI("nm.kill_self_usr2", pthread_kill(self, SIGUSR2));
	sigemptyset(&pend);
	PI("nm.pending_get", sigpending(&pend));
	PI("nm.pending_usr2", sigismember(&pend, SIGUSR2));
	PI("nm.sigwait", sigwait(&set, &sig));
	PI("nm.sigwait_sig", sig);
	PI("nm.sigmask_restore", pthread_sigmask(SIG_SETMASK, &old, NULL));
	PI("nm.sigmask_invalid", pthread_sigmask(99, &set, &old));

	PI("nm.threadid_rc", pthread_threadid_np(NULL, &tid));
	PI("nm.threadid_nonzero", tid != 0);
	PI("nm.threadid_self_rc", pthread_threadid_np(self, &tid2));
	PI("nm.threadid_eq", tid == tid2);
	PI("nm.from_mach_eq", pthread_from_mach_thread_np(pthread_mach_thread_np(self)) == self);
}

/* ---- remaining symbol gaps -------------------------------------------- */

static void
symbol_more_case(void)
{
	static const char *const syms[] = {
		"pthread_atfork",
		"pthread_cond_signal_thread_np",
		"pthread_cond_timedwait_relative_np",
		"pthread_cond_timedwait_monotonic_np",
		"pthread_condattr_setclock",
		"pthread_mutex_timedlock",
		"pthread_mutex_reltimedlock_np",
		"pthread_rwlock_timedrdlock",
		"pthread_rwlock_timedwrlock",
		"pthread_rwlock_reltimedrdlock_np",
		"pthread_rwlock_reltimedwrlock_np",
		"pthread_mutex_getprioceiling",
		"pthread_mutex_setprioceiling",
		"pthread_mutexattr_getpolicy_np",
		"pthread_mutexattr_setpolicy_np",
		"pthread_setname_np",
		"pthread_getname_np",
		"pthread_chdir_np",
		"pthread_fchdir_np",
		"pthread_threadid_np",
		"pthread_from_mach_thread_np",
		"pthread_get_stackaddr_np",
		"pthread_get_stacksize_np",
		"pthread_current_stack_contains_np",
		"pthread_set_qos_class_self_np",
		"pthread_get_qos_class_np",
		"pthread_attr_set_qos_class_np",
		"pthread_attr_get_qos_class_np",
		"pthread_override_qos_class_start_np",
		"pthread_override_qos_class_end_np",
		"pthread_qos_max_parallelism",
		"pthread_jit_write_protect_np",
		"pthread_jit_write_protect_supported_np",
		"pthread_jit_write_freeze_callbacks_np",
		"pthread_key_init_np",
		"pthread_main_thread_np",
		"pthread_is_threaded_np",
		"pthread_getconcurrency",
		"pthread_setconcurrency",
		"pthread_yield_np",
		"pthread_kill",
		"pthread_sigmask",
		"pthread_cancel",
		"pthread_setcancelstate",
		"pthread_setcanceltype",
		"pthread_testcancel",
		"pthread_create_suspended_np",
		"pthread_mach_thread_np",
		"pthread_getschedparam",
		"pthread_setschedparam",
		"pthread_getschedprio",
		"pthread_setschedprio",
		"sem_open",
		"sem_close",
		"sem_unlink",
		"sem_getvalue",
		"sem_wait",
		"sem_post",
		"sem_init",
		"sem_destroy",
		"sem_trywait",
		"sem_timedwait",
		"posix_spawn",
		"posix_spawnp",
	};

	for (size_t i = 0; i < sizeof syms / sizeof syms[0]; i++)
		P("dg2.%s=%d", syms[i], has(syms[i]));
}

static void
run_all(void)
{
	run("atfork_order", atfork_order_case);
	run("atfork_null", atfork_null_case);
	run("atfork_thread", atfork_thread_case);
	run("mutex_types", mutex_types_case);
	run("mutex_attr", mutex_attr_case);
	run("rwlock_more", rwlock_more_case);
	run("cond_more", cond_more_case);
	run("once_more", once_more_case);
	run("keys_more", keys_more_case);
	run("cleanup_more", cleanup_more_case);
	run("cleanup_pending", cleanup_pending_case);
	run("cleanup_main_exit2", cleanup_main_exit2_case);
	run("qos_more", qos_more_case);
	run("qos_override_more", qos_override_more_case);
	run("sem_named", sem_named_case);
	run("fork_locks", fork_locks_case);
	run("fork_tsd", fork_tsd_case);
	run("cancel_types", cancel_types_case);
	run("cancel_rwlock", cancel_rwlock_case);
	run("stack_more", stack_more_case);
	run("name_mask", name_mask_case);
	run("symbol_more", symbol_more_case);
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C275-SURVEY golden=missing %s", golden_path);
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
	P("C275-SURVEY lines=%d diffs=%d", n, diffs);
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

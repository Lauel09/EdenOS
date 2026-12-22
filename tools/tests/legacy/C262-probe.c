/*
 * C262: libsystem_pthread breadth 5 - differential probe for the families the
 * earlier pthread surveys (C161/C163/C166) left unpinned: per-thread cwd,
 * stack containment, main-thread identity, static key init, on-thread QoS,
 * scheduler hints, attr edges, mutex/rwlock/cond edges, TLS destructor
 * iterations, thread naming, thread ids and stack facts.
 *
 * Deterministic values only (return codes, booleans, counts); no addresses,
 * pids, thread ids or timing are printed. Every case runs in a forked child so
 * a crash or deadlock in one area cannot truncate the rest of the survey.
 *
 * Usage: C262-probe                 print all checks
 *        C262-probe --check GOLDEN  compare with the host golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach/mach.h>
#include <pthread.h>
#include <pthread/pthread.h>
#include <pthread/qos.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* SPI without an SDK declaration; symbols are exported by libsystem_pthread. */
extern int pthread_chdir_np(const char *);
extern int pthread_fchdir_np(int);
extern pthread_t pthread_main_thread_np(void);
extern int pthread_current_stack_contains_np(const void *, size_t);
extern int pthread_key_init_np(int, void (*)(void *));
extern int pthread_self_is_exiting_np(void);
extern int pthread_set_fixedpriority_self(void);
extern int pthread_set_timeshare_self(void);
extern int pthread_prefer_alternate_amx_self(void);
extern int pthread_prefer_alternate_cluster_self(void);
extern int pthread_attr_setcpupercent_np(pthread_attr_t *, int, unsigned long);
extern int pthread_set_qos_class_np(pthread_t, qos_class_t, int);
extern int pthread_qos_max_parallelism(qos_class_t, unsigned long);
extern int pthread_time_constraint_max_parallelism(unsigned long);
#define C262_MAX_PARALLELISM_PHYSICAL 0x1

#define P(...) printf(__VA_ARGS__), printf("\n")
#define PI(id, v) printf(id "=%lld\n", (long long)(v))

static void
run(const char *name, void (*fn)(void))
{
	fflush(stdout);
	pid_t p = fork();
	if (p == 0) {
		alarm(3);
		fn();
		_exit(0);
	}
	if (p < 0) {
		P("case.%s.fork=FAIL", name);
		return;
	}
	int st = 0;
	waitpid(p, &st, 0);
	if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
		P("case.%s.status=%d", name,
		    WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st));
	}
}

/* ---- per-thread cwd ---------------------------------------------------- */

struct cwd_facts {
	int seen_usr;
	int chdir_root_rc;
	int seen_root;
	int fchdir_rc;
	int seen_local;
	int chdir_missing_rc;
	int chdir_missing_errno;
};

static int
cwd_is(const char *want)
{
	char buf[PATH_MAX];
	if (getcwd(buf, sizeof buf) == NULL)
		return -1;
	return strcmp(buf, want) == 0;
}

static void *
cwd_thread(void *arg)
{
	struct cwd_facts *f = arg;
	int fd;

	f->seen_usr = cwd_is("/usr");
	f->chdir_root_rc = pthread_chdir_np("/");
	f->seen_root = cwd_is("/");
	fd = open("/usr/local", O_RDONLY | O_DIRECTORY);
	f->fchdir_rc = pthread_fchdir_np(fd);
	f->seen_local = cwd_is("/usr/local");
	if (fd >= 0)
		close(fd);
	return NULL;
}

static void
cwd_case(void)
{
	struct cwd_facts f = { 0 };
	pthread_t t;

	PI("cwd.main.chdir_usr.rc", pthread_chdir_np("/usr"));
	PI("cwd.main.is_usr", cwd_is("/usr"));
	PI("cwd.main.create.rc", pthread_create(&t, NULL, cwd_thread, &f));
	PI("cwd.main.join.rc", pthread_join(t, NULL));
	PI("cwd.thread.seen_usr", f.seen_usr);
	PI("cwd.thread.chdir_root.rc", f.chdir_root_rc);
	PI("cwd.thread.seen_root", f.seen_root);
	PI("cwd.thread.fchdir_rc", f.fchdir_rc);
	PI("cwd.thread.seen_local", f.seen_local);
	PI("cwd.main.still_usr", cwd_is("/usr"));
	errno = 0;
	f.chdir_missing_rc = pthread_chdir_np("/nonexistent-c262");
	f.chdir_missing_errno = errno;
	PI("cwd.main.chdir_missing.rc", f.chdir_missing_rc);
	PI("cwd.main.chdir_missing.errno", f.chdir_missing_errno);
	errno = 0;
	PI("cwd.main.fchdir_badfd.rc", pthread_fchdir_np(-1));
	PI("cwd.main.fchdir_badfd.errno", errno);
	PI("cwd.main.fchdir_unset.rc", pthread_fchdir_np(-1));
	PI("cwd.main.after_unset.ok", cwd_is("/") || cwd_is("/usr") ||
	    getcwd(NULL, 0) != NULL);
}

/* ---- stack containment ------------------------------------------------ */

static void *
stack_contains_thread(void *arg)
{
	int local;
	int *heap = malloc(sizeof(int));

	(void)arg;
	PI("sc.thread.local", pthread_current_stack_contains_np(&local, sizeof local));
	PI("sc.thread.heap", pthread_current_stack_contains_np(heap, sizeof(int)));
	free(heap);
	return NULL;
}

static void
stack_contains_case(void)
{
	int local;
	int *heap = malloc(64);
	pthread_t t;

	PI("sc.main.local", pthread_current_stack_contains_np(&local, sizeof local));
	PI("sc.main.local_zero", pthread_current_stack_contains_np(&local, 0));
	PI("sc.main.heap", pthread_current_stack_contains_np(heap, 64));
	PI("sc.main.null", pthread_current_stack_contains_np(NULL, 1));
	PI("sc.main.overflow", pthread_current_stack_contains_np((void *)(uintptr_t)-1, 2));
	free(heap);
	PI("sc.main.create.rc", pthread_create(&t, NULL, stack_contains_thread, NULL));
	PI("sc.main.join.rc", pthread_join(t, NULL));
}

/* ---- main-thread identity --------------------------------------------- */

static void *
main_thread_probe(void *arg)
{
	(void)arg;
	PI("mt.thread.main_np", pthread_main_np());
	PI("mt.thread.self_eq_main", pthread_self() == pthread_main_thread_np());
	PI("mt.thread.mach_eq_main",
	    pthread_mach_thread_np(pthread_self()) ==
	    pthread_mach_thread_np(pthread_main_thread_np()));
	return NULL;
}

static void
main_thread_case(void)
{
	pthread_t t;

	PI("mt.main.nonnull", pthread_main_thread_np() != NULL);
	PI("mt.main.main_np", pthread_main_np());
	PI("mt.main.self_eq", pthread_main_thread_np() == pthread_self());
	PI("mt.main.mach_eq",
	    pthread_mach_thread_np(pthread_main_thread_np()) ==
	    pthread_mach_thread_np(pthread_self()));
	PI("mt.main.create.rc", pthread_create(&t, NULL, main_thread_probe, NULL));
	PI("mt.main.join.rc", pthread_join(t, NULL));
}

/* ---- static key init -------------------------------------------------- */

static pthread_key_t ki_key;
static int ki_dtor_calls;

static void
ki_dtor(void *v)
{
	(void)v;
	ki_dtor_calls++;
}

static void
key_init_case(void)
{
	PI("ki.create.rc", pthread_key_create(&ki_key, NULL));
	PI("ki.init.rc", pthread_key_init_np((int)ki_key, ki_dtor));
	PI("ki.setspecific.rc", pthread_setspecific(ki_key, (void *)0x1));
	PI("ki.getspecific.eq", pthread_getspecific(ki_key) == (void *)0x1);
	PI("ki.init_neg.rc", pthread_key_init_np(-1, ki_dtor));
	PI("ki.init_big.rc", pthread_key_init_np(PTHREAD_KEYS_MAX, ki_dtor));
	PI("ki.delete.rc", pthread_key_delete(ki_key));
}

/* ---- on-thread QoS ---------------------------------------------------- */

static int
ok_or_eperm(int rc)
{
	return rc == 0 || rc == EPERM;
}

static void
qos_np_case(void)
{
	qos_class_t cls = QOS_CLASS_UNSPECIFIED;
	int relpri = -1;
	int rc;

	PI("qn.get.initial.rc", pthread_get_qos_class_np(pthread_self(), &cls, &relpri));
	PI("qn.get.initial.cls_nonzero", cls != QOS_CLASS_UNSPECIFIED);
	rc = pthread_set_qos_class_np(pthread_self(), QOS_CLASS_UTILITY, 0);
	PI("qn.set.utility.ok_or_eperm", ok_or_eperm(rc));
	PI("qn.get.utility.rc", pthread_get_qos_class_np(pthread_self(), &cls, &relpri));
	PI("qn.get.utility.consistent", rc != 0 || cls == QOS_CLASS_UTILITY);
	rc = pthread_set_qos_class_np(pthread_self(), QOS_CLASS_BACKGROUND, 0);
	PI("qn.set.background.ok_or_eperm", ok_or_eperm(rc));
	PI("qn.get.background.rc", pthread_get_qos_class_np(pthread_self(), &cls, &relpri));
	PI("qn.get.background.consistent", rc != 0 || cls == QOS_CLASS_BACKGROUND);
	PI("qn.set.invalid.rc", pthread_set_qos_class_np(pthread_self(), (qos_class_t)99, 0));
}

/* ---- scheduler hints / self properties -------------------------------- */

static void
self_misc_case(void)
{
	int rc;

	PI("sm.exiting", pthread_self_is_exiting_np());
	PI("sm.fixedpri.ok_or_eperm", ok_or_eperm(pthread_set_fixedpriority_self()));
	PI("sm.timeshare.ok_or_eperm", ok_or_eperm(pthread_set_timeshare_self()));
	rc = pthread_prefer_alternate_amx_self();
	PI("sm.amx.ok_or_einval", rc == 0 || rc == EINVAL || rc == ENOTSUP);
	rc = pthread_prefer_alternate_cluster_self();
	PI("sm.cluster.ok_or_einval", rc == 0 || rc == EINVAL || rc == ENOTSUP);
	PI("qm.utility_pos", pthread_qos_max_parallelism(QOS_CLASS_UTILITY, 0) > 0);
	PI("qm.utility_phys_pos",
	    pthread_qos_max_parallelism(QOS_CLASS_UTILITY,
	    C262_MAX_PARALLELISM_PHYSICAL) > 0);
	errno = 0;
	PI("qm.invalid.rc", pthread_qos_max_parallelism((qos_class_t)99, 0));
	PI("qm.invalid.errno", errno);
	PI("qm.tc_pos", pthread_time_constraint_max_parallelism(0) > 0);
}

/* ---- attribute edges -------------------------------------------------- */

static void
attr_more_case(void)
{
	pthread_attr_t a;
	int v = -1;
	size_t sz = 0;

	PI("am.init.rc", pthread_attr_init(&a));
	PI("am.inherit.get_default.rc", pthread_attr_getinheritsched(&a, &v));
	PI("am.inherit.default", v);
	PI("am.inherit.set_explicit.rc", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("am.inherit.get_explicit.rc", pthread_attr_getinheritsched(&a, &v));
	PI("am.inherit.get_explicit", v);
	PI("am.inherit.set_inherit.rc", pthread_attr_setinheritsched(&a, PTHREAD_INHERIT_SCHED));
	PI("am.inherit.set_invalid.rc", pthread_attr_setinheritsched(&a, 99));
	PI("am.scope.get_default.rc", pthread_attr_getscope(&a, &v));
	PI("am.scope.default", v);
	PI("am.scope.set_system.rc", pthread_attr_setscope(&a, PTHREAD_SCOPE_SYSTEM));
	PI("am.scope.get_system.rc", pthread_attr_getscope(&a, &v));
	PI("am.scope.get_system", v);
	PI("am.scope.set_process.rc", pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS));
	PI("am.scope.set_invalid.rc", pthread_attr_setscope(&a, 99));
	PI("am.policy.set_fifo.rc", pthread_attr_setschedpolicy(&a, SCHED_FIFO));
	PI("am.policy.get_fifo.rc", pthread_attr_getschedpolicy(&a, &v));
	PI("am.policy.get_fifo", v);
	PI("am.policy.set_rr.rc", pthread_attr_setschedpolicy(&a, SCHED_RR));
	PI("am.policy.get_rr.rc", pthread_attr_getschedpolicy(&a, &v));
	PI("am.policy.get_rr", v);
	PI("am.policy.set_invalid.rc", pthread_attr_setschedpolicy(&a, 99));
	PI("am.guard.set_0.rc", pthread_attr_setguardsize(&a, 0));
	PI("am.guard.get_0.rc", pthread_attr_getguardsize(&a, &sz));
	PI("am.guard.get_0", sz);
	PI("am.guard.set_huge.rc", pthread_attr_setguardsize(&a, 1u << 20));
	PI("am.guard.get_huge.rc", pthread_attr_getguardsize(&a, &sz));
	PI("am.guard.get_huge", sz);
	PI("am.stack.set_0.rc", pthread_attr_setstacksize(&a, 0));
	PI("am.stack.get_0.rc", pthread_attr_getstacksize(&a, &sz));
	PI("am.stack.get_0", sz);
	PI("am.cpu.set.rc", pthread_attr_setcpupercent_np(&a, 50, 10));
	PI("am.cpu.set_neg.rc", pthread_attr_setcpupercent_np(&a, -1, 10));
	PI("am.cpu.set_big.rc", pthread_attr_setcpupercent_np(&a, 300, 10));
	PI("am.destroy.rc", pthread_attr_destroy(&a));
}

/* ---- mutex edges ------------------------------------------------------ */

static void
mutex_more_case(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	int pol = -1, old = -1;

	PI("mm.attr_init.rc", pthread_mutexattr_init(&ma));
	PI("mm.policy.set_firstfit.rc", pthread_mutexattr_setpolicy_np(&ma, PTHREAD_MUTEX_POLICY_FIRSTFIT_NP));
	PI("mm.policy.get.rc", pthread_mutexattr_getpolicy_np(&ma, &pol));
	PI("mm.policy.get", pol);
	PI("mm.policy.set_fairshare.rc", pthread_mutexattr_setpolicy_np(&ma, PTHREAD_MUTEX_POLICY_FAIRSHARE_NP));
	PI("mm.policy.get2.rc", pthread_mutexattr_getpolicy_np(&ma, &pol));
	PI("mm.policy.get2", pol);
	PI("mm.policy.set_invalid.rc", pthread_mutexattr_setpolicy_np(&ma, 99));
	PI("mm.type.set_recursive.rc", pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE));
	PI("mm.init_rec.rc", pthread_mutex_init(&m, &ma));
	PI("mm.rec.lock1", pthread_mutex_lock(&m));
	PI("mm.rec.lock2", pthread_mutex_lock(&m));
	PI("mm.rec.try3", pthread_mutex_trylock(&m));
	PI("mm.rec.unlock1", pthread_mutex_unlock(&m));
	PI("mm.rec.unlock2", pthread_mutex_unlock(&m));
	PI("mm.rec.unlock3", pthread_mutex_unlock(&m));
	PI("mm.rec.unlock4", pthread_mutex_unlock(&m));
	PI("mm.rec.destroy.rc", pthread_mutex_destroy(&m));
	PI("mm.attr_destroy.rc", pthread_mutexattr_destroy(&ma));
	PI("mm.init.plain.rc", pthread_mutex_init(&m, NULL));
	PI("mm.prio.get.rc", pthread_mutex_getprioceiling(&m, &old));
	PI("mm.prio.get", old);
	PI("mm.prio.set.rc", pthread_mutex_setprioceiling(&m, 10, &old));
	PI("mm.destroy.rc", pthread_mutex_destroy(&m));
}

/* ---- rwlock edges ----------------------------------------------------- */

static void
rwlock_more_case(void)
{
	pthread_rwlock_t rw;

	PI("rm.init.rc", pthread_rwlock_init(&rw, NULL));
	PI("rm.rd1", pthread_rwlock_rdlock(&rw));
	PI("rm.rd2", pthread_rwlock_rdlock(&rw));
	PI("rm.trywr_held_rd", pthread_rwlock_trywrlock(&rw));
	PI("rm.unlock1", pthread_rwlock_unlock(&rw));
	PI("rm.unlock2", pthread_rwlock_unlock(&rw));
	PI("rm.unlock3", pthread_rwlock_unlock(&rw));
	PI("rm.tryrd", pthread_rwlock_tryrdlock(&rw));
	PI("rm.unlock_rd", pthread_rwlock_unlock(&rw));
	PI("rm.wr", pthread_rwlock_wrlock(&rw));
	PI("rm.tryrd_held_wr", pthread_rwlock_tryrdlock(&rw));
	PI("rm.trywr_held_wr", pthread_rwlock_trywrlock(&rw));
	PI("rm.unlock_wr", pthread_rwlock_unlock(&rw));
	PI("rm.destroy.rc", pthread_rwlock_destroy(&rw));
}

/* ---- cond edges ------------------------------------------------------- */

static void
cond_more_case(void)
{
	pthread_cond_t c;
	pthread_mutex_t m;
	struct timespec ts;

	PI("cm.cond_init.rc", pthread_cond_init(&c, NULL));
	PI("cm.mutex_init.rc", pthread_mutex_init(&m, NULL));
	PI("cm.mutex_lock.rc", pthread_mutex_lock(&m));
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec -= 10;
	PI("cm.timed_past_held", pthread_cond_timedwait(&c, &m, &ts));
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec += 20;
	ts.tv_nsec = 1000000000;
	PI("cm.timed_bad_nsec", pthread_cond_timedwait(&c, &m, &ts));
	PI("cm.broadcast_nowait", pthread_cond_broadcast(&c));
	PI("cm.signal_nowait", pthread_cond_signal(&c));
	PI("cm.mutex_unlock.rc", pthread_mutex_unlock(&m));
	PI("cm.cond_destroy.rc", pthread_cond_destroy(&c));
	PI("cm.mutex_destroy.rc", pthread_mutex_destroy(&m));
}

static void
cond_unheld_case(void)
{
	pthread_cond_t c;
	pthread_mutex_t m;
	struct timespec ts;

	PI("cu.cond_init.rc", pthread_cond_init(&c, NULL));
	PI("cu.mutex_init.rc", pthread_mutex_init(&m, NULL));
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_sec -= 10;
	PI("cu.timed_past_unheld", pthread_cond_timedwait(&c, &m, &ts));
}

/* ---- TLS destructor iterations --------------------------------------- */

static pthread_key_t it_key;
static int it_calls;

static void
it_dtor(void *v)
{
	it_calls++;
	if (v != NULL && it_calls < 10)
		pthread_setspecific(it_key, v);
}

static void *
it_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(it_key, (void *)0x1);
	return NULL;
}

static void
tls_iterations_case(void)
{
	pthread_t t;
	char *other;

	PI("ti.key_create.rc", pthread_key_create(&it_key, it_dtor));
	PI("ti.create.rc", pthread_create(&t, NULL, it_thread, NULL));
	PI("ti.join.rc", pthread_join(t, NULL));
	PI("ti.dtor_calls", it_calls);
	/* A value left over on a live thread is cleared by the same iteration
	 * limit only at thread exit, so inspect it from this thread. */
	PI("ti.main.setspecific.rc", pthread_setspecific(it_key, (void *)0x2));
	other = pthread_getspecific(it_key);
	PI("ti.main.other_nonnull", other != NULL);
	PI("ti.key_delete.rc", pthread_key_delete(it_key));
}

/* ---- thread naming ---------------------------------------------------- */

static void
name_more_case(void)
{
	char buf[64];

	memset(buf, 0, sizeof buf);
	PI("nm.get.main.rc", pthread_getname_np(pthread_main_thread_np(), buf, sizeof buf));
	PI("nm.get.main.len_nonzero", strlen(buf) > 0);
	PI("nm.set.self.rc", pthread_setname_np("C262-self"));
	memset(buf, 0, sizeof buf);
	PI("nm.get.self.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm.get.self.eq", strcmp(buf, "C262-self") == 0);
	memset(buf, 0x7f, sizeof buf);
	PI("nm.get.tiny.rc", pthread_getname_np(pthread_self(), buf, 2));
	PI("nm.get.tiny.len_le1", strlen(buf) <= 1);
	PI("nm.set.long.rc", pthread_setname_np(
	    "0123456789012345678901234567890123456789012345678901234567890123456789"));
	memset(buf, 0, sizeof buf);
	PI("nm.get.long.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	PI("nm.get.long.len", strlen(buf));
}

/* ---- thread ids ------------------------------------------------------- */

static uint64_t tid_thread_value;

static void *
tid_thread(void *arg)
{
	uint64_t tid = 0;
	(void)arg;
	PI("tid.thread.rc", pthread_threadid_np(NULL, &tid));
	PI("tid.thread.nonzero", tid != 0);
	tid_thread_value = tid;
	return NULL;
}

static void
threadid_case(void)
{
	uint64_t main_tid = 0;
	pthread_t t;

	PI("tid.main.rc", pthread_threadid_np(NULL, &main_tid));
	PI("tid.main.nonzero", main_tid != 0);
	PI("tid.main.of_self_eq", ({
	    uint64_t again = 0;
	    pthread_threadid_np(pthread_self(), &again);
	    again == main_tid;
	}));
	PI("tid.create.rc", pthread_create(&t, NULL, tid_thread, NULL));
	PI("tid.join.rc", pthread_join(t, NULL));
	PI("tid.thread.differs", tid_thread_value != main_tid);
}

/* ---- stack facts ------------------------------------------------------ */

static void *
stack_facts_thread(void *arg)
{
	size_t sz = pthread_get_stacksize_np(pthread_self());
	void *top = pthread_get_stackaddr_np(pthread_self());
	int local;

	(void)arg;
	PI("sf.thread.size_ge16k", sz >= 16384);
	PI("sf.thread.top_nonnull", top != NULL);
	PI("sf.thread.local_inside",
	    (char *)&local < (char *)top && (char *)&local >= (char *)top - sz);
	return NULL;
}

static void
stack_facts_case(void)
{
	size_t sz = pthread_get_stacksize_np(pthread_self());
	void *top = pthread_get_stackaddr_np(pthread_self());
	int local;
	pthread_t t;
	pthread_attr_t a;

	PI("sf.main.size_ge16k", sz >= 16384);
	PI("sf.main.top_nonnull", top != NULL);
	PI("sf.main.local_inside",
	    (char *)&local < (char *)top && (char *)&local >= (char *)top - sz);
	PI("sf.attr_init.rc", pthread_attr_init(&a));
	PI("sf.attr_setsize.rc", pthread_attr_setstacksize(&a, 1u << 20));
	PI("sf.create.rc", pthread_create(&t, &a, stack_facts_thread, NULL));
	PI("sf.join.rc", pthread_join(t, NULL));
	PI("sf.attr_destroy.rc", pthread_attr_destroy(&a));
}

/* ---- lifecycle edges -------------------------------------------------- */

static void *
quick_thread(void *arg)
{
	(void)arg;
	return (void *)0x7;
}

static void
lifecycle_case(void)
{
	pthread_t t;
	void *v = NULL;
	pthread_attr_t a;

	PI("lc.attr_init.rc", pthread_attr_init(&a));
	PI("lc.attr_setdetach.rc", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED));
	PI("lc.create_detached.rc", pthread_create(&t, &a, quick_thread, NULL));
	PI("lc.join_detached.nonzero", pthread_join(t, &v) != 0);
	PI("lc.attr_destroy.rc", pthread_attr_destroy(&a));
	PI("lc.create_joinable.rc", pthread_create(&t, NULL, quick_thread, NULL));
	usleep(50000);
	PI("lc.detach_after_exit.rc", pthread_detach(t));
	PI("lc.join_after_detach.nonzero", pthread_join(t, &v) != 0);
	PI("lc.create_joinable2.rc", pthread_create(&t, NULL, quick_thread, NULL));
	PI("lc.join2.rc", pthread_join(t, &v));
	PI("lc.join2.value_eq", v == (void *)0x7);
	PI("lc.join_twice.rc", pthread_join(t, &v));
	PI("lc.detach_joined.rc", pthread_detach(t));
}

/* ---- TSD edges -------------------------------------------------------- */

static pthread_key_t te_key, te_key2;
static int te_calls;

static void
te_dtor(void *v)
{
	te_calls++;
	if (v != NULL)
		pthread_setspecific(te_key, NULL);
}

static void *
te_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(te_key, (void *)0x1);
	return NULL;
}

static void
tsd_edges_case(void)
{
	pthread_t t;

	PI("te.key_create.rc", pthread_key_create(&te_key, te_dtor));
	PI("te.never_set_null", pthread_getspecific(te_key) == NULL);
	PI("te.set_null.rc", pthread_setspecific(te_key, NULL));
	PI("te.create.rc", pthread_create(&t, NULL, te_thread, NULL));
	PI("te.join.rc", pthread_join(t, NULL));
	PI("te.dtor_calls", te_calls);
	PI("te.key2_create.rc", pthread_key_create(&te_key2, NULL));
	PI("te.key2_set.rc", pthread_setspecific(te_key2, (void *)0x2));
	PI("te.key2_get_eq", pthread_getspecific(te_key2) == (void *)0x2);
	PI("te.key2_delete.rc", pthread_key_delete(te_key2));
	PI("te.key2_after_delete_null", pthread_getspecific(te_key2) == NULL);
	PI("te.key_delete.rc", pthread_key_delete(te_key));
}

/* ---- mutex protocol / prioceiling ------------------------------------- */

static void
mutex_protect_case(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	int proto = -1, ceil = -1, old = -1, rc;

	PI("mp.attr_init.rc", pthread_mutexattr_init(&ma));
	PI("mp.protocol.set_protect.rc", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_PROTECT));
	PI("mp.protocol.get.rc", pthread_mutexattr_getprotocol(&ma, &proto));
	PI("mp.protocol.get", proto);
	PI("mp.attr_ceil.set.rc", pthread_mutexattr_setprioceiling(&ma, 10));
	PI("mp.attr_ceil.get.rc", pthread_mutexattr_getprioceiling(&ma, &ceil));
	PI("mp.attr_ceil.get", ceil);
	PI("mp.init.rc", pthread_mutex_init(&m, &ma));
	PI("mp.mutex_ceil.get.rc", pthread_mutex_getprioceiling(&m, &old));
	PI("mp.mutex_ceil.get", old);
	rc = pthread_mutex_lock(&m);
	PI("mp.lock.ok_or_eperm", ok_or_eperm(rc));
	PI("mp.unlock.rc", pthread_mutex_unlock(&m));
	PI("mp.destroy.rc", pthread_mutex_destroy(&m));
	PI("mp.protocol.set_inherit.rc", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT));
	PI("mp.attr_ceil.set_inherit.rc", pthread_mutexattr_setprioceiling(&ma, 10));
	PI("mp.attr_destroy.rc", pthread_mutexattr_destroy(&ma));
}

/* ---- relative cond timeout ------------------------------------------- */

static void
cond_relative_case(void)
{
	pthread_cond_t c;
	pthread_mutex_t m;
	struct timespec ts;

	PI("cr.cond_init.rc", pthread_cond_init(&c, NULL));
	PI("cr.mutex_init.rc", pthread_mutex_init(&m, NULL));
	PI("cr.mutex_lock.rc", pthread_mutex_lock(&m));
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000;
	PI("cr.timed_relative_past", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	PI("cr.timed_relative_bad", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	PI("cr.mutex_unlock.rc", pthread_mutex_unlock(&m));
	PI("cr.cond_destroy.rc", pthread_cond_destroy(&c));
	PI("cr.mutex_destroy.rc", pthread_mutex_destroy(&m));
}

/* ---- attr QoS / detach ------------------------------------------------ */

static void
attr_qos_case(void)
{
	pthread_attr_t a;
	qos_class_t cls = QOS_CLASS_UNSPECIFIED;
	int relpri = -1;

	PI("aq.init.rc", pthread_attr_init(&a));
	PI("aq.qos.set.utility.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 0));
	PI("aq.qos.get.rc", pthread_attr_get_qos_class_np(&a, &cls, &relpri));
	PI("aq.qos.get.eq", cls == QOS_CLASS_UTILITY);
	PI("aq.qos.get.relpri", relpri);
	PI("aq.qos.set_invalid.rc", pthread_attr_set_qos_class_np(&a, (qos_class_t)99, 0));
	PI("aq.qos.set_bad_relpri.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_BACKGROUND, 1));
	PI("aq.detach.set_invalid.rc", pthread_attr_setdetachstate(&a, 99));
	PI("aq.destroy.rc", pthread_attr_destroy(&a));
}

/* ---- lifecycle after join --------------------------------------------- */

static void
lifecycle2_case(void)
{
	pthread_t t;
	void *v = NULL;

	PI("l2.create.rc", pthread_create(&t, NULL, quick_thread, NULL));
	PI("l2.join.rc", pthread_join(t, &v));
	PI("l2.join_value_eq", v == (void *)0x7);
	PI("l2.kill_joined.rc", pthread_kill(t, 0));
	PI("l2.cancel_joined.rc", pthread_cancel(t));
	PI("l2.kill_self_zero.rc", pthread_kill(pthread_self(), 0));
}

static void
run_all(void)
{
	run("cwd", cwd_case);
	run("stack_contains", stack_contains_case);
	run("main_thread", main_thread_case);
	run("key_init", key_init_case);
	run("qos_np", qos_np_case);
	run("self_misc", self_misc_case);
	run("attr_more", attr_more_case);
	run("mutex_more", mutex_more_case);
	run("rwlock_more", rwlock_more_case);
	run("cond_more", cond_more_case);
	run("cond_unheld", cond_unheld_case);
	run("tls_iterations", tls_iterations_case);
	run("name_more", name_more_case);
	run("threadid", threadid_case);
	run("stack_facts", stack_facts_case);
	run("lifecycle", lifecycle_case);
	run("tsd_edges", tsd_edges_case);
	run("mutex_protect", mutex_protect_case);
	run("cond_relative", cond_relative_case);
	run("attr_qos", attr_qos_case);
	run("lifecycle2", lifecycle2_case);
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C262-SURVEY golden=missing %s", golden_path);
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
	P("C262-SURVEY lines=%d diffs=%d", n, diffs);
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

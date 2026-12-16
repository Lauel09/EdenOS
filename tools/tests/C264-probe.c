/*
 * C264: libsystem_pthread breadth 6 - differential probe for the families the
 * earlier pthread surveys (C161/C163/C166/C262) left unpinned: once under
 * contention, cleanup handler ordering and delivery, cancellation edges
 * (pending while disabled, at cond/nanosleep/read/sem waits, self), scheduler
 * parameters, thread policies and affinity, QoS overrides, semaphores, fork
 * from a thread and exec, stack size/guard/custom stack edges, key/TSD delete
 * edges, mutex/rwlock/cond attribute and destroy edges, naming, kill and
 * sigmask.
 *
 * Deterministic values only (return codes, booleans, counts); no addresses,
 * pids, thread ids or timing are printed. Every case runs in a forked child so
 * a crash or deadlock in one area cannot truncate the rest of the survey.
 *
 * Usage: C264-probe                 print all checks
 *        C264-probe --check GOLDEN  compare with the host golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <mach/mach.h>
#include <mach/thread_policy.h>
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
#include <unistd.h>

extern pthread_t pthread_main_thread_np(void);
extern int pthread_current_stack_contains_np(const void *, size_t);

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
	if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
		P("case.%s.status=%d", name,
		    WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st));
}

static int
ok_or(int rc, int e)
{
	return rc == 0 || rc == e;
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
	for (int i = 0; i < 200000; i++) {
		if (*p >= want)
			return 1;
		sched_yield();
	}
	return 0;
}

/* ---- self facts ------------------------------------------------------- */

static void *
quick_thread(void *a)
{
	return a;
}

static void
misc_self_case(void)
{
	pthread_t t;

	PI("m1.is_threaded.initial", pthread_is_threaded_np());
	PI("m1.concurrency.initial", pthread_getconcurrency());
	PI("m1.concurrency.set2.rc", pthread_setconcurrency(2));
	PI("m1.concurrency.get2", pthread_getconcurrency());
	PI("m1.concurrency.set0.rc", pthread_setconcurrency(0));
	pthread_yield_np();
	PI("m1.yield.rc", 0);
	PI("m1.equal_self", pthread_equal(pthread_self(), pthread_self()));
	PI("m1.create.rc", pthread_create(&t, NULL, quick_thread, NULL));
	PI("m1.join.rc", pthread_join(t, NULL));
	PI("m1.is_threaded.after", pthread_is_threaded_np());
	PI("m1.mach_eq_self",
	    pthread_mach_thread_np(pthread_self()) == mach_thread_self());
	PI("m1.main_np", pthread_main_np());
	PI("m1.main_eq_self", pthread_main_thread_np() == pthread_self());
}

/* ---- pthread_once under contention ------------------------------------ */

static pthread_once_t om_ctl = PTHREAD_ONCE_INIT;
static int om_count;
static int om_rc[2];

static void
om_body(void)
{
	om_count++;
	struct timespec ts = { 0, 20000000 };
	nanosleep(&ts, NULL);
}

static void *
om_thread(void *a)
{
	long i = (long)a;
	om_rc[i] = pthread_once(&om_ctl, om_body);
	return NULL;
}

static void
once_mt_case(void)
{
	pthread_t t0, t1;

	PI("om.create0.rc", pthread_create(&t0, NULL, om_thread, (void *)0));
	PI("om.create1.rc", pthread_create(&t1, NULL, om_thread, (void *)1));
	PI("om.join0.rc", pthread_join(t0, NULL));
	PI("om.join1.rc", pthread_join(t1, NULL));
	PI("om.count", om_count);
	PI("om.rc0", om_rc[0]);
	PI("om.rc1", om_rc[1]);
	PI("om.main.rc", pthread_once(&om_ctl, om_body));
	PI("om.count.after", om_count);
}

/* ---- cleanup handlers ------------------------------------------------- */

static char cl_log[64];

static void
cl_h(void *a)
{
	strlcat(cl_log, (const char *)a, sizeof cl_log);
}

static void
cleanup_normal_case(void)
{
	pthread_cleanup_push(cl_h, "a");
	pthread_cleanup_pop(0);
	PI("cln.pop0.log_empty", cl_log[0] == 0);
	pthread_cleanup_push(cl_h, "b");
	pthread_cleanup_pop(1);
	P("cln.pop1.log=%s", cl_log);
}

static void *
cl_exit_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(cl_h, "a");
	pthread_cleanup_push(cl_h, "b");
	pthread_cleanup_push(cl_h, "c");
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
}

static void
cleanup_exit_case(void)
{
	pthread_t t;

	cl_log[0] = 0;
	PI("cle.create.rc", pthread_create(&t, NULL, cl_exit_thread, NULL));
	PI("cle.join.rc", pthread_join(t, NULL));
	P("cle.log=%s", cl_log);
	PI("cle.log_lifo", strcmp(cl_log, "cba") == 0);
}

static void
cl_main_print(void *a)
{
	(void)a;
	P("clm.handler_ran=1");
	fflush(stdout);
}

static void
cleanup_main_exit_case(void)
{
	pthread_cleanup_push(cl_main_print, NULL);
	pthread_exit(NULL);
	pthread_cleanup_pop(0);
}

static volatile int c_ran;

static void
c_flag_h(void *a)
{
	(void)a;
	c_ran = 1;
}

static void *
cl_cancel_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(c_flag_h, NULL);
	for (;;)
		pthread_testcancel();
	pthread_cleanup_pop(0);
}

static void
cleanup_cancel_case(void)
{
	pthread_t t;
	void *v = NULL;

	c_ran = 0;
	PI("clc.create.rc", pthread_create(&t, NULL, cl_cancel_thread, NULL));
	PI("clc.cancel.rc", pthread_cancel(t));
	PI("clc.join.rc", pthread_join(t, &v));
	PI("clc.join_canceled", v == PTHREAD_CANCELED);
	PI("clc.handler_ran", c_ran);
}

/* ---- cancellation edges ----------------------------------------------- */

static volatile int cd_stage;

static void *
cd_thread(void *a)
{
	int old;
	(void)a;
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
	cd_stage = 1;
	while (cd_stage < 2)
		sched_yield();
	pthread_testcancel();
	cd_stage = 3;
	while (cd_stage < 4)
		sched_yield();
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old);
	cd_stage = 5;
	pthread_testcancel();
	cd_stage = 6;
	return NULL;
}

static void
cancel_pending_case(void)
{
	pthread_t t;
	void *v = NULL;

	cd_stage = 0;
	PI("cd.create.rc", pthread_create(&t, NULL, cd_thread, NULL));
	PI("cd.reach_disabled", wait_flag(&cd_stage, 1));
	PI("cd.cancel.rc", pthread_cancel(t));
	cd_stage = 2;
	PI("cd.reach_after_testcancel", wait_flag(&cd_stage, 3));
	cd_stage = 4;
	PI("cd.join.rc", pthread_join(t, &v));
	PI("cd.join_canceled", v == PTHREAD_CANCELED);
	PI("cd.stage_at_cancel", cd_stage);
}

static void *
cs_thread(void *a)
{
	(void)a;
	PI("cs.self.cancel.rc", pthread_cancel(pthread_self()));
	pthread_testcancel();
	return NULL;
}

static void
cancel_self_case(void)
{
	pthread_t t;
	void *v = NULL;

	PI("cs.create.rc", pthread_create(&t, NULL, cs_thread, NULL));
	PI("cs.join.rc", pthread_join(t, &v));
	PI("cs.join_canceled", v == PTHREAD_CANCELED);
}

static pthread_mutex_t cx_m;
static pthread_cond_t cx_c;
static volatile int cx_ready;
static int cx_handler_trylock = -1;

static void
cx_handler(void *a)
{
	(void)a;
	cx_handler_trylock = pthread_mutex_trylock(&cx_m);
}

static void *
cx_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(cx_handler, NULL);
	pthread_mutex_lock(&cx_m);
	cx_ready = 1;
	pthread_cond_wait(&cx_c, &cx_m);
	pthread_mutex_unlock(&cx_m);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cancel_cond_case(void)
{
	pthread_t t;
	void *v = NULL;

	cx_ready = 0;
	cx_handler_trylock = -1;
	PI("cx.mutex_init.rc", pthread_mutex_init(&cx_m, NULL));
	PI("cx.cond_init.rc", pthread_cond_init(&cx_c, NULL));
	PI("cx.create.rc", pthread_create(&t, NULL, cx_thread, NULL));
	PI("cx.reach_ready", wait_flag(&cx_ready, 1));
	PI("cx.lock.rc", pthread_mutex_lock(&cx_m));
	PI("cx.cancel.rc", pthread_cancel(t));
	PI("cx.unlock.rc", pthread_mutex_unlock(&cx_m));
	PI("cx.join.rc", pthread_join(t, &v));
	PI("cx.join_canceled", v == PTHREAD_CANCELED);
	PI("cx.handler_trylock", cx_handler_trylock);
	int after = pthread_mutex_trylock(&cx_m);
	PI("cx.after_trylock", after);
	if (after == 0)
		PI("cx.after_unlock", pthread_mutex_unlock(&cx_m));
	PI("cx.mutex_destroy.rc", pthread_mutex_destroy(&cx_m));
	PI("cx.cond_destroy.rc", pthread_cond_destroy(&cx_c));
}

static void *
cn_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(c_flag_h, NULL);
	struct timespec ts = { 5, 0 };
	nanosleep(&ts, NULL);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cancel_nanosleep_case(void)
{
	pthread_t t;
	void *v = NULL;

	c_ran = 0;
	PI("cn.create.rc", pthread_create(&t, NULL, cn_thread, NULL));
	PI("cn.cancel.rc", pthread_cancel(t));
	PI("cn.join.rc", pthread_join(t, &v));
	PI("cn.join_canceled", v == PTHREAD_CANCELED);
	PI("cn.handler_ran", c_ran);
}

static int cr_fds[2];

static void *
cr_thread(void *a)
{
	(void)a;
	char c;
	pthread_cleanup_push(c_flag_h, NULL);
	read(cr_fds[0], &c, 1);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cancel_read_case(void)
{
	pthread_t t;
	void *v = NULL;

	c_ran = 0;
	PI("cr.pipe.rc", pipe(cr_fds));
	PI("cr.create.rc", pthread_create(&t, NULL, cr_thread, NULL));
	PI("cr.cancel.rc", pthread_cancel(t));
	PI("cr.join.rc", pthread_join(t, &v));
	PI("cr.join_canceled", v == PTHREAD_CANCELED);
	PI("cr.handler_ran", c_ran);
	close(cr_fds[0]);
	close(cr_fds[1]);
}

static int cw_fds[2];

static void *
cw_thread(void *a)
{
	(void)a;
	pthread_cleanup_push(c_flag_h, NULL);
	write(cw_fds[1], "x", 1);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cancel_write_case(void)
{
	pthread_t t;
	void *v = NULL;
	char buf[512];

	memset(buf, 'w', sizeof buf);
	c_ran = 0;
	PI("cw.pipe.rc", pipe(cw_fds));
	PI("cw.nonblock.rc", fcntl(cw_fds[1], F_SETFL, O_NONBLOCK));
	while (write(cw_fds[1], buf, sizeof buf) > 0)
		;
	PI("cw.blocking.rc", fcntl(cw_fds[1], F_SETFL, 0));
	PI("cw.create.rc", pthread_create(&t, NULL, cw_thread, NULL));
	PI("cw.cancel.rc", pthread_cancel(t));
	PI("cw.join.rc", pthread_join(t, &v));
	PI("cw.join_canceled", v == PTHREAD_CANCELED);
	PI("cw.handler_ran", c_ran);
	close(cw_fds[0]);
	close(cw_fds[1]);
}

static pthread_mutex_t cj_m;
static pthread_cond_t cj_c;
static volatile int cj_started;

static void *
cj_victim(void *a)
{
	(void)a;
	struct timespec ts = { 0, 100000000 };
	pthread_mutex_lock(&cj_m);
	pthread_cond_timedwait_relative_np(&cj_c, &cj_m, &ts);
	pthread_mutex_unlock(&cj_m);
	return NULL;
}

static void *
cj_joiner(void *a)
{
	(void)a;
	pthread_cleanup_push(c_flag_h, NULL);
	cj_started = 1;
	pthread_join((pthread_t)(uintptr_t)a, NULL);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cancel_join_case(void)
{
	pthread_t victim, joiner;
	void *v = NULL;

	c_ran = 0;
	cj_started = 0;
	PI("cj.mutex_init.rc", pthread_mutex_init(&cj_m, NULL));
	PI("cj.cond_init.rc", pthread_cond_init(&cj_c, NULL));
	PI("cj.victim.create.rc", pthread_create(&victim, NULL, cj_victim, NULL));
	PI("cj.joiner.create.rc", pthread_create(&joiner, NULL, cj_joiner, (void *)(uintptr_t)victim));
	PI("cj.reach_join", wait_flag(&cj_started, 1));
	PI("cj.joiner.cancel.rc", pthread_cancel(joiner));
	PI("cj.joiner.join.rc", pthread_join(joiner, &v));
	PI("cj.joiner.canceled", v == PTHREAD_CANCELED);
	PI("cj.joiner.handler_ran", c_ran);
	PI("cj.victim.signal.rc", pthread_cond_signal(&cj_c));
	PI("cj.victim.join.rc", pthread_join(victim, NULL));
	PI("cj.mutex_destroy.rc", pthread_mutex_destroy(&cj_m));
	PI("cj.cond_destroy.rc", pthread_cond_destroy(&cj_c));
}

/* ---- scheduler parameters, policies, affinity ------------------------- */

static int sp_policy = -1;
static int sp_priority = -1;

static void *
sp_thread(void *a)
{
	(void)a;
	struct sched_param sp;
	int pol = -1;
	if (pthread_getschedparam(pthread_self(), &pol, &sp) == 0) {
		sp_policy = pol;
		sp_priority = sp.sched_priority;
	}
	return NULL;
}

static void
sched_param_case(void)
{
	pthread_t t;
	struct sched_param sp;
	pthread_attr_t a;

	memset(&sp, 0, sizeof sp);
	PI("sp.create.rc", pthread_create(&t, NULL, sp_thread, NULL));
	PI("sp.join.rc", pthread_join(t, NULL));
	PI("sp.thread.policy", sp_policy);
	PI("sp.thread.priority", sp_priority);
	sp.sched_priority = 31;
	PI("sp.set.other.rc", pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp));
	sp.sched_priority = 100;
	errno = 0;
	PI("sp.set.badprio.rc", pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp));
	PI("sp.set.badprio.errno", errno);
	sp.sched_priority = 31;
	PI("sp.set.badpolicy.rc", pthread_setschedparam(pthread_self(), 99, &sp));
	PI("sp.attr_init.rc", pthread_attr_init(&a));
	PI("sp.attr.policy_fifo.rc", pthread_attr_setschedpolicy(&a, SCHED_FIFO));
	int pol = -1;
	PI("sp.attr.policy_get.rc", pthread_attr_getschedpolicy(&a, &pol));
	PI("sp.attr.policy_get", pol);
	PI("sp.attr.policy_invalid.rc", pthread_attr_setschedpolicy(&a, 99));
	sp.sched_priority = 15;
	PI("sp.attr.param_set.rc", pthread_attr_setschedparam(&a, &sp));
	PI("sp.attr.param_get.rc", pthread_attr_getschedparam(&a, &sp));
	PI("sp.attr.param_get", sp.sched_priority);
	PI("sp.attr_inherit.rc", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("sp.attr_inherit_get.rc", pthread_attr_getinheritsched(&a, &(int){0}));
	PI("sp.attr_destroy.rc", pthread_attr_destroy(&a));
}

static void
affinity_case(void)
{
	mach_port_t mt = mach_thread_self();
	thread_affinity_policy_data_t ap;
	thread_extended_policy_data_t ep;
	mach_msg_type_number_t cnt;
	kern_return_t kr;

	ap.affinity_tag = 3;
	cnt = THREAD_AFFINITY_POLICY_COUNT;
	kr = thread_policy_set(mt, THREAD_AFFINITY_POLICY,
	    (thread_policy_t)&ap, cnt);
	PI("af.set.affinity.kr", kr);
	ap.affinity_tag = 0;
	kr = thread_policy_get(mt, THREAD_AFFINITY_POLICY,
	    (thread_policy_t)&ap, &cnt, &(boolean_t){0});
	PI("af.get.affinity.kr", kr);
	PI("af.get.affinity.tag", ap.affinity_tag);
	ep.timeshare = 0;
	cnt = THREAD_EXTENDED_POLICY_COUNT;
	kr = thread_policy_set(mt, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ep, cnt);
	PI("af.set.extended.kr", kr);
	ep.timeshare = 1;
	kr = thread_policy_get(mt, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ep, &cnt, &(boolean_t){0});
	PI("af.get.extended.kr", kr);
	PI("af.get.extended.timeshare", ep.timeshare);
	ep.timeshare = 1;
	cnt = THREAD_EXTENDED_POLICY_COUNT;
	thread_policy_set(mt, THREAD_EXTENDED_POLICY, (thread_policy_t)&ep, cnt);
	mach_port_deallocate(mach_task_self(), mt);
}

/* ---- QoS -------------------------------------------------------------- */

static qos_class_t qq_attr_cls;
static int qq_attr_relpri;
static qos_class_t qq_thr_cls;
static int qq_thr_relpri;
static int qq_ov_nonnull;
static int qq_during_eq;
static int qq_end_rc;
static qos_class_t qq_after_cls;

static void *
qq_thread(void *a)
{
	(void)a;
	pthread_get_qos_class_np(pthread_self(), &qq_thr_cls, &qq_thr_relpri);
	pthread_override_t o = pthread_override_qos_class_start_np(
	    pthread_self(), QOS_CLASS_USER_INTERACTIVE, 0);
	qq_ov_nonnull = o != NULL;
	qos_class_t during = QOS_CLASS_UNSPECIFIED;
	int rp = 0;
	pthread_get_qos_class_np(pthread_self(), &during, &rp);
	qq_during_eq = during == QOS_CLASS_USER_INTERACTIVE;
	qq_end_rc = o ? pthread_override_qos_class_end_np(o) : -1;
	pthread_get_qos_class_np(pthread_self(), &qq_after_cls, &rp);
	return NULL;
}

static void
qos_override_case(void)
{
	pthread_t t;
	pthread_attr_t a;

	PI("qq.main_eq_qos_main", qos_class_self() == qos_class_main());
	PI("qq.attr_init.rc", pthread_attr_init(&a));
	PI("qq.attr_set.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 0));
	PI("qq.attr_get.rc", pthread_attr_get_qos_class_np(&a, &qq_attr_cls, &qq_attr_relpri));
	PI("qq.attr_get.eq", qq_attr_cls == QOS_CLASS_UTILITY);
	PI("qq.attr_get.relpri", qq_attr_relpri);
	PI("qq.create.rc", pthread_create(&t, &a, qq_thread, NULL));
	PI("qq.join.rc", pthread_join(t, NULL));
	PI("qq.thr_cls_eq", qq_thr_cls == QOS_CLASS_UTILITY);
	PI("qq.thr_relpri", qq_thr_relpri);
	PI("qq.override_nonnull", qq_ov_nonnull);
	PI("qq.during_eq", qq_during_eq);
	PI("qq.end_rc", qq_end_rc);
	PI("qq.after_eq", qq_after_cls == QOS_CLASS_UTILITY);
	PI("qq.attr_destroy.rc", pthread_attr_destroy(&a));
}

/* ---- semaphores ------------------------------------------------------- */

static void
alrm_handler(int sig)
{
	(void)sig;
}

static void
sem_case(void)
{
	sem_t s;
	struct sigaction sa;
	int val = -1;

	PI("se.init.rc", sem_init(&s, 0, 0));
	PI("se.getvalue.rc", sem_getvalue(&s, &val));
	PI("se.getvalue", val);
	errno = 0;
	PI("se.trywait.rc", sem_trywait(&s));
	PI("se.trywait.errno", errno);
	PI("se.post.rc", sem_post(&s));
	PI("se.getvalue2.rc", sem_getvalue(&s, &val));
	PI("se.getvalue2", val);
	PI("se.wait.rc", sem_trywait(&s));
	PI("se.getvalue3.rc", sem_getvalue(&s, &val));
	PI("se.getvalue3", val);
	errno = 0;
	PI("se.init.pshared.rc", sem_init(&s, 1, 0));
	PI("se.init.pshared.errno", errno);
	errno = 0;
	PI("se.init.neg.rc", sem_init(&s, 0, -1));
	PI("se.init.neg.errno", errno);
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = alrm_handler;
	sigemptyset(&sa.sa_mask);
	PI("se.eintr.sigaction.rc", sigaction(SIGALRM, &sa, NULL));
	PI("se.eintr.init.rc", sem_init(&s, 0, 0));
	alarm(1);
	errno = 0;
	PI("se.eintr.wait.rc", sem_wait(&s));
	PI("se.eintr.wait.errno", errno);
	alarm(0);
	PI("se.post2.rc", sem_post(&s));
	PI("se.destroy.rc", sem_destroy(&s));
	errno = 0;
	PI("se.destroy2.rc", sem_destroy(&s));
	PI("se.destroy2.errno", errno);
}

/* ---- fork / exec interactions ---------------------------------------- */

static int fk_child_status = -1;

static void *
fk_thread(void *a)
{
	(void)a;
	pid_t p = fork();
	if (p == 0) {
		raw_int("fk.child.main_np", pthread_main_np());
		raw_int("fk.child.self_eq_main",
		    pthread_self() == pthread_main_thread_np());
		raw_int("fk.child.is_threaded", pthread_is_threaded_np());
		_exit(0);
	}
	int st = 0;
	waitpid(p, &st, 0);
	fk_child_status = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	return NULL;
}

static void
fork_thread_case(void)
{
	pthread_t t;

	PI("fk.create.rc", pthread_create(&t, NULL, fk_thread, NULL));
	PI("fk.join.rc", pthread_join(t, NULL));
	PI("fk.child.status", fk_child_status);
}

static void
fork_mutex_case(void)
{
	pthread_mutex_t m;
	pid_t p;
	int st = 0;

	PI("fm.mutex_init.rc", pthread_mutex_init(&m, NULL));
	PI("fm.lock.rc", pthread_mutex_lock(&m));
	p = fork();
	if (p == 0) {
		raw_int("fm.child.trylock", pthread_mutex_trylock(&m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fm.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fm.unlock.rc", pthread_mutex_unlock(&m));
	PI("fm.mutex_destroy.rc", pthread_mutex_destroy(&m));
}

static void
fork_exec_case(void)
{
	pid_t p = fork();
	int st = 0;

	if (p == 0) {
		execl("/usr/bin/true", "true", (char *)NULL);
		_exit(99);
	}
	waitpid(p, &st, 0);
	PI("fe.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

static void *
fe_child_thread(void *a)
{
	return a;
}

static void
fork_create_case(void)
{
	pid_t p = fork();
	int st = 0;

	if (p == 0) {
		pthread_t t;
		int rc = pthread_create(&t, NULL, fe_child_thread, NULL);
		int jr = rc == 0 ? pthread_join(t, NULL) : -1;
		raw_int("fc.child.create.rc", rc);
		raw_int("fc.child.join.rc", jr);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fc.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

/* ---- stack size / guard / custom stack -------------------------------- */

static size_t sg_thread_size;
static int sg_thread_aligned;
static int sg_thread_contains;
static size_t sg_custom_size;
static int sg_custom_addr_eq;
static int sg_custom_contains;

static void *
sg_thread(void *a)
{
	(void)a;
	sg_thread_size = pthread_get_stacksize_np(pthread_self());
	sg_thread_aligned =
	    (uintptr_t)pthread_get_stackaddr_np(pthread_self()) % 4096 == 0;
	char local;
	sg_thread_contains = pthread_current_stack_contains_np(&local, 1);
	return NULL;
}

static char *sg_custom_base;
static size_t sg_custom_req;

static void *
sg_custom_thread(void *a)
{
	(void)a;
	char local;
	sg_custom_size = pthread_get_stacksize_np(pthread_self());
	sg_custom_addr_eq = (char *)pthread_get_stackaddr_np(pthread_self()) ==
	    sg_custom_base + sg_custom_req;
	sg_custom_contains = pthread_current_stack_contains_np(&local, 1);
	return NULL;
}

static void
stack_guard_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	size_t ss = 0, gs = 0;
	void *base = NULL, *cbase = NULL;

	PI("sg.stack_min", PTHREAD_STACK_MIN);
	PI("sg.attr_init.rc", pthread_attr_init(&a));
	PI("sg.set_64k.rc", pthread_attr_setstacksize(&a, 65536));
	PI("sg.get_64k.rc", pthread_attr_getstacksize(&a, &ss));
	PI("sg.get_64k", ss);
	PI("sg.set_odd.rc", pthread_attr_setstacksize(&a, 65537));
	PI("sg.get_odd.rc", pthread_attr_getstacksize(&a, &ss));
	PI("sg.get_odd", ss);
	PI("sg.set_min.rc", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	PI("sg.get_min.rc", pthread_attr_getstacksize(&a, &ss));
	PI("sg.get_min", ss);
	PI("sg.set_below_min.rc", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN - 1));
	PI("sg.set_guard0.rc", pthread_attr_setguardsize(&a, 0));
	PI("sg.get_guard0.rc", pthread_attr_getguardsize(&a, &gs));
	PI("sg.get_guard0", gs);
	PI("sg.set_guard4k.rc", pthread_attr_setguardsize(&a, 4096));
	PI("sg.get_guard4k.rc", pthread_attr_getguardsize(&a, &gs));
	PI("sg.get_guard4k", gs);
	PI("sg.set_guard1.rc", pthread_attr_setguardsize(&a, 1));
	PI("sg.get_guard1.rc", pthread_attr_getguardsize(&a, &gs));
	PI("sg.get_guard1", gs);
	PI("sg.set_stack.rc", pthread_attr_setstacksize(&a, 131072));
	PI("sg.set_guard4k2.rc", pthread_attr_setguardsize(&a, 4096));
	PI("sg.create.rc", pthread_create(&t, &a, sg_thread, NULL));
	PI("sg.join.rc", pthread_join(t, NULL));
	PI("sg.thread.size", sg_thread_size);
	PI("sg.thread.aligned", sg_thread_aligned);
	PI("sg.thread.contains", sg_thread_contains);
	PI("sg.getstack.rc", pthread_attr_getstack(&a, &base, &ss));
	PI("sg.getstack.size", ss);
	PI("sg.guard_gt_stack.rc", pthread_attr_setguardsize(&a, 1048576));
	PI("sg.create_guard_gt_stack.rc", pthread_create(&t, &a, sg_thread, NULL));
	PI("sg.set_stackaddr.rc", pthread_attr_setstackaddr(&a, (void *)0x10000));
	PI("sg.get_stackaddr.rc", pthread_attr_getstackaddr(&a, &base));
	PI("sg.get_stackaddr.eq", base == (void *)0x10000);
	PI("sg.attr_destroy.rc", pthread_attr_destroy(&a));

	sg_custom_req = 262144;
	PI("sg.custom.alloc.rc", posix_memalign((void **)&cbase, 16384, sg_custom_req));
	sg_custom_base = cbase;
	PI("sg.custom.attr_init.rc", pthread_attr_init(&a));
	PI("sg.custom.misaligned.rc", pthread_attr_setstack(&a, (char *)cbase + 1, sg_custom_req));
	PI("sg.custom.setstack.rc", pthread_attr_setstack(&a, cbase, sg_custom_req));
	PI("sg.custom.create.rc", pthread_create(&t, &a, sg_custom_thread, NULL));
	PI("sg.custom.join.rc", pthread_join(t, NULL));
	PI("sg.custom.size", sg_custom_size);
	PI("sg.custom.addr_eq", sg_custom_addr_eq);
	PI("sg.custom.contains", sg_custom_contains);
	PI("sg.custom.attr_destroy.rc", pthread_attr_destroy(&a));
	free(cbase);
}

/* ---- keys / TSD edges ------------------------------------------------- */

static int kt_dtor_calls;
static pthread_mutex_t kt_m;
static pthread_cond_t kt_c;
static volatile int kt_ready;

static void
kt_dtor(void *v)
{
	(void)v;
	kt_dtor_calls++;
}

static void *
kt_set_thread(void *a)
{
	pthread_setspecific((pthread_key_t)(uintptr_t)a, (void *)0x1);
	return NULL;
}

static void *
kt_wait_thread(void *a)
{
	pthread_mutex_lock(&kt_m);
	pthread_setspecific((pthread_key_t)(uintptr_t)a, (void *)0x2);
	kt_ready = 1;
	pthread_cond_wait(&kt_c, &kt_m);
	pthread_mutex_unlock(&kt_m);
	return NULL;
}

static void
keys_case(void)
{
	pthread_key_t k, k2;
	pthread_t t;

	kt_dtor_calls = 0;
	PI("kt.create.rc", pthread_key_create(&k, kt_dtor));
	PI("kt.get_unset", pthread_getspecific(k));
	PI("kt.set_null.rc", pthread_setspecific(k, NULL));
	PI("kt.thread.create.rc", pthread_create(&t, NULL, kt_set_thread, (void *)(uintptr_t)k));
	PI("kt.thread.join.rc", pthread_join(t, NULL));
	PI("kt.dtor_calls", kt_dtor_calls);
	PI("kt.delete.rc", pthread_key_delete(k));

	kt_dtor_calls = 0;
	kt_ready = 0;
	PI("kt2.mutex_init.rc", pthread_mutex_init(&kt_m, NULL));
	PI("kt2.cond_init.rc", pthread_cond_init(&kt_c, NULL));
	PI("kt2.create.rc", pthread_key_create(&k2, kt_dtor));
	PI("kt2.thread.create.rc", pthread_create(&t, NULL, kt_wait_thread, (void *)(uintptr_t)k2));
	PI("kt2.reach_ready", wait_flag(&kt_ready, 1));
	PI("kt2.delete_while_set.rc", pthread_key_delete(k2));
	PI("kt2.signal.rc", pthread_cond_signal(&kt_c));
	PI("kt2.thread.join.rc", pthread_join(t, NULL));
	PI("kt2.dtor_calls_after_delete", kt_dtor_calls);
	errno = 0;
	PI("kt2.delete_again.rc", pthread_key_delete(k2));
	PI("kt2.delete_again.errno", errno);
	PI("kt2.mutex_destroy.rc", pthread_mutex_destroy(&kt_m));
	PI("kt2.cond_destroy.rc", pthread_cond_destroy(&kt_c));
}

/* ---- mutex edges ------------------------------------------------------ */

static void
mutex_edge_case(void)
{
	pthread_mutex_t m;
	pthread_mutexattr_t a;

	PI("mx.attr_init.rc", pthread_mutexattr_init(&a));
	PI("mx.attr_type_invalid.rc", pthread_mutexattr_settype(&a, 99));
	PI("mx.attr_protocol_invalid.rc", pthread_mutexattr_setprotocol(&a, 99));
	errno = 0;
	PI("mx.attr_ceil_invalid.rc", pthread_mutexattr_setprioceiling(&a, 99));
	PI("mx.attr_ceil_invalid.errno", errno);
	PI("mx.attr_pshared_invalid.rc", pthread_mutexattr_setpshared(&a, 2));
	PI("mx.attr_pshared1.rc", pthread_mutexattr_setpshared(&a, 1));
	int ps = -1;
	PI("mx.attr_pshared_get.rc", pthread_mutexattr_getpshared(&a, &ps));
	PI("mx.attr_pshared_get", ps);
	PI("mx.attr_type_errcheck.rc", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK));
	PI("mx.init.errorcheck.rc", pthread_mutex_init(&m, &a));
	PI("mx.ec.lock1", pthread_mutex_lock(&m));
	PI("mx.ec.lock2", pthread_mutex_lock(&m));
	PI("mx.ec.destroy_locked", pthread_mutex_destroy(&m));
	PI("mx.ec.unlock1", pthread_mutex_unlock(&m));
	PI("mx.ec.unlock2", pthread_mutex_unlock(&m));
	PI("mx.ec.destroy", pthread_mutex_destroy(&m));
	PI("mx.ec.destroy2", pthread_mutex_destroy(&m));
	PI("mx.attr_destroy.rc", pthread_mutexattr_destroy(&a));

	PI("mx.rec.attr_init.rc", pthread_mutexattr_init(&a));
	PI("mx.rec.attr_type.rc", pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE));
	PI("mx.rec.init.rc", pthread_mutex_init(&m, &a));
	PI("mx.rec.lock1", pthread_mutex_lock(&m));
	PI("mx.rec.lock2", pthread_mutex_lock(&m));
	PI("mx.rec.unlock1", pthread_mutex_unlock(&m));
	PI("mx.rec.trylock", pthread_mutex_trylock(&m));
	PI("mx.rec.unlock2", pthread_mutex_unlock(&m));
	PI("mx.rec.unlock3", pthread_mutex_unlock(&m));
	PI("mx.rec.trylock_after", pthread_mutex_trylock(&m));
	PI("mx.rec.unlock4", pthread_mutex_unlock(&m));
	PI("mx.rec.destroy", pthread_mutex_destroy(&m));
	PI("mx.rec.attr_destroy.rc", pthread_mutexattr_destroy(&a));
}

static void
mutex_pshared_case(void)
{
	pthread_mutex_t *m;
	pthread_mutexattr_t a;
	pid_t p;
	int st = 0;

	m = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	PI("mp.mmap.fail", m == MAP_FAILED);
	PI("mp.attr_init.rc", pthread_mutexattr_init(&a));
	PI("mp.attr_pshared.rc", pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED));
	PI("mp.init.rc", pthread_mutex_init(m, &a));
	PI("mp.lock.rc", pthread_mutex_lock(m));
	p = fork();
	if (p == 0) {
		raw_int("mp.child.trylock", pthread_mutex_trylock(m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("mp.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("mp.unlock.rc", pthread_mutex_unlock(m));
	PI("mp.destroy.rc", pthread_mutex_destroy(m));
	PI("mp.attr_destroy.rc", pthread_mutexattr_destroy(&a));
	munmap(m, 4096);
}

/* ---- rwlock edges ----------------------------------------------------- */

static void
rwlock_edge_case(void)
{
	pthread_rwlock_t rw;
	pthread_rwlockattr_t a;

	PI("rw.attr_init.rc", pthread_rwlockattr_init(&a));
	PI("rw.attr_pshared.rc", pthread_rwlockattr_setpshared(&a, 1));
	int ps = -1;
	PI("rw.attr_pshared_get.rc", pthread_rwlockattr_getpshared(&a, &ps));
	PI("rw.attr_pshared_get", ps);
	PI("rw.attr_pshared_invalid.rc", pthread_rwlockattr_setpshared(&a, 2));
	PI("rw.init.rc", pthread_rwlock_init(&rw, &a));
	PI("rw.rdlock.rc", pthread_rwlock_rdlock(&rw));
	PI("rw.destroy_rdlocked", pthread_rwlock_destroy(&rw));
	PI("rw.rdlock2.rc", pthread_rwlock_rdlock(&rw));
	PI("rw.unlock1", pthread_rwlock_unlock(&rw));
	PI("rw.trywrlock_rdheld", pthread_rwlock_trywrlock(&rw));
	PI("rw.unlock2", pthread_rwlock_unlock(&rw));
	PI("rw.wrlock.rc", pthread_rwlock_wrlock(&rw));
	PI("rw.destroy_wrlocked", pthread_rwlock_destroy(&rw));
	PI("rw.tryrdlock_wrheld", pthread_rwlock_tryrdlock(&rw));
	PI("rw.unlock3", pthread_rwlock_unlock(&rw));
	PI("rw.destroy", pthread_rwlock_destroy(&rw));
	PI("rw.attr_destroy.rc", pthread_rwlockattr_destroy(&a));
}

/* ---- cond edges ------------------------------------------------------- */

static pthread_mutex_t cq_m;
static pthread_cond_t cq_c;
static volatile int cq_ready;
static int cq_destroy_waiter;

static void *
cq_waiter(void *a)
{
	(void)a;
	pthread_mutex_lock(&cq_m);
	cq_ready = 1;
	pthread_cond_wait(&cq_c, &cq_m);
	pthread_mutex_unlock(&cq_m);
	return NULL;
}

static pthread_cond_t cg_c;
static pthread_mutex_t cg_m;
static volatile int cg_flags;
static int cg_done1, cg_done2;

static void *
cg_waiter1(void *a)
{
	(void)a;
	pthread_mutex_lock(&cg_m);
	cg_flags |= 1;
	pthread_cond_wait(&cg_c, &cg_m);
	cg_done1 = 1;
	pthread_mutex_unlock(&cg_m);
	return NULL;
}

static void *
cg_waiter2(void *a)
{
	(void)a;
	pthread_mutex_lock(&cg_m);
	cg_flags |= 2;
	pthread_cond_wait(&cg_c, &cg_m);
	cg_done2 = 1;
	pthread_mutex_unlock(&cg_m);
	return NULL;
}

static void
cond_edge_case(void)
{
	pthread_cond_t c;
	pthread_condattr_t a;
	pthread_t t, t1, t2;

	PI("cq.attr_init.rc", pthread_condattr_init(&a));
	PI("cq.attr_pshared.rc", pthread_condattr_setpshared(&a, 1));
	int ps = -1;
	PI("cq.attr_pshared_get.rc", pthread_condattr_getpshared(&a, &ps));
	PI("cq.attr_pshared_get", ps);
	PI("cq.attr_pshared_invalid.rc", pthread_condattr_setpshared(&a, 2));
	PI("cq.init.rc", pthread_cond_init(&c, &a));
	PI("cq.mutex_init.rc", pthread_mutex_init(&cq_m, NULL));
	cq_ready = 0;
	PI("cq.waiter.create.rc", pthread_create(&t, NULL, cq_waiter, NULL));
	PI("cq.reach_ready", wait_flag(&cq_ready, 1));
	PI("cq.lock.rc", pthread_mutex_lock(&cq_m));
	cq_destroy_waiter = pthread_cond_destroy(&c);
	PI("cq.destroy_waiter", cq_destroy_waiter);
	PI("cq.broadcast.rc", pthread_cond_broadcast(&c));
	PI("cq.unlock.rc", pthread_mutex_unlock(&cq_m));
	PI("cq.join.rc", pthread_join(t, NULL));
	PI("cq.destroy_after.rc", pthread_cond_destroy(&c));

	cg_flags = 0;
	cg_done1 = cg_done2 = 0;
	PI("cg.cond_init.rc", pthread_cond_init(&cg_c, NULL));
	PI("cg.mutex_init.rc", pthread_mutex_init(&cg_m, NULL));
	PI("cg.create1.rc", pthread_create(&t1, NULL, cg_waiter1, NULL));
	PI("cg.create2.rc", pthread_create(&t2, NULL, cg_waiter2, NULL));
	int got = 0;
	for (int i = 0; i < 200000; i++) {
		pthread_mutex_lock(&cg_m);
		if (cg_flags == 3) {
			got = 1;
			break;
		}
		pthread_mutex_unlock(&cg_m);
		sched_yield();
	}
	PI("cg.both_waiting", got);
	PI("cg.signal_thread.rc", pthread_cond_signal_thread_np(&cg_c, t1));
	PI("cg.unlock.rc", pthread_mutex_unlock(&cg_m));
	PI("cg.join1.rc", pthread_join(t1, NULL));
	PI("cg.done1", cg_done1);
	PI("cg.done2_before_broadcast", cg_done2);
	PI("cg.broadcast.rc", pthread_cond_broadcast(&cg_c));
	PI("cg.join2.rc", pthread_join(t2, NULL));
	PI("cg.done2", cg_done2);
	PI("cg.cond_destroy.rc", pthread_cond_destroy(&cg_c));
	PI("cg.mutex_destroy.rc", pthread_mutex_destroy(&cg_m));
}

/* ---- naming, kill, sigmask -------------------------------------------- */

static void
name_case(void)
{
	char buf[128];
	char longname[80];
	pthread_t self = pthread_self();

	memset(longname, 'n', sizeof longname);
	longname[63] = 0;
	memset(buf, 0, sizeof buf);
	PI("nm63.set.rc", pthread_setname_np(longname));
	PI("nm63.get.rc", pthread_getname_np(self, buf, sizeof buf));
	PI("nm63.len", strlen(buf));
	PI("nm63.eq", strcmp(buf, longname) == 0);
	longname[63] = 'n';
	longname[64] = 0;
	PI("nm64.set.rc", pthread_setname_np(longname));
	PI("nm64.get.rc", pthread_getname_np(self, buf, sizeof buf));
	PI("nm64.len", strlen(buf));
	PI("nm.tiny.rc", pthread_getname_np(self, buf, 1));
	PI("nm.tiny.buf0", buf[0]);
}

static void
name_null_set_case(void)
{
	errno = 0;
	PI("nmn.set_null.rc", pthread_setname_np(NULL));
	PI("nmn.set_null.errno", errno);
}

static void
name_null_get_case(void)
{
	errno = 0;
	PI("nmg.get_null.rc", pthread_getname_np(pthread_self(), NULL, 10));
	PI("nmg.get_null.errno", errno);
}

static void
kill_mask_case(void)
{
	sigset_t set, pend;
	int sig = 0;

	errno = 0;
	PI("kb.kill_bad_sig.rc", pthread_kill(pthread_self(), 999));
	PI("kb.kill_bad_sig.errno", errno);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	PI("kb.mask_block.rc", pthread_sigmask(SIG_BLOCK, &set, NULL));
	PI("kb.kill_usr1.rc", pthread_kill(pthread_self(), SIGUSR1));
	PI("kb.pending.rc", sigpending(&pend));
	PI("kb.pending.usr1", sigismember(&pend, SIGUSR1));
	PI("kb.sigwait.rc", sigwait(&set, &sig));
	PI("kb.sigwait.eq", sig == SIGUSR1);
	PI("kb.pending2.rc", sigpending(&pend));
	PI("kb.pending2.usr1", sigismember(&pend, SIGUSR1));
	PI("kb.mask_unblock.rc", pthread_sigmask(SIG_UNBLOCK, &set, NULL));
}

/* ---- attr edges ------------------------------------------------------- */

static void
attr_edge_case(void)
{
	pthread_attr_t a;
	int v = -1;
	struct sched_param sp;

	memset(&sp, 0, sizeof sp);
	PI("at.init.rc", pthread_attr_init(&a));
	PI("at.detach_get.rc", pthread_attr_getdetachstate(&a, &v));
	PI("at.detach_get", v);
	PI("at.detach_set.rc", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED));
	PI("at.detach_get2.rc", pthread_attr_getdetachstate(&a, &v));
	PI("at.detach_get2", v);
	PI("at.scope_get.rc", pthread_attr_getscope(&a, &v));
	PI("at.scope_get", v);
	PI("at.scope_process.rc", pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS));
	PI("at.inherit_set.rc", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("at.inherit_get.rc", pthread_attr_getinheritsched(&a, &v));
	PI("at.inherit_get", v);
	PI("at.attr_destroy.rc", pthread_attr_destroy(&a));
}

/* ---- symbol presence (gap pinning) ------------------------------------ */

static void
symbol_gap_case(void)
{
	PI("dg.sem_timedwait", dlsym(RTLD_DEFAULT, "sem_timedwait") != NULL);
	PI("dg.pthread_mutex_timedlock",
	    dlsym(RTLD_DEFAULT, "pthread_mutex_timedlock") != NULL);
	PI("dg.pthread_rwlock_timedrdlock",
	    dlsym(RTLD_DEFAULT, "pthread_rwlock_timedrdlock") != NULL);
	PI("dg.pthread_rwlock_timedwrlock",
	    dlsym(RTLD_DEFAULT, "pthread_rwlock_timedwrlock") != NULL);
	PI("dg.pthread_chdir_np", dlsym(RTLD_DEFAULT, "pthread_chdir_np") != NULL);
	PI("dg.pthread_set_qos_class_self_np",
	    dlsym(RTLD_DEFAULT, "pthread_set_qos_class_self_np") != NULL);
	PI("dg.pthread_gettid_np", dlsym(RTLD_DEFAULT, "pthread_gettid_np") != NULL);
}

static void
run_all(void)
{
	run("misc_self", misc_self_case);
	run("once_mt", once_mt_case);
	run("cleanup_normal", cleanup_normal_case);
	run("cleanup_exit", cleanup_exit_case);
	run("cleanup_main_exit", cleanup_main_exit_case);
	run("cleanup_cancel", cleanup_cancel_case);
	run("cancel_pending", cancel_pending_case);
	run("cancel_self", cancel_self_case);
	run("cancel_cond", cancel_cond_case);
	run("cancel_nanosleep", cancel_nanosleep_case);
	run("cancel_read", cancel_read_case);
	run("cancel_write", cancel_write_case);
	run("cancel_join", cancel_join_case);
	run("sched_param", sched_param_case);
	run("affinity", affinity_case);
	run("qos_override", qos_override_case);
	run("sem", sem_case);
	run("fork_thread", fork_thread_case);
	run("fork_mutex", fork_mutex_case);
	run("fork_exec", fork_exec_case);
	run("fork_create", fork_create_case);
	run("stack_guard", stack_guard_case);
	run("keys", keys_case);
	run("mutex_edge", mutex_edge_case);
	run("mutex_pshared", mutex_pshared_case);
	run("rwlock_edge", rwlock_edge_case);
	run("cond_edge", cond_edge_case);
	run("name", name_case);
	run("name_null_set", name_null_set_case);
	run("name_null_get", name_null_get_case);
	run("kill_mask", kill_mask_case);
	run("attr_edge", attr_edge_case);
	run("symbol_gap", symbol_gap_case);
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C264-SURVEY golden=missing %s", golden_path);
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
	P("C264-SURVEY lines=%d diffs=%d", n, diffs);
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

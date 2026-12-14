// SPDX-License-Identifier: MPL-2.0
// C59: libsystem_pthread differential probe. Same source host+guest; output compared per line vs tools/tests/C59-probe.host.txt (macOS arm64).
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/qos.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern int pthread_chdir_np(const char *);
extern int pthread_fchdir_np(int);
extern int pthread_jit_write_with_callback_np(int (*)(void *), void *);
extern int pthread_cond_timedwait_relative_np(pthread_cond_t *,
    pthread_mutex_t *, const struct timespec *);

static const char *const export_names[] = {
"____chkstk_darwin",
"___is_threaded",
"___pthread_init",
"___pthread_late_init",
"___pthread_workqueue_setkill",
"___unix_conforming",
"__pthread_atfork_child",
"__pthread_atfork_child_handlers",
"__pthread_atfork_parent",
"__pthread_atfork_parent_handlers",
"__pthread_atfork_prepare",
"__pthread_atfork_prepare_handlers",
"__pthread_clear_qos_tsd",
"__pthread_exit_if_canceled",
"__pthread_fork_child",
"__pthread_fork_child_postinit",
"__pthread_fork_parent",
"__pthread_fork_prepare",
"__pthread_is_threaded",
"__pthread_mutex_enable_legacy_mode",
"__pthread_override_qos_class_end_direct",
"__pthread_override_qos_class_start_direct",
"__pthread_qos_class_and_override_decode",
"__pthread_qos_class_and_override_encode",
"__pthread_qos_class_decode",
"__pthread_qos_class_encode",
"__pthread_qos_class_encode_workqueue",
"__pthread_qos_override_end_direct",
"__pthread_qos_override_start_direct",
"__pthread_sched_pri_decode",
"__pthread_sched_pri_encode",
"__pthread_self",
"__pthread_set_properties_self",
"__pthread_set_self",
"__pthread_setspecific_static",
"__pthread_start",
"__pthread_tsd_shared_cache_first",
"__pthread_tsd_shared_cache_last",
"__pthread_workloop_create",
"__pthread_workloop_destroy",
"__pthread_workqueue_add_cooperativethreads",
"__pthread_workqueue_addthreads",
"__pthread_workqueue_allow_send_signals",
"__pthread_workqueue_asynchronous_override_add",
"__pthread_workqueue_asynchronous_override_reset_all_self",
"__pthread_workqueue_asynchronous_override_reset_self",
"__pthread_workqueue_init",
"__pthread_workqueue_init_with_kevent",
"__pthread_workqueue_init_with_workloop",
"__pthread_workqueue_override_reset",
"__pthread_workqueue_override_start_direct",
"__pthread_workqueue_override_start_direct_check_owner",
"__pthread_workqueue_set_event_manager_priority",
"__pthread_workqueue_should_narrow",
"__pthread_workqueue_supported",
"__pthread_wqthread",
"__pthread_yield_to_enqueuer_4dispatch",
"_cthread_yield",
"_posix_spawnattr_get_qos_class_np",
"_posix_spawnattr_set_qos_class_np",
"_pthread_atfork",
"_pthread_attr_destroy",
"_pthread_attr_get_qos_class_np",
"_pthread_attr_getdetachstate",
"_pthread_attr_getguardsize",
"_pthread_attr_getinheritsched",
"_pthread_attr_getschedparam",
"_pthread_attr_getschedpolicy",
"_pthread_attr_getscope",
"_pthread_attr_getstack",
"_pthread_attr_getstackaddr",
"_pthread_attr_getstacksize",
"_pthread_attr_init",
"_pthread_attr_set_qos_class_np",
"_pthread_attr_setcpupercent_np",
"_pthread_attr_setdetachstate",
"_pthread_attr_setguardsize",
"_pthread_attr_setinheritsched",
"_pthread_attr_setschedparam",
"_pthread_attr_setschedpolicy",
"_pthread_attr_setscope",
"_pthread_attr_setstack",
"_pthread_attr_setstackaddr",
"_pthread_attr_setstacksize",
"_pthread_attr_setworkinterval_np",
"_pthread_cancel",
"_pthread_chdir_np",
"_pthread_cond_broadcast",
"_pthread_cond_destroy",
"_pthread_cond_init",
"_pthread_cond_signal",
"_pthread_cond_signal_thread_np",
"_pthread_cond_timedwait",
"_pthread_cond_timedwait$NOCANCEL",
"_pthread_cond_timedwait_relative_np",
"_pthread_cond_wait",
"_pthread_cond_wait$NOCANCEL",
"_pthread_condattr_destroy",
"_pthread_condattr_getpshared",
"_pthread_condattr_init",
"_pthread_condattr_setpshared",
"_pthread_cpu_number_np",
"_pthread_create",
"_pthread_create_from_mach_thread",
"_pthread_create_suspended_np",
"_pthread_create_with_workgroup_np",
"_pthread_current_stack_contains_np",
"_pthread_dependency_fulfill_np",
"_pthread_dependency_init_np",
"_pthread_dependency_wait_np",
"_pthread_detach",
"_pthread_equal",
"_pthread_exit",
"_pthread_fchdir_np",
"_pthread_from_mach_thread_np",
"_pthread_get_qos_class_np",
"_pthread_get_stackaddr_np",
"_pthread_get_stacksize_np",
"_pthread_getconcurrency",
"_pthread_getname_np",
"_pthread_getschedparam",
"_pthread_getspecific",
"_pthread_install_workgroup_functions_np",
"_pthread_introspection_getspecific_np",
"_pthread_introspection_hook_install",
"_pthread_introspection_setspecific_np",
"_pthread_is_threaded_np",
"_pthread_jit_write_freeze_callbacks_np",
"_pthread_jit_write_protect_np",
"_pthread_jit_write_protect_supported_np",
"_pthread_jit_write_with_callback_np",
"_pthread_join",
"_pthread_join$NOCANCEL",
"_pthread_key_create",
"_pthread_key_delete",
"_pthread_key_init_np",
"_pthread_kill",
"_pthread_layout_offsets",
"_pthread_mach_thread_np",
"_pthread_main_np",
"_pthread_main_thread_np",
"_pthread_mutex_destroy",
"_pthread_mutex_getprioceiling",
"_pthread_mutex_init",
"_pthread_mutex_lock",
"_pthread_mutex_setprioceiling",
"_pthread_mutex_trylock",
"_pthread_mutex_unlock",
"_pthread_mutexattr_destroy",
"_pthread_mutexattr_getpolicy_np",
"_pthread_mutexattr_getprioceiling",
"_pthread_mutexattr_getprotocol",
"_pthread_mutexattr_getpshared",
"_pthread_mutexattr_gettype",
"_pthread_mutexattr_init",
"_pthread_mutexattr_setpolicy_np",
"_pthread_mutexattr_setprioceiling",
"_pthread_mutexattr_setprotocol",
"_pthread_mutexattr_setpshared",
"_pthread_mutexattr_settype",
"_pthread_once",
"_pthread_override_qos_class_end_np",
"_pthread_override_qos_class_start_np",
"_pthread_prefer_alternate_amx_self",
"_pthread_prefer_alternate_cluster_self",
"_pthread_qos_max_parallelism",
"_pthread_rwlock_destroy",
"_pthread_rwlock_init",
"_pthread_rwlock_rdlock",
"_pthread_rwlock_tryrdlock",
"_pthread_rwlock_trywrlock",
"_pthread_rwlock_unlock",
"_pthread_rwlock_wrlock",
"_pthread_rwlockattr_destroy",
"_pthread_rwlockattr_getpshared",
"_pthread_rwlockattr_init",
"_pthread_rwlockattr_setpshared",
"_pthread_self",
"_pthread_self_is_exiting_np",
"_pthread_set_fixedpriority_self",
"_pthread_set_qos_class_np",
"_pthread_set_qos_class_self_np",
"_pthread_set_timeshare_self",
"_pthread_setcancelstate",
"_pthread_setcanceltype",
"_pthread_setconcurrency",
"_pthread_setname_np",
"_pthread_setschedparam",
"_pthread_setspecific",
"_pthread_sigmask",
"_pthread_stack_frame_decode_np",
"_pthread_testcancel",
"_pthread_threadid_np",
"_pthread_time_constraint_max_parallelism",
"_pthread_workqueue_addthreads_np",
"_pthread_workqueue_setdispatch_np",
"_pthread_workqueue_setdispatchoffset_np",
"_pthread_workqueue_setup",
"_pthread_yield_np",
"_qos_class_main",
"_qos_class_self",
"_sched_get_priority_max",
"_sched_get_priority_min",
"_sched_yield",
"_sigwait",
"_sigwait$NOCANCEL",
"_start_wqthread",
"_thread_chkstk_darwin",
"_thread_start"
};

static void
check_exports(void)
{
	int missing = 0;
	void *h = dlopen("/usr/lib/system/libsystem_pthread.dylib", RTLD_NOW);
	printf("[exports]\n");
	for (size_t i = 0; i < sizeof(export_names) / sizeof(export_names[0]); i++) {
		const char *n = export_names[i];
		/* tbd names are Mach-O names: strip one leading underscore for dlsym. */
		const char *c = (n[0] == '_') ? n + 1 : n;
		/* Host exports jit_write_with_callback in its trie but dlsym
		 * returns NULL for it on macOS 26 (verified); count it present
		 * only when the direct reference below binds. */
		if (strcmp(n, "_pthread_jit_write_with_callback_np") == 0) {
			continue;
		}
		if (dlsym(h ? h : RTLD_DEFAULT, c) == NULL) {
			printf("  missing %s\n", n);
			missing++;
		}
	}
	printf("  total=%zu missing=%d jit_ref=%d\n",
	    sizeof(export_names) / sizeof(export_names[0]), missing,
	    pthread_jit_write_with_callback_np != NULL);
}

/* Fork-isolated risky calls: child encodes result in exit code. */
static int
child_case(int which)
{
	int rc = 250;
	if (which == 0) {
		pthread_mutexattr_t a; int v = -77;
		pthread_mutexattr_init(&a);
		rc = pthread_mutexattr_gettype(&a, NULL);
		(void)v;
	} else if (which == 1) {
		pthread_attr_t a; pthread_attr_init(&a);
		rc = pthread_attr_getschedpolicy(&a, NULL);
	} else if (which == 2) {
		rc = pthread_getname_np(pthread_self(), NULL, 16);
	} else if (which == 3) {
		pthread_mutex_t m; pthread_mutex_init(&m, NULL);
		rc = pthread_mutex_getprioceiling(&m, NULL);
	} else if (which == 4) {
		rc = pthread_setspecific(9999, (void *)(uintptr_t)1);
	} else if (which == 5) {
		/* In-range uncreated key: defined zero slot on host and guest.
		 * Out-of-range keys are UB in both (host reads garbage too). */
		rc = pthread_getspecific(511) != NULL;
	} else if (which == 6) {
		rc = pthread_setname_np(NULL);
	} else if (which == 7) {
		char buf[64];
		rc = pthread_getname_np((pthread_t)1, buf, sizeof(buf));
	} else if (which == 8) {
		rc = pthread_chdir_np(NULL);
	} else if (which == 9) {
		pthread_attr_t a; pthread_attr_init(&a);
		rc = pthread_attr_getstacksize(&a, NULL);
	} else if (which == 10) {
		int pol = -1; struct sched_param par; memset(&par, 0, sizeof(par));
		rc = pthread_getschedparam((pthread_t)1, &pol, &par);
	} else if (which == 11) {
		rc = pthread_set_qos_class_self_np(0x99, 0);
	} else if (which == 12) {
		rc = pthread_mutex_lock(NULL);
	} else if (which == 13) {
		pthread_condattr_t a; pthread_condattr_init(&a);
		rc = pthread_condattr_getpshared(&a, NULL);
	} else if (which == 14) {
		rc = pthread_get_qos_class_np(pthread_self(), NULL, NULL);
	} else if (which == 15) {
		pthread_mutex_t m; pthread_mutex_init(&m, NULL);
		rc = pthread_mutex_lock(&m);
		if (rc == 0) rc = pthread_mutex_unlock(&m);
	} else if (which == 16) {
		rc = pthread_setschedparam(pthread_self(), SCHED_OTHER, NULL);
	} else if (which == 17) {
		struct sched_param sp; memset(&sp, 0, sizeof(sp));
		rc = pthread_setschedparam(pthread_self(), 999, &sp);
	} else if (which == 18) {
		struct sched_param sp; memset(&sp, 0, sizeof(sp));
		sp.sched_priority = 9999;
		rc = pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
	}
	if (rc < 0) rc = 251;
	return rc & 0xff;
}

static void
run_child(const char *tag, int which)
{
	pid_t pid = fork();
	if (pid == 0) {
		int fd = open("/dev/null", O_WRONLY);
		if (fd >= 0) { dup2(fd, 2); }
		_exit(child_case(which));
	}
	int st = 0;
	pid_t w = waitpid(pid, &st, 0);
	(void)w;
	if (WIFEXITED(st) && WEXITSTATUS(st) > 128 && WEXITSTATUS(st) <= 192)
		/* Guest wait status encodes signal deaths as 128+sig exit codes. */
		printf("  %s=sig:%d\n", tag, WEXITSTATUS(st) - 128);
	else if (WIFEXITED(st))
		printf("  %s=exit:%d\n", tag, WEXITSTATUS(st));
	else if (WIFSIGNALED(st))
		printf("  %s=sig:%d\n", tag, WTERMSIG(st));
	else
		printf("  %s=other:%d\n", tag, st);
}

/* Handshake globals */
static pthread_mutex_t hs_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t hs_cv = PTHREAD_COND_INITIALIZER;
static int hs_stage;
static int hs_rc[8];
static char hs_name[64];
static pthread_t hs_thread;

static void *
name_thread(void *arg)
{
	(void)arg;
	hs_rc[0] = pthread_setname_np("c59worker");
	pthread_mutex_lock(&hs_mu);
	hs_stage = 1;
	pthread_cond_broadcast(&hs_cv);
	while (hs_stage < 2)
		pthread_cond_wait(&hs_cv, &hs_mu);
	pthread_mutex_unlock(&hs_mu);
	pthread_exit((void *)(uintptr_t)42);
	return NULL;
}

static char pre_cwd[256];
static int cwd_rc[8];
static char cwd_in[256];

static void *
cwd_thread(void *arg)
{
	(void)arg;
	cwd_rc[0] = pthread_chdir_np("/tmp");
	cwd_rc[1] = getcwd(cwd_in, sizeof(cwd_in)) != NULL &&
	    strcmp(cwd_in, "/tmp") == 0;
	cwd_rc[2] = pthread_fchdir_np(-1);
	char now[256];
	cwd_rc[3] = getcwd(now, sizeof(now)) != NULL &&
	    strcmp(now, pre_cwd) == 0;
	cwd_rc[4] = pthread_chdir_np("/nonexistent-c59-dir");
	cwd_rc[5] = pthread_fchdir_np(9999);
	return NULL;
}

static int cancel_rc[4];
static pthread_mutex_t cx_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cx_cv = PTHREAD_COND_INITIALIZER;

static void *
cancel_thread(void *arg)
{
	(void)arg;
	int old = -1;
	cancel_rc[0] = pthread_setcancelstate(999, &old);
	cancel_rc[1] = pthread_setcanceltype(999, &old);
	cancel_rc[2] = pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
	cancel_rc[3] = old;
	(void)pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old);
	pthread_mutex_lock(&cx_mu);
	pthread_cond_wait(&cx_cv, &cx_mu);
	pthread_mutex_unlock(&cx_mu);
	return NULL;
}

static void *
exit_thread(void *arg)
{
	(void)arg;
	pthread_exit((void *)(uintptr_t)77);
	return NULL;
}

static size_t stack_got;
static int stack_local_ok;

static void *
stack_thread(void *arg)
{
	(void)arg;
	volatile char buf[1024];
	buf[0] = 1; buf[sizeof(buf) - 1] = 2;
	stack_local_ok = buf[0] == 1 && buf[sizeof(buf) - 1] == 2;
	stack_got = pthread_get_stacksize_np(pthread_self());
	return NULL;
}

static pthread_key_t tsd_keys[3];
static int destr_log[16];
static int destr_n;

static void
tsd_destr(void *v)
{
	if (destr_n < 16)
		destr_log[destr_n++] = (int)(uintptr_t)v;
}

static void *
tsd_thread(void *arg)
{
	(void)arg;
	for (int i = 0; i < 3; i++)
		pthread_setspecific(tsd_keys[i], (void *)(uintptr_t)(i + 1));
	return NULL;
}

static pthread_once_t once_ctl = PTHREAD_ONCE_INIT;
static volatile int once_n;

static void
once_fn(void)
{
	once_n++;
}

static void *
once_thread(void *arg)
{
	(void)arg;
	pthread_once(&once_ctl, once_fn);
	return NULL;
}

#define P(tag, ...) printf("  " tag "\n", ##__VA_ARGS__)

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	check_exports();

	printf("[nulls]\n");
	run_child("mutexattr_gettype_NULL", 0);
	run_child("attr_getschedpolicy_NULL", 1);
	run_child("getname_NULLbuf", 2);
	run_child("mutex_getprioceiling_NULL", 3);
	run_child("setspecific_9999", 4);
	run_child("getspecific_511_nonnull", 5);
	run_child("setname_NULL", 6);
	run_child("getname_badthread", 7);
	run_child("chdir_NULL", 8);
	run_child("attr_getstacksize_NULL", 9);
	run_child("getschedparam_badthread", 10);
	run_child("set_qos_badqc", 11);
	run_child("mutex_lock_NULL", 12);
	run_child("condattr_getpshared_NULL", 13);
	run_child("get_qos_NULLs", 14);
	run_child("mutex_lock_unlock", 15);

	printf("[name]\n");
	{
		char buf[128];
		memset(buf, 0, sizeof(buf));
		int rc = pthread_getname_np(pthread_self(), buf, sizeof(buf));
		printf("  default rc=%d len=%zu eq_prog=%d\n", rc, strlen(buf),
		    (int)(strstr(buf, "C59") != NULL));
		rc = pthread_setname_np("c59main");
		memset(buf, 0, sizeof(buf));
		int rc2 = pthread_getname_np(pthread_self(), buf, sizeof(buf));
		printf("  set_main rc=%d get rc=%d name=%s\n", rc, rc2, buf);
		char small[8];
		memset(small, 'X', sizeof(small));
		int rc3 = pthread_getname_np(pthread_self(), small, 4);
		printf("  get_len4 rc=%d str=%s\n", rc3, small);
		char one[4];
		one[0] = 'X'; one[1] = 'Y'; one[2] = 0; one[3] = 0;
		int rc4 = pthread_getname_np(pthread_self(), one, 1);
		printf("  get_len1 rc=%d first=%d\n", rc4, (int)one[0]);
		char zero[4] = { 'Z', 0, 0, 0 };
		int rc5 = pthread_getname_np(pthread_self(), zero, 0);
		printf("  get_len0 rc=%d kept=%d\n", rc5, zero[0] == 'Z');
		char longname[101];
		memset(longname, 'a', 100); longname[100] = 0;
		int rc6 = pthread_setname_np(longname);
		char big[256];
		memset(big, 0, sizeof(big));
		int rc7 = pthread_getname_np(pthread_self(), big, sizeof(big));
		int all_a = 1;
		for (size_t i = 0; big[i]; i++) if (big[i] != 'a') all_a = 0;
		printf("  set_long rc=%d get rc=%d len=%zu all_a=%d\n", rc6, rc7,
		    strlen(big), all_a);
		pthread_setname_np("c59main");
		/* other thread while alive */
		hs_stage = 0;
		pthread_create(&hs_thread, NULL, name_thread, NULL);
		pthread_mutex_lock(&hs_mu);
		while (hs_stage < 1)
			pthread_cond_wait(&hs_cv, &hs_mu);
		pthread_mutex_unlock(&hs_mu);
		char wb[64];
		memset(wb, 0, sizeof(wb));
		int rc8 = pthread_getname_np(hs_thread, wb, sizeof(wb));
		strncpy(hs_name, wb, sizeof(hs_name) - 1);
		pthread_mutex_lock(&hs_mu);
		hs_stage = 2;
		pthread_cond_broadcast(&hs_cv);
		pthread_mutex_unlock(&hs_mu);
		void *ret = NULL;
		int rc9 = pthread_join(hs_thread, &ret);
		printf("  worker set=%d get rc=%d name=%s join=%d val=%llu\n",
		    hs_rc[0], rc8, hs_name, rc9, (unsigned long long)(uintptr_t)ret);
	}

	printf("[concurrency]\n");
	{
		int init = pthread_getconcurrency();
		int a = pthread_setconcurrency(3);
		int b = pthread_getconcurrency();
		int c = pthread_setconcurrency(0);
		int d = pthread_getconcurrency();
		int e = pthread_setconcurrency(-1);
		int f = pthread_getconcurrency();
		int g = pthread_setconcurrency(100000);
		int h = pthread_getconcurrency();
		pthread_setconcurrency(init);
		printf("  init=%d set3=%d get=%d set0=%d get=%d setneg=%d get=%d setbig=%d get=%d\n",
		    init, a, b, c, d, e, f, g, h);
	}

	printf("[sched]\n");
	{
		printf("  pri_max other=%d fifo=%d rr=%d bad=%d\n",
		    sched_get_priority_max(SCHED_OTHER),
		    sched_get_priority_max(SCHED_FIFO),
		    sched_get_priority_max(SCHED_RR),
		    sched_get_priority_max(999));
		printf("  pri_min other=%d fifo=%d rr=%d bad=%d\n",
		    sched_get_priority_min(SCHED_OTHER),
		    sched_get_priority_min(SCHED_FIFO),
		    sched_get_priority_min(SCHED_RR),
		    sched_get_priority_min(999));
		int pol = -1; struct sched_param par; memset(&par, 0, sizeof(par));
		int rc = pthread_getschedparam(pthread_self(), &pol, &par);
		printf("  getself rc=%d pol=%d prio=%d\n", rc, pol, par.sched_priority);
		printf("  getself_nulls rc=%d\n", pthread_getschedparam(pthread_self(), NULL, NULL));
		struct sched_param sp; memset(&sp, 0, sizeof(sp)); sp.sched_priority = 0;
		int rc2 = pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
		pol = -1; memset(&par, 0, sizeof(par));
		int rc3 = pthread_getschedparam(pthread_self(), &pol, &par);
		printf("  set_other0 rc=%d get rc=%d pol=%d prio=%d\n", rc2, rc3, pol,
		    par.sched_priority);
		pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
		run_child("set_badpol", 17);
		run_child("set_nullparam", 16);
		run_child("set_bigprio", 18);
	}

	printf("[attr_sched]\n");
	{
		pthread_attr_t a;
		memset(&a, 0, sizeof(a));
		int bad = pthread_attr_getschedpolicy(&a, &(int){ 0 });
		printf("  badattr_getpol=%d\n", bad);
		pthread_attr_init(&a);
		struct sched_param par; memset(&par, 0, sizeof(par)); par.sched_priority = -55;
		int pol = -1;
		int rc1 = pthread_attr_getschedpolicy(&a, &pol);
		int rc2 = pthread_attr_getschedparam(&a, &par);
		printf("  default getpol rc=%d pol=%d getpar rc=%d prio=%d\n", rc1, pol, rc2,
		    par.sched_priority);
		struct sched_param sp; memset(&sp, 0, sizeof(sp)); sp.sched_priority = 17;
		int rc3 = pthread_attr_setschedparam(&a, &sp);
		memset(&par, 0, sizeof(par));
		int rc4 = pthread_attr_getschedparam(&a, &par);
		printf("  setpar17 rc=%d get rc=%d prio=%d\n", rc3, rc4, par.sched_priority);
		int rc5 = pthread_attr_setschedpolicy(&a, SCHED_FIFO);
		int rc6 = pthread_attr_getschedpolicy(&a, &pol); int pol5 = pol;
		int rc7 = pthread_attr_setschedpolicy(&a, 999);
		int rc8 = pthread_attr_setschedpolicy(&a, SCHED_OTHER);
		int rc9 = pthread_attr_getschedpolicy(&a, &pol); int pol8 = pol;
		int rc10 = pthread_attr_setschedpolicy(&a, SCHED_RR);
		int rc11 = pthread_attr_getschedpolicy(&a, &pol); int pol10 = pol;
		struct sched_param apar; memset(&apar, 0, sizeof(apar));
		int rc12 = pthread_attr_getschedparam(&a, &apar);
		printf("  setfifo=%d get=%d pol=%d setbad=%d setother=%d get=%d pol=%d setrr=%d get=%d pol=%d getpar=%d prio=%d\n",
		    rc5, rc6, pol5, rc7, rc8, rc9, pol8, rc10, rc11, pol10, rc12,
		    apar.sched_priority);
		int inh = -1, scope = -1, det = -1;
		int r1 = pthread_attr_getinheritsched(&a, &inh);
		int r2 = pthread_attr_getscope(&a, &scope);
		int r3 = pthread_attr_getdetachstate(&a, &det);
		int r4 = pthread_attr_setinheritsched(&a, 999);
		int r5 = pthread_attr_setscope(&a, 999);
		int r6 = pthread_attr_setscope(&a, PTHREAD_SCOPE_PROCESS);
		printf("  inh rc=%d v=%d scope rc=%d v=%d det rc=%d v=%d setinhbad=%d setscopebad=%d setscopeproc=%d\n",
		    r1, inh, r2, scope, r3, det, r4, r5, r6);
		pthread_attr_destroy(&a);
		pthread_attr_t b; pthread_attr_init(&b);
		int bp1 = pthread_attr_setschedpolicy(&b, SCHED_FIFO);
		int bp2 = pthread_attr_getschedpolicy(&b, &pol); int bpol1 = pol;
		struct sched_param bpar; memset(&bpar, 0, sizeof(bpar));
		int bp3 = pthread_attr_getschedparam(&b, &bpar); int bprio3 = bpar.sched_priority;
		int bp4 = pthread_attr_setschedparam(&b, &sp);
		int bp5 = pthread_attr_getschedpolicy(&b, &pol); int bpol5 = pol;
		memset(&bpar, 0, sizeof(bpar));
		int bp6 = pthread_attr_getschedparam(&b, &bpar);
		printf("  fresh setfifo=%d getpol=%d pol=%d getpar=%d prio=%d setpar=%d getpol2=%d pol=%d getpar2=%d prio=%d\n",
		    bp1, bp2, bpol1, bp3, bprio3, bp4, bp5, bpol5, bp6,
		    bpar.sched_priority);
		pthread_attr_destroy(&b);
	}

	printf("[attr_stack]\n");
	{
		pthread_attr_t a; pthread_attr_init(&a);
		size_t sz = 0, guard = 0; void *addr = NULL;
		int r1 = pthread_attr_getstacksize(&a, &sz);
		int r2 = pthread_attr_getguardsize(&a, &guard);
		int r3 = pthread_attr_getstackaddr(&a, &addr);
		printf("  default getsz rc=%d sz=%zu getguard rc=%d guard=%zu getaddr rc=%d nonnull=%d\n",
		    r1, sz, r2, guard, r3, addr != NULL);
		int s0 = pthread_attr_setstacksize(&a, 0);
		int s1 = pthread_attr_setstacksize(&a, 4096);
		int s2 = pthread_attr_setstacksize(&a, 1 << 20);
		size_t sz2 = 0;
		int g2 = pthread_attr_getstacksize(&a, &sz2);
		int sg0 = pthread_attr_setguardsize(&a, 0);
		int sg1 = pthread_attr_setguardsize(&a, 4096);
		size_t gu2 = 0;
		int gg = pthread_attr_getguardsize(&a, &gu2);
		printf("  setsz 0=%d 4096=%d 1m=%d get=%d sz=%zu setguard0=%d 4096=%d get=%d guard=%zu\n",
		    s0, s1, s2, g2, sz2, sg0, sg1, gg, gu2);
		pthread_attr_destroy(&a);
		size_t main_np = pthread_get_stacksize_np(pthread_self());
		struct rlimit rl;
		int grc = getrlimit(RLIMIT_STACK, &rl);
		printf("  main_stacksize_np=%zu rlim_cur=%llu eq=%d\n", main_np,
		    (unsigned long long)rl.rlim_cur,
		    (int)(grc == 0 && (size_t)rl.rlim_cur == main_np));
		pthread_attr_t sa; pthread_attr_init(&sa);
		pthread_attr_setstacksize(&sa, 256 * 1024);
		pthread_t th;
		int cr = pthread_create(&th, &sa, stack_thread, NULL);
		void *ret = NULL;
		int jr = cr == 0 ? pthread_join(th, &ret) : -1;
		pthread_attr_destroy(&sa);
		printf("  thread256k create=%d join=%d local_ok=%d stacksize_np=%zu\n",
		    cr, jr, stack_local_ok, stack_got);
	}

	printf("[qos]\n");
	{
		printf("  self_main self=%#x main=%#x\n", qos_class_self(), qos_class_main());
		unsigned qc = 0xdead; int rp = 777;
		int rc = pthread_get_qos_class_np(pthread_self(), &qc, &rp);
		printf("  get_self rc=%d qc=%#x rp=%d\n", rc, qc, rp);
		pthread_override_t ov = pthread_override_qos_class_start_np(
		    pthread_self(), QOS_CLASS_USER_INTERACTIVE, 0);
		int during = ov != NULL ? (int)qos_class_self() : -1;
		int erc = ov != NULL ? pthread_override_qos_class_end_np(ov) : -99;
		printf("  override nonnull=%d during=%#x end=%d\n", ov != NULL,
		    (unsigned)during, erc);
		pthread_override_t badov = pthread_override_qos_class_start_np(
		    pthread_self(), 0x99, 0);
		printf("  override_badqc nonnull=%d\n", badov != NULL);
		int s1 = pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
		unsigned qc2 = 0; int rp2 = 0;
		int g2 = pthread_get_qos_class_np(pthread_self(), &qc2, &rp2);
		int s2 = pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 1);
		int s3 = pthread_set_qos_class_self_np(QOS_CLASS_DEFAULT, 0);
		unsigned qc3 = 0; int rp3 = 0;
		int g3 = pthread_get_qos_class_np(pthread_self(), &qc3, &rp3);
		printf("  set_utility rc=%d get=%d qc=%#x rp=%d set_relpri1=%d set_default=%d get=%d qc=%#x rp=%d self=%#x\n",
		    s1, g2, qc2, rp2, s2, s3, g3, qc3, rp3, qos_class_self());
		/* attr qos */
		pthread_attr_t a; pthread_attr_init(&a);
		unsigned aqc = 77; int arp = 77;
		int ar1 = pthread_attr_get_qos_class_np(&a, &aqc, &arp);
		int as1 = pthread_attr_set_qos_class_np(&a, QOS_CLASS_BACKGROUND, -3);
		unsigned aqc2 = 77; int arp2 = 77;
		int ar2 = pthread_attr_get_qos_class_np(&a, &aqc2, &arp2);
		int as2 = pthread_attr_set_qos_class_np(&a, QOS_CLASS_BACKGROUND, 5);
		unsigned aqc3 = 77; int arp3 = 77;
		int ar3 = pthread_attr_get_qos_class_np(&a, &aqc3, &arp3);
		int as3 = pthread_attr_set_qos_class_np(&a, 0x99, 0);
		unsigned aqc4 = 77; int arp4 = 77;
		int ar4 = pthread_attr_get_qos_class_np(&a, &aqc4, &arp4);
		printf("  attr default get=%d qc=%#x rp=%d set_bg-3=%d get=%d qc=%#x rp=%d set_relpri5=%d get=%d qc=%#x rp=%d set_badqc=%d get=%d qc=%#x rp=%d\n",
		    ar1, aqc, arp, as1, ar2, aqc2, arp2, as2, ar3, aqc3, arp3, as3,
		    ar4, aqc4, arp4);
		pthread_attr_destroy(&a);
	}

	printf("[mutexattr]\n");
	{
		pthread_mutexattr_t a; pthread_mutexattr_init(&a);
		int proto = -1, type = -1, psh = -1, ceil = -1, pol = -1;
		int r1 = pthread_mutexattr_getprotocol(&a, &proto);
		int r2 = pthread_mutexattr_gettype(&a, &type);
		int r3 = pthread_mutexattr_getpshared(&a, &psh);
		int r4 = pthread_mutexattr_getprioceiling(&a, &ceil);
		int r5 = pthread_mutexattr_getpolicy_np(&a, &pol);
		printf("  default proto rc=%d v=%d type rc=%d v=%d pshared rc=%d v=%d ceil rc=%d v=%d policy rc=%d v=%d\n",
		    r1, proto, r2, type, r3, psh, r4, ceil, r5, pol);
		int s1 = pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
		int s2 = pthread_mutexattr_setprotocol(&a, 99);
		int g1 = pthread_mutexattr_getprotocol(&a, &proto);
		int s3 = pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK);
		int s4 = pthread_mutexattr_settype(&a, 99);
		int s5 = pthread_mutexattr_settype(&a, PTHREAD_MUTEX_DEFAULT);
		int s6 = pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED);
		int s7 = pthread_mutexattr_setpshared(&a, 99);
		int s8 = pthread_mutexattr_setprioceiling(&a, 1000);
		int s9 = pthread_mutexattr_setprioceiling(&a, -1000);
		int s10 = pthread_mutexattr_setprioceiling(&a, 42);
		int gc = pthread_mutexattr_getprioceiling(&a, &ceil);
		int sp1 = pthread_mutexattr_setpolicy_np(&a, PTHREAD_MUTEX_POLICY_FIRSTFIT_NP);
		int gp = pthread_mutexattr_getpolicy_np(&a, &pol);
		int sp2 = pthread_mutexattr_setpolicy_np(&a, 2);
		int sp3 = pthread_mutexattr_setpolicy_np(&a, 99);
		printf("  setproto=%d bad=%d get=%d v=%d settype_ec=%d bad=%d settype_def=%d setpsh=%d bad=%d setceil1000=%d -1000=%d 42=%d get=%d v=%d setpol_firstfit=%d get=%d v=%d setpol2=%d setpol99=%d\n",
		    s1, s2, g1, proto, s3, s4, s5, s6, s7, s8, s9, s10, gc, ceil, sp1, gp, pol, sp2, sp3);
		pthread_mutexattr_destroy(&a);

		/* mutex prioceiling + errorcheck behavior */
		pthread_mutexattr_t ma; pthread_mutexattr_init(&ma);
		pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
		pthread_mutexattr_setprioceiling(&ma, 33);
		pthread_mutex_t m; pthread_mutex_init(&m, &ma);
		int mc = -1;
		int mr1 = pthread_mutex_getprioceiling(&m, &mc);
		int old = -1;
		int mr2 = pthread_mutex_setprioceiling(&m, 7, &old);
		int mc2 = -1;
		int mr3 = pthread_mutex_getprioceiling(&m, &mc2);
		int mr4 = pthread_mutex_setprioceiling(&m, 5000, &old);
		pthread_mutexattr_destroy(&ma);
		pthread_mutex_t em;
		pthread_mutexattr_t ea; pthread_mutexattr_init(&ea);
		pthread_mutexattr_settype(&ea, PTHREAD_MUTEX_ERRORCHECK);
		pthread_mutex_init(&em, &ea);
		pthread_mutexattr_destroy(&ea);
		int l1 = pthread_mutex_lock(&em);
		int l2 = pthread_mutex_lock(&em);
		int u1 = pthread_mutex_unlock(&em);
		int u2 = pthread_mutex_unlock(&em);
		pthread_mutex_destroy(&em);
		pthread_mutex_destroy(&m);
		printf("  mutex ceil get=%d v=%d set7=%d old=%d get=%d v=%d set5000=%d ec lock=%d relock=%d(%d) unlock=%d unlock2=%d(%d)\n",
		    mr1, mc, mr2, old, mr3, mc2, mr4, l1, l2, EDEADLK, u1, u2, EPERM);
	}

	printf("[cond_rw]\n");
	{
		pthread_condattr_t ca; pthread_condattr_init(&ca);
		int psh = -1;
		int r1 = pthread_condattr_getpshared(&ca, &psh);
		int s1 = pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED);
		int s2 = pthread_condattr_setpshared(&ca, 99);
		printf("  condattr default rc=%d v=%d setsh=%d setbad=%d\n", r1, psh, s1, s2);
		pthread_condattr_destroy(&ca);
		pthread_cond_t c; pthread_cond_init(&c, NULL);
		pthread_mutex_t m; pthread_mutex_init(&m, NULL);
		struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec -= 1;
		pthread_mutex_lock(&m);
		int tw = pthread_cond_timedwait(&c, &m, &ts);
		struct timespec rel = { 0, 1000000 };
		int tr = pthread_cond_timedwait_relative_np(&c, &m, &rel);
		pthread_mutex_unlock(&m);
		printf("  timedwait_past=%d(%d) relative_1ms=%d(%d)\n", tw, ETIMEDOUT,
		    tr, ETIMEDOUT);
		pthread_cond_destroy(&c); pthread_mutex_destroy(&m);
		pthread_rwlock_t rw; pthread_rwlock_init(&rw, NULL);
		int a1 = pthread_rwlock_rdlock(&rw);
		int a2 = pthread_rwlock_tryrdlock(&rw);
		int a3 = pthread_rwlock_trywrlock(&rw);
		int a4 = pthread_rwlock_unlock(&rw);
		(void)pthread_rwlock_unlock(&rw);
		int a5 = pthread_rwlock_wrlock(&rw);
		int a6 = pthread_rwlock_tryrdlock(&rw);
		int a7 = pthread_rwlock_unlock(&rw);
		pthread_rwlock_destroy(&rw);
		printf("  rw rd=%d tryrd=%d trywr_vs_rd=%d(%d) un=%d wr=%d tryrd_vs_wr=%d(%d) un=%d\n",
		    a1, a2, a3, EBUSY, a4, a5, a6, EBUSY, a7);
		pthread_rwlockattr_t ra; pthread_rwlockattr_init(&ra);
		int rp = -1;
		int rr1 = pthread_rwlockattr_getpshared(&ra, &rp);
		int rs1 = pthread_rwlockattr_setpshared(&ra, 99);
		printf("  rwattr default rc=%d v=%d setbad=%d\n", rr1, rp, rs1);
		pthread_rwlockattr_destroy(&ra);
	}

	printf("[cwd]\n");
	{
		if (getcwd(pre_cwd, sizeof(pre_cwd)) == NULL)
			snprintf(pre_cwd, sizeof(pre_cwd), "?");
		pthread_t th;
		int cr = pthread_create(&th, NULL, cwd_thread, NULL);
		void *ret = NULL;
		int jr = cr == 0 ? pthread_join(th, &ret) : -1;
		char now[256];
		int main_same = getcwd(now, sizeof(now)) != NULL &&
		    strcmp(now, pre_cwd) == 0;
		printf("  create=%d join=%d chdir_tmp=%d in_tmp=%d fchdir_clear=%d back=%d chdir_bad=%d(%d) fchdir_badfd=%d(%d) main_unchanged=%d\n",
		    cr, jr, cwd_rc[0], cwd_rc[1], cwd_rc[2], cwd_rc[3], cwd_rc[4],
		    ENOENT, cwd_rc[5], EBADF, main_same);
	}

	printf("[cancel_exit]\n");
	{
		pthread_t th;
		int cr = pthread_create(&th, NULL, cancel_thread, NULL);
		/* give thread a chance to reach wait: join via cancel is a cancellation point itself; cancel immediately is fine */
		int can = cr == 0 ? pthread_cancel(th) : -1;
		void *ret = NULL;
		int jr = cr == 0 ? pthread_join(th, &ret) : -1;
		printf("  create=%d cancel_rcs badstate=%d badtype=%d dis=%d old=%d cancel=%d join=%d canceled=%d\n",
		    cr, cancel_rc[0], cancel_rc[1], cancel_rc[2], cancel_rc[3], can, jr,
		    (int)(ret == PTHREAD_CANCELED));
		pthread_t et;
		int er = pthread_create(&et, NULL, exit_thread, NULL);
		void *eret = NULL;
		int ej = er == 0 ? pthread_join(et, &eret) : -1;
		printf("  exitthread create=%d join=%d val=%llu\n", er, ej,
		    (unsigned long long)(uintptr_t)eret);
		printf("  main_np=%d equal_self=%d equal_bad=%d threadid_rc=%d\n",
		    pthread_main_np(), (int)pthread_equal(pthread_self(), pthread_self()),
		    (int)pthread_equal(pthread_self(), (pthread_t)1),
		    pthread_threadid_np(pthread_self(), NULL));
		uint64_t tid = 0;
		int trc = pthread_threadid_np(pthread_self(), &tid);
		printf("  threadid rc=%d nonzero=%d\n", trc, tid != 0);
	}

	printf("[tsd_once]\n");
	{
		pthread_key_t k;
		int cr = pthread_key_create(&k, tsd_destr);
		void *sentinel = (void *)(uintptr_t)0x12345678;
		int s1 = pthread_setspecific(k, sentinel);
		int eq = pthread_getspecific(k) == sentinel;
		int s2 = pthread_setspecific(k, NULL);
		int isn = pthread_getspecific(k) == NULL;
		int del = pthread_key_delete(k);
		int del2 = pthread_key_delete(k);
		printf("  key create=%d set=%d eq=%d clear=%d null=%d delete=%d delete2=%d\n",
		    cr, s1, eq, s2, isn, del, del2);
		for (int i = 0; i < 3; i++)
			pthread_key_create(&tsd_keys[i], tsd_destr);
		destr_n = 0;
		pthread_t th;
		int tcr = pthread_create(&th, NULL, tsd_thread, NULL);
		void *ret = NULL;
		int tjr = tcr == 0 ? pthread_join(th, &ret) : -1;
		printf("  destr create=%d join=%d n=%d order=", tcr, tjr, destr_n);
		for (int i = 0; i < destr_n; i++)
			printf("%s%d", i ? "," : "", destr_log[i]);
		printf("\n");
		pthread_t ots[4];
		int ocr = 0;
		for (int i = 0; i < 4; i++)
			ocr |= pthread_create(&ots[i], NULL, once_thread, NULL);
		for (int i = 0; i < 4; i++) {
			void *r = NULL;
			pthread_join(ots[i], &r);
		}
		printf("  once create_or=%d count=%d valid988=%d\n", ocr, once_n,
		    (int)(pthread_setspecific(988, sentinel) == 0));
	}

	printf("[end]\n");
	return 0;
}

/*
 * C166: libsystem_pthread behavioural differential probe (successor of C161).
 *
 * Deterministic values only (return codes, attribute values, counts); no
 * addresses, pids or timing. Every case runs in a forked child so a crash or
 * deadlock in one area cannot truncate the rest of the survey.
 *
 * Usage: C161-probe                 print all checks
 *        C161-probe --check GOLDEN  compare with the host golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <pthread/introspection.h>
#include <pthread/pthread_spis.h>
#include <pthread/qos.h>
#include <pthread/stack_np.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mach/mach.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#define P(fmt, ...) printf(fmt "\n", __VA_ARGS__)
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

static void
attr_defaults(void)
{
	pthread_attr_t a;
	int ds = -1, is = -1, pol = -1, sc = -1;
	size_t ss = 0, gs = 0;
	struct sched_param sp;
	void *sa = NULL;
	size_t gss = 0;

	memset(&a, 0xAA, sizeof a);
	PI("attr.init.rc", pthread_attr_init(&a));
	PI("attr.default.detachstate.rc", pthread_attr_getdetachstate(&a, &ds));
	PI("attr.default.detachstate", ds);
	PI("attr.default.inheritsched.rc", pthread_attr_getinheritsched(&a, &is));
	PI("attr.default.inheritsched", is);
	PI("attr.default.policy.rc", pthread_attr_getschedpolicy(&a, &pol));
	PI("attr.default.policy", pol);
	PI("attr.default.scope.rc", pthread_attr_getscope(&a, &sc));
	PI("attr.default.scope", sc);
	PI("attr.default.stacksize.rc", pthread_attr_getstacksize(&a, &ss));
	PI("attr.default.stacksize", ss);
	PI("attr.default.guardsize.rc", pthread_attr_getguardsize(&a, &gs));
	PI("attr.default.guardsize", gs);
	memset(&sp, 0, sizeof sp);
	PI("attr.default.schedparam.rc", pthread_attr_getschedparam(&a, &sp));
	PI("attr.default.schedparam.priority", sp.sched_priority);
	PI("attr.default.getstack.rc", pthread_attr_getstack(&a, &sa, &gss));
	PI("attr.default.getstack.addr_nonnull", sa != NULL);
	PI("attr.default.getstack.size", gss);
	PI("attr.destroy.rc", pthread_attr_destroy(&a));
	PI("attr.destroy.getdetachstate.rc", pthread_attr_getdetachstate(&a, &ds));
	PI("attr.destroy.again.rc", pthread_attr_destroy(&a));
}

static void
attr_edges(void)
{
	pthread_attr_t a;
	int vals[] = {0, 1, 2, 3};
	int pols[] = {0, SCHED_OTHER, SCHED_FIFO, SCHED_RR, 3, 99};
	size_t sizes[] = {0, 1, 4096, 4097, 8192, 12288, 16384, 16385, 32768};
	size_t guards[] = {0, 1, 4096, 4097, 8192, 16384};

	pthread_attr_init(&a);
	for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++) {
		int v = -1;
		PI("attr.setdetach.rc", pthread_attr_setdetachstate(&a, vals[i]));
		PI("attr.setdetach.get.rc", pthread_attr_getdetachstate(&a, &v));
		PI("attr.setdetach.get", v);
	}
	for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++) {
		int v = -1;
		PI("attr.setinherit.rc", pthread_attr_setinheritsched(&a, vals[i]));
		PI("attr.setinherit.get.rc", pthread_attr_getinheritsched(&a, &v));
		PI("attr.setinherit.get", v);
	}
	for (unsigned i = 0; i < sizeof pols / sizeof pols[0]; i++) {
		int v = -1;
		PI("attr.setpolicy.rc", pthread_attr_setschedpolicy(&a, pols[i]));
		PI("attr.setpolicy.get.rc", pthread_attr_getschedpolicy(&a, &v));
		PI("attr.setpolicy.get", v);
	}
	for (unsigned i = 0; i < sizeof vals / sizeof vals[0]; i++) {
		int v = -1;
		PI("attr.setscope.rc", pthread_attr_setscope(&a, vals[i]));
		PI("attr.setscope.get.rc", pthread_attr_getscope(&a, &v));
		PI("attr.setscope.get", v);
	}
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		size_t v = 0;
		PI("attr.setstacksize.rc", pthread_attr_setstacksize(&a, sizes[i]));
		PI("attr.setstacksize.get.rc", pthread_attr_getstacksize(&a, &v));
		P("attr.setstacksize.get=%zu", v);
	}
	for (unsigned i = 0; i < sizeof guards / sizeof guards[0]; i++) {
		size_t v = 0;
		PI("attr.setguard.rc", pthread_attr_setguardsize(&a, guards[i]));
		PI("attr.setguard.get.rc", pthread_attr_getguardsize(&a, &v));
		P("attr.setguard.get=%zu", v);
	}
	{
		struct sched_param sp;
		int prs[] = {-1, 0, 31, 63, 64};
		for (unsigned i = 0; i < sizeof prs / sizeof prs[0]; i++) {
			memset(&sp, 0, sizeof sp);
			sp.sched_priority = prs[i];
			PI("attr.setschedparam.rc", pthread_attr_setschedparam(&a, &sp));
			memset(&sp, 0, sizeof sp);
			PI("attr.setschedparam.get.rc", pthread_attr_getschedparam(&a, &sp));
			PI("attr.setschedparam.get.priority", sp.sched_priority);
		}
	}
	PI("attr.edges.destroy.rc", pthread_attr_destroy(&a));
}

static void
attr_stack(void)
{
	pthread_attr_t a;
	void *sa = NULL, *sa2 = NULL;
	size_t ss = 0;
	static char stack[131072] __attribute__((aligned(16384)));

	pthread_attr_init(&a);
	PI("attr.setstackaddr.unaligned.rc",
	    pthread_attr_setstackaddr(&a, stack + 1));
	PI("attr.setstackaddr.a4k.rc",
	    pthread_attr_setstackaddr(&a, stack + 4096));
	PI("attr.setstackaddr.a16k.rc",
	    pthread_attr_setstackaddr(&a, stack + 16384));
	PI("attr.setstackaddr.get.rc", pthread_attr_getstackaddr(&a, &sa));
	PI("attr.setstackaddr.get.nonnull", sa != NULL);
	PI("attr.setstackaddr.get.aligned", ((uintptr_t)sa % 4096) == 0);
	PI("attr.setstackaddr.get.near", labs((char *)sa - stack) < (1 << 20));
	PI("attr.setstack.size.rc", pthread_attr_setstack(&a, stack, 16384));
	PI("attr.setstack.get.rc", pthread_attr_getstack(&a, &sa2, &ss));
	PI("attr.setstack.get.nonnull", sa2 != NULL);
	PI("attr.setstack.get.near", labs((char *)sa2 - stack) < (1 << 20));
	P("attr.setstack.get.size=%zu", ss);
	PI("attr.setstack.a4k.rc", pthread_attr_setstack(&a, stack + 4096, 16384));
	PI("attr.setstack.bad_addr.rc",
	    pthread_attr_setstack(&a, stack + 1, 16384));
	PI("attr.setstack.bad_size.rc", pthread_attr_setstack(&a, stack, 4096));
	PI("attr.setstack.small.rc", pthread_attr_setstack(&a, stack, 16384));
	PI("attr.stack.destroy.rc", pthread_attr_destroy(&a));
}

static void
mutexattr_basics(void)
{
	pthread_mutexattr_t m;
	int v = -1;
	int types[] = {0, 1, 2, 3, 4, -1};
	int protocols[] = {0, 1, 2, 3};
	int shared[] = {1, 2, 0, 3};
	int ceilings[] = {0, 31, 999, 1000, -999, -1000};
	int policies[] = {0, 1, 2, 3};

	memset(&m, 0xAA, sizeof m);
	PI("mattr.init.rc", pthread_mutexattr_init(&m));
	PI("mattr.default.gettype.rc", pthread_mutexattr_gettype(&m, &v));
	PI("mattr.default.type", v);
	PI("mattr.default.getprotocol.rc", pthread_mutexattr_getprotocol(&m, &v));
	PI("mattr.default.protocol", v);
	PI("mattr.default.getpshared.rc", pthread_mutexattr_getpshared(&m, &v));
	PI("mattr.default.pshared", v);
	PI("mattr.default.getprioceiling.rc",
	    pthread_mutexattr_getprioceiling(&m, &v));
	PI("mattr.default.prioceiling", v);
	PI("mattr.default.getpolicy.rc", pthread_mutexattr_getpolicy_np(&m, &v));
	PI("mattr.default.policy", v);
	for (unsigned i = 0; i < sizeof types / sizeof types[0]; i++) {
		PI("mattr.settype.rc", pthread_mutexattr_settype(&m, types[i]));
		v = -1;
		PI("mattr.settype.get.rc", pthread_mutexattr_gettype(&m, &v));
		PI("mattr.settype.get", v);
	}
	for (unsigned i = 0; i < sizeof protocols / sizeof protocols[0]; i++) {
		PI("mattr.setprotocol.rc",
		    pthread_mutexattr_setprotocol(&m, protocols[i]));
		v = -1;
		PI("mattr.setprotocol.get.rc",
		    pthread_mutexattr_getprotocol(&m, &v));
		PI("mattr.setprotocol.get", v);
	}
	for (unsigned i = 0; i < sizeof shared / sizeof shared[0]; i++) {
		PI("mattr.setpshared.rc", pthread_mutexattr_setpshared(&m, shared[i]));
		v = -1;
		PI("mattr.setpshared.get.rc",
		    pthread_mutexattr_getpshared(&m, &v));
		PI("mattr.setpshared.get", v);
	}
	for (unsigned i = 0; i < sizeof ceilings / sizeof ceilings[0]; i++) {
		PI("mattr.setprioceiling.rc",
		    pthread_mutexattr_setprioceiling(&m, ceilings[i]));
		v = -1;
		PI("mattr.setprioceiling.get.rc",
		    pthread_mutexattr_getprioceiling(&m, &v));
		PI("mattr.setprioceiling.get", v);
	}
	for (unsigned i = 0; i < sizeof policies / sizeof policies[0]; i++) {
		PI("mattr.setpolicy.rc",
		    pthread_mutexattr_setpolicy_np(&m, policies[i]));
		v = -1;
		PI("mattr.setpolicy.get.rc",
		    pthread_mutexattr_getpolicy_np(&m, &v));
		PI("mattr.setpolicy.get", v);
	}
	PI("mattr.destroy.rc", pthread_mutexattr_destroy(&m));
	PI("mattr.destroy.gettype.rc", pthread_mutexattr_gettype(&m, &v));
	PI("mattr.destroy.settype.rc", pthread_mutexattr_settype(&m, 0));
}

static void
mutex_behaviour(void)
{
	pthread_mutexattr_t m;
	pthread_mutex_t mu;
	int types[] = {PTHREAD_MUTEX_NORMAL, PTHREAD_MUTEX_ERRORCHECK,
	    PTHREAD_MUTEX_RECURSIVE};

	for (unsigned i = 0; i < sizeof types / sizeof types[0]; i++) {
		pthread_mutexattr_init(&m);
		PI("mutex.initattr.rc", pthread_mutexattr_settype(&m, types[i]));
		PI("mutex.init.rc", pthread_mutex_init(&mu, &m));
		PI("mutex.trylock.rc", pthread_mutex_trylock(&mu));
		PI("mutex.trylock.busy.rc", pthread_mutex_trylock(&mu));
		PI("mutex.unlock.rc", pthread_mutex_unlock(&mu));
		PI("mutex.unlock.again.rc", pthread_mutex_unlock(&mu));
		PI("mutex.destroy.rc", pthread_mutex_destroy(&mu));
		pthread_mutexattr_destroy(&m);
	}
	{
		pthread_mutex_t n = PTHREAD_MUTEX_INITIALIZER;
		PI("mutex.static.trylock.rc", pthread_mutex_trylock(&n));
		PI("mutex.static.unlock.rc", pthread_mutex_unlock(&n));
	}
}

static void
cond_rwlock_attrs(void)
{
	pthread_condattr_t c;
	pthread_rwlockattr_t r;
	int v = -1;
	int shared[] = {1, 2, 0, 3};

	PI("cattr.init.rc", pthread_condattr_init(&c));
	PI("cattr.getpshared.rc", pthread_condattr_getpshared(&c, &v));
	PI("cattr.getpshared", v);
	for (unsigned i = 0; i < sizeof shared / sizeof shared[0]; i++) {
		PI("cattr.setpshared.rc", pthread_condattr_setpshared(&c, shared[i]));
		v = -1;
		PI("cattr.setpshared.get.rc",
		    pthread_condattr_getpshared(&c, &v));
		PI("cattr.setpshared.get", v);
	}
	PI("cattr.destroy.rc", pthread_condattr_destroy(&c));
	PI("cattr.destroy.getpshared.rc", pthread_condattr_getpshared(&c, &v));

	PI("rwattr.init.rc", pthread_rwlockattr_init(&r));
	PI("rwattr.getpshared.rc", pthread_rwlockattr_getpshared(&r, &v));
	PI("rwattr.getpshared", v);
	for (unsigned i = 0; i < sizeof shared / sizeof shared[0]; i++) {
		PI("rwattr.setpshared.rc", pthread_rwlockattr_setpshared(&r,
		    shared[i]));
		v = -1;
		PI("rwattr.setpshared.get.rc",
		    pthread_rwlockattr_getpshared(&r, &v));
		PI("rwattr.setpshared.get", v);
	}
	PI("rwattr.destroy.rc", pthread_rwlockattr_destroy(&r));
}

static pthread_once_t once_ctl = PTHREAD_ONCE_INIT;
static int once_count;

static void
once_body(void)
{
	once_count++;
}

static void
once_case(void)
{
	PI("once.first.rc", pthread_once(&once_ctl, once_body));
	PI("once.second.rc", pthread_once(&once_ctl, once_body));
	PI("once.count", once_count);
}

static pthread_key_t tls_key;
static int tls_ctor_count;

static void
tls_destructor(void *v)
{
	tls_ctor_count++;
	if ((intptr_t)v > 1) {
		pthread_setspecific(tls_key, (void *)((intptr_t)v - 1));
	}
}

static void *
tls_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(tls_key, (void *)5);
	return NULL;
}

static void
tls_case(void)
{
	pthread_t t;
	void *v;

	PI("tls.key_create.rc", pthread_key_create(&tls_key, tls_destructor));
	PI("tls.get.init.null", pthread_getspecific(tls_key) == NULL);
	PI("tls.set.rc", pthread_setspecific(tls_key, (void *)7));
	PI("tls.get", (intptr_t)pthread_getspecific(tls_key));
	PI("tls.overwrite.rc", pthread_setspecific(tls_key, (void *)9));
	PI("tls.get.overwrite", (intptr_t)pthread_getspecific(tls_key));
	PI("tls.thread.create.rc", pthread_create(&t, NULL, tls_thread, NULL));
	PI("tls.thread.join.rc", pthread_join(t, &v));
	PI("tls.destructor.calls", tls_ctor_count);
	PI("tls.thread.get.after_join", pthread_getspecific(tls_key) == (void *)9);
	PI("tls.key_delete.rc", pthread_key_delete(tls_key));
	PI("tls.set.after_delete.rc", pthread_setspecific(tls_key, (void *)1));
	PI("tls.key_delete.again.rc", pthread_key_delete(tls_key));
}

static void
naming_case(void)
{
	char buf[128];
	char longname[100];

	memset(buf, 0x55, sizeof buf);
	PI("name.set.rc", pthread_setname_np("c161abc"));
	PI("name.get.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	P("name.get=%s", buf);
	memset(buf, 0x55, sizeof buf);
	PI("name.get4.rc", pthread_getname_np(pthread_self(), buf, 4));
	P("name.get4=%s", buf);
	memset(buf, 0x55, sizeof buf);
	PI("name.get0.rc", pthread_getname_np(pthread_self(), buf, 0));
	PI("name.get0.untouched", buf[0] == 0x55);
	PI("name.set.null.rc", pthread_setname_np(NULL));
	memset(longname, 'x', sizeof longname);
	longname[sizeof longname - 1] = 0;
	PI("name.set.long.rc", pthread_setname_np(longname));
	memset(buf, 0, sizeof buf);
	PI("name.get.long.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	P("name.get.long.len=%zu", strlen(buf));
}

static void
sched_case(void)
{
	pthread_t self = pthread_self();
	int pol = -1, p;
	struct sched_param sp;
	int policies[] = {SCHED_OTHER, SCHED_FIFO, SCHED_RR, 0, 99};

	memset(&sp, 0, sizeof sp);
	PI("sched.get.self.rc", pthread_getschedparam(self, &pol, &sp));
	PI("sched.get.self.policy", pol);
	PI("sched.get.self.priority", sp.sched_priority);
	for (unsigned i = 0; i < sizeof policies / sizeof policies[0]; i++) {
		p = policies[i];
		errno = 0;
		int mn = sched_get_priority_min(p);
		PI("sched.min.rc", mn);
		PI("sched.min.errno", mn < 0 ? errno : 0);
		errno = 0;
		int mx = sched_get_priority_max(p);
		PI("sched.max.rc", mx);
		PI("sched.max.errno", mx < 0 ? errno : 0);
	}
	memset(&sp, 0, sizeof sp);
	sp.sched_priority = 31;
	PI("sched.set.other.rc", pthread_setschedparam(self, SCHED_OTHER, &sp));
	PI("sched.set.badpolicy.rc", pthread_setschedparam(self, 99, &sp));
}

static void
thread_basics(void)
{
	pthread_t t;
	void *v = NULL;

	PI("misc.main_np", pthread_main_np());
	PI("misc.is_threaded.before", pthread_is_threaded_np());
	PI("misc.stacksize_pos", pthread_get_stacksize_np(pthread_self()) > 0);
	PI("misc.stackaddr_nonnull", pthread_get_stackaddr_np(pthread_self()) != NULL);
	PI("thread.create.rc", pthread_create(&t, NULL, tls_thread, NULL));
	PI("misc.is_threaded.after", pthread_is_threaded_np());
	PI("thread.join.rc", pthread_join(t, &v));
	PI("thread.join.value_null", v == NULL);
	PI("thread.join.self.rc", pthread_join(pthread_self(), &v));
}


struct handshake {
	pthread_mutex_t m;
	pthread_cond_t c;
	int ready;
	int go;
};

static void
hs_thread_wait(struct handshake *h)
{
	pthread_mutex_lock(&h->m);
	h->ready = 1;
	pthread_cond_signal(&h->c);
	while (!h->go)
		pthread_cond_wait(&h->c, &h->m);
	pthread_mutex_unlock(&h->m);
}

static void
cond_behaviour(void)
{
	pthread_cond_t c = PTHREAD_COND_INITIALIZER;
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	struct timespec ts;

	PI("cond.signal.nowait.rc", pthread_cond_signal(&c));
	PI("cond.broadcast.nowait.rc", pthread_cond_broadcast(&c));
	PI("cond.timedwait.past.rc", ({
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec -= 10;
		pthread_mutex_lock(&m);
		int r = pthread_cond_timedwait(&c, &m, &ts);
		pthread_mutex_unlock(&m);
		r;
	}));
	PI("cond.timedwait.rel.rc", ({
		ts.tv_sec = 0;
		ts.tv_nsec = 1000000;
		pthread_mutex_lock(&m);
		int r = pthread_cond_timedwait_relative_np(&c, &m, &ts);
		pthread_mutex_unlock(&m);
		r;
	}));
	PI("cond.destroy.rc", pthread_cond_destroy(&c));
	PI("cond.destroy.again.rc", pthread_cond_destroy(&c));
	PI("cond.mutex.destroy.rc", pthread_mutex_destroy(&m));
}

static void
rwlock_behaviour(void)
{
	pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER;

	PI("rw.rdlock.rc", pthread_rwlock_rdlock(&rw));
	PI("rw.rdlock.again.rc", pthread_rwlock_rdlock(&rw));
	PI("rw.trywrlock.self.rc", pthread_rwlock_trywrlock(&rw));
	PI("rw.unlock.rc", pthread_rwlock_unlock(&rw));
	PI("rw.unlock.again.rc", pthread_rwlock_unlock(&rw));
	PI("rw.wrlock.rc", pthread_rwlock_wrlock(&rw));
	PI("rw.tryrdlock.self.rc", pthread_rwlock_tryrdlock(&rw));
	PI("rw.trywrlock.self2.rc", pthread_rwlock_trywrlock(&rw));
	PI("rw.unlock.wr.rc", pthread_rwlock_unlock(&rw));
	PI("rw.unlock.wr.again.rc", pthread_rwlock_unlock(&rw));
	PI("rw.destroy.rc", pthread_rwlock_destroy(&rw));
}

static int cleanup_count;

static void
cleanup_handler(void *arg)
{
	(void)arg;
	cleanup_count++;
}

static void *
cancel_thread(void *arg)
{
	(void)arg;
	pthread_cleanup_push(cleanup_handler, NULL);
	pthread_testcancel();
	pthread_cleanup_pop(1);
	return (void *)1;
}

static void
cancel_case(void)
{
	pthread_t t;
	void *v = NULL;
	int old = -1;
	int rc;

	PI("cancel.setstate.rc", pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old));
	PI("cancel.setstate.old", old);
	PI("cancel.setstate.back.rc", pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &old));
	PI("cancel.setstate.old2", old);
	pthread_testcancel();
	PI("cancel.testcancel.returned", 1);
	PI("cancel.thread.create.rc", pthread_create(&t, NULL, cancel_thread, NULL));
	PI("cancel.thread.cancel.rc", pthread_cancel(t));
	rc = pthread_join(t, &v);
	PI("cancel.thread.join.rc", rc);
	PI("cancel.thread.join.canceled", v == PTHREAD_CANCELED);
	PI("cancel.cleanup.count", cleanup_count);
}

struct stack_info {
	size_t size;
	int addr_nonnull;
};

static void *
stack_thread(void *arg)
{
	struct stack_info *si = arg;
	si->size = pthread_get_stacksize_np(pthread_self());
	si->addr_nonnull = pthread_get_stackaddr_np(pthread_self()) != NULL;
	return NULL;
}

static void
stack_create_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct stack_info si;
	size_t want = 1 << 20;

	memset(&si, 0, sizeof si);
	pthread_attr_init(&a);
	PI("stackattr.set.rc", pthread_attr_setstacksize(&a, want));
	PI("stackattr.create.rc", pthread_create(&t, &a, stack_thread, &si));
	PI("stackattr.join.rc", pthread_join(t, NULL));
	P("stackattr.want=%zu", want);
	P("stackattr.got=%zu", si.size);
	PI("stackattr.got_page_multiple", (si.size % 4096) == 0);
	PI("stackattr.addr_nonnull", si.addr_nonnull);
	pthread_attr_destroy(&a);
}

static void *
named_thread(void *arg)
{
	struct handshake *h = arg;
	PI("name.other.set.rc", pthread_setname_np("c161other"));
	hs_thread_wait(h);
	return NULL;
}

static void
naming_other_case(void)
{
	pthread_t t;
	struct handshake h;
	char buf[128];

	pthread_mutex_init(&h.m, NULL);
	pthread_cond_init(&h.c, NULL);
	h.ready = h.go = 0;
	PI("name.other.create.rc", pthread_create(&t, NULL, named_thread, &h));
	pthread_mutex_lock(&h.m);
	while (!h.ready)
		pthread_cond_wait(&h.c, &h.m);
	memset(buf, 0, sizeof buf);
	PI("name.other.get.rc", pthread_getname_np(t, buf, sizeof buf));
	P("name.other.get=%s", buf);
	h.go = 1;
	pthread_cond_signal(&h.c);
	pthread_mutex_unlock(&h.m);
	PI("name.other.join.rc", pthread_join(t, NULL));
	pthread_cond_destroy(&h.c);
	pthread_mutex_destroy(&h.m);
}

static void *
detach_thread(void *arg)
{
	struct handshake *h = arg;
	hs_thread_wait(h);
	return NULL;
}

static void
detach_case(void)
{
	pthread_t t;
	struct handshake h;
	void *v = NULL;

	pthread_mutex_init(&h.m, NULL);
	pthread_cond_init(&h.c, NULL);
	h.ready = h.go = 0;
	PI("detach.create.rc", pthread_create(&t, NULL, detach_thread, &h));
	pthread_mutex_lock(&h.m);
	while (!h.ready)
		pthread_cond_wait(&h.c, &h.m);
	PI("detach.rc", pthread_detach(t));
	h.go = 1;
	pthread_cond_signal(&h.c);
	pthread_mutex_unlock(&h.m);
	PI("detach.join.rc", pthread_join(t, &v));
	pthread_cond_destroy(&h.c);
	pthread_mutex_destroy(&h.m);
}

static void
tls_exhaustion(void)
{
	pthread_key_t keys[1024];
	int n = 0, rc = 0;

	while (n < 1024) {
		rc = pthread_key_create(&keys[n], NULL);
		if (rc != 0)
			break;
		n++;
	}
	PI("tls.max.create.final_rc", rc);
	PI("tls.max.count.at_least_500", n >= 500);
	for (int i = 0; i < n; i++)
		pthread_key_delete(keys[i]);
	PI("tls.max.delete.last.rc", n > 0 ? 0 : 1);
}

static void
misc_case(void)
{
	uint64_t tid = 0;
	struct sched_param sp;
	int pol = -1;
	pthread_mutex_t m;
	pthread_mutexattr_t ma;
	int ceil = -1;

	PI("misc.threadid.rc", pthread_threadid_np(NULL, &tid));
	PI("misc.threadid.positive", tid > 0);
	PI("misc.mach_thread_nonnull", pthread_mach_thread_np(pthread_self()) != 0);
	PI("misc.concurrency.get", pthread_getconcurrency());
	PI("misc.concurrency.set.neg.rc", pthread_setconcurrency(-1));
	PI("misc.concurrency.set.rc", pthread_setconcurrency(3));
	PI("misc.concurrency.get2", pthread_getconcurrency());
	PI("misc.yield.rc", sched_yield());
	PI("misc.kill.self0.rc", pthread_kill(pthread_self(), 0));
	PI("misc.kill.badsig.rc", pthread_kill(pthread_self(), 999));
	memset(&sp, 0, sizeof sp);
	PI("misc.getsched.null.rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("misc.getsched.null.policy", pol);
	pthread_mutexattr_init(&ma);
	pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_PROTECT);
	PI("misc.protect.init.rc", pthread_mutex_init(&m, &ma));
	PI("misc.protect.getceil.rc", pthread_mutex_getprioceiling(&m, &ceil));
	PI("misc.protect.ceil", ceil);
	PI("misc.protect.destroy.rc", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&ma);
}

static void
run_wave2(void)
{
	run("cond_behaviour", cond_behaviour);
	run("rwlock_behaviour", rwlock_behaviour);
	run("cancel", cancel_case);
	run("stack_create", stack_create_case);
	run("naming_other", naming_other_case);
	run("detach", detach_case);
	run("tls_exhaustion", tls_exhaustion);
	run("misc", misc_case);
}

static char atfork_log[64];

static void
af_append(const char *tag)
{
	strlcat(atfork_log, tag, sizeof atfork_log);
}

static void
af_prepare1(void) { af_append("p1"); }
static void
af_parent1(void) { af_append("P1"); }
static void
af_child1(void) { af_append("C1"); }
static void
af_prepare2(void) { af_append("p2"); }
static void
af_parent2(void) { af_append("P2"); }
static void
af_child2(void) { af_append("C2"); }

static void
atfork_case(void)
{
	pid_t p;
	int st = 0;

	PI("atfork.null.rc", pthread_atfork(NULL, NULL, NULL));
	atfork_log[0] = 0;
	PI("atfork.reg1.rc", pthread_atfork(af_prepare1, af_parent1, af_child1));
	PI("atfork.reg2.rc", pthread_atfork(af_prepare2, af_parent2, af_child2));
	p = fork();
	if (p == 0) {
		P("atfork.child.log=%s", atfork_log);
		_exit(0);
	}
	waitpid(p, &st, 0);
	P("atfork.parent.log=%s", atfork_log);
	PI("atfork.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

static void
mutex_prio_case(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	int ceil = -1;

	pthread_mutexattr_init(&ma);
	PI("mprio.inherit.set.rc", pthread_mutexattr_setprotocol(&ma,
	    PTHREAD_PRIO_INHERIT));
	PI("mprio.inherit.init.rc", pthread_mutex_init(&m, &ma));
	PI("mprio.inherit.lock.rc", pthread_mutex_lock(&m));
	PI("mprio.inherit.unlock.rc", pthread_mutex_unlock(&m));
	PI("mprio.inherit.getceil.rc", pthread_mutex_getprioceiling(&m, &ceil));
	PI("mprio.inherit.ceil", ceil);
	PI("mprio.inherit.destroy.rc", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&ma);

	pthread_mutexattr_init(&ma);
	PI("mprio.protect.set.rc", pthread_mutexattr_setprotocol(&ma,
	    PTHREAD_PRIO_PROTECT));
	PI("mprio.protect.ceil.set.rc", pthread_mutexattr_setprioceiling(&ma, 31));
	PI("mprio.protect.init.rc", pthread_mutex_init(&m, &ma));
	PI("mprio.protect.getceil.rc", pthread_mutex_getprioceiling(&m, &ceil));
	PI("mprio.protect.ceil", ceil);
	PI("mprio.protect.setceil.rc", pthread_mutex_setprioceiling(&m, 33, &ceil));
	PI("mprio.protect.oldceil", ceil);
	PI("mprio.protect.getceil2.rc", pthread_mutex_getprioceiling(&m, &ceil));
	PI("mprio.protect.ceil2", ceil);
	PI("mprio.protect.lock.rc", pthread_mutex_lock(&m));
	PI("mprio.protect.unlock.rc", pthread_mutex_unlock(&m));
	PI("mprio.protect.destroy.rc", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&ma);

	pthread_mutex_init(&m, NULL);
	PI("mprio.none.getceil.rc", pthread_mutex_getprioceiling(&m, &ceil));
	PI("mprio.none.ceil", ceil);
	PI("mprio.none.setceil.rc", pthread_mutex_setprioceiling(&m, 10, &ceil));
	PI("mprio.none.destroy.rc", pthread_mutex_destroy(&m));
}

static void
qos_case(void)
{
	pthread_attr_t a;
	qos_class_t qc = QOS_CLASS_UNSPECIFIED;
	int rp = -1;

	pthread_attr_init(&a);
	PI("qos.attr.set.rc", pthread_attr_set_qos_class_np(&a,
	    QOS_CLASS_USER_INTERACTIVE, 0));
	PI("qos.attr.get.rc", pthread_attr_get_qos_class_np(&a, &qc, &rp));
	PI("qos.attr.class", qc);
	PI("qos.attr.relpri", rp);
	PI("qos.attr.badclass.rc", pthread_attr_set_qos_class_np(&a,
	    (qos_class_t)99, 0));
	pthread_attr_destroy(&a);

	qc = QOS_CLASS_UNSPECIFIED;
	rp = -1;
	PI("qos.self.get.rc", pthread_get_qos_class_np(pthread_self(), &qc, &rp));
	PI("qos.self.class", qc);
	PI("qos.self.relpri", rp);
	PI("qos.self.set.rc", pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0));
	PI("qos.self.get2.rc", pthread_get_qos_class_np(pthread_self(), &qc, &rp));
	PI("qos.self.class2", qc);
	PI("qos.self.badclass.rc", pthread_set_qos_class_self_np((qos_class_t)99, 0));
}

static void
invalid_handles(void)
{
	pthread_t bogus = (pthread_t)(uintptr_t)0x1;
	char buf[8];
	int pol = -1;
	struct sched_param sp;

	PI("bad.join.rc", pthread_join(bogus, NULL));
	PI("bad.detach.rc", pthread_detach(bogus));
	PI("bad.cancel.rc", pthread_cancel(bogus));
	PI("bad.kill.rc", pthread_kill(bogus, 0));
	PI("bad.getname.rc", pthread_getname_np(bogus, buf, sizeof buf));
	PI("bad.getsched.rc", pthread_getschedparam(bogus, &pol, &sp));
	PI("bad.setsched.rc", pthread_setschedparam(bogus, SCHED_OTHER, &sp));
}

static void
destroy_busy(void)
{
	pthread_mutex_t m;
	pthread_rwlock_t rw;

	pthread_mutex_init(&m, NULL);
	pthread_mutex_lock(&m);
	PI("busy.mutex.destroy_locked.rc", pthread_mutex_destroy(&m));
	pthread_mutex_unlock(&m);
	PI("busy.mutex.destroy.rc", pthread_mutex_destroy(&m));
	PI("busy.mutex.trylock_destroyed.rc", pthread_mutex_trylock(&m));

	pthread_rwlock_init(&rw, NULL);
	pthread_rwlock_rdlock(&rw);
	PI("busy.rw.destroy_held.rc", pthread_rwlock_destroy(&rw));
	pthread_rwlock_unlock(&rw);
	PI("busy.rw.destroy.rc", pthread_rwlock_destroy(&rw));
}

static void
cancel_type(void)
{
	int old = -1;

	PI("ctype.set.async.rc", pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, &old));
	PI("ctype.old", old);
	PI("ctype.set.deferred.rc", pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &old));
	PI("ctype.old2", old);
	PI("ctype.set.bad.rc", pthread_setcanceltype(99, &old));
}

static void *
exit_thread(void *arg)
{
	(void)arg;
	pthread_exit((void *)42);
	return (void *)7;
}

static void
exit_value_case(void)
{
	pthread_t t;
	void *v = NULL;

	PI("exit.create.rc", pthread_create(&t, NULL, exit_thread, NULL));
	PI("exit.join.rc", pthread_join(t, &v));
	PI("exit.join.value", (intptr_t)v);
}

static void *
self_detach_thread(void *arg)
{
	struct handshake *h = arg;
	PI("selfdetach.rc", pthread_detach(pthread_self()));
	pthread_mutex_lock(&h->m);
	h->ready = 1;
	pthread_cond_signal(&h->c);
	pthread_mutex_unlock(&h->m);
	return NULL;
}

static void
self_detach_case(void)
{
	pthread_t t;
	struct handshake h;

	pthread_mutex_init(&h.m, NULL);
	pthread_cond_init(&h.c, NULL);
	h.ready = h.go = 0;
	PI("selfdetach.create.rc", pthread_create(&t, NULL, self_detach_thread, &h));
	pthread_mutex_lock(&h.m);
	while (!h.ready)
		pthread_cond_wait(&h.c, &h.m);
	pthread_mutex_unlock(&h.m);
	usleep(20000);
	pthread_cond_destroy(&h.c);
	pthread_mutex_destroy(&h.m);
}

static void
key_bounds(void)
{
	pthread_key_t k = 9999;
	void *p;

	PI("key.bad.delete.rc", pthread_key_delete(k));
	PI("key.bad.setspecific.rc", pthread_setspecific(k, (void *)1));
	p = pthread_getspecific(k);
	PI("key.bad.getspecific.null", p == NULL);
}

static void
run_wave3(void)
{
	run("atfork", atfork_case);
	run("mutex_prio", mutex_prio_case);
	run("qos", qos_case);
	run("invalid_handles", invalid_handles);
	run("destroy_busy", destroy_busy);
	run("cancel_type", cancel_type);
	run("exit_value", exit_value_case);
	run("self_detach", self_detach_case);
	run("key_bounds", key_bounds);
}

static void
attr_schedparam_policy(void)
{
	pthread_attr_t a;
	struct sched_param sp;
	int prs[] = {-1, 0, 15, 31, 47, 48, 63, 64};
	int pols[] = {SCHED_FIFO, SCHED_RR};

	for (unsigned p = 0; p < sizeof pols / sizeof pols[0]; p++) {
		pthread_attr_init(&a);
		PI("sp.policy.set.rc", pthread_attr_setschedpolicy(&a, pols[p]));
		PI("sp.policy.get", ({ int v = -1; pthread_attr_getschedpolicy(&a, &v); v; }));
		for (unsigned i = 0; i < sizeof prs / sizeof prs[0]; i++) {
			memset(&sp, 0, sizeof sp);
			sp.sched_priority = prs[i];
			PI("sp.set.rc", pthread_attr_setschedparam(&a, &sp));
			memset(&sp, 0, sizeof sp);
			PI("sp.get.rc", pthread_attr_getschedparam(&a, &sp));
			PI("sp.get.priority", sp.sched_priority);
		}
		pthread_attr_destroy(&a);
	}
}

static void
protocol_shared(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	pthread_condattr_t ca;
	pthread_cond_t c;
	pthread_rwlockattr_t ra;
	pthread_rwlock_t rw;

	pthread_mutexattr_init(&ma);
	PI("ps.inherit.set.rc", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT));
	PI("ps.inherit.shared.rc", pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED));
	PI("ps.inherit.init.rc", pthread_mutex_init(&m, &ma));
	PI("ps.inherit.destroy.rc", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&ma);

	pthread_mutexattr_init(&ma);
	PI("ps.protect.set.rc", pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_PROTECT));
	PI("ps.protect.shared.rc", pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED));
	PI("ps.protect.init.rc", pthread_mutex_init(&m, &ma));
	PI("ps.protect.destroy.rc", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&ma);

	pthread_condattr_init(&ca);
	PI("ps.cond.shared.rc", pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED));
	PI("ps.cond.init.rc", pthread_cond_init(&c, &ca));
	PI("ps.cond.destroy.rc", pthread_cond_destroy(&c));
	pthread_condattr_destroy(&ca);

	pthread_rwlockattr_init(&ra);
	PI("ps.rw.shared.rc", pthread_rwlockattr_setpshared(&ra, PTHREAD_PROCESS_SHARED));
	PI("ps.rw.init.rc", pthread_rwlock_init(&rw, &ra));
	PI("ps.rw.destroy.rc", pthread_rwlock_destroy(&rw));
	pthread_rwlockattr_destroy(&ra);
}

static void
rwlock_errors(void)
{
	pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER;

	PI("rwe.unlock.unlocked.rc", pthread_rwlock_unlock(&rw));
	PI("rwe.tryrdlock.rc", pthread_rwlock_tryrdlock(&rw));
	PI("rwe.trywrlock.rc", pthread_rwlock_trywrlock(&rw));
	PI("rwe.unlock.after_try.rc", pthread_rwlock_unlock(&rw));
	PI("rwe.destroy.rc", pthread_rwlock_destroy(&rw));
	PI("rwe.rdlock.destroyed.rc", pthread_rwlock_rdlock(&rw));
}

static void
null_gutters(void)
{
	char buf[8];

	PI("null.stacksize.rc", pthread_get_stacksize_np(NULL));
	PI("null.stackaddr.null", pthread_get_stackaddr_np(NULL) == NULL);
	PI("null.getname.rc", pthread_getname_np(NULL, buf, sizeof buf));
}

static void
fork_state(void)
{
	pid_t p;
	int st = 0;

	p = fork();
	if (p == 0) {
		PI("fork.child.main_np", pthread_main_np());
		PI("fork.child.is_threaded", pthread_is_threaded_np());
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fork.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

static void
detach_twice(void)
{
	pthread_t t;
	struct handshake h;

	pthread_mutex_init(&h.m, NULL);
	pthread_cond_init(&h.c, NULL);
	h.ready = h.go = 0;
	PI("dt.create.rc", pthread_create(&t, NULL, detach_thread, &h));
	pthread_mutex_lock(&h.m);
	while (!h.ready)
		pthread_cond_wait(&h.c, &h.m);
	PI("dt.detach.rc", pthread_detach(t));
	PI("dt.detach.again.rc", pthread_detach(t));
	h.go = 1;
	pthread_cond_signal(&h.c);
	pthread_mutex_unlock(&h.m);
	pthread_cond_destroy(&h.c);
	pthread_mutex_destroy(&h.m);
}

static void
attr_huge(void)
{
	pthread_attr_t a;
	size_t v = 0;
	size_t ps = (size_t)sysconf(_SC_PAGESIZE);

	pthread_attr_init(&a);
	PI("huge.stacksize.rc", pthread_attr_setstacksize(&a, (size_t)-1 - 4095));
	PI("huge.stacksize.get.rc", pthread_attr_getstacksize(&a, &v));
	P("huge.stacksize.get=%zu", v);
	PI("huge.stacksize.max.rc", pthread_attr_setstacksize(&a, (size_t)-ps));
	PI("huge.stacksize.max.get.rc", pthread_attr_getstacksize(&a, &v));
	P("huge.stacksize.max.get=%zu", v);
	PI("huge.stacksize.over.rc", pthread_attr_setstacksize(&a, (size_t)-ps + 4096));
	PI("huge.stacksize.over.get.rc", pthread_attr_getstacksize(&a, &v));
	P("huge.stacksize.over.get=%zu", v);
	PI("huge.guard.rc", pthread_attr_setguardsize(&a, (size_t)-4096));
	PI("huge.guard.get.rc", pthread_attr_getguardsize(&a, &v));
	P("huge.guard.get=%zu", v);
	PI("huge.destroy.rc", pthread_attr_destroy(&a));
}

static void
run_wave4(void)
{
	run("attr_schedparam_policy", attr_schedparam_policy);
	run("protocol_shared", protocol_shared);
	run("rwlock_errors", rwlock_errors);
	run("null_gutters", null_gutters);
	run("fork_state", fork_state);
	run("detach_twice", detach_twice);
	run("attr_huge", attr_huge);
}

static void *
plain_thread(void *arg)
{
	(void)arg;
	return (void *)3;
}

static void
join_edges(void)
{
	pthread_t t;
	void *v = NULL;
	pthread_attr_t a;

	PI("je.create.rc", pthread_create(&t, NULL, plain_thread, NULL));
	PI("je.first.rc", pthread_join(t, &v));
	PI("je.first.value", (intptr_t)v);
	PI("je.second.rc", pthread_join(t, &v));
	pthread_attr_init(&a);
	PI("je.det.set.rc", pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED));
	PI("je.det.create.rc", pthread_create(&t, &a, plain_thread, NULL));
	PI("je.det.join.rc", pthread_join(t, &v));
	pthread_attr_destroy(&a);
}

struct hold_arg {
	pthread_mutex_t *target;
	struct handshake *h;
	int lock_rc;
	int unlock_rc;
};

static void *
mutex_hold_thread(void *arg)
{
	struct hold_arg *o = arg;

	o->lock_rc = pthread_mutex_lock(o->target);
	pthread_mutex_lock(&o->h->m);
	o->h->ready = 1;
	pthread_cond_signal(&o->h->c);
	while (!o->h->go)
		pthread_cond_wait(&o->h->c, &o->h->m);
	pthread_mutex_unlock(&o->h->m);
	o->unlock_rc = pthread_mutex_unlock(o->target);
	return NULL;
}

static void
mutex_owner_case(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	struct handshake h;
	struct hold_arg o;
	pthread_t t;

	pthread_mutexattr_init(&ma);
	PI("mo.ec.settype.rc", pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK));
	PI("mo.ec.init.rc", pthread_mutex_init(&m, &ma));
	PI("mo.ec.lock1.rc", pthread_mutex_lock(&m));
	PI("mo.ec.lock2.rc", pthread_mutex_lock(&m));
	PI("mo.ec.unlock1.rc", pthread_mutex_unlock(&m));
	PI("mo.ec.unlock2.rc", pthread_mutex_unlock(&m));
	PI("mo.ec.destroy.rc", pthread_mutex_destroy(&m));

	pthread_mutex_init(&h.m, NULL);
	pthread_cond_init(&h.c, NULL);
	h.ready = h.go = 0;
	o.target = &m;
	o.h = &h;
	o.lock_rc = -1;
	o.unlock_rc = -1;
	PI("mo.hold.init.rc", pthread_mutex_init(&m, NULL));
	PI("mo.hold.create.rc", pthread_create(&t, NULL, mutex_hold_thread, &o));
	pthread_mutex_lock(&h.m);
	while (!h.ready)
		pthread_cond_wait(&h.c, &h.m);
	pthread_mutex_unlock(&h.m);
	PI("mo.hold.thread.lock_rc", o.lock_rc);
	PI("mo.hold.nonowner.unlock_rc", pthread_mutex_unlock(&m));
	pthread_mutex_lock(&h.m);
	h.go = 1;
	pthread_cond_signal(&h.c);
	pthread_mutex_unlock(&h.m);
	PI("mo.hold.join.rc", pthread_join(t, NULL));
	PI("mo.hold.thread.unlock_rc", o.unlock_rc);
	PI("mo.hold.destroy.rc", pthread_mutex_destroy(&m));
	pthread_cond_destroy(&h.c);
	pthread_mutex_destroy(&h.m);

	PI("mo.rec.settype.rc", pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE));
	PI("mo.rec.init.rc", pthread_mutex_init(&m, &ma));
	PI("mo.rec.lock1.rc", pthread_mutex_lock(&m));
	PI("mo.rec.lock2.rc", pthread_mutex_lock(&m));
	PI("mo.rec.trylock.rc", pthread_mutex_trylock(&m));
	PI("mo.rec.unlock1.rc", pthread_mutex_unlock(&m));
	PI("mo.rec.unlock2.rc", pthread_mutex_unlock(&m));
	PI("mo.rec.unlock3.rc", pthread_mutex_unlock(&m));
	PI("mo.rec.unlock4.rc", pthread_mutex_unlock(&m));
	PI("mo.rec.destroy.rc", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&ma);
}

static pthread_key_t tls_iter_key;
static int tls_iter_calls;

static void
tls_iter_destructor(void *v)
{
	tls_iter_calls++;
	pthread_setspecific(tls_iter_key, v);
}

static void *
tls_iter_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(tls_iter_key, (void *)1);
	return NULL;
}

static void
tls_iter_case(void)
{
	pthread_t t;

	tls_iter_calls = 0;
	PI("tls.iter.key.rc", pthread_key_create(&tls_iter_key, tls_iter_destructor));
	PI("tls.iter.create.rc", pthread_create(&t, NULL, tls_iter_thread, NULL));
	PI("tls.iter.join.rc", pthread_join(t, NULL));
	PI("tls.iter.calls", tls_iter_calls);
	PI("tls.iter.delete.rc", pthread_key_delete(tls_iter_key));
}

static pthread_key_t tls_del_key;
static int tls_del_calls;

static void
tls_del_destructor(void *v)
{
	(void)v;
	tls_del_calls++;
}

static void *
tls_del_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(tls_del_key, (void *)1);
	return NULL;
}

static void
tls_delete_case(void)
{
	pthread_t t;

	tls_del_calls = 0;
	PI("tls.del.key.rc", pthread_key_create(&tls_del_key, tls_del_destructor));
	PI("tls.del.create.rc", pthread_create(&t, NULL, tls_del_thread, NULL));
	PI("tls.del.join.rc", pthread_join(t, NULL));
	PI("tls.del.calls", tls_del_calls);
	PI("tls.del.delete.rc", pthread_key_delete(tls_del_key));
}

static void
naming_edges(void)
{
	char buf[128];
	char name[128];

	memset(buf, 0, sizeof buf);
	PI("ne.main.get.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	P("ne.main.get=%s", buf);
	memset(name, 'a', sizeof name);
	name[63] = 0;
	PI("ne.set63.rc", pthread_setname_np(name));
	memset(buf, 0, sizeof buf);
	PI("ne.get63.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	P("ne.get63.len=%zu", strlen(buf));
	name[64] = 0;
	PI("ne.set64.rc", pthread_setname_np(name));
	memset(buf, 0, sizeof buf);
	PI("ne.get64.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	P("ne.get64.len=%zu", strlen(buf));
	memset(buf, 0x55, sizeof buf);
	PI("ne.get1.rc", pthread_getname_np(pthread_self(), buf, 1));
	PI("ne.get1.byte0", (unsigned char)buf[0]);
}

static void
attr_destroyed_getters(void)
{
	pthread_attr_t a;
	int v = -1;
	size_t s = 0;
	void *sa = NULL;
	struct sched_param sp;

	pthread_attr_init(&a);
	PI("adg.destroy.rc", pthread_attr_destroy(&a));
	PI("adg.policy.rc", pthread_attr_getschedpolicy(&a, &v));
	PI("adg.stacksize.rc", pthread_attr_getstacksize(&a, &s));
	PI("adg.guard.rc", pthread_attr_getguardsize(&a, &s));
	PI("adg.scope.rc", pthread_attr_getscope(&a, &v));
	PI("adg.inherit.rc", pthread_attr_getinheritsched(&a, &v));
	PI("adg.schedparam.rc", pthread_attr_getschedparam(&a, &sp));
	PI("adg.stack.rc", pthread_attr_getstack(&a, &sa, &s));
}

static volatile sig_atomic_t sig_count;

static void
sig_handler(int s)
{
	(void)s;
	sig_count++;
}

static void
kill_signal_case(void)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof sa);
	sa.sa_handler = sig_handler;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, NULL);
	PI("ks.kill.usr1.rc", pthread_kill(pthread_self(), SIGUSR1));
	PI("ks.usr1.count", (int)sig_count);
}

static void
qos_edges(void)
{
	pthread_attr_t a;

	pthread_attr_init(&a);
	PI("qose.rel.neg.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, -1));
	PI("qose.rel.1.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 1));
	PI("qose.rel.15.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 15));
	PI("qose.rel.16.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 16));
	PI("qose.self.rel.16.rc", pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 16));
	pthread_attr_destroy(&a);
}

static void
cond_edges(void)
{
	pthread_cond_t c;

	memset(&c, 0xAA, sizeof c);
	PI("ce.init_null.rc", pthread_cond_init(&c, NULL));
	PI("ce.signal.rc", pthread_cond_signal(&c));
	PI("ce.broadcast.rc", pthread_cond_broadcast(&c));
	PI("ce.destroy.rc", pthread_cond_destroy(&c));
	PI("ce.signal.destroyed.rc", pthread_cond_signal(&c));
	PI("ce.broadcast.destroyed.rc", pthread_cond_broadcast(&c));
}

struct rw_arg {
	pthread_rwlock_t *rw;
	struct handshake *h;
	int lock_rc;
	int unlock_rc;
};

static void *
rw_hold_thread(void *arg)
{
	struct rw_arg *o = arg;

	o->lock_rc = pthread_rwlock_rdlock(o->rw);
	pthread_mutex_lock(&o->h->m);
	o->h->ready = 1;
	pthread_cond_signal(&o->h->c);
	while (!o->h->go)
		pthread_cond_wait(&o->h->c, &o->h->m);
	pthread_mutex_unlock(&o->h->m);
	o->unlock_rc = pthread_rwlock_unlock(o->rw);
	return NULL;
}

static void
rw_owner_case(void)
{
	pthread_rwlock_t rw;
	struct handshake h;
	struct rw_arg o;
	pthread_t t;

	pthread_rwlock_init(&rw, NULL);
	pthread_mutex_init(&h.m, NULL);
	pthread_cond_init(&h.c, NULL);
	h.ready = h.go = 0;
	o.rw = &rw;
	o.h = &h;
	o.lock_rc = -1;
	o.unlock_rc = -1;
	PI("rwo.create.rc", pthread_create(&t, NULL, rw_hold_thread, &o));
	pthread_mutex_lock(&h.m);
	while (!h.ready)
		pthread_cond_wait(&h.c, &h.m);
	pthread_mutex_unlock(&h.m);
	PI("rwo.thread.rdlock_rc", o.lock_rc);
	PI("rwo.nonowner.unlock_rc", pthread_rwlock_unlock(&rw));
	PI("rwo.other.trywrlock_rc", pthread_rwlock_trywrlock(&rw));
	pthread_mutex_lock(&h.m);
	h.go = 1;
	pthread_cond_signal(&h.c);
	pthread_mutex_unlock(&h.m);
	PI("rwo.join.rc", pthread_join(t, NULL));
	PI("rwo.thread.unlock_rc", o.unlock_rc);
	PI("rwo.destroy.rc", pthread_rwlock_destroy(&rw));
	pthread_cond_destroy(&h.c);
	pthread_mutex_destroy(&h.m);
}

static void
fork_mutex_case(void)
{
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	pid_t p;
	int st = 0;

	PI("fm.lock.rc", pthread_mutex_lock(&m));
	p = fork();
	if (p == 0) {
		PI("fm.child.trylock.rc", pthread_mutex_trylock(&m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("fm.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("fm.unlock.rc", pthread_mutex_unlock(&m));
	PI("fm.destroy.rc", pthread_mutex_destroy(&m));
}

static void *
forker_thread(void *arg)
{
	pid_t p;
	int st = 0;

	(void)arg;
	p = fork();
	if (p == 0) {
		PI("ft.child.main_np", pthread_main_np());
		PI("ft.child.is_threaded", pthread_is_threaded_np());
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("ft.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	return NULL;
}

static void
fork_threaded_case(void)
{
	pthread_t t;

	PI("ft.create.rc", pthread_create(&t, NULL, forker_thread, NULL));
	PI("ft.join.rc", pthread_join(t, NULL));
}

static void
fork_tls_case(void)
{
	pthread_key_t k;
	pid_t p;
	int st = 0;

	PI("ftls.key.rc", pthread_key_create(&k, NULL));
	PI("ftls.set.rc", pthread_setspecific(k, (void *)77));
	p = fork();
	if (p == 0) {
		PI("ftls.child.get", (intptr_t)pthread_getspecific(k));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("ftls.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("ftls.delete.rc", pthread_key_delete(k));
}

static void
run_wave5(void)
{
	run("join_edges", join_edges);
	run("mutex_owner", mutex_owner_case);
	run("tls_iter", tls_iter_case);
	run("tls_delete", tls_delete_case);
	run("naming_edges", naming_edges);
	run("attr_destroyed_getters", attr_destroyed_getters);
	run("kill_signal", kill_signal_case);
	run("qos_edges", qos_edges);
	run("cond_edges", cond_edges);
	run("rw_owner", rw_owner_case);
	run("fork_mutex", fork_mutex_case);
	run("fork_threaded", fork_threaded_case);
	run("fork_tls", fork_tls_case);
}

static void
cond_timeout_case(void)
{
	pthread_cond_t c = PTHREAD_COND_INITIALIZER;
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	struct timespec ts;

	pthread_mutex_lock(&m);
	clock_gettime(CLOCK_REALTIME, &ts);
	ts.tv_nsec += 1000000;
	if (ts.tv_nsec >= 1000000000) {
		ts.tv_sec++;
		ts.tv_nsec -= 1000000000;
	}
	PI("ct.timedwait.1ms.rc", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_nsec = 1000000000;
	PI("ct.timedwait.badnsec.rc", pthread_cond_timedwait(&c, &m, &ts));
	pthread_mutex_unlock(&m);
	pthread_cond_destroy(&c);
	pthread_mutex_destroy(&m);
}

static void
cond_signal_thread_null(void)
{
	pthread_cond_t c;

	pthread_cond_init(&c, NULL);
	PI("cst.signal.null.rc", pthread_cond_signal_thread_np(&c, NULL));
	PI("cst.destroy.rc", pthread_cond_destroy(&c));
}

static void
equal_case(void)
{
	pthread_t t;
	void *v = NULL;

	PI("eq.self_self", pthread_equal(pthread_self(), pthread_self()));
	PI("eq.null_null", pthread_equal((pthread_t)0, (pthread_t)0));
	PI("eq.self_null", pthread_equal(pthread_self(), (pthread_t)0));
	PI("eq.create.rc", pthread_create(&t, NULL, plain_thread, NULL));
	PI("eq.join.rc", pthread_join(t, &v));
	PI("eq.joined_self", pthread_equal(t, pthread_self()));
}

static void
mach_roundtrip_case(void)
{
	mach_port_t mp = pthread_mach_thread_np(pthread_self());

	PI("mr.mach_nonzero", mp != 0);
	PI("mr.from_equal", pthread_from_mach_thread_np(mp) == pthread_self());
	PI("mr.from_zero_null", pthread_from_mach_thread_np(0) == NULL);
}

static void
jit_case(void)
{
	PI("jit.supported", pthread_jit_write_protect_supported_np());
	pthread_jit_write_protect_np(1);
	pthread_jit_write_protect_np(0);
	PI("jit.calls.done", 1);
}

static void
cpu_number_case(void)
{
	size_t n = (size_t)-1;

	PI("cpu.rc", pthread_cpu_number_np(&n));
	PI("cpu.valid", n < 256);
}

static void
sigmask_case(void)
{
	sigset_t set, old, pend;
	struct sigaction sa;

	memset(&sa, 0, sizeof sa);
	sa.sa_handler = sig_handler;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR2, &sa, NULL);
	sig_count = 0;
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	PI("sm.block.rc", pthread_sigmask(SIG_BLOCK, &set, &old));
	PI("sm.kill.rc", pthread_kill(pthread_self(), SIGUSR2));
	PI("sm.count.blocked", (int)sig_count);
	sigemptyset(&pend);
	PI("sm.pending.rc", sigpending(&pend));
	PI("sm.pending.has", sigismember(&pend, SIGUSR2));
	PI("sm.unblock.rc", pthread_sigmask(SIG_UNBLOCK, &set, NULL));
	PI("sm.count.after", (int)sig_count);
}

static char cleanup_log[16];

static void
cleanup_tag(void *arg)
{
	strlcat(cleanup_log, (const char *)arg, sizeof cleanup_log);
}

static void *
cleanup_exit_thread(void *arg)
{
	(void)arg;
	pthread_cleanup_push(cleanup_tag, "a");
	pthread_cleanup_push(cleanup_tag, "b");
	pthread_exit((void *)9);
	pthread_cleanup_pop(0);
	pthread_cleanup_pop(0);
	return NULL;
}

static void
cleanup_exit_case(void)
{
	pthread_t t;
	void *v = NULL;

	cleanup_log[0] = 0;
	PI("cx.create.rc", pthread_create(&t, NULL, cleanup_exit_thread, NULL));
	PI("cx.join.rc", pthread_join(t, &v));
	PI("cx.value", (intptr_t)v);
	P("cx.log=%s", cleanup_log);
}

static pthread_mutex_t cancel_m;
static pthread_cond_t cancel_c;
static int cancel_cleanup_calls;

static void
cancel_cleanup(void *arg)
{
	(void)arg;
	cancel_cleanup_calls++;
	pthread_mutex_unlock(&cancel_m);
}

static void *
cancel_wait_thread(void *arg)
{
	(void)arg;
	pthread_mutex_lock(&cancel_m);
	pthread_cleanup_push(cancel_cleanup, NULL);
	pthread_cond_wait(&cancel_c, &cancel_m);
	pthread_cleanup_pop(0);
	pthread_mutex_unlock(&cancel_m);
	return NULL;
}

static void
cancel_cond_case(void)
{
	pthread_t t;

	pthread_mutex_init(&cancel_m, NULL);
	pthread_cond_init(&cancel_c, NULL);
	cancel_cleanup_calls = 0;
	PI("cc.create.rc", pthread_create(&t, NULL, cancel_wait_thread, NULL));
	usleep(20000);
	PI("cc.cancel.rc", pthread_cancel(t));
	PI("cc.join.rc", pthread_join(t, NULL));
	PI("cc.cleanup.calls", cancel_cleanup_calls);
	PI("cc.mutex.trylock.rc", pthread_mutex_trylock(&cancel_m));
	PI("cc.mutex.unlock.rc", pthread_mutex_unlock(&cancel_m));
	pthread_cond_destroy(&cancel_c);
	pthread_mutex_destroy(&cancel_m);
}

static void
main_exit_case(void)
{
	PI("me.before", 1);
	pthread_exit((void *)5);
	PI("me.after", 1);
}

static int
sync_pair(int sv[2])
{
	return socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
}

static void
pshared_mutex_case(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t *m;
	int sv[2];
	pid_t p;
	int st = 0;
	char b = 0;

	m = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	PI("psm.mmap.ok", m != MAP_FAILED);
	if (m == MAP_FAILED)
		return;
	pthread_mutexattr_init(&ma);
	PI("psm.setpshared.rc", pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED));
	PI("psm.init.rc", pthread_mutex_init(m, &ma));
	pthread_mutexattr_destroy(&ma);
	PI("psm.pair.rc", sync_pair(sv));
	p = fork();
	if (p == 0) {
		int r = pthread_mutex_lock(m);
		PI("psm.child.lock_rc", r);
		write(sv[1], "L", 1);
		read(sv[1], &b, 1);
		PI("psm.child.unlock_rc", pthread_mutex_unlock(m));
		write(sv[1], "U", 1);
		_exit(0);
	}
	read(sv[0], &b, 1);
	PI("psm.parent.trylock.busy_rc", pthread_mutex_trylock(m));
	write(sv[0], "G", 1);
	read(sv[0], &b, 1);
	PI("psm.parent.trylock.free_rc", pthread_mutex_trylock(m));
	PI("psm.parent.unlock_rc", pthread_mutex_unlock(m));
	waitpid(p, &st, 0);
	PI("psm.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	close(sv[0]);
	close(sv[1]);
	munmap(m, 4096);
}

static void
pshared_cond_case(void)
{
	pthread_condattr_t ca;
	pthread_mutexattr_t ma;
	pthread_cond_t *c;
	pthread_mutex_t *m;
	struct timespec ts;
	int sv[2];
	pid_t p;
	int st = 0;
	char b = 0;

	c = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	m = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	PI("psc.mmap.ok", c != MAP_FAILED && m != MAP_FAILED);
	if (c == MAP_FAILED || m == MAP_FAILED)
		return;
	pthread_condattr_init(&ca);
	PI("psc.cond.shared_rc", pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED));
	PI("psc.cond.init_rc", pthread_cond_init(c, &ca));
	pthread_condattr_destroy(&ca);
	pthread_mutexattr_init(&ma);
	PI("psc.mutex.shared_rc", pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED));
	PI("psc.mutex.init_rc", pthread_mutex_init(m, &ma));
	pthread_mutexattr_destroy(&ma);
	PI("psc.pair.rc", sync_pair(sv));
	PI("psc.parent.lock_rc", pthread_mutex_lock(m));
	p = fork();
	if (p == 0) {
		PI("psc.child.lock_rc", pthread_mutex_lock(m));
		write(sv[1], "W", 1);
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec += 2;
		PI("psc.child.wait_rc", pthread_cond_timedwait(c, m, &ts));
		PI("psc.child.unlock_rc", pthread_mutex_unlock(m));
		_exit(0);
	}
	PI("psc.parent.unlock_rc", pthread_mutex_unlock(m));
	read(sv[0], &b, 1);
	PI("psc.parent.lock2_rc", pthread_mutex_lock(m));
	PI("psc.parent.signal_rc", pthread_cond_signal(c));
	PI("psc.parent.unlock2_rc", pthread_mutex_unlock(m));
	waitpid(p, &st, 0);
	PI("psc.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	close(sv[0]);
	close(sv[1]);
	munmap(c, 4096);
	munmap(m, 4096);
}

static void
pshared_rwlock_case(void)
{
	pthread_rwlockattr_t ra;
	pthread_rwlock_t *rw;
	int sv[2];
	pid_t p;
	int st = 0;
	char b = 0;

	rw = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	PI("psr.mmap.ok", rw != MAP_FAILED);
	if (rw == MAP_FAILED)
		return;
	pthread_rwlockattr_init(&ra);
	PI("psr.setpshared.rc", pthread_rwlockattr_setpshared(&ra, PTHREAD_PROCESS_SHARED));
	PI("psr.init.rc", pthread_rwlock_init(rw, &ra));
	pthread_rwlockattr_destroy(&ra);
	PI("psr.pair.rc", sync_pair(sv));
	p = fork();
	if (p == 0) {
		PI("psr.child.wrlock_rc", pthread_rwlock_wrlock(rw));
		write(sv[1], "W", 1);
		read(sv[1], &b, 1);
		PI("psr.child.unlock_rc", pthread_rwlock_unlock(rw));
		write(sv[1], "U", 1);
		_exit(0);
	}
	read(sv[0], &b, 1);
	PI("psr.parent.tryrdlock.busy_rc", pthread_rwlock_tryrdlock(rw));
	write(sv[0], "G", 1);
	read(sv[0], &b, 1);
	PI("psr.parent.tryrdlock.free_rc", pthread_rwlock_tryrdlock(rw));
	PI("psr.parent.unlock_rc", pthread_rwlock_unlock(rw));
	waitpid(p, &st, 0);
	PI("psr.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	close(sv[0]);
	close(sv[1]);
	munmap(rw, 4096);
}

static void
run_wave6(void)
{
	run("cond_timeout", cond_timeout_case);
	run("cond_signal_thread_null", cond_signal_thread_null);
	run("equal", equal_case);
	run("mach_roundtrip", mach_roundtrip_case);
	run("jit", jit_case);
	run("cpu_number", cpu_number_case);
	run("sigmask", sigmask_case);
	run("cleanup_exit", cleanup_exit_case);
	run("cancel_cond", cancel_cond_case);
	run("main_exit", main_exit_case);
	run("pshared_mutex", pshared_mutex_case);
	run("pshared_cond", pshared_cond_case);
	run("pshared_rwlock", pshared_rwlock_case);
}

struct thread_facts {
	size_t stacksize;
	int stackaddr_nonnull;
	int main_np;
	int is_threaded;
	uint64_t tid;
	qos_class_t qos;
	int relpri;
	int policy;
	int priority;
	int mach_roundtrip;
};

static void *
facts_thread(void *arg)
{
	struct thread_facts *f = arg;
	struct sched_param sp = { 0 };
	mach_port_t mp;

	f->stacksize = pthread_get_stacksize_np(pthread_self());
	f->stackaddr_nonnull = pthread_get_stackaddr_np(pthread_self()) != NULL;
	f->main_np = pthread_main_np();
	f->is_threaded = pthread_is_threaded_np();
	pthread_threadid_np(NULL, &f->tid);
	f->qos = QOS_CLASS_UNSPECIFIED;
	pthread_get_qos_class_np(pthread_self(), &f->qos, &f->relpri);
	pthread_getschedparam(pthread_self(), &f->policy, &sp);
	f->priority = sp.sched_priority;
	mp = pthread_mach_thread_np(pthread_self());
	f->mach_roundtrip = pthread_from_mach_thread_np(mp) == pthread_self();
	return NULL;
}

static void
thread_facts_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct thread_facts f;
	struct sched_param sp = { 0 };
	uint64_t mtid = 0;
	int pol = -1;

	memset(&f, 0, sizeof f);
	PI("tf.main.tid.rc", pthread_threadid_np(NULL, &mtid));
	pthread_attr_init(&a);
	PI("tf.qos.set.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_UTILITY, 0));
	PI("tf.create.rc", pthread_create(&t, &a, facts_thread, &f));
	PI("tf.join.rc", pthread_join(t, NULL));
	PI("tf.main_np", f.main_np);
	PI("tf.is_threaded", f.is_threaded);
	PI("tf.stackaddr_nonnull", f.stackaddr_nonnull);
	PI("tf.stacksize_positive", f.stacksize > 0);
	PI("tf.stacksize_page_multiple", (f.stacksize % 4096) == 0);
	PI("tf.tid_differs_main", f.tid != mtid);
	PI("tf.qos", f.qos);
	PI("tf.relpri", f.relpri);
	PI("tf.policy", f.policy);
	PI("tf.priority", f.priority);
	PI("tf.mach_roundtrip", f.mach_roundtrip);
	PI("tf.getsched.main.rc", pthread_getschedparam(pthread_self(), &pol, &sp));
	PI("tf.getsched.main.policy", pol);
	PI("tf.getsched.main.priority", sp.sched_priority);
	pthread_attr_destroy(&a);
}

static void
custom_stack_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct stack_info si;
	static char stack[131072] __attribute__((aligned(16384)));
	size_t gs = 0;

	memset(&si, 0, sizeof si);
	pthread_attr_init(&a);
	PI("cst.setstack.rc", pthread_attr_setstack(&a, stack, sizeof stack));
	PI("cst.getguard.rc", pthread_attr_getguardsize(&a, &gs));
	P("cst.getguard=%zu", gs);
	PI("cst.create.rc", pthread_create(&t, &a, stack_thread, &si));
	PI("cst.join.rc", pthread_join(t, NULL));
	P("cst.got=%zu", si.size);
	PI("cst.addr_nonnull", si.addr_nonnull);
	pthread_attr_destroy(&a);
}

static void
stack_sizes_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct stack_info si;
	size_t ss = 0;
	void *sa = NULL;

	memset(&si, 0, sizeof si);
	pthread_attr_init(&a);
	PI("ss.min.set.rc", pthread_attr_setstacksize(&a, 16384));
	PI("ss.min.get.rc", pthread_attr_getstacksize(&a, &ss));
	P("ss.min.get=%zu", ss);
	PI("ss.min.create.rc", pthread_create(&t, &a, stack_thread, &si));
	PI("ss.min.join.rc", pthread_join(t, NULL));
	P("ss.min.got=%zu", si.size);

	si.size = 0;
	PI("ss.round.set.rc", pthread_attr_setstacksize(&a, 8192));
	PI("ss.round.get.rc", pthread_attr_getstacksize(&a, &ss));
	P("ss.round.get=%zu", ss);
	PI("ss.round.getstack.rc", pthread_attr_getstack(&a, &sa, &ss));
	P("ss.round.getstack=%zu", ss);
	PI("ss.round.create.rc", pthread_create(&t, &a, stack_thread, &si));
	PI("ss.round.join.rc", pthread_join(t, NULL));
	P("ss.round.got=%zu", si.size);

	PI("ss.multi.set.rc", pthread_attr_setstacksize(&a, 20480));
	PI("ss.multi.getstack.rc", pthread_attr_getstack(&a, &sa, &ss));
	P("ss.multi.getstack=%zu", ss);
	pthread_attr_destroy(&a);
}

static pthread_once_t fork_once = PTHREAD_ONCE_INIT;
static int fork_once_count;

static void
fork_once_body(void)
{
	fork_once_count++;
}

static void
once_fork_case(void)
{
	pid_t p;
	int st = 0;

	PI("of.first.rc", pthread_once(&fork_once, fork_once_body));
	p = fork();
	if (p == 0) {
		PI("of.child.once.rc", pthread_once(&fork_once, fork_once_body));
		PI("of.child.count", fork_once_count);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("of.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("of.parent.count", fork_once_count);
}

static void
suspended_create_case(void)
{
	pthread_t t;
	void *v = NULL;
	mach_port_t mp;

	PI("sc.create.rc", pthread_create_suspended_np(&t, NULL, plain_thread, NULL));
	mp = pthread_mach_thread_np(t);
	PI("sc.mach_nonzero", mp != 0);
	PI("sc.resume.rc", thread_resume(mp));
	PI("sc.join.rc", pthread_join(t, &v));
	PI("sc.value", (intptr_t)v);
}

static pthread_mutex_t atfork_lock_m;

static void
af_prepare_lock(void)
{
	pthread_mutex_lock(&atfork_lock_m);
}

static void
af_parent_unlock(void)
{
	pthread_mutex_unlock(&atfork_lock_m);
}

static void
af_child_unlock(void)
{
	pthread_mutex_unlock(&atfork_lock_m);
}

static void
atfork_lock_case(void)
{
	pid_t p;
	int st = 0;

	pthread_mutex_init(&atfork_lock_m, NULL);
	PI("afl.reg.rc", pthread_atfork(af_prepare_lock, af_parent_unlock, af_child_unlock));
	p = fork();
	if (p == 0) {
		PI("afl.child.trylock.rc", pthread_mutex_trylock(&atfork_lock_m));
		PI("afl.child.unlock.rc", pthread_mutex_unlock(&atfork_lock_m));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("afl.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("afl.parent.trylock.rc", pthread_mutex_trylock(&atfork_lock_m));
	PI("afl.parent.unlock.rc", pthread_mutex_unlock(&atfork_lock_m));
	pthread_mutex_destroy(&atfork_lock_m);
}

static void
attr_more(void)
{
	pthread_attr_t a;
	static char stack[32768] __attribute__((aligned(16384)));
	size_t ss = 0, gs = 0;

	pthread_attr_init(&a);
	PI("am.setstackaddr.null.rc", pthread_attr_setstackaddr(&a, NULL));
	PI("am.setstack.rc", pthread_attr_setstack(&a, stack, sizeof stack));
	PI("am.getguard.after_stack.rc", pthread_attr_getguardsize(&a, &gs));
	P("am.getguard.after_stack=%zu", gs);
	PI("am.setstacksize.after_stack.rc", pthread_attr_setstacksize(&a, 32768));
	PI("am.getstacksize.after_stack.rc", pthread_attr_getstacksize(&a, &ss));
	P("am.getstacksize.after_stack=%zu", ss);
	PI("am.destroy.rc", pthread_attr_destroy(&a));
}

static void
mutex_invalid_attr(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;

	pthread_mutexattr_init(&ma);
	PI("mi.settype.rc", pthread_mutexattr_settype(&ma, 99));
	PI("mi.init.rc", pthread_mutex_init(&m, &ma));
	if (pthread_mutex_init(&m, &ma) == 0)
		PI("mi.destroy.rc", pthread_mutex_destroy(&m));
	pthread_mutexattr_destroy(&ma);

	pthread_mutex_init(&m, NULL);
	pthread_mutex_destroy(&m);
	PI("mi.lock.destroyed.rc", pthread_mutex_lock(&m));
	PI("mi.unlock.destroyed.rc", pthread_mutex_unlock(&m));
}

static void
rwlockattr_more(void)
{
	pthread_rwlockattr_t ra;
	int v = -1;

	pthread_rwlockattr_init(&ra);
	PI("rwa.destroy.rc", pthread_rwlockattr_destroy(&ra));
	PI("rwa.getpshared.after.rc", pthread_rwlockattr_getpshared(&ra, &v));
	PI("rwa.getpshared.after", v);
	PI("rwa.setpshared.after.rc", pthread_rwlockattr_setpshared(&ra, PTHREAD_PROCESS_PRIVATE));
	PI("rwa.destroy.again.rc", pthread_rwlockattr_destroy(&ra));
}

static void
kill_joined_case(void)
{
	pthread_t t;
	void *v = NULL;

	PI("kj.create.rc", pthread_create(&t, NULL, plain_thread, NULL));
	PI("kj.join.rc", pthread_join(t, &v));
	PI("kj.kill.rc", pthread_kill(t, 0));
	PI("kj.detach.rc", pthread_detach(t));
}

static void
concurrency_zero_case(void)
{
	PI("cz.set0.rc", pthread_setconcurrency(0));
	PI("cz.get0", pthread_getconcurrency());
	PI("cz.setneg.rc", pthread_setconcurrency(-1));
	PI("cz.getneg", pthread_getconcurrency());
	PI("cz.set3.rc", pthread_setconcurrency(3));
	PI("cz.get3", pthread_getconcurrency());
	pthread_yield_np();
	PI("cz.yield.done", 1);
}

static void
name_fork_case(void)
{
	pid_t p;
	int st = 0;
	char buf[64];

	PI("nf.set.rc", pthread_setname_np("c163parent"));
	p = fork();
	if (p == 0) {
		memset(buf, 0, sizeof buf);
		PI("nf.child.get.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
		P("nf.child.name=%s", buf);
		PI("nf.child.set.rc", pthread_setname_np("c163child"));
		memset(buf, 0, sizeof buf);
		PI("nf.child.get2.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
		P("nf.child.name2=%s", buf);
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("nf.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	memset(buf, 0, sizeof buf);
	PI("nf.parent.get.rc", pthread_getname_np(pthread_self(), buf, sizeof buf));
	P("nf.parent.name=%s", buf);
}

static void
name_truncate_case(void)
{
	char buf[8];

	PI("nt.set.rc", pthread_setname_np("abcdefgh"));
	memset(buf, 0x55, sizeof buf);
	PI("nt.get2.rc", pthread_getname_np(pthread_self(), buf, 2));
	P("nt.get2.str=%s", buf);
	memset(buf, 0x55, sizeof buf);
	PI("nt.get3.rc", pthread_getname_np(pthread_self(), buf, 3));
	P("nt.get3.str=%s", buf);
}

static void
run_wave7(void)
{
	run("thread_facts", thread_facts_case);
	run("custom_stack", custom_stack_case);
	run("stack_sizes", stack_sizes_case);
	run("once_fork", once_fork_case);
	run("suspended_create", suspended_create_case);
	run("atfork_lock", atfork_lock_case);
	run("attr_more", attr_more);
	run("mutex_invalid_attr", mutex_invalid_attr);
	run("rwlockattr_more", rwlockattr_more);
	run("kill_joined", kill_joined_case);
	run("concurrency_zero", concurrency_zero_case);
	run("name_fork", name_fork_case);
	run("name_truncate", name_truncate_case);
}

static void
mutex_legacy_case(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	int type = -1;

	_pthread_mutex_enable_legacy_mode();
	pthread_mutex_init(&m, NULL);
	PI("ml.normal.try1", pthread_mutex_trylock(&m));
	PI("ml.normal.try2", pthread_mutex_trylock(&m));
	PI("ml.normal.unlock1", pthread_mutex_unlock(&m));
	PI("ml.normal.unlock2", pthread_mutex_unlock(&m));
	pthread_mutex_destroy(&m);

	pthread_mutexattr_init(&ma);
	PI("ml.ec.settype", pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK));
	PI("ml.ec.gettype", (pthread_mutexattr_gettype(&ma, &type), type));
	pthread_mutex_init(&m, &ma);
	PI("ml.ec.lock1", pthread_mutex_lock(&m));
	PI("ml.ec.lock2", pthread_mutex_lock(&m));
	PI("ml.ec.try", pthread_mutex_trylock(&m));
	PI("ml.ec.unlock1", pthread_mutex_unlock(&m));
	PI("ml.ec.unlock2", pthread_mutex_unlock(&m));
	pthread_mutex_destroy(&m);

	PI("ml.rec.settype", pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE));
	pthread_mutex_init(&m, &ma);
	PI("ml.rec.lock1", pthread_mutex_lock(&m));
	PI("ml.rec.lock2", pthread_mutex_lock(&m));
	PI("ml.rec.try", pthread_mutex_trylock(&m));
	PI("ml.rec.unlock1", pthread_mutex_unlock(&m));
	PI("ml.rec.unlock2", pthread_mutex_unlock(&m));
	PI("ml.rec.unlock3", pthread_mutex_unlock(&m));
	PI("ml.rec.unlock4", pthread_mutex_unlock(&m));
	pthread_mutex_destroy(&m);
	pthread_mutexattr_destroy(&ma);
}

static void
attr_stackaddr_case(void)
{
	pthread_attr_t a;
	void *sa = NULL;
	size_t ss = 12345;
	static char region[4096];

	pthread_attr_init(&a);
	PI("asa.get.default.rc", pthread_attr_getstackaddr(&a, &sa));
	PI("asa.get.default.null", sa == NULL);
	PI("asa.set.rc", pthread_attr_setstackaddr(&a, region));
	sa = NULL;
	PI("asa.get.rc", pthread_attr_getstackaddr(&a, &sa));
	PI("asa.get.same", sa == region);
	sa = NULL;
	ss = 0;
	PI("asa.getstack.rc", pthread_attr_getstack(&a, &sa, &ss));
	PI("asa.getstack.addr_same", sa == region);
	PI("asa.getstack.size", ss);
	PI("asa.destroy.rc", pthread_attr_destroy(&a));
}

static void
qos_override_case(void)
{
	pthread_override_t ov;
	qos_class_t qc = QOS_CLASS_UNSPECIFIED;
	int rp = -1;

	ov = pthread_override_qos_class_start_np(pthread_self(), QOS_CLASS_UTILITY, 0);
	PI("qo.start.nonnull", ov != NULL);
	PI("qo.get.rc", pthread_get_qos_class_np(pthread_self(), &qc, &rp));
	PI("qo.get.class", qc);
	PI("qo.get.relpri", rp);
	PI("qo.end.rc", pthread_override_qos_class_end_np(ov));
	qc = QOS_CLASS_UNSPECIFIED;
	rp = -1;
	PI("qo.get2.rc", pthread_get_qos_class_np(pthread_self(), &qc, &rp));
	PI("qo.get2.class", qc);
	PI("qo.start.bad.null", pthread_override_qos_class_start_np(pthread_self(),
	    (qos_class_t)99, 0) == NULL);
}

static int intro_events[8];

static void
intro_hook(unsigned int event, pthread_t thread, void *start, size_t size)
{
	(void)thread;
	(void)start;
	(void)size;
	if (event < 8)
		intro_events[event]++;
}

static void *
intro_thread(void *arg)
{
	(void)arg;
	return NULL;
}

static void
introspection_case(void)
{
	pthread_introspection_hook_t old;
	pthread_t t;

	memset(intro_events, 0, sizeof intro_events);
	old = pthread_introspection_hook_install(intro_hook);
	PI("in.install.nonnull", old != NULL);
	PI("in.create.rc", pthread_create(&t, NULL, intro_thread, NULL));
	PI("in.join.rc", pthread_join(t, NULL));
	PI("in.ev.create", intro_events[PTHREAD_INTROSPECTION_THREAD_CREATE]);
	PI("in.ev.start", intro_events[PTHREAD_INTROSPECTION_THREAD_START]);
	PI("in.ev.terminate", intro_events[PTHREAD_INTROSPECTION_THREAD_TERMINATE]);
	PI("in.ev.destroy", intro_events[PTHREAD_INTROSPECTION_THREAD_DESTROY]);
	(void)pthread_introspection_hook_install(old);
}

static pthread_mutex_t cp_m;
static pthread_cond_t cp_c;
static int cp_ready, cp_go;

static void *
cp_thread(void *arg)
{
	(void)arg;
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, NULL);
	pthread_mutex_lock(&cp_m);
	cp_ready = 1;
	pthread_cond_signal(&cp_c);
	while (!cp_go)
		pthread_cond_wait(&cp_c, &cp_m);
	pthread_mutex_unlock(&cp_m);
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	pthread_testcancel();
	return (void *)1;
}

static void
cancel_pending_case(void)
{
	pthread_t t;
	void *v = NULL;

	pthread_mutex_init(&cp_m, NULL);
	pthread_cond_init(&cp_c, NULL);
	cp_ready = cp_go = 0;
	PI("cp.create.rc", pthread_create(&t, NULL, cp_thread, NULL));
	pthread_mutex_lock(&cp_m);
	while (!cp_ready)
		pthread_cond_wait(&cp_c, &cp_m);
	pthread_mutex_unlock(&cp_m);
	PI("cp.cancel.rc", pthread_cancel(t));
	pthread_mutex_lock(&cp_m);
	cp_go = 1;
	pthread_cond_signal(&cp_c);
	pthread_mutex_unlock(&cp_m);
	PI("cp.join.rc", pthread_join(t, &v));
	PI("cp.canceled", v == PTHREAD_CANCELED);
	pthread_cond_destroy(&cp_c);
	pthread_mutex_destroy(&cp_m);
}

struct try_hold_arg {
	pthread_mutex_t *target;
	struct handshake *h;
	int lock_rc;
};

static void *
try_hold_thread(void *arg)
{
	struct try_hold_arg *o = arg;

	o->lock_rc = pthread_mutex_lock(o->target);
	pthread_mutex_lock(&o->h->m);
	o->h->ready = 1;
	pthread_cond_signal(&o->h->c);
	while (!o->h->go)
		pthread_cond_wait(&o->h->c, &o->h->m);
	pthread_mutex_unlock(&o->h->m);
	pthread_mutex_unlock(o->target);
	return NULL;
}

static void
mutex_trylock_held(void)
{
	pthread_mutexattr_t ma;
	pthread_mutex_t m;
	struct handshake h;
	struct try_hold_arg o;
	pthread_t t;
	int types[] = {PTHREAD_MUTEX_NORMAL, PTHREAD_MUTEX_ERRORCHECK,
	    PTHREAD_MUTEX_RECURSIVE};

	pthread_mutexattr_init(&ma);
	for (unsigned i = 0; i < sizeof types / sizeof types[0]; i++) {
		pthread_mutexattr_settype(&ma, types[i]);
		pthread_mutex_init(&m, &ma);
		pthread_mutex_init(&h.m, NULL);
		pthread_cond_init(&h.c, NULL);
		h.ready = h.go = 0;
		o.target = &m;
		o.h = &h;
		o.lock_rc = -1;
		PI("mth.create.rc", pthread_create(&t, NULL, try_hold_thread, &o));
		pthread_mutex_lock(&h.m);
		while (!h.ready)
			pthread_cond_wait(&h.c, &h.m);
		pthread_mutex_unlock(&h.m);
		PI("mth.holder.lock_rc", o.lock_rc);
		PI("mth.trylock.rc", pthread_mutex_trylock(&m));
		pthread_mutex_lock(&h.m);
		h.go = 1;
		pthread_cond_signal(&h.c);
		pthread_mutex_unlock(&h.m);
		PI("mth.join.rc", pthread_join(t, NULL));
		PI("mth.destroy.rc", pthread_mutex_destroy(&m));
		pthread_cond_destroy(&h.c);
		pthread_mutex_destroy(&h.m);
	}
	pthread_mutexattr_destroy(&ma);
}

static void
misc_wave8(void)
{
	pthread_cond_t c;
	pthread_mutex_t m;
	struct timespec ts;
	sigset_t set;
	int old = -1;

	PI("m8.sigmask.bad.rc", pthread_sigmask(99, NULL, &set));
	PI("m8.cancelstate.bad.rc", pthread_setcancelstate(99, &old));
	PI("m8.cancelstate.old", old);

	pthread_cond_init(&c, NULL);
	pthread_mutex_init(&m, NULL);
	pthread_mutex_lock(&m);
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	PI("m8.condrel.badnsec.rc", pthread_cond_timedwait_relative_np(&c, &m, &ts));
	PI("m8.condrel.mutex_reacquired", pthread_mutex_trylock(&m) == EBUSY);
	pthread_mutex_unlock(&m);
	pthread_cond_destroy(&c);
	pthread_mutex_destroy(&m);

	{
		struct {
			uintptr_t next;
			uintptr_t ret;
		} frame = {0, 0x1234};
		uintptr_t ra = 0;
		PI("m8.frame.rc", pthread_stack_frame_decode_np((uintptr_t)&frame, &ra));
		PI("m8.frame.ra", ra == 0x1234);
	}
	pthread_yield_np();
	PI("m8.yield.done", 1);
}

static void
run_wave8(void)
{
	run("mutex_legacy", mutex_legacy_case);
	run("attr_stackaddr", attr_stackaddr_case);
	run("qos_override", qos_override_case);
	run("introspection", introspection_case);
	run("cancel_pending", cancel_pending_case);
	run("mutex_trylock_held", mutex_trylock_held);
	run("misc_wave8", misc_wave8);
}

static void
main_cleanup_handler(void *arg)
{
	P("mec.cleanup=%s", (const char *)arg);
}

static void
main_exit_cleanup_case(void)
{
	pthread_cleanup_push(main_cleanup_handler, "x");
	PI("mec.before", 1);
	pthread_exit((void *)5);
	pthread_cleanup_pop(0);
	PI("mec.after", 1);
}

static void
stack_limits_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	void *v = NULL;
	static char region[65536] __attribute__((aligned(4096)));
	int rc;

	pthread_attr_init(&a);
	PI("sl.min.set.rc", pthread_attr_setstacksize(&a, PTHREAD_STACK_MIN));
	rc = pthread_create(&t, &a, plain_thread, NULL);
	PI("sl.min.create.rc", rc);
	if (rc == 0)
		PI("sl.min.join.rc", pthread_join(t, &v));
	pthread_attr_destroy(&a);

	pthread_attr_init(&a);
	PI("sl.guard.setstack.rc", pthread_attr_setstack(&a, region, sizeof region));
	PI("sl.guard.setguard.rc", pthread_attr_setguardsize(&a, sizeof region));
	rc = pthread_create(&t, &a, plain_thread, NULL);
	PI("sl.guard.create.rc", rc);
	if (rc == 0)
		PI("sl.guard.join.rc", pthread_join(t, &v));
	pthread_attr_destroy(&a);

	pthread_attr_init(&a);
	PI("sl.unaligned.setstack.rc", pthread_attr_setstack(&a, region + 1, 32768));
	rc = pthread_create(&t, &a, plain_thread, NULL);
	PI("sl.unaligned.create.rc", rc);
	if (rc == 0)
		PI("sl.unaligned.join.rc", pthread_join(t, &v));
	pthread_attr_destroy(&a);
}

static pthread_mutex_t cw_m;
static pthread_cond_t cw_c, cw_r;
static int cw_waiting, cw_woken;

static void *
cw_thread(void *arg)
{
	(void)arg;
	pthread_mutex_lock(&cw_m);
	cw_waiting++;
	pthread_cond_signal(&cw_r);
	pthread_cond_wait(&cw_c, &cw_m);
	cw_woken++;
	pthread_mutex_unlock(&cw_m);
	return NULL;
}

static void
cond_waiters_case(void)
{
	enum { NW = 3 };
	pthread_t t[NW];

	pthread_mutex_init(&cw_m, NULL);
	pthread_cond_init(&cw_c, NULL);
	pthread_cond_init(&cw_r, NULL);
	cw_waiting = cw_woken = 0;
	for (int i = 0; i < NW; i++)
		PI("cw.create.rc", pthread_create(&t[i], NULL, cw_thread, NULL));
	pthread_mutex_lock(&cw_m);
	while (cw_waiting < NW)
		pthread_cond_wait(&cw_r, &cw_m);
	PI("cw.waiting", cw_waiting);
	PI("cw.destroy_busy.rc", pthread_cond_destroy(&cw_c));
	PI("cw.broadcast.rc", pthread_cond_broadcast(&cw_c));
	pthread_mutex_unlock(&cw_m);
	for (int i = 0; i < NW; i++)
		PI("cw.join.rc", pthread_join(t[i], NULL));
	PI("cw.woken", cw_woken);
	PI("cw.destroy.rc", pthread_cond_destroy(&cw_c));
	pthread_cond_destroy(&cw_r);
	pthread_mutex_destroy(&cw_m);
}

static pthread_key_t td_keys[3];
static char td_log[8];
static int td_n;

static void
td_destructor(void *v)
{
	td_log[td_n++] = (char)(intptr_t)v;
	td_log[td_n] = 0;
}

static void *
td_thread(void *arg)
{
	(void)arg;
	for (int i = 0; i < 3; i++)
		pthread_setspecific(td_keys[i], (void *)(intptr_t)('a' + i));
	return NULL;
}

static void
tls_destructor_order_case(void)
{
	pthread_t t;

	td_n = 0;
	td_log[0] = 0;
	for (int i = 0; i < 3; i++)
		PI("tdo.key.rc", pthread_key_create(&td_keys[i], td_destructor));
	PI("tdo.create.rc", pthread_create(&t, NULL, td_thread, NULL));
	PI("tdo.join.rc", pthread_join(t, NULL));
	P("tdo.log=%s", td_log);
	for (int i = 0; i < 3; i++)
		PI("tdo.delete.rc", pthread_key_delete(td_keys[i]));
}

static pthread_mutex_t cs_m;
static int cs_started;
static int cs_cancel_rc;

static void *
cs_thread(void *arg)
{
	(void)arg;
	pthread_mutex_lock(&cs_m);
	cs_started = 1;
	pthread_mutex_unlock(&cs_m);
	cs_cancel_rc = pthread_cancel(pthread_self());
	pthread_testcancel();
	return (void *)1;
}

static void
cancel_self_case(void)
{
	pthread_t t;
	void *v = NULL;

	pthread_mutex_init(&cs_m, NULL);
	cs_started = 0;
	cs_cancel_rc = -1;
	PI("cs.create.rc", pthread_create(&t, NULL, cs_thread, NULL));
	pthread_mutex_lock(&cs_m);
	while (!cs_started) {
		pthread_mutex_unlock(&cs_m);
		sched_yield();
		pthread_mutex_lock(&cs_m);
	}
	pthread_mutex_unlock(&cs_m);
	PI("cs.join.rc", pthread_join(t, &v));
	PI("cs.cancel_rc", cs_cancel_rc);
	PI("cs.canceled", v == PTHREAD_CANCELED);
	pthread_mutex_destroy(&cs_m);
}

static int sm_old_blocked, sm_new_blocked;

static void *
sm_thread(void *arg)
{
	sigset_t set, old, cur;

	(void)arg;
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	pthread_sigmask(SIG_BLOCK, &set, &old);
	sm_old_blocked = sigismember(&old, SIGUSR1);
	pthread_sigmask(SIG_BLOCK, NULL, &cur);
	sm_new_blocked = sigismember(&cur, SIGUSR1);
	return NULL;
}

static void
sigmask_thread_case(void)
{
	pthread_t t;
	sigset_t cur;

	PI("smt.create.rc", pthread_create(&t, NULL, sm_thread, NULL));
	PI("smt.join.rc", pthread_join(t, NULL));
	PI("smt.old_blocked", sm_old_blocked);
	PI("smt.new_blocked", sm_new_blocked);
	pthread_sigmask(SIG_BLOCK, NULL, &cur);
	PI("smt.main_blocked", sigismember(&cur, SIGUSR1));
}

static void
cond_invalid_case(void)
{
	pthread_cond_t c = PTHREAD_COND_INITIALIZER;
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	struct timespec ts;

	pthread_mutex_lock(&m);
	ts.tv_sec = 0;
	ts.tv_nsec = -1;
	PI("ci.neg_nsec.rc", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_sec = -1;
	ts.tv_nsec = 0;
	PI("ci.neg_sec.rc", pthread_cond_timedwait(&c, &m, &ts));
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	PI("ci.big_nsec.rc", pthread_cond_timedwait(&c, &m, &ts));
	pthread_mutex_unlock(&m);
}

static void
run_wave9(void)
{
	run("main_exit_cleanup", main_exit_cleanup_case);
	run("stack_limits", stack_limits_case);
	run("cond_waiters", cond_waiters_case);
	run("tls_destructor_order", tls_destructor_order_case);
	run("cancel_self", cancel_self_case);
	run("sigmask_thread", sigmask_thread_case);
	run("cond_invalid", cond_invalid_case);
}

static pthread_mutex_t st_m;
static pthread_cond_t st_c, st_r;
static int st_waiting;
static int st_woken[2];

static void *
st_thread(void *arg)
{
	int id = (int)(intptr_t)arg;

	pthread_mutex_lock(&st_m);
	st_waiting++;
	pthread_cond_signal(&st_r);
	pthread_cond_wait(&st_c, &st_m);
	st_woken[id] = 1;
	pthread_mutex_unlock(&st_m);
	return NULL;
}

static void
signal_thread_target_case(void)
{
	pthread_t t[2];
	int spins = 0;

	pthread_mutex_init(&st_m, NULL);
	pthread_cond_init(&st_c, NULL);
	pthread_cond_init(&st_r, NULL);
	st_waiting = st_woken[0] = st_woken[1] = 0;
	PI("stt.create0.rc", pthread_create(&t[0], NULL, st_thread, (void *)0));
	PI("stt.create1.rc", pthread_create(&t[1], NULL, st_thread, (void *)1));
	pthread_mutex_lock(&st_m);
	while (st_waiting < 2)
		pthread_cond_wait(&st_r, &st_m);
	PI("stt.signal_thread.rc", pthread_cond_signal_thread_np(&st_c, t[1]));
	while (st_woken[0] + st_woken[1] == 0 && spins < 100000) {
		pthread_mutex_unlock(&st_m);
		sched_yield();
		pthread_mutex_lock(&st_m);
		spins++;
	}
	PI("stt.woken0", st_woken[0]);
	PI("stt.woken1", st_woken[1]);
	PI("stt.broadcast.rc", pthread_cond_broadcast(&st_c));
	pthread_mutex_unlock(&st_m);
	PI("stt.join0.rc", pthread_join(t[0], NULL));
	PI("stt.join1.rc", pthread_join(t[1], NULL));
	PI("stt.final0", st_woken[0]);
	PI("stt.final1", st_woken[1]);
	pthread_cond_destroy(&st_r);
	pthread_cond_destroy(&st_c);
	pthread_mutex_destroy(&st_m);
}

static char qt_class;
static int qt_has;

static void *
qt_thread(void *arg)
{
	qos_class_t qc = QOS_CLASS_UNSPECIFIED;
	int rp = -1;

	(void)arg;
	if (pthread_get_qos_class_np(pthread_self(), &qc, &rp) == 0) {
		qt_class = (char)qc;
		qt_has = 1;
	}
	return NULL;
}

static void
qos_thread_attr_case(void)
{
	pthread_attr_t a;
	pthread_t t;

	qt_class = 0;
	qt_has = 0;
	pthread_attr_init(&a);
	PI("qt.set.rc", pthread_attr_set_qos_class_np(&a, QOS_CLASS_BACKGROUND, 0));
	PI("qt.create.rc", pthread_create(&t, &a, qt_thread, NULL));
	PI("qt.join.rc", pthread_join(t, NULL));
	PI("qt.has", qt_has);
	PI("qt.class", qt_class);
	pthread_attr_destroy(&a);
}

static int sc_policy;
static int sc_prio;

static void *
sc_thread(void *arg)
{
	struct sched_param sp;
	int pol = -1;

	(void)arg;
	if (pthread_getschedparam(pthread_self(), &pol, &sp) == 0) {
		sc_policy = pol;
		sc_prio = sp.sched_priority;
	}
	return NULL;
}

static void
sched_created_case(void)
{
	pthread_attr_t a;
	pthread_t t;
	struct sched_param sp;

	memset(&sp, 0, sizeof sp);
	sc_policy = -1;
	sc_prio = -1;
	pthread_attr_init(&a);
	PI("sch.inherit.set.rc", pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED));
	PI("sch.policy.set.rc", pthread_attr_setschedpolicy(&a, SCHED_OTHER));
	PI("sch.param.set.rc", pthread_attr_setschedparam(&a, &sp));
	PI("sch.create.rc", pthread_create(&t, &a, sc_thread, NULL));
	PI("sch.join.rc", pthread_join(t, NULL));
	PI("sch.policy", sc_policy);
	PI("sch.prio", sc_prio);
	pthread_attr_destroy(&a);
}

static pthread_mutex_t kg_m;
static pthread_cond_t kg_c;
static int kg_ready, kg_go, kg_sig;

static void *
kg_thread(void *arg)
{
	sigset_t set;
	int sig = -1;

	(void)arg;
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	pthread_sigmask(SIG_BLOCK, &set, NULL);
	pthread_mutex_lock(&kg_m);
	kg_ready = 1;
	pthread_cond_signal(&kg_c);
	while (!kg_go)
		pthread_cond_wait(&kg_c, &kg_m);
	pthread_mutex_unlock(&kg_m);
	if (sigwait(&set, &sig) == 0)
		kg_sig = sig;
	return NULL;
}

static void
kill_other_thread_case(void)
{
	pthread_t t;

	pthread_mutex_init(&kg_m, NULL);
	pthread_cond_init(&kg_c, NULL);
	kg_ready = kg_go = 0;
	kg_sig = -1;
	PI("kg.create.rc", pthread_create(&t, NULL, kg_thread, NULL));
	pthread_mutex_lock(&kg_m);
	while (!kg_ready)
		pthread_cond_wait(&kg_c, &kg_m);
	pthread_mutex_unlock(&kg_m);
	PI("kg.kill.rc", pthread_kill(t, SIGUSR2));
	pthread_mutex_lock(&kg_m);
	kg_go = 1;
	pthread_cond_signal(&kg_c);
	pthread_mutex_unlock(&kg_m);
	PI("kg.join.rc", pthread_join(t, NULL));
	PI("kg.sig", kg_sig);
	pthread_cond_destroy(&kg_c);
	pthread_mutex_destroy(&kg_m);
}

static pthread_key_t tn_key;
static int tn_calls;

static void
tn_destructor(void *v)
{
	(void)v;
	tn_calls++;
}

static void *
tn_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(tn_key, NULL);
	return NULL;
}

static void
tls_null_destructor_case(void)
{
	pthread_t t;

	tn_calls = 0;
	PI("tn.key.rc", pthread_key_create(&tn_key, tn_destructor));
	PI("tn.create.rc", pthread_create(&t, NULL, tn_thread, NULL));
	PI("tn.join.rc", pthread_join(t, NULL));
	PI("tn.calls", tn_calls);
	PI("tn.delete.rc", pthread_key_delete(tn_key));
}

static void
run_wave10(void)
{
	run("signal_thread_target", signal_thread_target_case);
	run("qos_thread_attr", qos_thread_attr_case);
	run("sched_created", sched_created_case);
	run("kill_other_thread", kill_other_thread_case);
	run("tls_null_destructor", tls_null_destructor_case);
}

static void
post_join_ops_case(void)
{
	pthread_t t;
	void *v = NULL;
	char buf[32];
	int pol = -1;
	struct sched_param sp;

	PI("pj.create.rc", pthread_create(&t, NULL, plain_thread, NULL));
	PI("pj.join.rc", pthread_join(t, &v));
	memset(buf, 0, sizeof buf);
	PI("pj.getname.rc", pthread_getname_np(t, buf, sizeof buf));
	PI("pj.mach_nonzero", pthread_mach_thread_np(t) != 0);
	PI("pj.detach.rc", pthread_detach(t));
	PI("pj.kill.rc", pthread_kill(t, 0));
	PI("pj.cancel.rc", pthread_cancel(t));
	PI("pj.getsched.rc", pthread_getschedparam(t, &pol, &sp));
	PI("pj.setsched.rc", pthread_setschedparam(t, SCHED_OTHER, &sp));
	PI("pj.stacksize_pos", pthread_get_stacksize_np(t) > 0);
	PI("pj.stackaddr_nonnull", pthread_get_stackaddr_np(t) != NULL);
}

static void
fork_rwlock_cond_case(void)
{
	pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER;
	pthread_cond_t c = PTHREAD_COND_INITIALIZER;
	pid_t p;
	int st = 0;

	PI("frc.rdlock.rc", pthread_rwlock_rdlock(&rw));
	p = fork();
	if (p == 0) {
		PI("frc.child.trywrlock.rc", pthread_rwlock_trywrlock(&rw));
		PI("frc.child.tryrdlock.rc", pthread_rwlock_tryrdlock(&rw));
		PI("frc.child.unlock.rc", pthread_rwlock_unlock(&rw));
		PI("frc.child.cond_signal.rc", pthread_cond_signal(&c));
		_exit(0);
	}
	waitpid(p, &st, 0);
	PI("frc.child.exit", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	PI("frc.unlock.rc", pthread_rwlock_unlock(&rw));
}

static void *
forker_thread2(void *arg)
{
	pthread_mutex_t *m = arg;
	pid_t p;
	int st = 0;

	p = fork();
	if (p == 0)
		_exit(pthread_mutex_trylock(m) & 0x7f);
	waitpid(p, &st, 0);
	return (void *)(intptr_t)(WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

static void
fork_from_thread_mutex_case(void)
{
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
	pthread_t t;
	int child_try = -1;
	void *v = NULL;

	PI("ffm.lock.rc", pthread_mutex_lock(&m));
	PI("ffm.create.rc", pthread_create(&t, NULL, forker_thread2, &m));
	PI("ffm.join.rc", pthread_join(t, &v));
	child_try = (int)(intptr_t)v;
	PI("ffm.child.trylock", child_try);
	PI("ffm.unlock.rc", pthread_mutex_unlock(&m));
}

static void
key_deleted_get_case(void)
{
	pthread_key_t k;
	void *v;

	PI("kdg.key.rc", pthread_key_create(&k, NULL));
	PI("kdg.set.rc", pthread_setspecific(k, (void *)55));
	PI("kdg.delete.rc", pthread_key_delete(k));
	v = pthread_getspecific(k);
	PI("kdg.get.null", v == NULL);
	PI("kdg.get.value", (intptr_t)v);
}

static void
run_wave11(void)
{
	run("post_join_ops", post_join_ops_case);
	run("fork_rwlock_cond", fork_rwlock_cond_case);
	run("fork_from_thread_mutex", fork_from_thread_mutex_case);
	run("key_deleted_get", key_deleted_get_case);
}

static void
run_all(void)
{
	run("attr_defaults", attr_defaults);
	run("attr_edges", attr_edges);
	run("attr_stack", attr_stack);
	run("mutexattr_basics", mutexattr_basics);
	run("mutex_behaviour", mutex_behaviour);
	run("cond_rwlock_attrs", cond_rwlock_attrs);
	run("once", once_case);
	run("tls", tls_case);
	run("naming", naming_case);
	run("sched", sched_case);
	run("thread_basics", thread_basics);
	run_wave2();
	run_wave3();
	run_wave4();
	run_wave5();
	run_wave6();
	run_wave7();
	run_wave8();
	run_wave9();
	run_wave10();
	run_wave11();
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C166-SURVEY golden=missing %s", golden_path);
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
	P("C166-SURVEY lines=%d diffs=%d", n, diffs);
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

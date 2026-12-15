/*
 * C161: libsystem_pthread behavioural differential probe.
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
#include <pthread.h>
#include <pthread/qos.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
	PI("tls.max.count", n);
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
}

static int
compare(FILE *got, const char *golden_path)
{
	FILE *gold = fopen(golden_path, "r");
	char g[512], o[512];
	int n = 0, diffs = 0;

	if (gold == NULL) {
		P("C161-SURVEY golden=missing %s", golden_path);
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
	P("C161-SURVEY lines=%d diffs=%d", n, diffs);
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

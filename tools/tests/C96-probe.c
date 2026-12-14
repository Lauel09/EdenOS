/* SPDX-License-Identifier: MPL-2.0
 * C96-probe.c - CANON Phase 1 host/guest differential probe for
 * libsystem_pthread, libsystem_platform and libmacho exports we carry.
 * Deterministic lines only (no pointers, ids, times); guest output must equal
 * the committed host golden. <2s.
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <libkern/OSAtomic.h>
#include <libkern/OSCacheControl.h>
#include <os/lock.h>

#include <mach-o/arch.h>
#include <mach-o/fat.h>
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <mach-o/loader.h>
#include <mach-o/swap.h>
#if defined(LC_FILESET_ENTRY)
#define C96_HAVE_FILESET_STRUCT 1
#else
#define C96_HAVE_FILESET_STRUCT 0
#define LC_FILESET_ENTRY (0x35 | 0x80000000)
struct c96_lc_str { uint32_t offset; };
struct c96_fileset_entry_command {
	uint32_t cmd;
	uint32_t cmdsize;
	uint64_t vmaddr;
	uint64_t fileoff;
	struct c96_lc_str entry_id;
	uint32_t reserved;
};
extern void swap_fileset_entry_command(struct c96_fileset_entry_command *cmd,
    int target_byte_sex);
#endif

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_cond_t cv_ready = PTHREAD_COND_INITIALIZER;
static int ready, waiting, woke;

static void *
cond_waiter(void *arg)
{
	pthread_mutex_lock(&m);
	waiting++;
	pthread_cond_signal(&cv_ready);
	while (!ready)
		pthread_cond_wait(&cv, &m);
	woke++;
	pthread_mutex_unlock(&m);
	return arg;
}

static pthread_key_t tsd_key;
static int tsd_dtor;

static void
tsd_destructor(void *v)
{
	(void)v;
	tsd_dtor++;
}

static void *
tsd_thread(void *arg)
{
	pthread_setspecific(tsd_key, (void *)"thread");
	return arg;
}

static pthread_once_t once_ctl = PTHREAD_ONCE_INIT;
static int once_count;

static void
once_init(void)
{
	once_count++;
}

static void *
once_thread(void *arg)
{
	pthread_once(&once_ctl, once_init);
	return arg;
}

static void *
value_thread(void *arg)
{
	return arg;
}

static pthread_t main_thread;
static int in_thread_equal;

static void *
self_thread(void *arg)
{
	in_thread_equal = pthread_equal(pthread_self(), main_thread);
	return arg;
}

static void *
name_thread(void *arg)
{
	char buf[128];

	(void)arg;
	pthread_setname_np("c96-thread-name");
	buf[0] = 0;
	pthread_getname_np(pthread_self(), buf, sizeof(buf));
	printf("C96 pthread thread-name=%s\n", buf);
	return NULL;
}

static int rw_try_rc;

static void *
rw_reader(void *arg)
{
	rw_try_rc = pthread_rwlock_tryrdlock((pthread_rwlock_t *)arg);
	return NULL;
}

static void
attr_section(void)
{
	pthread_attr_t at;
	int v, rc;
	size_t sz;
	void *addr = NULL;
	struct sched_param sp;

	rc = pthread_attr_init(&at);
	printf("C96 pthread attr-init rc=%d\n", rc);
	rc = pthread_attr_getdetachstate(&at, &v);
	printf("C96 pthread attr-detachstate-default rc=%d val=%d\n", rc, v);
	rc = pthread_attr_getguardsize(&at, &sz);
	printf("C96 pthread attr-guardsize-default rc=%d val=%lu\n", rc, (unsigned long)sz);
	rc = pthread_attr_getstacksize(&at, &sz);
	printf("C96 pthread attr-stacksize-default rc=%d val=%lu\n", rc, (unsigned long)sz);
	rc = pthread_attr_getschedpolicy(&at, &v);
	printf("C96 pthread attr-schedpolicy-default rc=%d val=%d\n", rc, v);
	rc = pthread_attr_getinheritsched(&at, &v);
	printf("C96 pthread attr-inheritsched-default rc=%d val=%d\n", rc, v);
	rc = pthread_attr_getscope(&at, &v);
	printf("C96 pthread attr-scope-default rc=%d val=%d\n", rc, v);
	rc = pthread_attr_getschedparam(&at, &sp);
	printf("C96 pthread attr-schedparam-default rc=%d prio=%d\n", rc, sp.sched_priority);

	rc = pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
	printf("C96 pthread attr-set-detached rc=%d\n", rc);
	pthread_attr_getdetachstate(&at, &v);
	printf("C96 pthread attr-detachstate-readback val=%d\n", v);
	rc = pthread_attr_setdetachstate(&at, 999);
	printf("C96 pthread attr-set-detachstate-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	pthread_attr_setdetachstate(&at, PTHREAD_CREATE_JOINABLE);

	rc = pthread_attr_setguardsize(&at, 0x4000);
	pthread_attr_getguardsize(&at, &sz);
	printf("C96 pthread attr-guardsize-16k rc=%d val=%lu\n", rc, (unsigned long)sz);
	rc = pthread_attr_setstacksize(&at, 0x80000);
	pthread_attr_getstacksize(&at, &sz);
	printf("C96 pthread attr-stacksize-512k rc=%d val=%lu\n", rc, (unsigned long)sz);
	rc = pthread_attr_setschedpolicy(&at, SCHED_FIFO);
	pthread_attr_getschedpolicy(&at, &v);
	printf("C96 pthread attr-schedpolicy-fifo rc=%d val=%d\n", rc, v);
	rc = pthread_attr_setschedpolicy(&at, 999);
	printf("C96 pthread attr-schedpolicy-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	rc = pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
	pthread_attr_getinheritsched(&at, &v);
	printf("C96 pthread attr-inheritsched-explicit rc=%d val=%d\n", rc, v);
	rc = pthread_attr_setscope(&at, PTHREAD_SCOPE_SYSTEM);
	pthread_attr_getscope(&at, &v);
	printf("C96 pthread attr-scope-system rc=%d val=%d\n", rc, v);
	rc = pthread_attr_setscope(&at, 999);
	printf("C96 pthread attr-scope-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	sp.sched_priority = 5;
	rc = pthread_attr_setschedparam(&at, &sp);
	sp.sched_priority = 0;
	pthread_attr_getschedparam(&at, &sp);
	printf("C96 pthread attr-schedparam-set5 rc=%d prio=%d\n", rc, sp.sched_priority);
	{
		void *buf = NULL;
		if (posix_memalign(&buf, 0x4000, 0x10000) == 0) {
			rc = pthread_attr_setstack(&at, buf, 0x10000);
			pthread_attr_getstack(&at, &addr, &sz);
			printf("C96 pthread attr-setstack rc=%d addr-match=%d size=%lu\n",
			    rc, addr == buf, (unsigned long)sz);
			free(buf);
		}
	}
	rc = pthread_attr_destroy(&at);
	printf("C96 pthread attr-destroy rc=%d\n", rc);
}

static void
mutexattr_section(void)
{
	pthread_mutexattr_t ma;
	int v, rc;

	rc = pthread_mutexattr_init(&ma);
	printf("C96 pthread mutexattr-init rc=%d\n", rc);
	pthread_mutexattr_gettype(&ma, &v);
	printf("C96 pthread mutexattr-type-default val=%d\n", v);
	pthread_mutexattr_getpshared(&ma, &v);
	printf("C96 pthread mutexattr-pshared-default val=%d\n", v);
	pthread_mutexattr_getprotocol(&ma, &v);
	printf("C96 pthread mutexattr-protocol-default val=%d\n", v);
	rc = pthread_mutexattr_getprioceiling(&ma, &v);
	printf("C96 pthread mutexattr-prioceiling-default rc=%d val=%d\n", rc, v);

	rc = pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
	pthread_mutexattr_gettype(&ma, &v);
	printf("C96 pthread mutexattr-set-errorcheck rc=%d val=%d\n", rc, v);
	rc = pthread_mutexattr_settype(&ma, 12345);
	printf("C96 pthread mutexattr-settype-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	rc = pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED);
	pthread_mutexattr_getpshared(&ma, &v);
	printf("C96 pthread mutexattr-set-pshared rc=%d val=%d\n", rc, v);
	rc = pthread_mutexattr_setpshared(&ma, 999);
	printf("C96 pthread mutexattr-setpshared-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	rc = pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);
	pthread_mutexattr_getprotocol(&ma, &v);
	printf("C96 pthread mutexattr-set-protocol-inherit rc=%d val=%d\n", rc, v);
	rc = pthread_mutexattr_setprotocol(&ma, 999);
	printf("C96 pthread mutexattr-setprotocol-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	rc = pthread_mutexattr_setprioceiling(&ma, 12);
	pthread_mutexattr_getprioceiling(&ma, &v);
	printf("C96 pthread mutexattr-set-prioceiling rc=%d val=%d\n", rc, v);
	rc = pthread_mutexattr_destroy(&ma);
	printf("C96 pthread mutexattr-destroy rc=%d\n", rc);
}

static void
condattr_rwlockattr_section(void)
{
	pthread_condattr_t ca;
	pthread_rwlockattr_t rwa;
	int v, rc;

	rc = pthread_condattr_init(&ca);
	printf("C96 pthread condattr-init rc=%d\n", rc);
	pthread_condattr_getpshared(&ca, &v);
	printf("C96 pthread condattr-pshared-default val=%d\n", v);
	rc = pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED);
	pthread_condattr_getpshared(&ca, &v);
	printf("C96 pthread condattr-set-pshared rc=%d val=%d\n", rc, v);
	rc = pthread_condattr_setpshared(&ca, 999);
	printf("C96 pthread condattr-setpshared-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	rc = pthread_condattr_destroy(&ca);
	printf("C96 pthread condattr-destroy rc=%d\n", rc);

	rc = pthread_rwlockattr_init(&rwa);
	printf("C96 pthread rwlockattr-init rc=%d\n", rc);
	pthread_rwlockattr_getpshared(&rwa, &v);
	printf("C96 pthread rwlockattr-pshared-default val=%d\n", v);
	rc = pthread_rwlockattr_setpshared(&rwa, PTHREAD_PROCESS_SHARED);
	pthread_rwlockattr_getpshared(&rwa, &v);
	printf("C96 pthread rwlockattr-set-pshared rc=%d val=%d\n", rc, v);
	rc = pthread_rwlockattr_setpshared(&rwa, 999);
	printf("C96 pthread rwlockattr-setpshared-bad rc=%d einval=%d\n", rc, rc == EINVAL);
	rc = pthread_rwlockattr_destroy(&rwa);
	printf("C96 pthread rwlockattr-destroy rc=%d\n", rc);
}

static void
key_section(void)
{
	void *v;
	int rc;

	rc = pthread_key_create(&tsd_key, tsd_destructor);
	printf("C96 pthread key-create rc=%d\n", rc);
	v = pthread_getspecific(tsd_key);
	printf("C96 pthread key-get-initial null=%d\n", v == NULL);
	rc = pthread_setspecific(tsd_key, (void *)"main");
	v = pthread_getspecific(tsd_key);
	printf("C96 pthread key-set-main rc=%d match=%d\n", rc, strcmp((char *)v, "main") == 0);
	tsd_dtor = 0;
	{
		pthread_t t;
		pthread_create(&t, NULL, tsd_thread, NULL);
		pthread_join(t, NULL);
	}
	printf("C96 pthread key-destructor-on-exit count=%d\n", tsd_dtor);
	rc = pthread_key_delete(tsd_key);
	printf("C96 pthread key-delete rc=%d\n", rc);
	rc = pthread_setspecific(tsd_key, (void *)"after");
	printf("C96 pthread key-set-after-delete rc=%d einval=%d\n", rc, rc == EINVAL);
	rc = pthread_setspecific((pthread_key_t)9999, (void *)"bogus");
	printf("C96 pthread key-set-bogus rc=%d einval=%d\n", rc, rc == EINVAL);
}

static void
mutex_cond_rwlock_section(void)
{
	pthread_mutex_t mu;
	pthread_mutexattr_t ma;
	pthread_rwlock_t rwl;
	pthread_t t1, t2;
	void *rv;
	int rc, rc2;

	pthread_mutex_init(&mu, NULL);
	pthread_mutex_lock(&mu);
	rc = pthread_mutex_trylock(&mu);
	printf("C96 pthread mutex-trylock-held rc=%d busy=%d\n", rc, rc == EBUSY);
	rc = pthread_mutex_unlock(&mu);
	printf("C96 pthread mutex-unlock rc=%d\n", rc);
	rc = pthread_mutex_trylock(&mu);
	printf("C96 pthread mutex-trylock-free rc=%d\n", rc);
	pthread_mutex_unlock(&mu);
	rc = pthread_mutex_destroy(&mu);
	printf("C96 pthread mutex-destroy rc=%d\n", rc);

	pthread_mutexattr_init(&ma);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&mu, &ma);
	pthread_mutex_lock(&mu);
	rc = pthread_mutex_lock(&mu);
	rc2 = pthread_mutex_unlock(&mu);
	printf("C96 pthread mutex-recursive lock2=%d unlock=%d\n", rc, rc2);
	pthread_mutex_unlock(&mu);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
	pthread_mutex_init(&mu, &ma);
	pthread_mutex_lock(&mu);
	rc = pthread_mutex_lock(&mu);
	printf("C96 pthread mutex-errorcheck-relock rc=%d edeadlk=%d\n", rc, rc == EDEADLK);
	pthread_mutex_unlock(&mu);
	rc = pthread_mutex_unlock(&mu);
	printf("C96 pthread mutex-errorcheck-unlock rc=%d eperm=%d\n", rc, rc == EPERM);
	pthread_mutexattr_destroy(&ma);

	pthread_mutex_lock(&m);
	ready = 0;
	waiting = 0;
	woke = 0;
	pthread_create(&t1, NULL, cond_waiter, NULL);
	while (waiting < 1)
		pthread_cond_wait(&cv_ready, &m);
	ready = 1;
	pthread_cond_signal(&cv);
	pthread_mutex_unlock(&m);
	pthread_join(t1, &rv);
	printf("C96 pthread cond-signal woke=%d\n", woke);

	pthread_mutex_lock(&m);
	ready = 0;
	waiting = 0;
	woke = 0;
	pthread_create(&t1, NULL, cond_waiter, NULL);
	pthread_create(&t2, NULL, cond_waiter, NULL);
	while (waiting < 2)
		pthread_cond_wait(&cv_ready, &m);
	ready = 1;
	pthread_cond_broadcast(&cv);
	pthread_mutex_unlock(&m);
	pthread_join(t1, &rv);
	pthread_join(t2, &rv);
	printf("C96 pthread cond-broadcast woke=%d\n", woke);

	pthread_mutex_lock(&m);
	{
		struct timespec ts;
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec -= 1;
		rc = pthread_cond_timedwait(&cv, &m, &ts);
		printf("C96 pthread cond-timedwait-past rc=%d etimedout=%d\n", rc, rc == ETIMEDOUT);
	}
	pthread_mutex_unlock(&m);

	pthread_rwlock_init(&rwl, NULL);
	rc = pthread_rwlock_rdlock(&rwl);
	rc2 = pthread_rwlock_rdlock(&rwl);
	printf("C96 pthread rwlock rdlock=%d rdlock2=%d\n", rc, rc2);
	pthread_rwlock_unlock(&rwl);
	pthread_rwlock_unlock(&rwl);
	rc = pthread_rwlock_trywrlock(&rwl);
	printf("C96 pthread rwlock trywrlock-free rc=%d\n", rc);
	pthread_rwlock_unlock(&rwl);
	pthread_rwlock_wrlock(&rwl);
	rw_try_rc = 999;
	pthread_create(&t1, NULL, rw_reader, &rwl);
	pthread_join(t1, &rv);
	printf("C96 pthread rwlock tryrdlock-vs-writer rc=%d busy=%d\n", rw_try_rc, rw_try_rc == EBUSY);
	pthread_rwlock_unlock(&rwl);
	rc = pthread_rwlock_destroy(&rwl);
	printf("C96 pthread rwlock-destroy rc=%d\n", rc);
}

static void
thread_section(void)
{
	pthread_attr_t at;
	pthread_t t;
	void *rv;
	int rc, v, *ip;
	char buf[128];
	struct sched_param sp;
	size_t ss;
	void *sa;
	char local;

	printf("C96 pthread is-threaded-np=%d\n", pthread_is_threaded_np());
	ip = &v;
	pthread_create(&t, NULL, value_thread, ip);
	rc = pthread_join(t, &rv);
	printf("C96 pthread join-value rc=%d match=%d\n", rc, rv == ip);

	pthread_attr_init(&at);
	pthread_attr_setstacksize(&at, 0x80000);
	pthread_create(&t, &at, value_thread, NULL);
	pthread_attr_destroy(&at);
	pthread_join(t, &rv);

	pthread_create(&t, NULL, self_thread, NULL);
	pthread_join(t, &rv);
	printf("C96 pthread self main-np=%d equal-main=%d in-thread-equal=%d\n",
	    pthread_main_np(), pthread_equal(pthread_self(), main_thread), in_thread_equal);

	pthread_create(&t, NULL, name_thread, NULL);
	pthread_join(t, &rv);

	buf[0] = 0;
	rc = pthread_getname_np(pthread_self(), buf, sizeof(buf));
	printf("C96 pthread main-getname rc=%d nonempty=%d\n", rc, buf[0] != 0);
	rc = pthread_setname_np("c96-main-renamed");
	buf[0] = 0;
	pthread_getname_np(pthread_self(), buf, sizeof(buf));
	printf("C96 pthread main-setname rc=%d name=%s\n", rc, buf);

	rc = pthread_getschedparam(pthread_self(), &v, &sp);
	printf("C96 pthread main-getschedparam rc=%d policy=%d prio=%d\n", rc, v, sp.sched_priority);
	rc = pthread_setschedparam(pthread_self(), v, &sp);
	printf("C96 pthread main-setschedparam-same rc=%d\n", rc);

	ss = pthread_get_stacksize_np(pthread_self());
	sa = pthread_get_stackaddr_np(pthread_self());
	printf("C96 pthread main-stack size-ge-16k=%d contains-local=%d\n",
	    ss >= 0x4000, (char *)&local >= (char *)sa - ss && (char *)&local < (char *)sa);

	{
		pthread_t d;
		pthread_create(&d, NULL, value_thread, NULL);
		pthread_detach(d);
		rc = pthread_join(d, &rv);
		printf("C96 pthread join-detached rc=%d einval=%d\n", rc, rc == EINVAL);
	}

	rc = pthread_getconcurrency();
	printf("C96 pthread getconcurrency rc=%d\n", rc);
	rc = pthread_setconcurrency(2);
	printf("C96 pthread setconcurrency rc=%d get=%d\n", rc, pthread_getconcurrency());
	pthread_setconcurrency(0);

	rc = pthread_kill(pthread_self(), 0);
	printf("C96 pthread kill-self-0 rc=%d\n", rc);

	{
		int oldstate = -1, oldtype = -1;
		rc = pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &oldstate);
		printf("C96 pthread setcancelstate rc=%d old=%d\n", rc, oldstate);
		rc = pthread_setcanceltype(PTHREAD_CANCEL_DEFERRED, &oldtype);
		printf("C96 pthread setcanceltype rc=%d old=%d\n", rc, oldtype);
		pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, NULL);
	}
}

static void
platform_section(void)
{
	volatile int32_t i32 = 1;
	volatile int64_t i64 = 1;
	volatile uint32_t u32 = 0xf0;
	OSSpinLock sl = OS_SPINLOCK_INIT;
	os_unfair_lock ul = OS_UNFAIR_LOCK_INIT;
	char code[64];

	printf("C96 platform inc32=%d dec32=%d add32=%d\n",
	    OSAtomicIncrement32(&i32), OSAtomicDecrement32(&i32), OSAtomicAdd32(5, &i32));
	printf("C96 platform inc32-barrier=%d add64=%lld\n",
	    OSAtomicIncrement32Barrier(&i32), (long long)OSAtomicAdd64(9, &i64));
	printf("C96 platform or32=%u and32=%u xor32=%u\n",
	    OSAtomicOr32(0x0f, (uint32_t *)&u32), OSAtomicAnd32(0xff, (uint32_t *)&u32),
	    OSAtomicXor32(0x3, (uint32_t *)&u32));
	printf("C96 platform or32-orig=%u and32-orig=%u xor32-orig=%u\n",
	    OSAtomicOr32Orig(0x1, (uint32_t *)&u32), OSAtomicAnd32Orig(0xfe, (uint32_t *)&u32),
	    OSAtomicXor32Orig(0x1, (uint32_t *)&u32));
	printf("C96 platform cas32-ok=%d cas32-fail=%d\n",
	    OSAtomicCompareAndSwap32(u32, 7, (volatile int32_t *)&u32),
	    OSAtomicCompareAndSwap32(u32 + 1, 9, (volatile int32_t *)&u32));
	i64 = 100;
	printf("C96 platform cas64-ok=%d cas64-fail=%d\n",
	    OSAtomicCompareAndSwap64(100, 101, &i64), OSAtomicCompareAndSwap64(100, 102, &i64));
	printf("C96 platform test-set=%d test-clear=%d\n",
	    OSAtomicTestAndSet(0, (volatile void *)&u32), OSAtomicTestAndClear(0, (volatile void *)&u32));

	printf("C96 platform spinlock-lock=0 try-held=%d\n", (OSSpinLockLock(&sl), OSSpinLockTry(&sl)));
	OSSpinLockUnlock(&sl);
	printf("C96 platform spinlock try-free=%d\n", OSSpinLockTry(&sl));
	OSSpinLockUnlock(&sl);

	os_unfair_lock_lock(&ul);
	printf("C96 platform unfair try-held=%d\n", os_unfair_lock_trylock(&ul));
	os_unfair_lock_unlock(&ul);
	printf("C96 platform unfair try-free=%d\n", os_unfair_lock_trylock(&ul));
	os_unfair_lock_unlock(&ul);

	memset(code, 0, sizeof(code));
	sys_icache_invalidate(code, sizeof(code));
	sys_dcache_flush(code, sizeof(code));
	OSMemoryBarrier();
	printf("C96 platform cache-and-barrier ok=1\n");
	printf("C96 platform ffs=%d ffsl=%d ffsll=%d fls=%d flsl=%d flsll=%d\n",
	    ffs(0x18), ffsl(0x18l), ffsll(0x18ll), fls(0x18), flsl(0x18l), flsll(0x18ll));
}

static void
macho_section(void)
{
	const NXArchInfo *ai;
	struct fat_header fh, fh2;
	struct mach_header_64 mh, mh2;
	unsigned long sz = 0;

	ai = NXGetArchInfoFromCpuType(CPU_TYPE_ARM64, CPU_SUBTYPE_ARM64_ALL);
	printf("C96 macho arm64=%s cputype=%d sub=%d\n", ai ? ai->name : "(null)",
	    ai ? ai->cputype : -1, ai ? ai->cpusubtype : -1);
	ai = NXGetArchInfoFromCpuType(CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL);
	printf("C96 macho x86_64=%s sub=%d\n", ai ? ai->name : "(null)", ai ? ai->cpusubtype : -1);
	ai = NXGetArchInfoFromCpuType(CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL);
	printf("C96 macho i386=%s\n", ai ? ai->name : "(null)");
	ai = NXGetArchInfoFromCpuType(0x12345678, 0);
	printf("C96 macho bogus-cpu null=%d\n", ai == NULL);
	ai = NXGetArchInfoFromName("arm64");
	printf("C96 macho name-arm64=%s\n", ai ? ai->name : "(null)");
	ai = NXGetArchInfoFromName("x86_64");
	printf("C96 macho name-x86_64=%s\n", ai ? ai->name : "(null)");
	ai = NXGetArchInfoFromName("bogus");
	printf("C96 macho name-bogus null=%d\n", ai == NULL);
	printf("C96 macho combine arm64=%d x86_64=%d\n",
	    NXCombineCpuSubtypes(CPU_TYPE_ARM64, CPU_SUBTYPE_ARM64_ALL, CPU_SUBTYPE_ARM64E),
	    NXCombineCpuSubtypes(CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, CPU_SUBTYPE_X86_64_H));

	memset(&fh, 0, sizeof(fh));
	fh.magic = FAT_MAGIC;
	fh.nfat_arch = 0x01020304;
	fh2 = fh;
	swap_fat_header(&fh2, NX_BigEndian);
	printf("C96 macho swap-fat-header magic=0x%x nfat=0x%x\n", fh2.magic, fh2.nfat_arch);
	swap_fat_header(&fh2, NX_LittleEndian);
	printf("C96 macho swap-fat-header-roundtrip magic=0x%x nfat=0x%x\n", fh2.magic, fh2.nfat_arch);

	memset(&mh, 0, sizeof(mh));
	mh.magic = MH_MAGIC_64;
	mh.cputype = CPU_TYPE_ARM64;
	mh.cpusubtype = 2;
	mh.filetype = MH_EXECUTE;
	mh.ncmds = 1;
	mh.sizeofcmds = 0x01020304;
	mh.flags = 0x05060708;
	mh.reserved = 0x11223344;
	mh2 = mh;
	swap_mach_header_64(&mh2, NX_BigEndian);
	printf("C96 macho swap-mh64 magic=0x%x cputype=0x%x ncmds=0x%x sizeofcmds=0x%x flags=0x%x reserved=0x%x\n",
	    mh2.magic, mh2.cputype, mh2.ncmds, mh2.sizeofcmds, mh2.flags, mh2.reserved);
	swap_mach_header_64(&mh2, NX_LittleEndian);
	printf("C96 macho swap-mh64-roundtrip magic=0x%x ncmds=%d reserved=0x%x\n",
	    mh2.magic, mh2.ncmds, mh2.reserved);

	{
		const struct mach_header_64 *self = &_mh_execute_header;
		unsigned char *p = getsectiondata(self, "__TEXT", "__text", &sz);
		const struct section_64 *s = getsectbyname("__TEXT", "__text");

		printf("C96 macho getsectiondata-self found=%d size-positive=%d\n",
		    p != NULL, sz > 0);
		printf("C96 macho getsectbyname-self nonnull=%d size-positive=%d\n",
		    s != NULL, s ? s->size > 0 : 0);
		p = getsectiondata(self, "__TEXT", "__nope", &sz);
		printf("C96 macho getsectiondata-missing null=%d\n", p == NULL);
	}
	{
		struct fat_arch fa[2];
		const struct fat_arch *best;
		memset(fa, 0, sizeof(fa));
		fa[0].cputype = CPU_TYPE_X86_64;
		fa[0].cpusubtype = CPU_SUBTYPE_X86_64_ALL;
		fa[0].offset = 0x1000;
		fa[0].size = 0x100;
		fa[0].align = 12;
		fa[1].cputype = CPU_TYPE_ARM64;
		fa[1].cpusubtype = CPU_SUBTYPE_ARM64_ALL;
		fa[1].offset = 0x2000;
		fa[1].size = 0x200;
		fa[1].align = 14;
		best = NXFindBestFatArch(CPU_TYPE_X86_64, CPU_SUBTYPE_X86_64_ALL, fa, 2);
		printf("C96 macho findbest-x86_64=%d offset=0x%x\n",
		    best ? (int)(best - fa) : -1, best ? best->offset : 0);
		best = NXFindBestFatArch(CPU_TYPE_ARM64, CPU_SUBTYPE_ARM64_ALL, fa, 2);
		printf("C96 macho findbest-arm64=%d offset=0x%x\n",
		    best ? (int)(best - fa) : -1, best ? best->offset : 0);
		best = NXFindBestFatArch(CPU_TYPE_I386, CPU_SUBTYPE_I386_ALL, fa, 2);
		printf("C96 macho findbest-none null=%d\n", best == NULL);
	}

	{
#if C96_HAVE_FILESET_STRUCT
		typedef struct fileset_entry_command fe_t;
#else
		typedef struct c96_fileset_entry_command fe_t;
#endif
		fe_t fe;
		memset(&fe, 0, sizeof(fe));
		fe.cmd = LC_FILESET_ENTRY;
		fe.cmdsize = 0x55667788;
		fe.vmaddr = 0x0102030405060708ULL;
		fe.fileoff = 0x1112131415161718ULL;
		fe.entry_id.offset = 0x21222324;
		fe.reserved = 0x31323334;
		swap_fileset_entry_command(&fe, NX_BigEndian);
		printf("C96 macho swap-fileset cmd=0x%x cmdsize=0x%x vmaddr=0x%llx fileoff=0x%llx id=0x%x res=0x%x\n",
		    fe.cmd, fe.cmdsize, (unsigned long long)fe.vmaddr,
		    (unsigned long long)fe.fileoff, fe.entry_id.offset, fe.reserved);
		swap_fileset_entry_command(&fe, NX_LittleEndian);
		printf("C96 macho swap-fileset-roundtrip cmd-ok=%d vmaddr-ok=%d id-ok=%d res-ok=%d\n",
		    fe.cmd == LC_FILESET_ENTRY, fe.vmaddr == 0x0102030405060708ULL,
		    fe.entry_id.offset == 0x21222324, fe.reserved == 0x31323334);
	}
}

int
main(int argc, char **argv)
{
	const char *golden_path = argc > 1 ? argv[1] : NULL;
	FILE *real_stdout = stdout;
	FILE *mem = NULL;
	char *mem_buf = NULL;
	size_t mem_len = 0;

	if (golden_path) {
		mem = open_memstream(&mem_buf, &mem_len);
		if (mem == NULL) {
			printf("C96-GATE FAIL open_memstream\n");
			return 1;
		}
		stdout = mem;
	}
	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C96-BEGIN\n");
	main_thread = pthread_self();
	attr_section();
	mutexattr_section();
	condattr_rwlockattr_section();
	key_section();
	once_count = 0;
	{
		pthread_t a, b;
		pthread_create(&a, NULL, once_thread, NULL);
		pthread_create(&b, NULL, once_thread, NULL);
		pthread_join(a, NULL);
		pthread_join(b, NULL);
	}
	printf("C96 pthread once count=%d\n", once_count);
	mutex_cond_rwlock_section();
	thread_section();
	platform_section();
	macho_section();
	printf("C96-END\n");
	if (golden_path) {
		FILE *g;
		char *exp = NULL;
		long n = 0;

		fflush(mem);
		fclose(mem);
		stdout = real_stdout;
		g = fopen(golden_path, "r");
		if (g == NULL) {
			printf("C96-GATE FAIL cannot-open-golden %s\n", golden_path);
			return 1;
		}
		fseek(g, 0, SEEK_END);
		n = ftell(g);
		fseek(g, 0, SEEK_SET);
		exp = malloc((size_t)n + 1);
		if (exp == NULL || fread(exp, 1, (size_t)n, g) != (size_t)n) {
			fclose(g);
			printf("C96-GATE FAIL golden-read\n");
			return 1;
		}
		exp[n] = 0;
		fclose(g);
		if (mem_len == (size_t)n && memcmp(mem_buf, exp, (size_t)n) == 0) {
			printf("C96-GATE PASS\n");
			return 0;
		}
		{
			const char *a = mem_buf, *b = exp;
			int line = 1;
			while (*a && *b && *a == *b) {
				if (*a == '\n')
					line++;
				a++;
				b++;
			}
			printf("C96-GATE FAIL first-diff line %d\n", line);
			printf("C96-GATE FAIL expected: %.60s\n", b);
			printf("C96-GATE FAIL observed: %.60s\n", a);
		}
		return 1;
	}
	return 0;
}

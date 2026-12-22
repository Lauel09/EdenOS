/*
 * C5-pthread.c - CANON Phase 1 host/guest differential probe for pthread:
 * mutex types, cond wait/signal/broadcast/timedwait, rwlock, TSD, once,
 * detach/join. Fixed output only. <2s.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static pthread_cond_t cv_ready = PTHREAD_COND_INITIALIZER;
static int ready, waiting, woke;
static int tsd_dtor, once_count;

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

static int rw_try_rc = -999;

static void *
rw_reader(void *arg)
{
	pthread_rwlock_t *l = arg;

	rw_try_rc = pthread_rwlock_tryrdlock(l);
	return NULL;
}

static pthread_key_t tsd_key;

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

static pthread_t main_thread;

static void *
self_thread(void *arg)
{
	int *out = arg;

	*out = pthread_equal(pthread_self(), main_thread);
	return arg;
}

static void *
detached_thread(void *arg)
{
	return arg;
}

int
main(void)
{
	pthread_mutex_t mu;
	pthread_mutexattr_t ma;
	pthread_condattr_t ca;
	pthread_rwlock_t rwl;
	pthread_t t1, t2;
	void *rv;
	int rc, rc2;

	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5THR-BEGIN\n");
	main_thread = pthread_self();

	memset(&mu, 0, sizeof(mu));
	rc = pthread_mutex_init(&mu, NULL);
	rc2 = pthread_mutex_lock(&mu);
	printf("C5THR mutex-init rc=%d lock=%d\n", rc, rc2);
	rc = pthread_mutex_trylock(&mu);
	printf("C5THR mutex-trylock-held rc=%d busy=%d\n", rc, rc == EBUSY);
	rc = pthread_mutex_unlock(&mu);
	printf("C5THR mutex-unlock rc=%d\n", rc);

	pthread_mutexattr_init(&ma);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&mu, &ma);
	rc = pthread_mutex_lock(&mu);
	rc2 = pthread_mutex_lock(&mu);
	printf("C5THR recursive lock=%d lock2=%d\n", rc, rc2);
	pthread_mutex_unlock(&mu);
	pthread_mutex_unlock(&mu);

	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
	pthread_mutex_init(&mu, &ma);
	pthread_mutex_lock(&mu);
	rc = pthread_mutex_lock(&mu);
	printf("C5THR errorcheck-relock rc=%d edeadlk=%d\n", rc, rc == EDEADLK);
	pthread_mutex_unlock(&mu);
	rc = pthread_mutex_unlock(&mu);
	printf("C5THR errorcheck-unlock-unheld rc=%d eperm=%d\n", rc, rc == EPERM);
	rc = pthread_mutexattr_settype(&ma, 12345);
	printf("C5THR mutexattr-bad-type rc=%d einval=%d\n", rc, rc == EINVAL);
	pthread_mutexattr_destroy(&ma);
	pthread_mutex_destroy(&mu);

	pthread_condattr_init(&ca);
	pthread_cond_init(&cv, &ca);
	pthread_condattr_destroy(&ca);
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
	printf("C5THR cond-signal woke=%d\n", woke);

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
	printf("C5THR cond-broadcast woke=%d\n", woke);

	pthread_mutex_lock(&m);
	{
		struct timespec ts;

		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec -= 1;
		rc = pthread_cond_timedwait(&cv, &m, &ts);
		printf("C5THR cond-timedwait-past rc=%d etimedout=%d\n", rc,
		    rc == ETIMEDOUT);
	}
	pthread_mutex_unlock(&m);

	pthread_rwlock_init(&rwl, NULL);
	rc = pthread_rwlock_rdlock(&rwl);
	rc2 = pthread_rwlock_rdlock(&rwl);
	printf("C5THR rwlock rdlock=%d rdlock2=%d\n", rc, rc2);
	pthread_rwlock_unlock(&rwl);
	pthread_rwlock_unlock(&rwl);
	pthread_rwlock_wrlock(&rwl);
	pthread_create(&t1, NULL, rw_reader, &rwl);
	pthread_join(t1, &rv);
	printf("C5THR rwlock tryrdlock-vs-writer rc=%d busy=%d\n", rw_try_rc,
	    rw_try_rc == EBUSY);
	pthread_rwlock_unlock(&rwl);
	pthread_rwlock_destroy(&rwl);

	rc = pthread_key_create(&tsd_key, tsd_destructor);
	tsd_dtor = 0;
	pthread_setspecific(tsd_key, (void *)"main");
	printf("C5THR tsd create=%d main=%d\n", rc,
	    strcmp((char *)pthread_getspecific(tsd_key), "main") == 0);
	pthread_create(&t1, NULL, tsd_thread, NULL);
	pthread_join(t1, &rv);
	printf("C5THR tsd destructor-on-thread-exit=%d\n", tsd_dtor == 1);
	rc = pthread_key_delete(tsd_key);
	printf("C5THR tsd delete=%d\n", rc);

	once_count = 0;
	pthread_create(&t1, NULL, once_thread, NULL);
	pthread_create(&t2, NULL, once_thread, NULL);
	pthread_join(t1, &rv);
	pthread_join(t2, &rv);
	printf("C5THR once count=%d\n", once_count);

	{
		int in_thread = -1;
		pthread_attr_t at;

		pthread_attr_init(&at);
		pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
		pthread_create(&t1, &at, detached_thread, NULL);
		rc = pthread_join(t1, &rv);
		printf("C5THR join-detached rc=%d einval=%d\n", rc, rc == EINVAL);
		pthread_attr_destroy(&at);
		pthread_create(&t1, NULL, self_thread, &in_thread);
		pthread_join(t1, &rv);
		printf("C5THR self main=%d thread_equal_main=%d\n",
		    pthread_equal(pthread_self(), main_thread), in_thread);
	}

	printf("C5THR-END\n");
	return 0;
}

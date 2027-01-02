/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * FreeBSD synchronisation primitives on the OS dependent interface.
 */

#include "eden_usb_global.h"

struct mtx Giant;

void
mtx_init(struct mtx *m, const char *name, const char *type, int opt)
{
	(void)name;
	(void)type;
	(void)opt;
	m->lock = eden_os_lock_alloc();
	if (m->lock == NULL)
		panic("mtx_init: out of memory\n");
	m->owner = NULL;
	m->recurse = 0;
}

void
mtx_destroy(struct mtx *m)
{
	if (m->lock != NULL)
		eden_os_lock_free(m->lock);
	m->lock = NULL;
}

static int
mtx_is_mine(struct mtx *m)
{
	return (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) ==
	    eden_os_thread_self());
}

void
mtx_lock(struct mtx *m)
{
	if (mtx_is_mine(m)) {
		m->recurse++;
		return;
	}
	eden_os_lock(m->lock);
	__atomic_store_n(&m->owner, eden_os_thread_self(), __ATOMIC_RELAXED);
}

void
mtx_unlock(struct mtx *m)
{
	if (m->recurse != 0) {
		m->recurse--;
		return;
	}
	__atomic_store_n(&m->owner, NULL, __ATOMIC_RELAXED);
	eden_os_unlock(m->lock);
}

int
mtx_owned(struct mtx *m)
{
	return (mtx_is_mine(m));
}

void
sx_init_flags(struct sx *sx, const char *name, int flags)
{
	(void)flags;
	mtx_init(&sx->m, name, NULL, MTX_DEF);
}

void
sx_destroy(struct sx *sx)
{
	mtx_destroy(&sx->m);
}

void
sx_xlock(struct sx *sx)
{
	mtx_lock(&sx->m);
}

void
sx_xunlock(struct sx *sx)
{
	mtx_unlock(&sx->m);
}

int
sx_xlocked(struct sx *sx)
{
	return (mtx_owned(&sx->m));
}

void
cv_init(struct cv *cv, const char *desc)
{
	(void)desc;
	cv->unused = 0;
}

void
cv_destroy(struct cv *cv)
{
	(void)cv;
}

/* The lock is released completely while asleep, recursion restored after. */
static int
eden_cv_sleep(void *cv, struct mtx *m, uint32_t ms)
{
	int recurse = m->recurse;
	int timedout;

	m->recurse = 0;
	__atomic_store_n(&m->owner, NULL, __ATOMIC_RELAXED);
	timedout = eden_os_sleep(m->lock, cv, ms);
	__atomic_store_n(&m->owner, eden_os_thread_self(), __ATOMIC_RELAXED);
	m->recurse = recurse;
	return (timedout);
}

void
cv_wait(struct cv *cv, struct mtx *m)
{
	(void)eden_cv_sleep(cv, m, 0);
}

int
cv_timedwait(struct cv *cv, struct mtx *m, int timo)
{
	return (eden_cv_sleep(cv, m, timo > 0 ? (uint32_t)timo : 1) ?
	    EWOULDBLOCK : 0);
}

int
mtx_sleep(void *chan, struct mtx *m, int pri, const char *wmesg, int timo)
{
	(void)pri;
	(void)wmesg;
	return (eden_cv_sleep(chan, m, timo > 0 ? (uint32_t)timo : 0) ?
	    EWOULDBLOCK : 0);
}

int
msleep_sbt(void *chan, struct mtx *m, int pri, const char *wmesg,
    int64_t sbt, int64_t precision, int flags)
{
	(void)precision;
	(void)flags;
	return (mtx_sleep(chan, m, pri, wmesg,
	    sbt > 0 ? (int)(sbt / SBT_1MS) + 1 : 0));
}

void
wakeup(void *chan)
{
	eden_os_wakeup(NULL, chan, 0);
}

void
wakeup_one(void *chan)
{
	eden_os_wakeup(NULL, chan, 1);
}

void
cv_signal(struct cv *cv)
{
	/* Wake all: every waiter in the USB sources rechecks its condition. */
	eden_os_wakeup(NULL, cv, 0);
}

void
cv_broadcast(struct cv *cv)
{
	eden_os_wakeup(NULL, cv, 0);
}

int
pause(const char *what, int timo)
{
	(void)what;
	eden_os_sleep_ms(timo > 0 ? (uint32_t)timo : 1);
	return (0);
}

void
DELAY(unsigned int us)
{
	eden_os_delay_us(us);
}

/*
 * Callouts. "pending" and "generation" are protected by the state lock; the
 * handler runs with the callout's mutex held and checks them again there, so
 * callout_stop() under that mutex always prevents a later call.
 */
struct eden_callout_state {
	void   *lock;
	void   *timer;
	struct mtx *mtx;
	callout_fn_t *func;
	void   *arg;
	uint64_t generation;
	uint64_t armed;
	int	flags;
	int	pending;
	int	draining;	/* a handler may not re-arm while this is set */
};

static void
eden_callout_fire(void *arg)
{
	struct eden_callout_state *s = arg;
	callout_fn_t *func;
	void *farg;
	uint64_t generation;

	eden_os_lock(s->lock);
	generation = s->armed;
	eden_os_unlock(s->lock);

	if (s->mtx != NULL)
		mtx_lock(s->mtx);
	eden_os_lock(s->lock);
	if (!s->pending || s->generation != generation) {
		eden_os_unlock(s->lock);
		if (s->mtx != NULL)
			mtx_unlock(s->mtx);
		return;
	}
	s->pending = 0;
	func = s->func;
	farg = s->arg;
	eden_os_unlock(s->lock);

	func(farg);
	if (s->mtx != NULL && (s->flags & CALLOUT_RETURNUNLOCKED) == 0)
		mtx_unlock(s->mtx);
}

static struct eden_callout_state *
eden_callout_state_alloc(struct callout *c)
{
	struct eden_callout_state *s = eden_os_alloc(sizeof(*s));

	if (s == NULL)
		panic("callout: out of memory\n");
	s->lock = eden_os_lock_alloc();
	s->timer = eden_os_timer_alloc(eden_callout_fire, s);
	if (s->lock == NULL || s->timer == NULL)
		panic("callout: out of memory\n");
	s->mtx = c->c_mtx;
	s->flags = c->c_flags;
	c->state = s;
	return (s);
}

void
callout_init_mtx(struct callout *c, struct mtx *m, int flags)
{
	c->c_mtx = m;
	c->c_flags = flags;
	(void)eden_callout_state_alloc(c);
}

void
callout_reset(struct callout *c, int to_ticks, callout_fn_t *func, void *arg)
{
	struct eden_callout_state *s = c->state;
	uint32_t ms = to_ticks > 0 ? (uint32_t)to_ticks : 1;

	/* A drained callout may be armed again, as in FreeBSD. */
	if (s == NULL)
		s = eden_callout_state_alloc(c);
	eden_os_lock(s->lock);
	if (!s->draining) {
		s->func = func;
		s->arg = arg;
		s->pending = 1;
		s->armed = ++s->generation;
		eden_os_timer_arm(s->timer, ms);
	}
	eden_os_unlock(s->lock);
}

void
callout_stop(struct callout *c)
{
	struct eden_callout_state *s = c->state;

	if (s == NULL)
		return;
	eden_os_lock(s->lock);
	s->pending = 0;
	s->generation++;
	(void)eden_os_timer_cancel(s->timer);
	eden_os_unlock(s->lock);
}

/* Must be called without the callout's mutex held, as in FreeBSD. */
void
callout_drain(struct callout *c)
{
	struct eden_callout_state *s = c->state;

	if (s == NULL)
		return;
	eden_os_lock(s->lock);
	s->draining = 1;
	eden_os_unlock(s->lock);
	callout_stop(c);
	/* Waits for a running handler, which still sees this state. */
	eden_os_timer_free(s->timer);
	eden_os_lock_free(s->lock);
	eden_os_free(s);
	c->state = NULL;
}

int
callout_pending(struct callout *c)
{
	struct eden_callout_state *s = c->state;
	int pending;

	if (s == NULL)
		return (0);
	eden_os_lock(s->lock);
	pending = s->pending;
	eden_os_unlock(s->lock);
	return (pending);
}

int
kthread_add(void (*fn)(void *), void *arg, struct proc *p,
    struct thread **newtd, int flags, int pages, const char *fmt, ...)
{
	(void)p;
	(void)flags;
	(void)pages;
	(void)fmt;
	/*
	 * usb_process.c waits while its thread pointer is set and the thread
	 * clears it when it exits: set it before the thread can run. It is
	 * only ever compared with NULL.
	 */
	if (newtd != NULL)
		*newtd = (struct thread *)arg;
	if (eden_os_thread_start(fn, arg) != 0) {
		if (newtd != NULL)
			*newtd = NULL;
		return (ENOMEM);
	}
	return (0);
}

int
kproc_kthread_add(void (*fn)(void *), void *arg, struct proc **p,
    struct thread **newtd, int flags, int pages, const char *pname,
    const char *fmt, ...)
{
	(void)pname;
	(void)fmt;
	if (p != NULL)
		*p = NULL;
	return (kthread_add(fn, arg, NULL, newtd, flags, pages, ""));
}

void
kthread_exit(void)
{
	eden_os_thread_exit();
	__builtin_unreachable();
}

void
eden_usb_sync_init(void)
{
	mtx_init(&Giant, "Giant", NULL, MTX_DEF | MTX_RECURSE);
}

void
eden_usb_sync_uninit(void)
{
	mtx_destroy(&Giant);
}

/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * mtx, sx, cv and callout for the FreeBSD USB sources, on eden_usb_osdep.h.
 */
#ifndef EDEN_USB_SYNC_H
#define EDEN_USB_SYNC_H

#define	MA_OWNED 1
#define	MA_NOTOWNED 2
#define	SA_XLOCKED 1
#define	SA_UNLOCKED 2

/* FreeBSD mutexes used by USB may recurse (Giant, MTX_RECURSE). */
struct mtx {
	void   *lock;
	void   *volatile owner;
	int	recurse;
};

struct sx {
	struct mtx m;
};

struct cv {
	int	unused;
};

void	mtx_init(struct mtx *, const char *, const char *, int);
void	mtx_destroy(struct mtx *);
void	mtx_lock(struct mtx *);
void	mtx_unlock(struct mtx *);
int	mtx_owned(struct mtx *);
#define	mtx_lock_spin(m) mtx_lock(m)
#define	mtx_unlock_spin(m) mtx_unlock(m)
#define	mtx_assert(m, what) do { } while (0)
extern struct mtx Giant;

#define	sx_init(sx, name) sx_init_flags(sx, name, 0)
void	sx_init_flags(struct sx *, const char *, int);
void	sx_destroy(struct sx *);
void	sx_xlock(struct sx *);
void	sx_xunlock(struct sx *);
int	sx_xlocked(struct sx *);
#define	sx_assert(sx, what) do { } while (0)

void	cv_init(struct cv *, const char *desc);
void	cv_destroy(struct cv *);
void	cv_wait(struct cv *, struct mtx *);
/* Returns EWOULDBLOCK when "ticks" (milliseconds) passed. */
int	cv_timedwait(struct cv *, struct mtx *, int);
void	cv_signal(struct cv *);
void	cv_broadcast(struct cv *);

typedef void callout_fn_t (void *);
struct eden_callout_state;
struct callout {
	/* Freed by callout_drain(); the next callout_reset() allocates again. */
	struct eden_callout_state *state;
	struct mtx *c_mtx;
	int	c_flags;
	callout_fn_t *c_func;	/* only written in polling mode */
};

void	callout_init_mtx(struct callout *, struct mtx *, int);
void	callout_reset(struct callout *, int, callout_fn_t *, void *);
void	callout_stop(struct callout *);
void	callout_drain(struct callout *);
int	callout_pending(struct callout *);
void	eden_usb_sync_init(void);
void	eden_usb_sync_uninit(void);

#define	cv_wait_sig(cv, m) (cv_wait(cv, m), 0)

/* Channel sleeps (usbhid.c). "timo" is in ticks (milliseconds), 0 waits. */
int	mtx_sleep(void *, struct mtx *, int, const char *, int);
int	msleep_sbt(void *, struct mtx *, int, const char *, int64_t, int64_t, int);
void	wakeup(void *);
void	wakeup_one(void *);
#define	SBT_1MS ((int64_t)((1LL << 32) / 1000))
#define	C_HARDCLOCK 0

/* Kernel threads (usb_process.c); priorities stay at the XNU default. */
#define	thread_lock(td) do { } while (0)
#define	thread_unlock(td) do { } while (0)
#define	sched_prio(td, prio) do { } while (0)
#define	kthread_suspend(td, timo) (0)
#define	kthread_suspend_check() do { } while (0)
#define	PRI_MIN_KERN 48
#define	PWAIT (PRI_MIN_KERN + 28)
struct proc;
struct thread;
#define	curthread ((struct thread *)eden_os_thread_self())
#define	RFHIGHPID 0
int	kproc_kthread_add(void (*)(void *), void *, struct proc **,
	    struct thread **, int, int, const char *, const char *, ...);
int	kthread_add(void (*)(void *), void *, struct proc *,
	    struct thread **, int, int, const char *, ...);
void	kthread_exit(void) __attribute__((noreturn));

#endif /* EDEN_USB_SYNC_H */

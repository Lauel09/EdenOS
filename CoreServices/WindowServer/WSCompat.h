/*
 * WSCompat.h — the few FreeBSD-only interfaces WindowServer used, expressed on
 * XNU: login_cap(3), kvm_getprocs(3) and mmap flags.  Everything here is a
 * thin shim; nothing is emulated beyond what WindowServer actually calls.
 */
#ifndef WSCOMPAT_H
#define WSCOMPAT_H

#include <sys/types.h>
#include <sys/mman.h>
#include <sys/sysctl.h>
#include <sys/param.h>
#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <string.h>
#include <unistd.h>

#ifndef MAP_NOCORE
#define MAP_NOCORE 0	/* FreeBSD: exclude from core dumps; no XNU equivalent */
#endif
#ifndef MAP_NOSYNC
#define MAP_NOSYNC 0	/* FreeBSD: no XNU equivalent */
#endif

/* ---- login_cap(3): only setusercontext(LOGIN_SETALL & ~LOGIN_SETLOGIN) ---- */
typedef struct ws_login_cap { int unused; } login_cap_t;
#define LOGIN_SETLOGIN 0x0001
#define LOGIN_SETALL   0xffff

static inline login_cap_t *login_getpwclass(const struct passwd *pw)
{
	static login_cap_t lc;
	(void)pw;
	return &lc;
}

static inline void login_close(login_cap_t *lc) { (void)lc; }

/* Drop to the user's identity: groups, gid, uid (the login-class limits and
 * environment of FreeBSD's version have no counterpart here). */
static inline int setusercontext(login_cap_t *lc, const struct passwd *pw,
    uid_t uid, unsigned int flags)
{
	(void)lc; (void)flags;
	if (initgroups(pw->pw_name, (int)pw->pw_gid) < 0)
		return -1;
	if (setgid(pw->pw_gid) < 0)
		return -1;
	return setuid(uid);
}

/* ---- kvm_getprocs(KERN_PROC_PID): pid -> uid/gid via sysctl ---- */
struct ws_kinfo_proc {
	pid_t ki_pid;
	uid_t ki_uid;
	gid_t ki_rgid;
};
#define kinfo_proc ws_kinfo_proc	/* WindowServer's `struct kinfo_proc *kp` */
typedef int kvm_t;

static inline kvm_t *kvm_open(const char *a, const char *b, const char *c,
    int d, const char *e)
{
	static kvm_t handle = 1;
	(void)a; (void)b; (void)c; (void)d; (void)e;
	return &handle;
}

static inline void kvm_close(kvm_t *k) { (void)k; }

/* Returns a pointer to a static result (WindowServer reads it immediately). */
static inline struct ws_kinfo_proc *kvm_getprocs(kvm_t *k, int op, pid_t pid, int *count)
{
	static struct ws_kinfo_proc out;
	int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid };
	/* Darwin's struct is shadowed by the macro above; spell it via typeof. */
	#undef kinfo_proc
	struct kinfo_proc kp;
	#define kinfo_proc ws_kinfo_proc
	size_t len = sizeof(kp);

	(void)k; (void)op;
	*count = 0;
	memset(&kp, 0, sizeof(kp));
	if (sysctl(mib, 4, &kp, &len, NULL, 0) < 0 || len == 0)
		return NULL;
	out.ki_pid = kp.kp_proc.p_pid;
	out.ki_uid = kp.kp_eproc.e_ucred.cr_uid;
	out.ki_rgid = kp.kp_eproc.e_pcred.p_rgid;
	*count = 1;
	return &out;
}

#endif /* WSCOMPAT_H */

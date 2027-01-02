/*
 * vtty.c: Virtual terminal (/dev/vttyN) device driver
 *
 * Provides a minimal Linux-compatible VT subsystem for WindowServer.
 * WindowServer opens /dev/vtty0, queries/allocates VTs via ioctl
 * (VT_GETACTIVE, VT_OPENQRY, VT_ACTIVATE, VT_SETMODE), then switches
 * to the allocated VT.  Since this is a single-seat system with one
 * framebuffer, all VTs are aliases of the same underlying console.
 *
 * Registered as a pseudo-device via MASTER.
 */

#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/systm.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/conf.h>
#include <sys/proc.h>
#include <sys/proc_internal.h>
#include <sys/uio.h>
#include <sys/malloc.h>
#include <sys/vtty.h>
#include <sys/consio.h>
#include <miscfs/devfs/devfs.h>

int vtty_major = -1;
static void *vtty_nodes[MAX_VT];

#define VT_MINOR_BASE	0	/* /dev/vtty0 = minor 0 */

static int vtty_open(dev_t dev, int flags, int devtype, struct proc *p);
static int vtty_close(dev_t dev, int flags, int devtype, struct proc *p);
static int vtty_ioctl(dev_t dev, u_long cmd, caddr_t data, int flag, struct proc *p);

static struct cdevsw vtty_cdevsw = {
	.d_open       = vtty_open,
	.d_close      = vtty_close,
	.d_read       = eno_rdwrt,
	.d_write      = eno_rdwrt,
	.d_ioctl      = vtty_ioctl,
	.d_stop       = eno_stop,
	.d_reset      = eno_reset,
	.d_ttys       = NULL,
	.d_select     = eno_select,
	.d_mmap       = eno_mmap,
	.d_strategy   = eno_strat,
	.d_reserved_1 = NULL,
	.d_reserved_2 = NULL,
	.d_type       = D_TTY,   /* VTs are tty-class devices */
};

/*
 * vtty_init - MASTER pseudo-device init entry point.
 * Registers the char device and creates /dev/vtty0 through /dev/vtty7.
 */
int
vtty_init(__unused int the_cnt)
{
	vtty_major = cdevsw_add(-1, &vtty_cdevsw);
	if (vtty_major < 0) {
		printf("vtty: cdevsw_add() failed");
		return vtty_major;
	}

	for (int i = 0; i < MAX_VT; i++) {
		char name[16];
		snprintf(name, sizeof(name), "vtty%d", i);
		vtty_nodes[i] = devfs_make_node(
		    makedev(vtty_major, VT_MINOR_BASE + i),
		    DEVFS_CHAR, UID_ROOT, GID_TTY, 0620, "%s", name);
		if (vtty_nodes[i] == NULL) {
			printf("vtty: devfs_make_node(/dev/%s) failed", name);
		}
	}

	printf("vtty: /dev/vtty0 through /dev/vtty%d registered (major %d)",
	    MAX_VT - 1, vtty_major);
	return 0;
}

/*
 * vtty_open - open /dev/vttyN
 */
static int
vtty_open(__unused dev_t dev, __unused int flags,
          __unused int devtype, __unused struct proc *p)
{
	return 0;
}

/*
 * vtty_close - close /dev/vttyN
 */
static int
vtty_close(__unused dev_t dev, __unused int flags,
           __unused int devtype, __unused struct proc *p)
{
	return 0;
}

/*
 * vtty_ioctl - handle VT_GETACTIVE, VT_OPENQRY, VT_ACTIVATE, VT_SETMODE,
 *              VT_GETMODE, CONS_MOUSECTL, etc.
 */
static int
vtty_ioctl(__unused dev_t dev, u_long cmd, caddr_t data,
           __unused int flag, struct proc *p)
{
	int minor = minor(dev);

	switch (cmd) {
	case TIOCSCTTY: {
		/* Apple's tty.c handles TIOCSCTTY; the vnode layer
		 * (bsd/vfs/vfs_vnops.c vn_ioctl) stores s_ttyvp only when the
		 * device ioctl succeeds.  Apply the same guards Apple does:
		 * the caller must have a session and be its leader, and the
		 * session must not already have a controlling terminal. */
		struct session *sessp = SESSION_NULL;
		struct pgrp *pg = proc_pgrp(p, &sessp);
		bool have_tty;

		if (sessp == SESSION_NULL) {
			if (pg != PGRP_NULL) {
				pgrp_rele(pg);
			}
			return EPERM;
		}
		if (!SESS_LEADER(p, sessp)) {
			pgrp_rele(pg);
			return EPERM;
		}
		session_lock(sessp);
		have_tty = (sessp->s_ttyvp != NULL);
		session_unlock(sessp);
		pgrp_rele(pg);
		return have_tty ? EPERM : 0;
	}
	case VT_GETACTIVE: {
		/* Return the currently active VT (always 1) */
		if (data == NULL)
			return EINVAL;
		*(int *)data = 1;
		return 0;
	}
	case VT_OPENQRY: {
		/* Return the next allocatable VT (always 2) */
		if (data == NULL)
			return EINVAL;
		*(int *)data = 2;
		return 0;
	}
	case VT_ACTIVATE: {
		/* Activate VT given by data argument - no-op on single seat */
		return 0;
	}
	case VT_SETMODE: {
		/* Set VT mode - accept any mode on single seat */
		if (data == NULL)
			return EINVAL;
		return 0;
	}
	case VT_GETMODE: {
		if (data == NULL)
			return EINVAL;
		struct vt_mode *mode = (struct vt_mode *)data;
		mode->mode = VT_PROCESS;
		mode->waitv = 0;
		mode->relsig = 0;
		mode->acqsig = 0;
		mode->frsig = 0;
		return 0;
	}
	case VT_GETSTATE: {
		if (data == NULL)
			return EINVAL;
		struct vt_stat *state = (struct vt_stat *)data;
		state->v_active = 1;
		state->v_signal = 0;
		state->v_state = 0;
		return 0;
	}
	case VT_RELDISP:
	case VT_DISALLOCATE:
		return 0;
	case CONS_MOUSECTL:
		/* Hide/show mouse cursor - no-op on GOP framebuffer */
		return 0;
	default:
		return ENOTTY;
	}
}

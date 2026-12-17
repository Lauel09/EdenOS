#ifndef _SYS_VTTY_H_
#define _SYS_VTTY_H_

#include <sys/ioccom.h>

/*
 * Virtual terminal (VT) ioctl definitions.
 *
 * These match the Linux VT ioctl ABI so that userspace (WindowServer)
 * can allocate, activate, and query virtual terminals via /dev/vttyN.
 */

/* VT ioctl commands (Linux-compatible numbering) */
#define VT_GETMODE          _IOR('v', 1, struct vt_mode)
#define VT_SETMODE          _IOW('v', 2, struct vt_mode)
#define VT_GETACTIVE        _IOR('v', 3, int)
#define VT_ACTIVATE         _IO('v', 4)
#define VT_OPENQRY          _IOR('v', 6, int)
#define VT_RELDISP          _IOW('v', 7, int)
#define VT_DISALLOCATE      _IOW('v', 8, int)
#define VT_GETSTATE         _IOR('v', 9, struct vt_stat)

/* VT mode values */
#define VT_AUTO             0
#define VT_PROCESS          1
#define VT_ACKACQ           2

struct vt_mode {
	char	mode;		/* VT mode (VT_AUTO/VT_PROCESS/VT_ACKACQ) */
	char	waitv;		/* unused */
	short	relsig;		/* signal for release request */
	short	acqsig;		/* signal for acquire request */
	short	frsig;		/* signal for framebuffer switch */
};

struct vt_stat {
	unsigned short	v_active;	/* active VT */
	unsigned short	v_signal;	/* signal to send */
	unsigned short	v_state;	/* VT state */
};

#define MAX_VT		8		/* number of virtual terminals */

#endif /* _SYS_VTTY_H_ */

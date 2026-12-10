#ifndef _SYS_CONSIO_H_
#define _SYS_CONSIO_H_

#include <sys/ioccom.h>

/*
 * Console ioctl definitions (FreeBSD-compatible).
 *
 * Used by WindowServer to hide/show the console mouse cursor.
 */

struct mouse_info {
	int	operation;	/* operation to perform (MOUSE_*) */
	int	flags;		/* operation flags */
	int	buttons;	/* number of buttons */
	int	z;		/* z-axis position */
	int	x;		/* x position */
	int	y;		/* y position */
	int	xmin;		/* x min */
	int	ymin;		/* y min */
	int	xmax;		/* x max */
	int	ymax;		/* y max */
	int	packetsize;	/* packet size */
	int	datasize;	/* data size */
	int	protocol;	/* protocol */
	int	model;		/* model */
	int	vendor;		/* vendor */
	int	unit;		/* unit */
	int	type;		/* type */
	int	subtype;	/* subtype */
	int	resolution;	/* resolution */
	int	accelfactor;	/* acceleration factor */
	int	resolution_x;	/* x resolution */
	int	resolution_y;	/* y resolution */
	int	sample_rate;	/* sample rate */
	int	button_count;	/* button count */
	int	button_mask;	/* button mask */
	int	button_state;	/* button state */
	int	syn_dx;		/* synchronized dx */
	int	syn_dy;		/* synchronized dy */
	int	syn_dz;		/* synchronized dz */
	int	syn_buttons;	/* synchronized buttons */
	int	res0;		/* reserved */
	int	res1;		/* reserved */
	unsigned long long time;	/* timestamp */
};

#define MOUSE_HIDE	2	/* hide mouse cursor */
#define MOUSE_SHOW	1	/* show mouse cursor */

/* Console mouse control ioctl */
#define CONS_MOUSECTL	_IOW('C', 110, struct mouse_info)

#endif /* _SYS_CONSIO_H_ */

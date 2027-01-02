/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * The pointer side of a HID device: which of its reports hidms.c decodes (the
 * choice OpenBSD's ims makes) and what they mean in IOKit's conventions.
 */
#ifndef EDEN_HIDPTR_H
#define EDEN_HIDPTR_H

#include "eden_wsmouse.h"
#include "hid.h"
#include "hidmsvar.h"

#ifdef __cplusplus
extern "C" {
#endif

struct eden_ptr_event {
	int		absolute;
	int32_t		x, y;		/* 0 to EDEN_HIDPTR_ABS_MAX */
	int32_t		dx, dy;		/* relative motion, down positive */
	int32_t		scroll_v;	/* up positive */
	int32_t		scroll_h;	/* left positive */
	uint32_t	buttons;	/* left 1, right 2, middle 4 */
};

#define EDEN_HIDPTR_MAX 3
#define EDEN_HIDPTR_ABS_MAX 32767

struct eden_hidptr {
	struct device	dev;
	struct hidms	ms[EDEN_HIDPTR_MAX];
	int		reportid[EDEN_HIDPTR_MAX];
	int		count;
	int		pending;
	struct eden_ptr_event ev;
};

/* returns the number of pointer reports found */
int	eden_hidptr_setup(struct eden_hidptr *, const char *name, void *desc,
	    int dlen, int nrepid);
int	eden_hidptr_absolute(const struct eden_hidptr *);
/* returns nonzero when the report produced an event */
int	eden_hidptr_input(struct eden_hidptr *, int reportid, uint8_t *data,
	    u_int len, struct eden_ptr_event *);

#ifdef __cplusplus
}
#endif

#endif

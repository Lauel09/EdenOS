/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* The wsmouse calls hidms.c makes; eden_hidptr.c collects them into events. */
#ifndef EDEN_WSMOUSE_H
#define EDEN_WSMOUSE_H

#include "eden_ihidev_os.h"

enum wsmouseval { WSMOUSE_ABS_X, WSMOUSE_ABS_Y };

void	wsmouse_set(struct device *, enum wsmouseval, int, int);
void	wsmouse_buttons(struct device *, u_int);
void	wsmouse_motion(struct device *, int, int, int, int);
void	wsmouse_input_sync(struct device *);

#define WSMOUSE_INPUT(dev, btns, dx, dy, dz, dw)		\
	do {							\
		wsmouse_buttons((dev), (btns));			\
		wsmouse_motion((dev), (dx), (dy), (dz), (dw));	\
		wsmouse_input_sync(dev);			\
	} while (0)

#endif

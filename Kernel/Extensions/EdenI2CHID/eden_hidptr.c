/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#include "eden_hidptr.h"

/* ims_match() of OpenBSD's ims.c */
static int
pointer_report(void *desc, int dlen, int id)
{
	if (hid_is_collection(desc, dlen, id,
	    HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_POINTER)) ||
	    hid_is_collection(desc, dlen, id,
	    HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_MOUSE)) ||
	    hid_is_collection(desc, dlen, id,
	    HID_USAGE2(HUP_DIGITIZERS, HUD_PEN)))
		return (1);
	return (hid_is_collection(desc, dlen, id,
	    HID_USAGE2(HUP_DIGITIZERS, HUD_TOUCHSCREEN)) &&
	    hid_locate(desc, dlen, HID_USAGE2(HUP_GENERIC_DESKTOP, HUG_X),
	    id, hid_input, NULL, NULL));
}

static int
absolute(const struct hidms *ms)
{
	return ((ms->sc_flags & (HIDMS_ABSX | HIDMS_ABSY)) ==
	    (HIDMS_ABSX | HIDMS_ABSY));
}

int
eden_hidptr_setup(struct eden_hidptr *p, const char *name, void *desc,
    int dlen, int nrepid)
{
	int id, i;

	memset(p, 0, sizeof(*p));
	for (i = 0; i < 15 && name[i] != '\0'; i++)
		p->dev.dv_xname[i] = name[i];
	for (id = 0; id < nrepid && p->count < EDEN_HIDPTR_MAX; id++) {
		struct hidms *ms = &p->ms[p->count];

		if (!pointer_report(desc, dlen, id))
			continue;
		memset(ms, 0, sizeof(*ms));
		if (hidms_setup(&p->dev, ms, 0, id, desc, dlen) != 0)
			continue;
		if (ms->sc_loc_x.size == 0 || ms->sc_loc_y.size == 0)
			continue;
		/* one axis absolute, or no usable range: not a pointer */
		if (((ms->sc_flags & HIDMS_ABSX) != 0) !=
		    ((ms->sc_flags & HIDMS_ABSY) != 0))
			continue;
		if (absolute(ms) &&
		    (ms->sc_tsscale.maxx <= ms->sc_tsscale.minx ||
		    ms->sc_tsscale.maxy <= ms->sc_tsscale.miny))
			continue;
		ms->sc_wsmousedev = &p->dev;
		p->reportid[p->count++] = id;
	}
	return (p->count);
}

int
eden_hidptr_absolute(const struct eden_hidptr *p)
{
	return (p->count != 0 && absolute(&p->ms[0]));
}

/* from the device's logical range to IOKit's 16 bit bounds */
static int32_t
scale(int32_t value, int min, int max)
{
	int64_t v = (int64_t)value - min, range = (int64_t)max - min;

	if (v < 0)
		v = 0;
	if (v > range)
		v = range;
	return ((int32_t)(v * EDEN_HIDPTR_ABS_MAX / range));
}

/* hidms.c reports through these; they are all called on p->dev */
static struct eden_hidptr *
hidptr_of(struct device *dev)
{
	return ((struct eden_hidptr *)(void *)((char *)dev -
	    offsetof(struct eden_hidptr, dev)));
}

void
wsmouse_set(struct device *dev, enum wsmouseval type, int value, int aux)
{
	struct eden_hidptr *p = hidptr_of(dev);

	(void)aux;
	if (type == WSMOUSE_ABS_X)
		p->ev.x = value;
	else
		p->ev.y = value;
}

/* wsmouse numbers the buttons left, middle, right */
void
wsmouse_buttons(struct device *dev, u_int buttons)
{
	hidptr_of(dev)->ev.buttons = (buttons & ~6u) | ((buttons & 2u) << 1) |
	    ((buttons & 4u) >> 1);
}

/* wsmouse counts y up, z towards the user and w to the right */
void
wsmouse_motion(struct device *dev, int dx, int dy, int dz, int dw)
{
	struct eden_ptr_event *ev = &hidptr_of(dev)->ev;

	ev->dx = dx;
	ev->dy = (int32_t)(0u - (uint32_t)dy);
	ev->scroll_v = (int32_t)(0u - (uint32_t)dz);
	ev->scroll_h = (int32_t)(0u - (uint32_t)dw);
}

void
wsmouse_input_sync(struct device *dev)
{
	hidptr_of(dev)->pending = 1;
}

int
eden_hidptr_input(struct eden_hidptr *p, int reportid, uint8_t *data, u_int len,
    struct eden_ptr_event *out)
{
	int i;

	for (i = 0; i < p->count; i++) {
		struct hidms *ms = &p->ms[i];

		if (p->reportid[i] != reportid)
			continue;
		p->pending = 0;
		hidms_input(ms, data, len);
		if (!p->pending)
			return (0);
		*out = p->ev;
		out->absolute = absolute(ms);
		if (out->absolute) {
			out->x = scale(p->ev.x, ms->sc_tsscale.minx,
			    ms->sc_tsscale.maxx);
			out->y = scale(p->ev.y, ms->sc_tsscale.miny,
			    ms->sc_tsscale.maxy);
		}
		return (1);
	}
	return (0);
}

/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

#include "eden_usb_global.h"
#include <dev/hid/hid.h>
#include "eden_hid_input.h"

#define	EDEN_HID_FIELDS 512
#define	EDEN_HID_ARRAY 16	/* elements and listed usages of an array */

enum { F_KEY, F_BUTTON, F_X, F_Y, F_WHEEL, F_PAN, F_LED };

struct eden_hid_field {
	struct hid_location loc;
	int32_t usage;		/* page << 16 | usage; first of an array */
	int32_t logical_min;
	int32_t logical_max;
	uint8_t id;
	uint8_t kind;
	uint8_t relative;
	uint8_t array;
	uint8_t pressed;	/* a variable key or button */
	uint8_t nusages;
	uint16_t held[EDEN_HID_ARRAY];	/* usages an array reports down */
	uint32_t usages[EDEN_HID_ARRAY];
};

struct eden_hid_input {
	struct eden_hid_field *fields;
	uint32_t count;
	int kinds;
	int numbered;		/* reports start with their ID */
	uint32_t buttons;
	int32_t x, y;
	const void *descriptor;
	uint16_t length;
};

static int
eden_hid_classify(const struct hid_item *h, uint32_t usage)
{
	uint32_t page = usage >> 16, id = usage & 0xffff;
	int variable = (h->flags & HIO_VARIABLE) != 0;

	if (h->kind == hid_output)
		return (page == HUP_LEDS && variable && id >= 1 && id <= 3 ?
		    F_LED : -1);
	switch (page) {
	case HUP_KEYBOARD:
		return (F_KEY);
	case HUP_CONSUMER:
		if (variable && id == 0x238)	/* AC Pan */
			return (F_PAN);
		return (F_KEY);
	case HUP_BUTTON:
		return (variable && id >= 1 && id <= 32 ? F_BUTTON : -1);
	case HUP_GENERIC_DESKTOP:
		if (!variable)
			return (-1);
		if (id == HUG_X)
			return (F_X);
		if (id == HUG_Y)
			return (F_Y);
		if (id == HUG_WHEEL)
			return (F_WHEEL);
		return (-1);
	default:
		return (-1);
	}
}

/* Digitizers and joysticks are not turned into pointer events. */
static int
eden_hid_application(uint32_t usage)
{
	uint32_t page = usage >> 16, id = usage & 0xffff;

	if (page == HUP_GENERIC_DESKTOP)
		return (id == HUG_POINTER || id == HUG_MOUSE ||
		    id == HUG_KEYBOARD || id == HUG_KEYPAD ||
		    id == HUG_SYSTEM_CONTROL);
	return (page == HUP_CONSUMER);
}

static int
eden_hid_parse(struct eden_hid_input *in, enum hid_kind pass)
{
	struct eden_hid_field *f;
	struct hid_data *s;
	struct hid_item h;
	int application = 0, kind, i;
	uint32_t usage;

	s = hid_start_parse(in->descriptor, in->length, 1 << pass);
	if (s == NULL)
		return (0);
	while (hid_get_item(s, &h)) {
		if (h.kind == hid_collection) {
			if (h.collevel == 1)
				application = eden_hid_application(h.usage);
			continue;
		}
		if (h.kind != pass)
			continue;
		if (h.report_ID != 0)
			in->numbered = 1;
		if (!application || (h.flags & HIO_CONST) != 0 ||
		    h.loc.size == 0 || h.loc.size > 32 || h.loc.count == 0 ||
		    in->count == EDEN_HID_FIELDS)
			continue;
		usage = h.usage;
		kind = eden_hid_classify(&h, usage);
		if (kind < 0)
			continue;
		f = &in->fields[in->count++];
		f->loc = h.loc;
		f->usage = usage;
		f->logical_min = h.logical_minimum;
		f->logical_max = h.logical_maximum;
		/*
		 * With a minimum of 0 or more the maximum is unsigned: a one
		 * byte 0xff is 255, as boot keyboards declare their keys.
		 */
		if (f->logical_min >= 0 && f->logical_max < f->logical_min)
			f->logical_max = (int32_t)((uint32_t)f->logical_max &
			    (h.loc.size < 31 ? (1U << h.loc.size) - 1 : INT32_MAX));
		f->id = h.report_ID;
		f->kind = kind;
		f->relative = (h.flags & HIO_RELATIVE) != 0;
		f->array = (h.flags & HIO_VARIABLE) == 0;
		if (f->array) {
			if (f->loc.count > EDEN_HID_ARRAY)
				f->loc.count = EDEN_HID_ARRAY;
			if (h.nusages > 1) {
				f->nusages = h.nusages > EDEN_HID_ARRAY ?
				    EDEN_HID_ARRAY : h.nusages;
				for (i = 0; i < f->nusages; i++)
					f->usages[i] = h.usages[i];
			}
		}
		if (kind == F_KEY)
			in->kinds |= (usage >> 16) == HUP_CONSUMER ?
			    EDEN_HID_CONSUMER : EDEN_HID_KEYBOARD;
		else if (kind != F_LED && kind != F_PAN)
			in->kinds |= EDEN_HID_POINTER;
	}
	hid_end_parse(s);
	return (1);
}

struct eden_hid_input *
eden_hid_input_create(const void *descriptor, uint16_t length)
{
	struct eden_hid_input *in;

	if (descriptor == NULL || length == 0)
		return (NULL);
	in = eden_os_alloc(sizeof(*in));
	if (in == NULL)
		return (NULL);
	in->fields = eden_os_alloc(EDEN_HID_FIELDS * sizeof(*in->fields));
	if (in->fields == NULL) {
		eden_hid_input_destroy(in);
		return (NULL);
	}
	in->descriptor = descriptor;
	in->length = length;
	/* The parser takes one report kind at a time. */
	if (!eden_hid_parse(in, hid_input) || !eden_hid_parse(in, hid_output)) {
		eden_hid_input_destroy(in);
		return (NULL);
	}
	return (in);
}

void
eden_hid_input_destroy(struct eden_hid_input *in)
{
	if (in == NULL)
		return;
	if (in->fields != NULL)
		eden_os_free(in->fields);
	eden_os_free(in);
}

int
eden_hid_input_kinds(const struct eden_hid_input *in)
{
	return (in->kinds);
}

static void
eden_hid_key(const struct eden_hid_sink *sink, uint32_t page, uint32_t usage,
    int down)
{
	/* Usages 0 to 3 of the keyboard page are error codes, not keys. */
	if (usage == 0 || (page == HUP_KEYBOARD && usage < 4))
		return;
	sink->key(sink->ctx, page, usage, down);
}

/* The usages an array field holds down now; 0 marks an empty slot. */
static int
eden_hid_array(const struct eden_hid_field *f, const uint8_t *data,
    size_t length, uint16_t now[EDEN_HID_ARRAY])
{
	struct hid_location loc = f->loc;
	uint32_t i;
	int64_t index;
	int32_t value;

	loc.count = 1;
	for (i = 0; i < f->loc.count; i++, loc.pos += loc.size) {
		value = f->logical_min < 0 ? hid_get_data(data, length, &loc) :
		    (int32_t)hid_get_udata(data, length, &loc);
		now[i] = 0;
		if (value < f->logical_min || value > f->logical_max)
			continue;
		index = (int64_t)value - f->logical_min;
		if (f->nusages != 0)
			now[i] = index < f->nusages ? f->usages[index] : 0;
		else if ((f->usage & 0xffff) + index <= 0xffff)
			now[i] = (f->usage & 0xffff) + index;
		/* ErrorRollOver: keep the keys already held. */
		if ((f->usage >> 16) == HUP_KEYBOARD && now[i] == 1)
			return (0);
	}
	return (1);
}

static int
eden_hid_contains(const uint16_t *set, uint32_t count, uint16_t usage)
{
	uint32_t i;

	for (i = 0; i < count; i++)
		if (set[i] == usage)
			return (1);
	return (0);
}

static void
eden_hid_update_array(struct eden_hid_field *f, const uint16_t *now,
    const struct eden_hid_sink *sink)
{
	uint32_t i, count = f->loc.count, page = (uint32_t)f->usage >> 16;

	for (i = 0; i < count; i++)
		if (f->held[i] != 0 && !eden_hid_contains(now, count, f->held[i]))
			eden_hid_key(sink, page, f->held[i], 0);
	for (i = 0; i < count; i++)
		if (now[i] != 0 && !eden_hid_contains(f->held, count, now[i]) &&
		    !eden_hid_contains(now, i, now[i]))
			eden_hid_key(sink, page, now[i], 1);
	memcpy(f->held, now, count * sizeof(now[0]));
}

void
eden_hid_input_report(struct eden_hid_input *in, const uint8_t *data,
    size_t length, const struct eden_hid_sink *sink)
{
	struct eden_hid_field *f;
	uint16_t now[EDEN_HID_ARRAY];
	uint32_t i, buttons = in->buttons;
	int32_t value, dx = 0, dy = 0, wheel = 0, pan = 0;
	int32_t x = in->x, y = in->y, xmax = 0, ymax = 0;
	int motion = 0, absolute = 0;
	uint8_t id = 0;

	if (in->numbered) {
		if (length == 0)
			return;
		id = *data++;
		length--;
	}
	if (length > 4096)
		return;
	for (i = 0; i < in->count; i++) {
		f = &in->fields[i];
		if (f->id != id || f->kind == F_LED)
			continue;
		/* A field a short report lacks keeps its state. */
		if ((uint64_t)f->loc.pos + (uint64_t)f->loc.size * f->loc.count >
		    (uint64_t)length * 8)
			continue;
		if (f->array) {
			if (eden_hid_array(f, data, length, now))
				eden_hid_update_array(f, now, sink);
			continue;
		}
		value = f->logical_min < 0 ?
		    hid_get_data(data, length, &f->loc) :
		    (int32_t)hid_get_udata(data, length, &f->loc);
		switch (f->kind) {
		case F_KEY:
			if ((value != 0) != f->pressed) {
				f->pressed = value != 0;
				eden_hid_key(sink, (uint32_t)f->usage >> 16,
				    f->usage & 0xffff, f->pressed);
			}
			break;
		case F_BUTTON:
			f->pressed = value != 0;
			if (value != 0)
				buttons |= 1U << ((f->usage & 0xffff) - 1);
			else
				buttons &= ~(1U << ((f->usage & 0xffff) - 1));
			motion = 1;
			break;
		case F_X:
		case F_Y:
			motion = 1;
			if (f->relative) {
				*(f->kind == F_X ? &dx : &dy) = value;
				break;
			}
			absolute = 1;
			if (f->logical_max <= f->logical_min)
				break;
			if (value < f->logical_min)
				value = f->logical_min;
			if (value > f->logical_max)
				value = f->logical_max;
			*(f->kind == F_X ? &x : &y) =
			    (int32_t)((int64_t)value - f->logical_min);
			*(f->kind == F_X ? &xmax : &ymax) = (int32_t)
			    ((int64_t)f->logical_max - f->logical_min);
			break;
		case F_WHEEL:
			wheel = value;
			break;
		case F_PAN:
			pan = -value;	/* AC Pan is positive to the right */
			break;
		}
	}
	if (absolute && xmax > 0 && ymax > 0) {
		if (x != in->x || y != in->y || buttons != in->buttons)
			sink->pointer(sink->ctx, 1, x, y, xmax, ymax, buttons);
		in->x = x;
		in->y = y;
	} else if (motion && (dx != 0 || dy != 0 || buttons != in->buttons)) {
		sink->pointer(sink->ctx, 0, dx, dy, 0, 0, buttons);
	}
	in->buttons = buttons;
	if (wheel != 0 || pan != 0)
		sink->scroll(sink->ctx, wheel, pan);
}

void
eden_hid_input_release(struct eden_hid_input *in,
    const struct eden_hid_sink *sink)
{
	static const uint16_t none[EDEN_HID_ARRAY];
	struct eden_hid_field *f;
	uint32_t i;

	for (i = 0; i < in->count; i++) {
		f = &in->fields[i];
		if (f->array) {
			eden_hid_update_array(f, none, sink);
		} else if (f->kind == F_KEY && f->pressed) {
			f->pressed = 0;
			eden_hid_key(sink, (uint32_t)f->usage >> 16,
			    f->usage & 0xffff, 0);
		}
	}
	if (in->buttons != 0) {
		in->buttons = 0;
		sink->pointer(sink->ctx, 0, 0, 0, 0, 0, 0);
	}
}

size_t
eden_hid_input_leds(const struct eden_hid_input *in, unsigned leds,
    uint8_t *report, size_t size, uint8_t *id)
{
	const struct eden_hid_field *f, *first = NULL;
	struct hid_location loc;
	uint32_t i;
	int length;

	for (i = 0; i < in->count && first == NULL; i++)
		if (in->fields[i].kind == F_LED)
			first = &in->fields[i];
	if (first == NULL)
		return (0);
	/* Includes the report ID byte. */
	length = hid_report_size(in->descriptor, in->length, hid_output,
	    first->id);
	if (length <= 0 || (size_t)length > size)
		return (0);
	memset(report, 0, length);
	*id = first->id;
	if (first->id != 0)
		report[0] = first->id;
	for (i = 0; i < in->count; i++) {
		f = &in->fields[i];
		if (f->kind != F_LED || f->id != first->id)
			continue;
		if ((leds & (1U << ((f->usage & 0xffff) - 1))) == 0)
			continue;
		loc = f->loc;
		loc.count = 1;
		hid_put_udata(report + (first->id != 0), length -
		    (first->id != 0), &loc, 1);
	}
	return (length);
}

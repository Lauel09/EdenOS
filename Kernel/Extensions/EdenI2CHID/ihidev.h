/* $OpenBSD: ihidev.h,v 1.12 2026/06/01 18:04:05 mglocker Exp $ */
/*
 * HID-over-i2c driver
 *
 * Copyright (c) 2015, 2016 joshua stein <jcs@openbsd.org>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include "eden_ihidev_os.h"
#include "../EdenI2C/i2cvar.h"

/* longest report and report descriptor accepted from a device */
#define IHIDEV_MAX_REPORT	4096
#define IHIDEV_MAX_DESCRIPTOR	4096
#define IHIDEV_MAX_REPORT_IDS	256

/* 5.1.1 - HID Descriptor Format */
struct i2c_hid_desc {
	uint16_t wHIDDescLength;
	uint16_t bcdVersion;
	uint16_t wReportDescLength;
	uint16_t wReportDescRegister;
	uint16_t wInputRegister;
	uint16_t wMaxInputLength;
	uint16_t wOutputRegister;
	uint16_t wMaxOutputLength;
	uint16_t wCommandRegister;
	uint16_t wDataRegister;
	uint16_t wVendorID;
	uint16_t wProductID;
	uint16_t wVersionID;
	uint32_t reserved;
} __packed;

struct ihidev_softc {
	char		sc_name[16];
	i2c_tag_t	sc_tag;
	i2c_addr_t	sc_addr;

	u_int		sc_hid_desc_addr;
	union {
		uint8_t	hid_desc_buf[sizeof(struct i2c_hid_desc)];
		struct i2c_hid_desc hid_desc;
	};

	uint8_t		*sc_report;
	int		sc_reportlen;

	int		sc_nrepid;
	u_int		sc_isize;
	u_char		*sc_ibuf;
	int		sc_lastrepid;	/* report id of last non-empty input */
	int		sc_repsizes[IHIDEV_MAX_REPORT_IDS];

	int		sc_poll;
	int		sc_fastpoll;
	int		sc_dying;

	int		sc_quirks;

	/*
	 * Called for each input report: raw as the device sent it (report ID
	 * first when it has one), data without the ID at its declared size.
	 * raw is NULL for the zeroed report that ends a polled contact.
	 */
	void		*sc_cookie;
	void		(*sc_input)(void *, const u_char *raw, u_int rawlen,
			    int reportid, u_char *data, u_int len);
};

struct i2c_hid_report_request {
	u_int id;
	u_int type;
#define I2C_HID_REPORT_TYPE_INPUT	0x1
#define I2C_HID_REPORT_TYPE_OUTPUT	0x2
#define I2C_HID_REPORT_TYPE_FEATURE	0x3
	void *data;
	u_int len;
};

#ifdef __cplusplus
extern "C" {
#endif

/* all return 0 on success */
int ihidev_attach(struct ihidev_softc *);	/* leaves the device on */
void ihidev_detach(struct ihidev_softc *);	/* powers off; keeps memory */
void ihidev_free(struct ihidev_softc *);
int ihidev_suspend(struct ihidev_softc *);
int ihidev_resume(struct ihidev_softc *);
/* one input read; returns 0 when there was no report */
int ihidev_intr(struct ihidev_softc *);
/* len is the space in data, and on return the bytes the device sent */
int ihidev_get_report(struct ihidev_softc *, int type, int id, void *data, u_int *len);
int ihidev_set_report(struct ihidev_softc *, int type, int id, const void *data, u_int len);

#ifdef __cplusplus
}
#endif

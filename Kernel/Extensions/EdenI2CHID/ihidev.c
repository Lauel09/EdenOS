/* $OpenBSD: ihidev.c,v 1.47 2026/12/15 19:14:47 armani Exp $ */
/*
 * HID-over-i2c driver
 *
 * https://msdn.microsoft.com/en-us/library/windows/hardware/dn642101%28v=vs.85%29.aspx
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
#include "hid.h"
#include "ihidev.h"

/* #define IHIDEV_DEBUG */

#ifdef IHIDEV_DEBUG
#define DPRINTF(x) printf x
#else
#define DPRINTF(x)
#endif

/* 7.2 */
enum {
	I2C_HID_CMD_DESCR	= 0x0,
	I2C_HID_CMD_RESET	= 0x1,
	I2C_HID_CMD_GET_REPORT	= 0x2,
	I2C_HID_CMD_SET_REPORT	= 0x3,
	I2C_HID_CMD_GET_IDLE	= 0x4,
	I2C_HID_CMD_SET_IDLE	= 0x5,
	I2C_HID_CMD_GET_PROTO	= 0x6,
	I2C_HID_CMD_SET_PROTO	= 0x7,
	I2C_HID_CMD_SET_POWER	= 0x8,

	/* pseudo commands */
	I2C_HID_REPORT_DESCR	= 0x100,
	I2C_HID_RESET_RESPONSE	= 0x101,
};

static int I2C_HID_POWER_ON	= 0x0;
static int I2C_HID_POWER_OFF	= 0x1;

#define IHIDEV_QUIRK_RETRY_GET_REPORT	0x1

static const struct ihidev_quirks {
	uint16_t		ihq_vid;
	uint16_t		ihq_pid;
	int			ihq_quirks;
} ihidev_devs[] = {
	/* HONOR MagicBook Art 14 Touchpad (QTEC0002) */
	{ 0x35cc, 0x0104, IHIDEV_QUIRK_RETRY_GET_REPORT },
};

static int
ihidev_quirks(struct ihidev_softc *sc)
{
	const struct ihidev_quirks	*q;
	uint16_t			 vid, pid;
	int 				 i, nent;

	nent = (int)(sizeof(ihidev_devs) / sizeof(ihidev_devs[0]));

	vid = letoh16(sc->hid_desc.wVendorID);
	pid = letoh16(sc->hid_desc.wProductID);

	for (i = 0, q = ihidev_devs; i < nent; i++, q++)
		if (vid == q->ihq_vid && pid == q->ihq_pid)
			return (q->ihq_quirks);

	return (0);
}

static void
ihidev_sleep(struct ihidev_softc *sc, int ms)
{
	(void)sc;
	eden_ihid_sleep(ms);
}

static int
ihidev_hid_command(struct ihidev_softc *sc, int hidcmd, void *arg)
{
	int res = 1;

	iic_acquire_bus(sc->sc_tag, 0);

	switch (hidcmd) {
	case I2C_HID_CMD_DESCR: {
		/*
		 * 5.2.2 - HID Descriptor Retrieval
		 * register is passed from the controller
		 */
		uint8_t cmd[] = {
			htole16(sc->sc_hid_desc_addr) & 0xff,
			htole16(sc->sc_hid_desc_addr) >> 8,
		};

		DPRINTF(("%s: HID command I2C_HID_CMD_DESCR at 0x%x\n",
		    sc->sc_name, htole16(sc->sc_hid_desc_addr)));

		/* 20 00 */
		res = iic_exec(sc->sc_tag, I2C_OP_READ_WITH_STOP, sc->sc_addr,
		    &cmd, sizeof(cmd), &sc->hid_desc_buf,
		    sizeof(struct i2c_hid_desc), 0);

		break;
	}
	case I2C_HID_CMD_RESET: {
		uint8_t cmd[] = {
			htole16(sc->hid_desc.wCommandRegister) & 0xff,
			htole16(sc->hid_desc.wCommandRegister) >> 8,
			0,
			I2C_HID_CMD_RESET,
		};

		DPRINTF(("%s: HID command I2C_HID_CMD_RESET\n",
		    sc->sc_name));

		/* 22 00 00 01 */
		res = iic_exec(sc->sc_tag, I2C_OP_WRITE_WITH_STOP, sc->sc_addr,
		    &cmd, sizeof(cmd), NULL, 0, 0);

		break;
	}
	case I2C_HID_CMD_GET_REPORT: {
		struct i2c_hid_report_request *rreq =
		    (struct i2c_hid_report_request *)arg;

		uint8_t cmd[] = {
			htole16(sc->hid_desc.wCommandRegister) & 0xff,
			htole16(sc->hid_desc.wCommandRegister) >> 8,
			0,
			I2C_HID_CMD_GET_REPORT,
			0, 0, 0,
		};
		int cmdlen = 7;
		int dataoff = 4;
		int report_id = rreq->id;
		int report_len = rreq->len + 2 + 1;
		int attempt, ntries, hdr;
		int d = 0;
		uint8_t *tmprep;

		DPRINTF(("%s: HID command I2C_HID_CMD_GET_REPORT %d "
		    "(type %d, len %d)\n", sc->sc_name, report_id,
		    rreq->type, rreq->len));

		/*
		 * 7.2.2.4 - "The protocol is optimized for Report < 15.  If a
		 * report ID >= 15 is necessary, then the Report ID in the Low
		 * Byte must be set to 1111 and a Third Byte is appended to the
		 * protocol.  This Third Byte contains the entire/actual report
		 * ID."
		 */
		if (report_id >= 15) {
			cmd[dataoff++] = report_id;
			report_id = 15;
		} else
			cmdlen--;

		cmd[2] = report_id | rreq->type << 4;

		cmd[dataoff++] = sc->hid_desc.wDataRegister & 0xff;
		cmd[dataoff] = sc->hid_desc.wDataRegister >> 8;

		/*
		 * 7.2.2.2 - Response will be a 2-byte length value,
		 * the report id, and then the report.
		 * Allocate rreq->len + 2 + 1 bytes, read into that temporary
		 * buffer, and then copy only the report back out to
		 * rreq->data.
		 */
		tmprep = malloc(report_len, M_DEVBUF, M_WAITOK | M_ZERO);
		if (tmprep == NULL)
			break;
		/* the length, and the ID when the report has one */
		hdr = 2 + (rreq->id ? 1 : 0);

		/* type 3 id 8: 22 00 38 02 23 00 */
		ntries = (sc->sc_quirks & IHIDEV_QUIRK_RETRY_GET_REPORT) ?
		    5 : 1;
		for (attempt = 0; attempt < ntries; attempt++) {
			memset(tmprep, 0, report_len);
			res = iic_exec(sc->sc_tag, I2C_OP_READ_WITH_STOP,
			    sc->sc_addr, &cmd, cmdlen, tmprep, report_len, 0);

			d = tmprep[0] | tmprep[1] << 8;
			if (res == 0 && d >= hdr &&
			    (rreq->id == 0 || tmprep[2] == rreq->id))
				break;
			res = res ? res : 1;

			if (attempt + 1 < ntries)
				ihidev_sleep(sc, 100);
		}

		if (res == 0) {
			if (d > report_len)
				d = report_len;
			d -= hdr;
			if (d > (int)rreq->len)
				d = rreq->len;
			memset(rreq->data, 0, rreq->len);
			memcpy(rreq->data, tmprep + hdr, d);
			rreq->len = d;
		}
		free(tmprep, M_DEVBUF, report_len);

		break;
	}
	case I2C_HID_CMD_SET_REPORT: {
		struct i2c_hid_report_request *rreq =
		    (struct i2c_hid_report_request *)arg;

		uint8_t cmd[] = {
			htole16(sc->hid_desc.wCommandRegister) & 0xff,
			htole16(sc->hid_desc.wCommandRegister) >> 8,
			0,
			I2C_HID_CMD_SET_REPORT,
			0, 0, 0, 0, 0, 0,
		};
		int cmdlen = sizeof(cmd);
		int report_id = rreq->id;
		int report_len = 2 + (report_id ? 1 : 0) + rreq->len;
		int dataoff;
		uint8_t *finalcmd;

		DPRINTF(("%s: HID command I2C_HID_CMD_SET_REPORT %d "
		    "(type %d, len %d):", sc->sc_name, report_id,
		    rreq->type, rreq->len));

		/*
		 * 7.2.3.4 - "The protocol is optimized for Report < 15.  If a
		 * report ID >= 15 is necessary, then the Report ID in the Low
		 * Byte must be set to 1111 and a Third Byte is appended to the
		 * protocol.  This Third Byte contains the entire/actual report
		 * ID."
		 */
		dataoff = 4;
		if (report_id >= 15) {
			cmd[dataoff++] = report_id;
			report_id = 15;
		} else
			cmdlen--;

		cmd[2] = report_id | rreq->type << 4;

		cmd[dataoff++] = htole16(sc->hid_desc.wDataRegister) & 0xff;
		cmd[dataoff++] = htole16(sc->hid_desc.wDataRegister) >> 8;

		cmd[dataoff++] = report_len & 0xff;
		cmd[dataoff++] = report_len >> 8;
		cmd[dataoff] = rreq->id;
		if (rreq->id == 0)
			cmdlen--;

		finalcmd = malloc(cmdlen + rreq->len, M_DEVBUF,
		    M_WAITOK | M_ZERO);
		if (finalcmd == NULL)
			break;

		memcpy(finalcmd, cmd, cmdlen);
		memcpy(finalcmd + cmdlen, rreq->data, rreq->len);

		/* type 3 id 4: 22 00 34 03 23 00 04 00 04 03 */
		res = iic_exec(sc->sc_tag, I2C_OP_WRITE_WITH_STOP, sc->sc_addr,
		    finalcmd, cmdlen + rreq->len, NULL, 0, 0);

		free(finalcmd, M_DEVBUF, cmdlen + rreq->len);

 		break;
 	}

	case I2C_HID_CMD_SET_POWER: {
		int power = *(int *)arg;
		uint8_t cmd[] = {
			htole16(sc->hid_desc.wCommandRegister) & 0xff,
			htole16(sc->hid_desc.wCommandRegister) >> 8,
			power,
			I2C_HID_CMD_SET_POWER,
		};

		DPRINTF(("%s: HID command I2C_HID_CMD_SET_POWER(%d)\n",
		    sc->sc_name, power));

		/* 22 00 00 08 */
		res = iic_exec(sc->sc_tag, I2C_OP_WRITE_WITH_STOP, sc->sc_addr,
		    &cmd, sizeof(cmd), NULL, 0, 0);

		break;
	}
	case I2C_HID_REPORT_DESCR: {
		uint8_t cmd[] = {
			htole16(sc->hid_desc.wReportDescRegister) & 0xff,
			htole16(sc->hid_desc.wReportDescRegister) >> 8,
		};

		DPRINTF(("%s: HID command I2C_HID_REPORT_DESCR at 0x%x with "
		    "size %d\n", sc->sc_name, cmd[0],
		    sc->sc_reportlen));

		/* 20 00 */
		res = iic_exec(sc->sc_tag, I2C_OP_READ_WITH_STOP, sc->sc_addr,
		    &cmd, sizeof(cmd), sc->sc_report, sc->sc_reportlen, 0);

		break;
	}
	case I2C_HID_RESET_RESPONSE: {
		int i;
		uint8_t buf[2] = { 0xff, 0xff };

		DPRINTF(("%s: HID command I2C_HID_RESET_RESPONSE\n",
		    sc->sc_name));

		/*
		 * 7.2.1 states that a device should response for RESET
		 * in less than 5 seconds. It uses poll instead of
		 * tsleep because interrupts are blocked during autoconf.
		 */
		for (i = 0; i < 50; i++) {
			ihidev_sleep(sc, 100);
			res = iic_exec(sc->sc_tag, I2C_OP_READ_WITH_STOP,
			    sc->sc_addr, NULL, 0, buf, sizeof(buf), 0);
			DPRINTF(("%s: read attempt %d: 0x%x, 0x%x, res: %d\n",
			    sc->sc_name, i, buf[0], buf[1], res));
			if (!res)
				res = (buf[0] != 0x00 || buf[1] != 0x00);
			if (!res)
				break;
		}

		break;
	}
	default:
		printf("%s: unknown command %d\n", sc->sc_name,
		    hidcmd);
	}

	iic_release_bus(sc->sc_tag, 0);

	return (res);
}

static int
ihidev_poweron(struct ihidev_softc *sc)
{
	if (ihidev_hid_command(sc, I2C_HID_CMD_SET_POWER, &I2C_HID_POWER_ON)) {
		printf("%s: failed to power on\n", sc->sc_name);
		return (1);
	}

	ihidev_sleep(sc, 100);

	return 0;
}


static int
ihidev_reset(struct ihidev_softc *sc)
{
	DPRINTF(("%s: resetting\n", sc->sc_name));

	if (ihidev_poweron(sc))
		return (1);

	if (ihidev_hid_command(sc, I2C_HID_CMD_RESET, 0)) {
		printf("%s: failed to reset hardware\n", sc->sc_name);

		ihidev_hid_command(sc, I2C_HID_CMD_SET_POWER,
		    &I2C_HID_POWER_OFF);

		return (1);
	}

	if (ihidev_hid_command(sc, I2C_HID_RESET_RESPONSE, 0)) {
		printf("%s: unexpected reset response\n",
		    sc->sc_name);
		return (1);
	}

	return (0);
}

/*
 * 5.2.2 - HID Descriptor Retrieval
 *
 * parse HID Descriptor that has already been read into hid_desc with
 * I2C_HID_CMD_DESCR
 */
static int
ihidev_hid_desc_parse(struct ihidev_softc *sc)
{
	int len, isize;

	sc->sc_quirks = ihidev_quirks(sc);

	/* must be v01.00 */
	if (letoh16(sc->hid_desc.bcdVersion) != 0x0100) {
		printf("%s: bad HID descriptor bcdVersion (0x%x)\n",
		    sc->sc_name, letoh16(sc->hid_desc.bcdVersion));
		return (1);
	}

	/* must be 30 bytes for v1.00 */
	if (letoh16(sc->hid_desc.wHIDDescLength) !=
	    sizeof(struct i2c_hid_desc)) {
		printf("%s: bad HID descriptor size (%d != %zu)\n",
		    sc->sc_name, letoh16(sc->hid_desc.wHIDDescLength),
		    sizeof(struct i2c_hid_desc));
		return (1);
	}

	len = letoh16(sc->hid_desc.wReportDescLength);
	if (len <= 0 || len > IHIDEV_MAX_DESCRIPTOR) {
		printf("%s: bad HID report descriptor size (%d)\n",
		    sc->sc_name, len);
		return (1);
	}

	isize = letoh16(sc->hid_desc.wMaxInputLength);
	if (isize < 2 || isize > IHIDEV_MAX_REPORT) {
		printf("%s: bad input report size (%d)\n", sc->sc_name, isize);
		return (1);
	}

	if (ihidev_reset(sc))
		return (1);

	sc->sc_reportlen = len;
	sc->sc_report = malloc(sc->sc_reportlen, M_DEVBUF, M_WAITOK | M_ZERO);
	if (sc->sc_report == NULL)
		return (1);

	if (ihidev_hid_command(sc, I2C_HID_REPORT_DESCR, 0)) {
		printf("%s: failed fetching HID report\n", sc->sc_name);
		return (1);
	}

	return (0);
}

static int
ihidev_maxrepid(void *buf, int len)
{
	struct hid_data *d;
	struct hid_item h;
	uint32_t maxid = 0;
	int seen = 0;

	h.report_ID = 0;
	for (d = hid_start_parse(buf, len, hid_all); hid_get_item(d, &h);) {
		seen = 1;
		if (h.report_ID > maxid)
			maxid = h.report_ID;
	}
	hid_end_parse(d);

	if (!seen || maxid >= IHIDEV_MAX_REPORT_IDS)
		return (-1);
	return (maxid);
}

int
ihidev_attach(struct ihidev_softc *sc)
{
	int repid, repsz;

	sc->sc_lastrepid = -1;

	/* a declared device that is not fitted does not answer: say nothing */
	if (ihidev_hid_command(sc, I2C_HID_CMD_DESCR, NULL))
		return (1);
	if (ihidev_hid_desc_parse(sc))
		goto fail;

	sc->sc_nrepid = ihidev_maxrepid(sc->sc_report, sc->sc_reportlen);
	if (sc->sc_nrepid < 0) {
		printf("%s: unusable report descriptor\n", sc->sc_name);
		goto fail;
	}
	sc->sc_nrepid++;

	/* find largest report size and allocate memory for input buffer */
	sc->sc_isize = letoh16(sc->hid_desc.wMaxInputLength);
	for (repid = 0; repid < sc->sc_nrepid; repid++) {
		repsz = hid_report_size(sc->sc_report, sc->sc_reportlen,
		    hid_input, repid);
		if (repsz < 0 || repsz > IHIDEV_MAX_REPORT) {
			printf("%s: report %d too long\n", sc->sc_name, repid);
			goto fail;
		}
		sc->sc_repsizes[repid] = repsz;
		/* Room for the length and the report ID in front. */
		if (repsz > 0 && repsz + 3 > (int)sc->sc_isize)
			sc->sc_isize = repsz + 3;
	}
	sc->sc_ibuf = malloc(sc->sc_isize, M_DEVBUF, M_WAITOK | M_ZERO);
	if (sc->sc_ibuf == NULL)
		goto fail;

	return (0);

fail:
	/* only a device that completed its reset is known to take commands */
	if (sc->sc_report != NULL)
		ihidev_detach(sc);
	ihidev_free(sc);
	return (1);
}

void
ihidev_detach(struct ihidev_softc *sc)
{
	sc->sc_dying = 1;
	if (ihidev_hid_command(sc, I2C_HID_CMD_SET_POWER, &I2C_HID_POWER_OFF))
		printf("%s: failed to power down\n", sc->sc_name);
}

void
ihidev_free(struct ihidev_softc *sc)
{
	if (sc->sc_ibuf != NULL) {
		free(sc->sc_ibuf, M_DEVBUF, sc->sc_isize);
		sc->sc_ibuf = NULL;
	}
	if (sc->sc_report != NULL) {
		free(sc->sc_report, M_DEVBUF, sc->sc_reportlen);
		sc->sc_report = NULL;
	}
}

int
ihidev_suspend(struct ihidev_softc *sc)
{
	sc->sc_dying = 1;
	return (ihidev_hid_command(sc, I2C_HID_CMD_SET_POWER,
	    &I2C_HID_POWER_OFF));
}

int
ihidev_resume(struct ihidev_softc *sc)
{
	int res = ihidev_poweron(sc);

	sc->sc_dying = 0;
	return (res);
}

int
ihidev_intr(struct ihidev_softc *sc)
{
	int psize, res, rsz, i, fast = 0, rawlen, maxlen;
	u_char *p;
	u_int rep = 0;

	if (sc->sc_dying)
		return (0);

	maxlen = letoh16(sc->hid_desc.wMaxInputLength);
	memset(sc->sc_ibuf, 0, sc->sc_isize);

	iic_acquire_bus(sc->sc_tag, 0);
	res = iic_exec(sc->sc_tag, I2C_OP_READ_WITH_STOP, sc->sc_addr, NULL, 0,
	    sc->sc_ibuf, maxlen, 0);
	iic_release_bus(sc->sc_tag, 0);
	if (res != 0) {
		sc->sc_fastpoll = 0;
		return (0);
	}

	/*
	 * 6.1.1 - First two bytes are the packet length, which must be less
	 * than or equal to wMaxInputLength
	 */
	psize = sc->sc_ibuf[0] | sc->sc_ibuf[1] << 8;
	if (psize <= 2 || psize > (int)sc->sc_isize) {
		if (sc->sc_poll) {
			/* empty packet: hand out a zeroed report once so
			 * that contacts are released (polled finger-up) */
			int lrep = sc->sc_lastrepid;

			if (lrep >= 0 && lrep < sc->sc_nrepid) {
				rsz = sc->sc_repsizes[lrep];
				if (rsz > 0 && rsz <= (int)sc->sc_isize) {
					memset(sc->sc_ibuf, 0, rsz);
					sc->sc_input(sc->sc_cookie, NULL, 0,
					    lrep, sc->sc_ibuf, rsz);
				}
				sc->sc_lastrepid = -1;
			}
			sc->sc_fastpoll = 0;
		}
		return (0);
	}
	/* no more than was read is real */
	if (psize > maxlen)
		psize = maxlen;

	/* 3rd byte is the report id */
	p = sc->sc_ibuf + 2;
	psize -= 2;
	rawlen = psize;
	if (psize > 0 && sc->sc_nrepid != 1)
		rep = *p++, psize--;

	if (rep >= (u_int)sc->sc_nrepid) {
		printf("%s: bad report id %d\n", sc->sc_name, rep);
		sc->sc_fastpoll = 0;
		return (0);
	}

	/* Hand the report over with its declared size. */
	rsz = sc->sc_repsizes[rep];
	if (psize > rsz)
		psize = rsz;
	else if (psize < rsz) {
		memset(p + psize, 0, rsz - psize);
		psize = rsz;
	}
	if (psize == 0) {
		sc->sc_fastpoll = 0;
		return (0);
	}

	for (i = 1; i < psize; i++) {
		if (p[i] != 0 && p[i] != 0xff)
			fast = 1;
	}

	sc->sc_lastrepid = rep;
	sc->sc_input(sc->sc_cookie, sc->sc_ibuf + 2, rawlen, rep, p, psize);
	sc->sc_fastpoll = fast;

	return (1);
}

int
ihidev_get_report(struct ihidev_softc *sc, int type, int id, void *data,
    u_int *len)
{
	struct i2c_hid_report_request rreq;

	if (id < 0 || id > 255 || *len == 0 || *len > IHIDEV_MAX_REPORT)
		return (1);
	rreq.type = type;
	rreq.id = id;
	rreq.data = data;
	rreq.len = *len;

	if (ihidev_hid_command(sc, I2C_HID_CMD_GET_REPORT, &rreq)) {
		printf("%s: failed fetching report\n", sc->sc_name);
		return (1);
	}
	*len = rreq.len;

	return (0);
}

int
ihidev_set_report(struct ihidev_softc *sc, int type, int id, const void *data,
    u_int len)
{
	struct i2c_hid_report_request rreq;

	if (id < 0 || id > 255 || len > IHIDEV_MAX_REPORT)
		return (1);
	rreq.type = type;
	rreq.id = id;
	rreq.data = (void *)(uintptr_t)data;
	rreq.len = len;

	if (ihidev_hid_command(sc, I2C_HID_CMD_SET_REPORT, &rreq)) {
		printf("%s: failed setting report\n", sc->sc_name);
		return (1);
	}

	return (0);
}

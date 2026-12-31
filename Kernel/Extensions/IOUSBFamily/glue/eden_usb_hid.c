/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The child of usbhid (FreeBSD's hidbus place). usbhid calls the interrupt
 * handler with its lock held, so reports are queued here and one thread per
 * interface hands them to IOKit and writes the LEDs.
 */

#include "eden_usb_global.h"
#include <dev/hid/hid.h>
#include "hid_if.h"
#include "eden_usb_dev.h"
#include "eden_usb_hid.h"
#include "eden_usb_hw.h"

#define	EDEN_HID_QUEUE 64

struct eden_usb_hw *eden_usb_hw_of(device_t);	/* eden_usb_bus.c */

struct eden_usb_hid {
	struct mtx mtx;
	struct cv cv;
	device_t dev;		/* the hidbus child */
	void *nub;
	struct eden_hid_input *input;
	struct eden_hid_sink sink;
	uint8_t *descriptor;
	uint16_t descriptor_length;
	uint8_t *queue;		/* EDEN_HID_QUEUE reports of "size" bytes */
	uint32_t lengths[EDEN_HID_QUEUE];
	uint32_t head;
	uint32_t count;
	uint32_t size;
	uint8_t *report;	/* the thread's copy */
	unsigned leds_wanted;
	unsigned leds_sent;
	char name[80];
	char serial[80];
	int refs;
	int users;
	int running;
	int dead;
};

struct eden_hidbus_softc {
	struct eden_usb_hid *hid;
};

void
eden_usb_hid_retain(struct eden_usb_hid *hid)
{
	mtx_lock(&hid->mtx);
	hid->refs++;
	mtx_unlock(&hid->mtx);
}

void
eden_usb_hid_release(struct eden_usb_hid *hid)
{
	int last;

	mtx_lock(&hid->mtx);
	last = (--hid->refs == 0);
	mtx_unlock(&hid->mtx);
	if (!last)
		return;
	eden_hid_input_destroy(hid->input);
	if (hid->descriptor != NULL)
		eden_os_free(hid->descriptor);
	if (hid->queue != NULL)
		eden_os_free(hid->queue);
	if (hid->report != NULL)
		eden_os_free(hid->report);
	cv_destroy(&hid->cv);
	mtx_destroy(&hid->mtx);
	eden_os_free(hid);
}

void
eden_usb_hid_set_leds(struct eden_usb_hid *hid, unsigned leds)
{
	mtx_lock(&hid->mtx);
	hid->leds_wanted = leds;
	cv_broadcast(&hid->cv);
	mtx_unlock(&hid->mtx);
}

/* Holds the device for a request; false once it is detaching. */
static int
eden_hid_enter(struct eden_usb_hid *hid)
{
	int ok;

	mtx_lock(&hid->mtx);
	ok = !hid->dead;
	if (ok)
		hid->users++;
	mtx_unlock(&hid->mtx);
	return (ok);
}

static void
eden_hid_leave(struct eden_usb_hid *hid)
{
	mtx_lock(&hid->mtx);
	hid->users--;
	cv_broadcast(&hid->cv);
	mtx_unlock(&hid->mtx);
}

static int
eden_hid_error(int error)
{
	switch (error) {
	case 0:
		return (EDEN_USB_OK);
	case ENOMEM:
		return (EDEN_USB_NOMEM);
	case EINVAL:
	case ENOBUFS:
		return (EDEN_USB_INVAL);
	case ETIMEDOUT:
		return (EDEN_USB_TIMEOUT);
	default:
		return (EDEN_USB_IOERR);
	}
}

int
eden_usb_hid_get_report(struct eden_usb_hid *hid, uint8_t type, uint8_t id,
    void *data, uint16_t length)
{
	int error;

	if (!eden_hid_enter(hid))
		return (EDEN_USB_NODEV);
	error = HID_GET_REPORT(device_get_parent(hid->dev), hid->dev, data,
	    length, NULL, type, id);
	eden_hid_leave(hid);
	return (eden_hid_error(error));
}

int
eden_usb_hid_set_report(struct eden_usb_hid *hid, uint8_t type, uint8_t id,
    const void *data, uint16_t length)
{
	int error;

	if (!eden_hid_enter(hid))
		return (EDEN_USB_NODEV);
	error = HID_SET_REPORT(device_get_parent(hid->dev), hid->dev, data,
	    length, type, id);
	eden_hid_leave(hid);
	return (eden_hid_error(error));
}

static void
eden_hid_intr(void *context, void *data, hid_size_t length)
{
	struct eden_usb_hid *hid = context;
	uint32_t slot;

	mtx_lock(&hid->mtx);
	if (!hid->dead && length != 0 && hid->count < EDEN_HID_QUEUE) {
		if (length > hid->size)
			length = hid->size;
		slot = (hid->head + hid->count) % EDEN_HID_QUEUE;
		memcpy(hid->queue + (size_t)slot * hid->size, data, length);
		hid->lengths[slot] = length;
		hid->count++;
		cv_broadcast(&hid->cv);
	}
	mtx_unlock(&hid->mtx);
}

static void
eden_hid_write_leds(struct eden_usb_hid *hid, unsigned leds)
{
	uint8_t report[64], id = 0;
	size_t length;

	length = eden_hid_input_leds(hid->input, leds, report, sizeof(report),
	    &id);
	if (length != 0)
		(void)eden_usb_hid_set_report(hid, 2, id, report, length);
}

static void
eden_hid_thread(void *arg)
{
	struct eden_usb_hid *hid = arg;
	uint32_t length;
	unsigned leds;

	mtx_lock(&hid->mtx);
	while (!hid->dead) {
		if (hid->count != 0) {
			length = hid->lengths[hid->head];
			memcpy(hid->report,
			    hid->queue + (size_t)hid->head * hid->size, length);
			hid->head = (hid->head + 1) % EDEN_HID_QUEUE;
			hid->count--;
			mtx_unlock(&hid->mtx);
			eden_usb_hid_input(hid->nub, hid->report, length);
			eden_hid_input_report(hid->input, hid->report, length,
			    &hid->sink);
			mtx_lock(&hid->mtx);
		} else if (hid->leds_wanted != hid->leds_sent) {
			leds = hid->leds_wanted;
			hid->leds_sent = leds;
			mtx_unlock(&hid->mtx);
			eden_hid_write_leds(hid, leds);
			mtx_lock(&hid->mtx);
		} else
			cv_wait(&hid->cv, &hid->mtx);
	}
	hid->running = 0;
	cv_broadcast(&hid->cv);
	mtx_unlock(&hid->mtx);
	kthread_exit();
}

static int
eden_hidbus_probe(device_t dev)
{
	(void)dev;
	return (BUS_PROBE_DEFAULT);
}

static void
eden_hid_shutdown(struct eden_usb_hid *hid)
{
	device_t parent = device_get_parent(hid->dev);

	(void)HID_INTR_STOP(parent, hid->dev);
	mtx_lock(&hid->mtx);
	hid->dead = 1;
	cv_broadcast(&hid->cv);
	while (hid->running || hid->users != 0)
		cv_wait(&hid->cv, &hid->mtx);
	mtx_unlock(&hid->mtx);
	HID_INTR_UNSETUP(parent, hid->dev);
	eden_hid_input_release(hid->input, &hid->sink);
	eden_usb_hid_removed(hid->nub);
}

static int
eden_hidbus_attach(device_t dev)
{
	struct eden_hidbus_softc *sc = device_get_softc(dev);
	const struct hid_device_info *info = device_get_ivars(dev);
	device_t parent = device_get_parent(dev);
	struct usb_attach_arg *uaa = device_get_ivars(parent);
	struct usb_device *udev = uaa->device;
	struct eden_usb_hid_info nub;
	struct eden_usb_hid *hid;
	struct hid_rdesc_info rdesc;
	struct thread *td;
	uint8_t id;
	int isize;

	hid = eden_os_alloc(sizeof(*hid));
	if (hid == NULL)
		return (ENOMEM);
	mtx_init(&hid->mtx, "eden usb hid", NULL, MTX_DEF);
	cv_init(&hid->cv, "eden usb hid");
	hid->dev = dev;
	hid->refs = 1;
	strlcpy(hid->name, info->name, sizeof(hid->name));
	strlcpy(hid->serial, info->serial, sizeof(hid->serial));

	hid->descriptor_length = info->rdescsize;
	if (info->rdescsize == 0 ||
	    (hid->descriptor = eden_os_alloc(info->rdescsize)) == NULL ||
	    HID_GET_RDESC(parent, dev, hid->descriptor, info->rdescsize) != 0)
		goto fail;
	hid->input = eden_hid_input_create(hid->descriptor,
	    hid->descriptor_length);
	if (hid->input == NULL)
		goto fail;

	memset(&rdesc, 0, sizeof(rdesc));
	rdesc.data = hid->descriptor;
	rdesc.len = hid->descriptor_length;
	isize = hid_report_size_max(rdesc.data, rdesc.len, hid_input,
	    &rdesc.iid);
	rdesc.isize = isize;
	rdesc.osize = hid_report_size_max(rdesc.data, rdesc.len, hid_output,
	    &rdesc.oid);
	rdesc.fsize = hid_report_size_max(rdesc.data, rdesc.len, hid_feature,
	    &rdesc.fid);
	if (isize <= 0)
		goto fail;
	hid->size = isize;
	hid->queue = eden_os_alloc((size_t)hid->size * EDEN_HID_QUEUE);
	hid->report = eden_os_alloc(hid->size);
	if (hid->queue == NULL || hid->report == NULL)
		goto fail;

	/* A boot device may come up speaking the boot protocol. */
	if (uaa->info.bInterfaceSubClass == UISUBCLASS_BOOT)
		(void)HID_SET_PROTOCOL(parent, dev, 1);

	memset(&nub, 0, sizeof(nub));
	nub.controller = eden_usb_hw_of(udev->bus->parent)->ctx;
	nub.vendor = UGETW(udev->ddesc.idVendor);
	nub.product = UGETW(udev->ddesc.idProduct);
	nub.version = UGETW(udev->ddesc.bcdDevice);
	/* Bus, then device and interface: unique while attached. */
	id = uaa->info.bIfaceNum;
	nub.location_id = (uint32_t)device_get_unit(udev->bus->bdev) << 24 |
	    (uint32_t)udev->device_index << 8 | id;
	nub.kinds = eden_hid_input_kinds(hid->input);
	nub.descriptor = hid->descriptor;
	nub.descriptor_length = hid->descriptor_length;
	nub.name = hid->name;
	nub.serial = hid->serial;
	hid->nub = eden_usb_hid_added(hid, &nub);
	if (hid->nub == NULL)
		goto fail;
	eden_usb_hid_sink(hid->nub, &hid->sink);

	HID_INTR_SETUP(parent, dev, eden_hid_intr, hid, &rdesc);
	hid->running = 1;
	if (kthread_add(eden_hid_thread, hid, NULL, &td, 0, 0, "usbhid") != 0)
		hid->running = 0;
	if (!hid->running || HID_INTR_START(parent, dev) != 0) {
		eden_hid_shutdown(hid);
		eden_usb_hid_release(hid);
		return (ENXIO);
	}
	sc->hid = hid;
	return (0);
fail:
	eden_usb_hid_release(hid);
	return (ENXIO);
}

static int
eden_hidbus_detach(device_t dev)
{
	struct eden_hidbus_softc *sc = device_get_softc(dev);

	if (sc->hid != NULL) {
		eden_hid_shutdown(sc->hid);
		eden_usb_hid_release(sc->hid);
		sc->hid = NULL;
	}
	return (0);
}

/*
 * usbhid's ioctl forwards raw requests from character devices, which do not
 * exist here; usb_generic.c, which checks them, is not imported.
 */
int
usb_check_request(struct usb_device *udev, struct usb_device_request *req)
{
	(void)udev;
	(void)req;
	return (EPERM);
}

static device_method_t eden_hidbus_methods[] = {
	DEVMETHOD(device_probe, eden_hidbus_probe),
	DEVMETHOD(device_attach, eden_hidbus_attach),
	DEVMETHOD(device_detach, eden_hidbus_detach),
	DEVMETHOD_END
};

static driver_t eden_hidbus_driver = {
	.name = "hidbus",
	.methods = eden_hidbus_methods,
	.size = sizeof(struct eden_hidbus_softc),
};

DRIVER_MODULE(hidbus, usbhid, eden_hidbus_driver, NULL, NULL);

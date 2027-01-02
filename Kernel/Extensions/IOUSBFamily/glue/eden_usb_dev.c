/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * Device handles and pipes for the IOKit nubs.
 *
 * Lock order: dev->mtx before pipe->mtx; neither is held across a USB stack
 * call that sleeps. dev->users counts calls inside the stack, and removal
 * waits for it to drain before the usb_device is freed.
 */

#include "eden_usb_global.h"
#include "eden_usb_dev.h"
#include "eden_usb_hw.h"

#define	EDEN_PIPE_BUFSIZE 16384

struct eden_usb_hw *eden_usb_hw_of(device_t);	/* eden_usb_bus.c */

struct eden_usb_pipe {
	struct eden_usb_pipe *next;
	struct mtx mtx;
	struct cv cv;
	struct usb_xfer *xfer;
	uint8_t address;		/* bEndpointAddress */
	uint8_t iface_index;
	uint32_t generation;
	int busy;
	int done;
	int result;
	int clear_stall;
	uint8_t *data;
	uint32_t length;
	uint32_t offset;
	uint32_t chunk;
};

struct eden_usb_dev {
	struct eden_usb_dev *next;
	struct usb_device *udev;	/* NULL once removed */
	void *nub;
	struct mtx mtx;
	struct cv cv;
	struct eden_usb_pipe *pipes;
	int refs;
	int users;
	int dead;
	int reconfiguring;
};

static struct mtx eden_dev_list_mtx;
static struct eden_usb_dev *eden_dev_list;
static struct usb_bus_methods eden_methods;
static const struct usb_bus_methods *eden_methods_orig;

static int
eden_usb_error(usb_error_t error)
{
	switch (error) {
	case USB_ERR_NORMAL_COMPLETION:
	case USB_ERR_SHORT_XFER:
		return (EDEN_USB_OK);
	case USB_ERR_TIMEOUT:
		return (EDEN_USB_TIMEOUT);
	case USB_ERR_STALLED:
		return (EDEN_USB_STALL);
	case USB_ERR_CANCELLED:
		return (EDEN_USB_ABORTED);
	case USB_ERR_NOMEM:
		return (EDEN_USB_NOMEM);
	case USB_ERR_INVAL:
	case USB_ERR_BAD_BUFSIZE:
		return (EDEN_USB_INVAL);
	case USB_ERR_IN_USE:
		return (EDEN_USB_BUSY);
	default:
		return (EDEN_USB_IOERR);
	}
}

void
eden_usb_dev_retain(struct eden_usb_dev *dev)
{
	mtx_lock(&dev->mtx);
	dev->refs++;
	mtx_unlock(&dev->mtx);
}

void
eden_usb_dev_release(struct eden_usb_dev *dev)
{
	int last;

	mtx_lock(&dev->mtx);
	last = (--dev->refs == 0);
	mtx_unlock(&dev->mtx);
	if (last) {
		cv_destroy(&dev->cv);
		mtx_destroy(&dev->mtx);
		eden_os_free(dev);
	}
}

/* Returns the usb_device, held until eden_dev_leave(), or NULL. */
static struct usb_device *
eden_dev_enter(struct eden_usb_dev *dev)
{
	struct usb_device *udev = NULL;

	mtx_lock(&dev->mtx);
	while (dev->reconfiguring && !dev->dead)
		cv_wait(&dev->cv, &dev->mtx);
	if (!dev->dead) {
		udev = dev->udev;
		dev->users++;
	}
	mtx_unlock(&dev->mtx);
	return (udev);
}

static void
eden_dev_leave(struct eden_usb_dev *dev)
{
	mtx_lock(&dev->mtx);
	dev->users--;
	cv_broadcast(&dev->cv);
	mtx_unlock(&dev->mtx);
}

static struct eden_usb_pipe *
eden_pipe_find(struct eden_usb_dev *dev, uint8_t address)
{
	struct eden_usb_pipe *p;

	for (p = dev->pipes; p != NULL; p = p->next)
		if (p->address == address)
			break;
	return (p);
}

/* Ends the running transfer of a pipe and those requested before now. */
static void
eden_pipe_cancel(struct eden_usb_pipe *p)
{
	mtx_lock(&p->mtx);
	p->generation++;
	if (p->busy && !p->done) {
		usbd_transfer_stop(p->xfer);
		/* A transfer stopped before its setup never calls back. */
		p->done = 1;
		p->result = EDEN_USB_ABORTED;
		cv_broadcast(&p->cv);
	}
	mtx_unlock(&p->mtx);
}

/*
 * Cancels and frees the pipes of one interface, or all of them for
 * USB_IFACE_INDEX_ANY. New calls must be held off by the caller.
 */
static void
eden_dev_drop_pipes(struct eden_usb_dev *dev, uint8_t iface_index)
{
	struct eden_usb_pipe **link, *p, *dropped = NULL;

	mtx_lock(&dev->mtx);
	for (p = dev->pipes; p != NULL; p = p->next)
		if (iface_index == USB_IFACE_INDEX_ANY ||
		    p->iface_index == iface_index)
			eden_pipe_cancel(p);
	while (dev->users != 0)
		cv_wait(&dev->cv, &dev->mtx);
	for (link = &dev->pipes; (p = *link) != NULL;) {
		if (iface_index == USB_IFACE_INDEX_ANY ||
		    p->iface_index == iface_index) {
			*link = p->next;
			p->next = dropped;
			dropped = p;
		} else
			link = &p->next;
	}
	mtx_unlock(&dev->mtx);

	while ((p = dropped) != NULL) {
		dropped = p->next;
		usbd_transfer_unsetup(&p->xfer, 1);
		cv_destroy(&p->cv);
		mtx_destroy(&p->mtx);
		eden_os_free(p);
	}
}

static struct eden_usb_dev *
eden_dev_of(struct usb_device *udev)
{
	struct eden_usb_dev *dev;

	mtx_lock(&eden_dev_list_mtx);
	for (dev = eden_dev_list; dev != NULL; dev = dev->next)
		if (dev->udev == udev)
			break;
	mtx_unlock(&eden_dev_list_mtx);
	return (dev);
}

static void
eden_dev_removed(struct eden_usb_dev *dev)
{
	struct eden_usb_dev **link;
	int giant = 0;

	mtx_lock(&eden_dev_list_mtx);
	for (link = &eden_dev_list; *link != NULL; link = &(*link)->next) {
		if (*link == dev) {
			*link = dev->next;
			break;
		}
	}
	mtx_unlock(&eden_dev_list_mtx);

	/*
	 * The explore thread holds Giant here, and a configuration change that
	 * must finish first takes it. As in FreeBSD, sleeping lets go of it.
	 */
	while (mtx_owned(&Giant)) {
		mtx_unlock(&Giant);
		giant++;
	}
	mtx_lock(&dev->mtx);
	dev->dead = 1;
	cv_broadcast(&dev->cv);
	mtx_unlock(&dev->mtx);
	eden_dev_drop_pipes(dev, USB_IFACE_INDEX_ANY);
	mtx_lock(&dev->mtx);
	while (dev->reconfiguring)
		cv_wait(&dev->cv, &dev->mtx);
	mtx_unlock(&dev->mtx);
	while (giant-- > 0)
		mtx_lock(&Giant);
	dev->udev = NULL;
	if (dev->nub != NULL)
		eden_usb_nub_removed(dev->nub);
	eden_usb_dev_release(dev);
}

/* usb_free_device() announces the detach first, with the device intact. */
static void
eden_usb_state_change(struct usb_device *udev)
{
	struct eden_usb_dev *dev;

	if (eden_methods_orig->device_state_change != NULL)
		eden_methods_orig->device_state_change(udev);
	if (usb_get_device_state(udev) != USB_STATE_DETACHED)
		return;
	dev = eden_dev_of(udev);
	if (dev != NULL)
		eden_dev_removed(dev);
}

void
eden_usb_dev_init(void)
{
	mtx_init(&eden_dev_list_mtx, "eden usb devices", NULL, MTX_DEF);
}

/* Runs on the explore thread of the bus. */
void
eden_usb_dev_configured(struct usb_device *udev)
{
	struct eden_usb_dev *dev;
	struct eden_usb_hw *hw;

	/*
	 * Every bus has the same methods; copy them once, as another
	 * controller's thread may be calling through the copy.
	 */
	mtx_lock(&eden_dev_list_mtx);
	if (eden_methods_orig == NULL) {
		eden_methods_orig = udev->bus->methods;
		eden_methods = *udev->bus->methods;
		eden_methods.device_state_change = eden_usb_state_change;
	}
	udev->bus->methods = &eden_methods;
	mtx_unlock(&eden_dev_list_mtx);
	if (eden_dev_of(udev) != NULL)
		return;		/* a later SET_CONFIGURATION */
	dev = eden_os_alloc(sizeof(*dev));
	if (dev == NULL)
		return;
	mtx_init(&dev->mtx, "eden usb device", NULL, MTX_DEF);
	cv_init(&dev->cv, "eden usb device");
	dev->udev = udev;
	dev->refs = 1;
	mtx_lock(&eden_dev_list_mtx);
	dev->next = eden_dev_list;
	eden_dev_list = dev;
	mtx_unlock(&eden_dev_list_mtx);
	hw = eden_usb_hw_of(udev->bus->parent);
	dev->nub = eden_usb_nub_added(dev, hw->ctx);
}

static void
eden_copy_string(char *to, size_t len, const char *from)
{
	snprintf(to, len, "%s", from != NULL ? from : "");
}

int
eden_usb_dev_info(struct eden_usb_dev *dev, struct eden_usb_dev_info *info)
{
	struct usb_device *udev = eden_dev_enter(dev);
	struct eden_usb_hw *hw;

	if (udev == NULL)
		return (EDEN_USB_NODEV);
	memset(info, 0, sizeof(*info));
	hw = eden_usb_hw_of(udev->bus->parent);
	info->controller = hw->ctx;
	info->bus_unit = device_get_unit(udev->bus->bdev);
	info->address = udev->device_index;
	info->parent_address = udev->parent_hub != NULL ?
	    udev->parent_hub->device_index : 0;
	info->port = udev->port_no;
	info->depth = udev->depth;
	switch (udev->speed) {
	case USB_SPEED_LOW:
		info->speed = 0;
		break;
	case USB_SPEED_FULL:
		info->speed = 1;
		break;
	case USB_SPEED_HIGH:
		info->speed = 2;
		break;
	default:
		info->speed = 3;
		break;
	}
	info->config_value = udev->curr_config_index == USB_UNCONFIG_INDEX ?
	    0 : udev->curr_config_no;
	memcpy(info->device_desc, &udev->ddesc, sizeof(info->device_desc));
	eden_copy_string(info->manufacturer, sizeof(info->manufacturer),
	    udev->manufacturer);
	eden_copy_string(info->product, sizeof(info->product), udev->product);
	eden_copy_string(info->serial, sizeof(info->serial), udev->serial);
	eden_dev_leave(dev);
	return (EDEN_USB_OK);
}

int
eden_usb_dev_control(struct eden_usb_dev *dev, const uint8_t setup[8],
    void *data, uint32_t *actual, uint32_t timeout_ms)
{
	struct usb_device *udev;
	struct usb_device_request req;
	uint16_t done = 0;
	usb_error_t error;

	_Static_assert(sizeof(req) == 8, "setup packet");
	*actual = 0;
	memcpy(&req, setup, sizeof(req));
	if (UGETW(req.wLength) != 0 && data == NULL)
		return (EDEN_USB_INVAL);
	/* The stack owns the address, the configuration and the settings. */
	if (req.bmRequestType == UT_WRITE_DEVICE &&
	    req.bRequest == UR_SET_ADDRESS)
		return (EDEN_USB_UNSUPPORTED);
	if (req.bmRequestType == UT_WRITE_DEVICE &&
	    req.bRequest == UR_SET_CONFIG)
		return (eden_usb_dev_set_config(dev, req.wValue[0]));
	if (req.bmRequestType == UT_WRITE_INTERFACE &&
	    req.bRequest == UR_SET_INTERFACE)
		return (eden_usb_dev_set_alt(dev, req.wIndex[0],
		    req.wValue[0]));

	udev = eden_dev_enter(dev);
	if (udev == NULL)
		return (EDEN_USB_NODEV);
	error = usbd_do_request_flags(udev, NULL, &req, data,
	    USB_SHORT_XFER_OK, &done,
	    timeout_ms != 0 ? timeout_ms : USB_DEFAULT_TIMEOUT);
	*actual = done;
	eden_dev_leave(dev);
	return (eden_usb_error(error));
}

/* Holds off new calls and drops pipes; the usb_device stays valid. */
static struct usb_device *
eden_dev_reconfigure_begin(struct eden_usb_dev *dev, uint8_t iface_index)
{
	struct usb_device *udev;

	mtx_lock(&dev->mtx);
	while (dev->reconfiguring && !dev->dead)
		cv_wait(&dev->cv, &dev->mtx);
	if (dev->dead) {
		mtx_unlock(&dev->mtx);
		return (NULL);
	}
	dev->reconfiguring = 1;
	udev = dev->udev;
	mtx_unlock(&dev->mtx);
	eden_dev_drop_pipes(dev, iface_index);
	mtx_lock(&dev->mtx);
	if (dev->dead) {
		dev->reconfiguring = 0;
		cv_broadcast(&dev->cv);
		udev = NULL;
	}
	mtx_unlock(&dev->mtx);
	return (udev);
}

static void
eden_dev_reconfigure_end(struct eden_usb_dev *dev)
{
	mtx_lock(&dev->mtx);
	dev->reconfiguring = 0;
	cv_broadcast(&dev->cv);
	mtx_unlock(&dev->mtx);
}

/*
 * The explore thread holds the enumeration lock while it frees a device, and
 * waits there for "users" to drain: never wait for that lock as a user.
 */
int
eden_usb_dev_set_config(struct eden_usb_dev *dev, uint8_t value)
{
	struct usb_device *udev;
	struct usb_config_descriptor cd;
	usb_error_t error = USB_ERR_INVAL;
	uint8_t index, unlock;

	udev = eden_dev_reconfigure_begin(dev, USB_IFACE_INDEX_ANY);
	if (udev == NULL)
		return (EDEN_USB_NODEV);
	if (udev->curr_config_index != USB_UNCONFIG_INDEX &&
	    udev->curr_config_no == value) {
		error = USB_ERR_NORMAL_COMPLETION;
	} else {
		unlock = usbd_enum_lock(udev);
		if (value == 0) {
			error = usbd_set_config_index(udev,
			    USB_UNCONFIG_INDEX);
		} else {
			for (index = 0; index < udev->ddesc.bNumConfigurations;
			    index++) {
				if (usbd_req_get_config_desc(udev, NULL, &cd,
				    index) != 0)
					break;
				if (cd.bConfigurationValue != value)
					continue;
				error = usbd_set_config_index(udev, index);
				if (error == 0)
					error = usb_probe_and_attach(udev,
					    USB_IFACE_INDEX_ANY);
				break;
			}
		}
		if (unlock)
			usbd_enum_unlock(udev);
	}
	eden_dev_reconfigure_end(dev);
	return (eden_usb_error(error));
}

/* The index of the interface with this number, or USB_IFACE_INDEX_ANY. */
static uint8_t
eden_iface_index(struct usb_device *udev, uint8_t number)
{
	struct usb_interface *iface;
	uint8_t i;

	for (i = 0; (iface = usbd_get_iface(udev, i)) != NULL; i++)
		if (iface->idesc != NULL &&
		    iface->idesc->bInterfaceNumber == number)
			return (i);
	return (USB_IFACE_INDEX_ANY);
}

int
eden_usb_dev_set_alt(struct eden_usb_dev *dev, uint8_t iface_number,
    uint8_t alt)
{
	struct usb_device *udev;
	usb_error_t error = USB_ERR_INVAL;
	uint8_t index;

	udev = eden_dev_enter(dev);
	if (udev == NULL)
		return (EDEN_USB_NODEV);
	index = eden_iface_index(udev, iface_number);
	eden_dev_leave(dev);
	if (index == USB_IFACE_INDEX_ANY)
		return (EDEN_USB_INVAL);
	udev = eden_dev_reconfigure_begin(dev, index);
	if (udev == NULL)
		return (EDEN_USB_NODEV);
	error = usbd_set_alt_interface_index(udev, index, alt);
	eden_dev_reconfigure_end(dev);
	return (eden_usb_error(error));
}

int
eden_usb_dev_iface_claimed(struct eden_usb_dev *dev, uint8_t iface_number)
{
	struct usb_device *udev = eden_dev_enter(dev);
	struct usb_interface *iface;
	uint8_t index;
	int claimed = 0;

	if (udev == NULL)
		return (0);
	index = eden_iface_index(udev, iface_number);
	if (index != USB_IFACE_INDEX_ANY) {
		iface = usbd_get_iface(udev, index);
		claimed = iface->subdev != NULL &&
		    device_is_attached(iface->subdev);
	}
	eden_dev_leave(dev);
	return (claimed);
}

int
eden_usb_dev_reenumerate(struct eden_usb_dev *dev)
{
	struct usb_device *udev = eden_dev_enter(dev);
	int error = EDEN_USB_OK;

	if (udev == NULL)
		return (EDEN_USB_NODEV);
	if (udev->parent_hub == NULL)
		error = EDEN_USB_UNSUPPORTED;
	else
		usbd_start_re_enumerate(udev);
	eden_dev_leave(dev);
	return (error);
}

static void
eden_pipe_callback(struct usb_xfer *xfer, usb_error_t error)
{
	struct eden_usb_pipe *p = usbd_xfer_softc(xfer);
	struct usb_page_cache *pc = usbd_xfer_get_frame(xfer, 0);
	int in = (p->address & UE_DIR_IN) != 0;
	int actlen;

	if (!p->busy || p->done)
		return;
	switch (USB_GET_STATE(xfer)) {
	case USB_ST_TRANSFERRED:
		usbd_xfer_status(xfer, &actlen, NULL, NULL, NULL);
		if ((uint32_t)actlen > p->chunk)
			actlen = p->chunk;
		if (in && actlen > 0)
			usbd_copy_out(pc, 0, p->data + p->offset, actlen);
		p->offset += actlen;
		if (p->offset >= p->length || (uint32_t)actlen < p->chunk)
			break;
		/* FALLTHROUGH */
	case USB_ST_SETUP:
		p->chunk = p->length - p->offset;
		if (p->chunk > usbd_xfer_max_len(xfer))
			p->chunk = usbd_xfer_max_len(xfer);
		if (!in && p->chunk > 0)
			usbd_copy_in(pc, 0, p->data + p->offset, p->chunk);
		if (p->clear_stall) {
			p->clear_stall = 0;
			usbd_xfer_set_stall(xfer);
		}
		usbd_xfer_set_frame_len(xfer, 0, p->chunk);
		usbd_xfer_set_frames(xfer, 1);
		usbd_transfer_submit(xfer);
		return;
	default:
		p->done = 1;
		p->result = eden_usb_error(error);
		cv_broadcast(&p->cv);
		return;
	}
	p->done = 1;
	p->result = EDEN_USB_OK;
	cv_broadcast(&p->cv);
}

/* The interface and type of an endpoint in the current alternate settings. */
static int
eden_endpoint_find(struct usb_device *udev, uint8_t address,
    uint8_t *iface_index, uint8_t *type)
{
	struct usb_endpoint *ep;
	uint8_t i;

	for (i = 0; i < udev->endpoints_max; i++) {
		ep = udev->endpoints + i;
		if (ep->edesc == NULL ||
		    ep->edesc->bEndpointAddress != address)
			continue;
		*iface_index = ep->iface_index;
		*type = ep->edesc->bmAttributes & UE_XFERTYPE;
		return (1);
	}
	return (0);
}

int
eden_usb_pipe_open(struct eden_usb_dev *dev, uint8_t address, uint8_t interval)
{
	struct usb_config config;
	struct usb_device *udev;
	struct eden_usb_pipe *p, *other;
	uint8_t iface_index, type;
	usb_error_t error;

	udev = eden_dev_enter(dev);
	if (udev == NULL)
		return (EDEN_USB_NODEV);
	mtx_lock(&dev->mtx);
	p = eden_pipe_find(dev, address);
	mtx_unlock(&dev->mtx);
	if (p != NULL) {
		eden_dev_leave(dev);
		return (EDEN_USB_OK);
	}
	if (!eden_endpoint_find(udev, address, &iface_index, &type)) {
		eden_dev_leave(dev);
		return (EDEN_USB_INVAL);
	}
	if (type != UE_BULK && type != UE_INTERRUPT) {
		eden_dev_leave(dev);
		return (EDEN_USB_UNSUPPORTED);
	}
	p = eden_os_alloc(sizeof(*p));
	if (p == NULL) {
		eden_dev_leave(dev);
		return (EDEN_USB_NOMEM);
	}
	mtx_init(&p->mtx, "eden usb pipe", NULL, MTX_DEF);
	cv_init(&p->cv, "eden usb pipe");
	p->address = address;
	p->iface_index = iface_index;

	memset(&config, 0, sizeof(config));
	config.type = type;
	config.endpoint = address & UE_ADDR;
	config.direction = (address & UE_DIR_IN) ? UE_DIR_IN : UE_DIR_OUT;
	config.bufsize = EDEN_PIPE_BUFSIZE;
	config.frames = 1;
	config.interval = type == UE_INTERRUPT ? interval : 0;
	config.flags.pipe_bof = 1;
	config.flags.short_xfer_ok = 1;
	config.flags.proxy_buffer = 1;
	config.callback = eden_pipe_callback;
	error = usbd_transfer_setup(udev, &iface_index, &p->xfer, &config, 1, p,
	    &p->mtx);
	if (error == 0) {
		mtx_lock(&dev->mtx);
		other = eden_pipe_find(dev, address);
		if (other == NULL) {
			p->next = dev->pipes;
			dev->pipes = p;
			p = NULL;
		}
		mtx_unlock(&dev->mtx);
	}
	if (p != NULL) {
		usbd_transfer_unsetup(&p->xfer, 1);
		cv_destroy(&p->cv);
		mtx_destroy(&p->mtx);
		eden_os_free(p);
	}
	eden_dev_leave(dev);
	return (eden_usb_error(error));
}

/* Returns the pipe with the device held, or NULL. */
static struct eden_usb_pipe *
eden_pipe_enter(struct eden_usb_dev *dev, uint8_t address, int *error)
{
	struct eden_usb_pipe *p;

	if (eden_dev_enter(dev) == NULL) {
		*error = EDEN_USB_NODEV;
		return (NULL);
	}
	mtx_lock(&dev->mtx);
	p = eden_pipe_find(dev, address);
	mtx_unlock(&dev->mtx);
	if (p == NULL) {
		eden_dev_leave(dev);
		*error = EDEN_USB_INVAL;
	}
	return (p);
}

/*
 * Pipes are only freed by a drop, which waits for all users; so closing one
 * cancels it and leaves the freeing to the next drop.
 */
int
eden_usb_pipe_close(struct eden_usb_dev *dev, uint8_t address)
{
	return (eden_usb_pipe_abort(dev, address));
}

uint32_t
eden_usb_pipe_generation(struct eden_usb_dev *dev, uint8_t address)
{
	struct eden_usb_pipe *p;
	uint32_t generation = 0;
	int error;

	p = eden_pipe_enter(dev, address, &error);
	if (p != NULL) {
		mtx_lock(&p->mtx);
		generation = p->generation;
		mtx_unlock(&p->mtx);
		eden_dev_leave(dev);
	}
	return (generation);
}

int
eden_usb_pipe_transfer(struct eden_usb_dev *dev, uint8_t address,
    uint32_t generation, void *data, uint32_t length, uint32_t timeout_ms,
    uint32_t *actual)
{
	struct eden_usb_pipe *p;
	int error;

	*actual = 0;
	p = eden_pipe_enter(dev, address, &error);
	if (p == NULL)
		return (error);
	mtx_lock(&p->mtx);
	while (p->busy && p->generation == generation)
		cv_wait(&p->cv, &p->mtx);
	if (p->generation != generation) {
		error = EDEN_USB_ABORTED;
	} else {
		p->busy = 1;
		p->done = 0;
		p->data = data;
		p->length = length;
		p->offset = 0;
		p->chunk = 0;
		/*
		 * A stopped transfer may still be on its way out; its callback
		 * must not complete this request.
		 */
		p->done = 1;
		p->result = EDEN_USB_OK;
		mtx_unlock(&p->mtx);
		usbd_transfer_drain(p->xfer);
		mtx_lock(&p->mtx);
		if (p->generation != generation) {
			p->result = EDEN_USB_ABORTED;
		} else {
			p->done = 0;
			usbd_xfer_set_timeout(p->xfer, timeout_ms);
			usbd_transfer_start(p->xfer);
		}
		while (!p->done)
			cv_wait(&p->cv, &p->mtx);
		*actual = p->offset;
		error = p->result;
		/* The callback must not touch "data" after this returns. */
		p->busy = 0;
		cv_broadcast(&p->cv);
	}
	mtx_unlock(&p->mtx);
	eden_dev_leave(dev);
	return (error);
}

int
eden_usb_pipe_abort(struct eden_usb_dev *dev, uint8_t address)
{
	struct eden_usb_pipe *p;
	int error = EDEN_USB_OK;

	p = eden_pipe_enter(dev, address, &error);
	if (p == NULL)
		return (error);
	eden_pipe_cancel(p);
	eden_dev_leave(dev);
	return (EDEN_USB_OK);
}

int
eden_usb_pipe_clear_stall(struct eden_usb_dev *dev, uint8_t address)
{
	struct eden_usb_pipe *p;
	int error = EDEN_USB_OK;

	p = eden_pipe_enter(dev, address, &error);
	if (p == NULL)
		return (error);
	eden_pipe_cancel(p);
	mtx_lock(&p->mtx);
	p->clear_stall = 1;	/* sent ahead of the next transfer */
	mtx_unlock(&p->mtx);
	eden_dev_leave(dev);
	return (EDEN_USB_OK);
}

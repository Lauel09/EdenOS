/*
 * libudev.c: Minimal libudev stub for ravynOS
 *
 * Provides just enough of the libudev API for libinput to initialize.
 * Since ravynOS does not have a full udev device manager, all enumeration
 * calls enumerate a small static table of evdev nodes (/dev/input/event0
 * keyboard, event1 mouse), listed only when the node exists.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>

#include "libudev.h"

struct udev {
	int refcnt;
};

struct udev_list_entry {
	const char *name;
	const char *value;
	struct udev_list_entry *next;
};

struct udev_enumerate {
	struct udev *udev;
	int refcnt;
	char *match_subsystem;
	struct udev_list_entry *list;	/* owned; names are malloc'd */
};

/* Static table of known input devices; listed only if the node exists. */
struct udev_devdesc {
	const char *sysname;
	const char *name;		/* NAME property */
	const char *kind_prop;		/* ID_INPUT_KEYBOARD / ID_INPUT_MOUSE */
};

static const struct udev_devdesc udev_devtable[] = {
	{ "event0", "ravynOS Keyboard", "ID_INPUT_KEYBOARD" },
	{ "event1", "ravynOS Mouse", "ID_INPUT_MOUSE" },
};
#define UDEV_NDEVS (sizeof(udev_devtable) / sizeof(udev_devtable[0]))

struct udev_device {
	struct udev *udev;
	int refcnt;
	const struct udev_devdesc *desc;	/* NULL for the parent */
	char *sysname;
	char *syspath;
	char *devnode;
	char *action;
	const char *subsystem;
	struct udev_device *parent;		/* owned, not refcounted out */
	struct udev_list_entry *props;		/* owned */
};

struct udev_monitor {
	struct udev *udev;
	int fd;
	int wfd;
};

/* --------------------------------------------------------------------- */

static int
udev_node_exists(const struct udev_devdesc *d, struct stat *st)
{
	char path[64];
	struct stat tmp;

	snprintf(path, sizeof(path), "/dev/input/%s", d->sysname);
	return stat(path, st ? st : &tmp) == 0;
}

static void
udev_list_free(struct udev_list_entry *e, int free_name, int free_value)
{
	struct udev_list_entry *n;

	for (; e != NULL; e = n) {
		n = e->next;
		if (free_name)
			free((void *)e->name);
		if (free_value)
			free((void *)e->value);
		free(e);
	}
}

static void
udev_list_append(struct udev_list_entry ***tail, const char *name,
    const char *value)
{
	struct udev_list_entry *e = calloc(1, sizeof(*e));

	if (e == NULL)
		return;
	e->name = strdup(name);
	e->value = value ? strdup(value) : NULL;
	**tail = e;
	*tail = &e->next;
}

static struct udev_device *
udev_device_alloc(struct udev *udev, const struct udev_devdesc *desc,
    const char *sysname, const char *syspath, const char *devnode)
{
	struct udev_device *d = calloc(1, sizeof(*d));

	if (d == NULL)
		return NULL;
	d->udev = udev_ref(udev);
	d->refcnt = 1;
	d->desc = desc;
	d->subsystem = "input";
	d->sysname = strdup(sysname);
	d->syspath = strdup(syspath);
	d->devnode = devnode ? strdup(devnode) : NULL;
	return d;
}

static struct udev_device *
udev_device_create(struct udev *udev, const struct udev_devdesc *desc)
{
	char syspath[64], devnode[64], ppath[80];
	struct udev_list_entry **tail;
	struct udev_device *d, *p;

	snprintf(syspath, sizeof(syspath), "/sys/class/input/%s", desc->sysname);
	snprintf(devnode, sizeof(devnode), "/dev/input/%s", desc->sysname);
	d = udev_device_alloc(udev, desc, desc->sysname, syspath, devnode);
	if (d == NULL)
		return NULL;

	snprintf(ppath, sizeof(ppath), "/sys/devices/virtual/input/input-%s",
	    desc->sysname);
	p = udev_device_alloc(udev, NULL, "input-parent", ppath, NULL);
	d->parent = p;
	if (p != NULL)
		p->subsystem = "input";

	tail = &d->props;
	udev_list_append(&tail, "ID_INPUT", "1");
	udev_list_append(&tail, desc->kind_prop, "1");
	udev_list_append(&tail, "NAME", desc->name);
	udev_list_append(&tail, "ID_SEAT", "seat0");
	udev_list_append(&tail, "DEVNAME", devnode);
	udev_list_append(&tail, "SUBSYSTEM", "input");
	return d;
}

static const struct udev_devdesc *
udev_find_desc(const char *sysname)
{
	size_t i;

	for (i = 0; i < UDEV_NDEVS; i++)
		if (strcmp(udev_devtable[i].sysname, sysname) == 0)
			return &udev_devtable[i];
	return NULL;
}

/* --------------------------------------------------------------------- */

struct udev *
udev_new(void)
{
	struct udev *udev = calloc(1, sizeof(*udev));

	if (udev)
		udev->refcnt = 1;
	return udev;
}

struct udev *
udev_ref(struct udev *udev)
{
	if (udev)
		udev->refcnt++;
	return udev;
}

void
udev_unref(struct udev *udev)
{
	if (udev && --udev->refcnt == 0)
		free(udev);
}

/* --------------------------------------------------------------------- */

struct udev_enumerate *
udev_enumerate_new(struct udev *udev)
{
	struct udev_enumerate *enumerate = calloc(1, sizeof(*enumerate));

	if (enumerate) {
		enumerate->udev = udev_ref(udev);
		enumerate->refcnt = 1;
	}
	return enumerate;
}

int
udev_enumerate_add_match_subsystem(struct udev_enumerate *enumerate,
    const char *subsystem)
{
	if (!enumerate)
		return -1;
	free(enumerate->match_subsystem);
	enumerate->match_subsystem = subsystem ? strdup(subsystem) : NULL;
	return 0;
}

int
udev_enumerate_scan_devices(struct udev_enumerate *enumerate)
{
	struct udev_list_entry **tail;
	char syspath[64];
	size_t i;

	if (!enumerate)
		return -1;
	udev_list_free(enumerate->list, 1, 0);
	enumerate->list = NULL;
	if (enumerate->match_subsystem != NULL &&
	    strcmp(enumerate->match_subsystem, "input") != 0)
		return 0;
	tail = &enumerate->list;
	for (i = 0; i < UDEV_NDEVS; i++) {
		if (!udev_node_exists(&udev_devtable[i], NULL))
			continue;
		snprintf(syspath, sizeof(syspath), "/sys/class/input/%s",
		    udev_devtable[i].sysname);
		udev_list_append(&tail, syspath, NULL);
	}
	return 0;
}

struct udev_list_entry *
udev_enumerate_get_list_entry(struct udev_enumerate *enumerate)
{
	return enumerate ? enumerate->list : NULL;
}

struct udev_enumerate *
udev_enumerate_ref(struct udev_enumerate *enumerate)
{
	if (enumerate)
		enumerate->refcnt++;
	return enumerate;
}

void
udev_enumerate_unref(struct udev_enumerate *enumerate)
{
	if (enumerate == NULL || --enumerate->refcnt > 0)
		return;
	udev_list_free(enumerate->list, 1, 0);
	udev_unref(enumerate->udev);
	free(enumerate->match_subsystem);
	free(enumerate);
}

/* --------------------------------------------------------------------- */

struct udev_device *
udev_device_new_from_syspath(struct udev *udev, const char *syspath)
{
	const char *base;
	const struct udev_devdesc *d;

	if (udev == NULL || syspath == NULL)
		return NULL;
	if (strncmp(syspath, "/sys/class/input/", 17) != 0)
		return NULL;
	base = syspath + 17;
	d = udev_find_desc(base);
	if (d == NULL || !udev_node_exists(d, NULL))
		return NULL;
	return udev_device_create(udev, d);
}

struct udev_device *
udev_device_new_from_devnum(struct udev *udev, char type, dev_t devnum)
{
	size_t i;
	struct stat st;

	if (udev == NULL || type != 'c')
		return NULL;
	for (i = 0; i < UDEV_NDEVS; i++) {
		if (udev_node_exists(&udev_devtable[i], &st) &&
		    S_ISCHR(st.st_mode) && st.st_rdev == devnum)
			return udev_device_create(udev, &udev_devtable[i]);
	}
	return NULL;
}

struct udev_device *
udev_device_get_parent(struct udev_device *device)
{
	return device ? device->parent : NULL;
}

struct udev_device *
udev_device_get_parent_with_subsystem_devtype(struct udev_device *device,
    const char *subsystem, __unused const char *devtype)
{
	struct udev_device *p;

	if (device == NULL)
		return NULL;
	for (p = device->parent; p != NULL; p = p->parent)
		if (subsystem == NULL || strcmp(subsystem, p->subsystem) == 0)
			return p;
	return NULL;
}

struct udev_device *
udev_device_ref(struct udev_device *device)
{
	if (device)
		device->refcnt++;
	return device;
}

void
udev_device_unref(struct udev_device *device)
{
	if (device == NULL || --device->refcnt > 0)
		return;
	udev_device_unref(device->parent);	/* owned ref, NULL-safe */
	udev_list_free(device->props, 1, 1);
	udev_unref(device->udev);
	free(device->sysname);
	free(device->syspath);
	free(device->devnode);
	free(device->action);
	free(device);
}

const char *
udev_device_get_sysname(struct udev_device *device)
{
	return device ? device->sysname : NULL;
}

const char *
udev_device_get_syspath(struct udev_device *device)
{
	return device ? device->syspath : NULL;
}

const char *
udev_device_get_devnode(struct udev_device *device)
{
	return device ? device->devnode : NULL;
}

const char *
udev_device_get_subsystem(struct udev_device *device)
{
	return device ? device->subsystem : NULL;
}

const char *
udev_device_get_devtype(__unused struct udev_device *device)
{
	return NULL;
}

const char *
udev_device_get_sysattr_value(__unused struct udev_device *device,
    __unused const char *sysattr)
{
	return NULL;
}

const char *
udev_device_get_property_value(struct udev_device *device,
    const char *property)
{
	struct udev_list_entry *e;

	if (device == NULL || property == NULL)
		return NULL;
	for (e = device->props; e != NULL; e = e->next)
		if (strcmp(e->name, property) == 0)
			return e->value;
	return NULL;
}

struct udev_list_entry *
udev_device_get_properties_list_entry(struct udev_device *device)
{
	return device ? device->props : NULL;
}

int
udev_device_get_is_initialized(struct udev_device *device)
{
	return device != NULL && device->desc != NULL;
}

const char *
udev_device_get_action(struct udev_device *device)
{
	return device ? device->action : NULL;
}

struct udev *
udev_device_get_udev(struct udev_device *device)
{
	return device ? device->udev : NULL;
}

/* --------------------------------------------------------------------- */

struct udev_list_entry *
udev_list_entry_get_next(struct udev_list_entry *entry)
{
	return entry ? entry->next : NULL;
}

const char *
udev_list_entry_get_name(struct udev_list_entry *entry)
{
	return entry ? entry->name : NULL;
}

const char *
udev_list_entry_get_value(struct udev_list_entry *entry)
{
	return entry ? entry->value : NULL;
}

struct udev_monitor *
udev_monitor_new_from_netlink(struct udev *__unused udev,
    __unused const char *name)
{
	/*
	 * No device manager: a monitor that never yields events.  libinput
	 * registers the fd with epoll, so it must be a valid descriptor; the
	 * read end of a pipe nobody writes to never becomes readable.
	 */
	struct udev_monitor *m = calloc(1, sizeof(*m));
	int p[2];

	if (m == NULL)
		return NULL;
	m->fd = -1;
	if (pipe(p) == 0) {
		fcntl(p[0], F_SETFD, FD_CLOEXEC);
		fcntl(p[1], F_SETFD, FD_CLOEXEC);
		fcntl(p[0], F_SETFL, O_NONBLOCK);
		m->fd = p[0];
		m->wfd = p[1];
	}
	return m;
}

int
udev_monitor_filter_add_match_subsystem_devtype(
    struct udev_monitor *__unused monitor, __unused const char *subsystem,
    __unused const char *devtype)
{
	return 0;
}

int
udev_monitor_enable_receiving(struct udev_monitor *__unused monitor)
{
	return 0;
}

int
udev_monitor_get_fd(struct udev_monitor *monitor)
{
	return monitor ? monitor->fd : -1;
}

struct udev_device *
udev_monitor_receive_device(struct udev_monitor *__unused monitor)
{
	return NULL;
}

void
udev_monitor_unref(struct udev_monitor *monitor)
{
	if (monitor == NULL)
		return;
	if (monitor->fd >= 0) {
		close(monitor->fd);
		close(monitor->wfd);
	}
	free(monitor);
}

int
udev_assign_seat(__unused int fd, __unused const char *seatname)
{
	return 0;
}

int
udev_input(struct udev *__unused udev)
{
	return 0;
}

int
udev_flag(void)
{
	return 0;
}

int
udev_group(void)
{
	return 0;
}

int
udev_handler(void)
{
	return 0;
}

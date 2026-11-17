/*
 * libudev.c: Minimal libudev stub for ravynOS
 *
 * Provides just enough of the libudev API for libinput to initialize.
 * Since ravynOS does not have a full udev device manager, all enumeration
 * calls return empty (no devices).  This is sufficient for WindowServer
 * to start without input devices; input can be added later when a real
 * input stack is available.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>

#include "libudev.h"

struct udev {
	int dummy;
};

struct udev_enumerate {
	struct udev *udev;
	char *match_subsystem;
};

struct udev_list_entry {
	const char *name;
	const char *value;
	struct udev_list_entry *next;
};

struct udev_device {
	struct udev *udev;
	char *sysname;
	char *syspath;
	char *devnode;
	char *action;
};

struct udev_monitor {
	struct udev *udev;
	int fd;
};

/* --------------------------------------------------------------------- */

struct udev *
udev_new(void)
{
	struct udev *udev = calloc(1, sizeof(*udev));
	return udev;
}

struct udev *
udev_ref(struct udev *udev)
{
	return udev;
}

void
udev_unref(struct udev *udev)
{
	free(udev);
}

/* --------------------------------------------------------------------- */

struct udev_enumerate *
udev_enumerate_new(struct udev *udev)
{
	struct udev_enumerate *enumerate = calloc(1, sizeof(*enumerate));
	if (enumerate)
		enumerate->udev = udev;
	return enumerate;
}

int
udev_enumerate_add_match_subsystem(struct udev_enumerate *enumerate,
    __unused const char *subsystem)
{
	if (!enumerate)
		return -1;
	/* Subsystem matching is not supported; no devices will be found. */
	return 0;
}

int
udev_enumerate_scan_devices(struct udev_enumerate *__unused enumerate)
{
	/* No devices to scan. */
	return 0;
}

struct udev_list_entry *
udev_enumerate_get_list_entry(struct udev_enumerate *__unused enumerate)
{
	return NULL; /* empty list */
}

void
udev_enumerate_unref(struct udev_enumerate *enumerate)
{
	free(enumerate->match_subsystem);
	free(enumerate);
}

/* --------------------------------------------------------------------- */

struct udev_device *
udev_device_new_from_syspath(struct udev *__unused udev,
    __unused const char *syspath)
{
	return NULL; /* no devices */
}

struct udev_device *
udev_device_new_from_devnum(struct udev *__unused udev,
    __unused char type, __unused dev_t devnum)
{
	return NULL;
}

struct udev_device *
udev_device_get_parent(struct udev_device *__unused device)
{
	return NULL;
}

struct udev_device *
udev_device_get_parent_with_subsystem_devtype(
    struct udev_device *__unused device,
    __unused const char *subsystem, __unused const char *devtype)
{
	return NULL;
}

struct udev_device *
udev_device_ref(struct udev_device *device)
{
	return device;
}

void
udev_device_unref(struct udev_device *__unused device)
{
}

const char *
udev_device_get_sysname(struct udev_device *__unused device)
{
	return NULL;
}

const char *
udev_device_get_syspath(struct udev_device *__unused device)
{
	return NULL;
}

const char *
udev_device_get_devnode(struct udev_device *__unused device)
{
	return NULL;
}

const char *
udev_device_get_property_value(struct udev_device *__unused device,
    __unused const char *property)
{
	return NULL;
}

int
udev_device_get_is_initialized(struct udev_device *__unused device)
{
	return 0;
}

const char *
udev_device_get_action(struct udev_device *__unused device)
{
	return NULL;
}

struct udev *
udev_device_get_udev(struct udev_device *__unused device)
{
	return NULL;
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

struct udev_monitor *
udev_monitor_new_from_netlink(struct udev *__unused udev,
    __unused const char *name)
{
	/* No device manager: a monitor that never yields events. */
	return calloc(1, sizeof(struct udev_monitor));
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
udev_monitor_get_fd(struct udev_monitor *__unused monitor)
{
	return -1;
}

struct udev_device *
udev_monitor_receive_device(struct udev_monitor *__unused monitor)
{
	return NULL;
}

void
udev_monitor_unref(struct udev_monitor *monitor)
{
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

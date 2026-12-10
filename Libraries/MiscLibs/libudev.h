#ifndef _LIBUDEV_H_
#define _LIBUDEV_H_

#include <sys/types.h>

struct udev;
struct udev_enumerate;
struct udev_device;
struct udev_list_entry;
struct udev_monitor;

#ifdef __cplusplus
extern "C" {
#endif

struct udev *udev_new(void);
struct udev *udev_ref(struct udev *udev);
void udev_unref(struct udev *udev);

struct udev_enumerate *udev_enumerate_new(struct udev *udev);
int udev_enumerate_add_match_subsystem(struct udev_enumerate *enumerate,
    const char *subsystem);
int udev_enumerate_scan_devices(struct udev_enumerate *enumerate);
struct udev_list_entry *udev_enumerate_get_list_entry(
    struct udev_enumerate *enumerate);
struct udev_enumerate *udev_enumerate_ref(struct udev_enumerate *enumerate);
void udev_enumerate_unref(struct udev_enumerate *enumerate);

struct udev_list_entry *udev_list_entry_get_next(struct udev_list_entry *entry);
const char *udev_list_entry_get_name(struct udev_list_entry *entry);
const char *udev_list_entry_get_value(struct udev_list_entry *entry);
#define udev_list_entry_foreach(entry, first)				\
	for ((entry) = (first); (entry) != NULL;			\
	     (entry) = udev_list_entry_get_next(entry))

struct udev_monitor *udev_monitor_new_from_netlink(struct udev *udev,
    const char *name);
int udev_monitor_filter_add_match_subsystem_devtype(
    struct udev_monitor *monitor, const char *subsystem, const char *devtype);
int udev_monitor_enable_receiving(struct udev_monitor *monitor);
int udev_monitor_get_fd(struct udev_monitor *monitor);
struct udev_device *udev_monitor_receive_device(struct udev_monitor *monitor);
void udev_monitor_unref(struct udev_monitor *monitor);

struct udev_device *udev_device_new_from_syspath(struct udev *udev,
    const char *syspath);
struct udev_device *udev_device_new_from_devnum(struct udev *udev,
    char type, dev_t devnum);
struct udev_device *udev_device_get_parent(struct udev_device *device);
struct udev_device *udev_device_get_parent_with_subsystem_devtype(
    struct udev_device *device, const char *subsystem, const char *devtype);
struct udev_device *udev_device_ref(struct udev_device *device);
void udev_device_unref(struct udev_device *device);
const char *udev_device_get_sysname(struct udev_device *device);
const char *udev_device_get_syspath(struct udev_device *device);
const char *udev_device_get_devnode(struct udev_device *device);
const char *udev_device_get_subsystem(struct udev_device *device);
const char *udev_device_get_devtype(struct udev_device *device);
const char *udev_device_get_sysattr_value(struct udev_device *device,
    const char *sysattr);
struct udev_list_entry *udev_device_get_properties_list_entry(
    struct udev_device *device);
const char *udev_device_get_property_value(struct udev_device *device,
    const char *property);
int udev_device_get_is_initialized(struct udev_device *device);
const char *udev_device_get_action(struct udev_device *device);
struct udev *udev_device_get_udev(struct udev_device *device);

int udev_assign_seat(int fd, const char *seatname);
int udev_input(struct udev *udev);
int udev_flag(void);
int udev_group(void);
int udev_handler(void);

#ifdef __cplusplus
}
#endif

#endif /* _LIBUDEV_H_ */

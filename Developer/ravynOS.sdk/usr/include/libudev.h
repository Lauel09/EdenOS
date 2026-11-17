#ifndef _LIBUDEV_H_
#define _LIBUDEV_H_

#include <sys/types.h>

struct udev;
struct udev_enumerate;
struct udev_device;
struct udev_list_entry;

#ifdef __cplusplus
extern "C" {
#endif

struct udev *udev_new(void);
void udev_unref(struct udev *udev);

struct udev_enumerate *udev_enumerate_new(struct udev *udev);
int udev_enumerate_add_match_subsystem(struct udev_enumerate *enumerate,
    const char *subsystem);
int udev_enumerate_scan_devices(struct udev_enumerate *enumerate);
struct udev_list_entry *udev_enumerate_get_list_entry(
    struct udev_enumerate *enumerate);
void udev_enumerate_unref(struct udev_enumerate *enumerate);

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
const char *udev_device_get_property_value(struct udev_device *device,
    const char *property);
int udev_device_get_is_initialized(struct udev_device *device);
const char *udev_device_get_action(struct udev_device *device);
struct udev *udev_device_get_udev(struct udev_device *device);

int udev_device_change_seat(struct udev_device *device, const char *seat);
int udev_assign_seat(int fd, const char *seatname);
int udev_input(struct udev *udev);
int udev_flag(void);
int udev_group(void);
int udev_handler(void);

#ifdef __cplusplus
}
#endif

#endif /* _LIBUDEV_H_ */

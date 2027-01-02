/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * Devices of the FreeBSD USB stack as the IOKit nubs see them. A handle
 * outlives its device: after removal every call returns EDEN_USB_NODEV.
 */
#ifndef EDEN_USB_DEV_H
#define EDEN_USB_DEV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    EDEN_USB_OK = 0,
    EDEN_USB_NODEV,
    EDEN_USB_TIMEOUT,
    EDEN_USB_STALL,
    EDEN_USB_ABORTED,
    EDEN_USB_NOMEM,
    EDEN_USB_INVAL,
    EDEN_USB_BUSY,
    EDEN_USB_IOERR,
    EDEN_USB_UNSUPPORTED,
};

struct eden_usb_dev;
struct eden_usb_pipe;

struct eden_usb_dev_info {
    void *controller;           /* ctx of the controller's eden_usb_hw */
    uint8_t bus_unit;
    uint8_t address;            /* unique on its bus */
    uint8_t parent_address;     /* 0 for a root hub */
    uint8_t port;               /* on the parent hub */
    uint8_t depth;
    uint8_t speed;              /* 0 low, 1 full, 2 high, 3 super */
    uint8_t config_value;       /* 0 when unconfigured */
    uint8_t device_desc[18];
    char manufacturer[128];
    char product[128];
    char serial[128];
};

/*
 * Implemented by the IOKit side. "added" returns its nub, which gets
 * "removed" before the device goes away; both run on the explore thread.
 */
void *eden_usb_nub_added(struct eden_usb_dev *dev, void *controller);
void eden_usb_nub_removed(void *nub);

void eden_usb_dev_retain(struct eden_usb_dev *dev);
void eden_usb_dev_release(struct eden_usb_dev *dev);

int eden_usb_dev_info(struct eden_usb_dev *dev, struct eden_usb_dev_info *info);
/* "setup" is the 8 byte request; timeout 0 means the stack's default. */
int eden_usb_dev_control(struct eden_usb_dev *dev, const uint8_t setup[8],
    void *data, uint32_t *actual, uint32_t timeout_ms);
int eden_usb_dev_set_config(struct eden_usb_dev *dev, uint8_t value);
int eden_usb_dev_set_alt(struct eden_usb_dev *dev, uint8_t iface_number,
    uint8_t alt);
/* Non-zero when a FreeBSD class driver (hub, disk, HID) runs the interface. */
int eden_usb_dev_iface_claimed(struct eden_usb_dev *dev, uint8_t iface_number);
int eden_usb_dev_reenumerate(struct eden_usb_dev *dev);

/*
 * Bulk and interrupt pipes of the current alternate settings. Opening an open
 * endpoint succeeds. A transfer carries the generation read when it was
 * requested: an abort after that ends it with EDEN_USB_ABORTED.
 */
int eden_usb_pipe_open(struct eden_usb_dev *dev, uint8_t endpoint_address,
    uint8_t interval);
int eden_usb_pipe_close(struct eden_usb_dev *dev, uint8_t endpoint_address);
uint32_t eden_usb_pipe_generation(struct eden_usb_dev *dev,
    uint8_t endpoint_address);
int eden_usb_pipe_transfer(struct eden_usb_dev *dev, uint8_t endpoint_address,
    uint32_t generation, void *data, uint32_t length, uint32_t timeout_ms,
    uint32_t *actual);
int eden_usb_pipe_abort(struct eden_usb_dev *dev, uint8_t endpoint_address);
int eden_usb_pipe_clear_stall(struct eden_usb_dev *dev,
    uint8_t endpoint_address);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_USB_DEV_H */

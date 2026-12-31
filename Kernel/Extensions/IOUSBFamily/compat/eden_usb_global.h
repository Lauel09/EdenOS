/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * USB_GLOBAL_INCLUDE_FILE for the FreeBSD USB sources: build configuration and
 * the headers every upstream .c file expects.
 */
#ifndef EDEN_USB_GLOBAL_H
#define EDEN_USB_GLOBAL_H

#include "eden_usb_prefix.h"

/* Values as in upstream dev/usb/usb_freebsd.h; userland interfaces are off. */
#define	USB_HAVE_UGEN 0
#define	USB_HAVE_DEVCTL 0
#define	USB_HAVE_BUSDMA 1
#define	USB_HAVE_COMPAT_LINUX 0
#define	USB_HAVE_USER_IO 0
#define	USB_HAVE_MBUF 0
#define	USB_HAVE_TT_SUPPORT 1
#define	USB_HAVE_POWERD 1
#define	USB_HAVE_MSCTEST 1
#define	USB_HAVE_MSCTEST_AUTOQUIRK 0
#define	USB_HAVE_MSCTEST_DETACH 1
#define	USB_HAVE_PF 0
#define	USB_HAVE_ROOT_MOUNT_HOLD 0
#define	USB_HAVE_ID_SECTION 0
#define	USB_HAVE_PER_BUS_PROCESS 1
#define	USB_HAVE_FIXED_ENDPOINT 0
#define	USB_HAVE_FIXED_IFACE 0
#define	USB_HAVE_FIXED_CONFIG 0
#define	USB_HAVE_FIXED_PORT 0
#define	USB_HAVE_DISABLE_ENUM 1
#define	USB_HAVE_MALLOC_WAITOK 1
#define	USB_CALLOUT_ZERO_TICKS 1
#define	USB_TD_GET_PROC(td) (td)
#define	USB_PROC_GET_GID(td) 0
#define	USB_HOST_ALIGN 64
#define	USB_FS_ISOC_UFRAME_MAX 4
#define	USB_BUS_MAX 256
#define	USB_MAX_DEVICES 128
#define	USB_CONFIG_MAX 65535
#define	USB_IFACE_MAX 32
#define	USB_FIFO_MAX 128
#define	USB_MAX_EP_STREAMS 8
#define	USB_MAX_EP_UNITS 32
#define	USB_MAX_PORTS 255
#define	USB_MAX_FS_ISOC_FRAMES_PER_XFER (120)
#define	USB_MAX_HS_ISOC_FRAMES_PER_XFER (8*120)
#define	USB_HUB_MAX_DEPTH 5
#define	USB_EP0_BUFSIZE 1024
#define	USB_CS_RESET_LIMIT 20
#define	USB_MAX_AUTO_QUIRK 8
#define	USB_IN_POLLING_MODE_FUNC() 0
#define	USB_IN_POLLING_MODE_VALUE() 0

#include "eden_usb_kernel.h"

typedef uint32_t usb_timeout_t;		/* milliseconds */
typedef uint32_t usb_frlength_t;	/* bytes */
typedef uint32_t usb_frcount_t;		/* units */
typedef uint32_t usb_size_t;		/* bytes */
typedef uint32_t usb_ticks_t;		/* system defined */
typedef uint16_t usb_power_mask_t;	/* see "USB_HW_POWER_XXX" */
typedef uint16_t usb_stream_t;		/* stream ID */

#define	USB_DEBUG_VAR usb_debug
#include <dev/usb/usb_endian.h>
#include <dev/usb/usb.h>
#include <dev/usb/usbdi.h>
#include <dev/usb/usb_core.h>
#include <dev/usb/usb_debug.h>
#include <dev/usb/usb_process.h>
#include <dev/usb/usb_busdma.h>
#include <dev/usb/usb_dynamic.h>
#include <dev/usb/usb_transfer.h>
#include <dev/usb/usb_device.h>
#include <dev/usb/usb_hub.h>
#include <sys/_bitset.h>
#include <sys/bitset.h>
#include <dev/usb/usb_hub_private.h>
#include <dev/usb/usb_controller.h>
#include <dev/usb/usb_bus.h>
#include <dev/usb/usbdi_util.h>
#include <dev/usb/usb_request.h>
#include <dev/usb/usb_util.h>
#include <dev/usb/usbhid.h>
#include <dev/usb/usb_ioctl.h>
#include <dev/usb/usb_msctest.h>
#include <dev/usb/usb_pci.h>
#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>
#include <dev/usb/quirk/usb_quirk.h>

#endif /* EDEN_USB_GLOBAL_H */

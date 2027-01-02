/*
 * Synopsys DesignWare I2C controller, ACPI side for EdenOS
 * Ported from OpenBSD dwiic_acpi.c (see Kernel/_PROVENANCE)
 *
 * Copyright (c) 2015, 2016 joshua stein <jcs@openbsd.org>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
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

/*
 * uACPI runs here, so this side finds the controllers and the HID over I2C
 * devices below them.  EdenDesignWareI2C drives the hardware.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>

extern "C" {
#include <uacpi/uacpi.h>
#include <uacpi/utilities.h>
#include <uacpi/resources.h>
#include <uacpi/namespace.h>
}

#include "ACPIPlatformExpert.h"
#include "EdenDesignWareI2CData.h"

#if defined(__i386__) || defined(__x86_64__)
#include "PICShared.h"
#endif

void eden_dwiic_acpi_publish(ACPIPlatformExpert *expert);

static const char *const dwiic_hids[] = {
    "AMDI0010", "APMC0D0F", "INT33C2", "INT33C3", "INT3432", "INT3433", "80860F41", "808622C1",
};

static const char *const ihidev_hids[] = { "PNP0C50", "ACPI0C50" };

struct dwiic_crs {
    bool has_irq;
    uacpi_u32 irq;
    bool irq_edge;
    bool irq_low;
    bool irq_shared;
    bool has_i2c;
    uacpi_u16 i2c_addr;
    uacpi_u32 i2c_speed;
    uacpi_u64 mem_base;
    uacpi_u64 mem_size;
};

static uacpi_iteration_decision
dwiic_acpi_parse_crs(void *arg, uacpi_resource *res)
{
    dwiic_crs *crs = (dwiic_crs *)arg;

    switch (res->type) {
    case UACPI_RESOURCE_TYPE_IRQ:
        if (res->irq.num_irqs != 0) {
            crs->has_irq = true;
            crs->irq = res->irq.irqs[0];
            crs->irq_edge = res->irq.triggering == UACPI_TRIGGERING_EDGE;
            crs->irq_low = res->irq.polarity == UACPI_POLARITY_ACTIVE_LOW;
            crs->irq_shared = res->irq.sharing != 0;
        }
        break;
    case UACPI_RESOURCE_TYPE_EXTENDED_IRQ:
        if (res->extended_irq.num_irqs != 0) {
            crs->has_irq = true;
            crs->irq = res->extended_irq.irqs[0];
            crs->irq_edge = res->extended_irq.triggering == UACPI_TRIGGERING_EDGE;
            crs->irq_low = res->extended_irq.polarity == UACPI_POLARITY_ACTIVE_LOW;
            crs->irq_shared = res->extended_irq.sharing != 0;
        }
        break;
    case UACPI_RESOURCE_TYPE_SERIAL_I2C_CONNECTION:
        crs->has_i2c = true;
        crs->i2c_addr = res->i2c_connection.slave_address;
        crs->i2c_speed = res->i2c_connection.connection_speed;
        break;
    case UACPI_RESOURCE_TYPE_FIXED_MEMORY32:
        if (crs->mem_size == 0) {
            crs->mem_base = res->fixed_memory32.address;
            crs->mem_size = res->fixed_memory32.length;
        }
        break;
    case UACPI_RESOURCE_TYPE_MEMORY32:
        if (crs->mem_size == 0) {
            crs->mem_base = res->memory32.minimum;
            crs->mem_size = res->memory32.length;
        }
        break;
    default:
        break;
    }
    return UACPI_ITERATION_DECISION_CONTINUE;
}

static void
set_data(OSDictionary *dict, const char *key, const void *bytes, unsigned len)
{
    OSData *data = OSData::withBytes(bytes, len);
    if (data != NULL) {
        dict->setObject(key, data);
        data->release();
    }
}

static void
set_string(OSDictionary *dict, const char *key, const char *value)
{
    OSString *string = OSString::withCString(value);
    if (string != NULL) {
        dict->setObject(key, string);
        string->release();
    }
}

static void
set_node_path(OSDictionary *dict, uacpi_namespace_node *node)
{
    const uacpi_char *path = uacpi_namespace_node_generate_absolute_path(node);
    if (path != UACPI_NULL) {
        set_string(dict, "acpi-path", path);
        uacpi_free_absolute_path(path);
    }
}

/* SSCN and FMCN return a package of SCL HCNT, SCL LCNT and SDA hold time */
static bool
dwiic_acpi_get_params(uacpi_namespace_node *node, const char *method, const char *key,
                      OSDictionary *data)
{
    uacpi_object *res = UACPI_NULL;
    uacpi_object_array package;
    UInt32 value[3];
    bool ok = false;

    if (uacpi_eval_package(node, method, UACPI_NULL, &res) != UACPI_STATUS_OK) {
        return false;
    }
    if (uacpi_object_get_package(res, &package) == UACPI_STATUS_OK && package.count > 2) {
        ok = true;
        for (int i = 0; i < 3; i++) {
            uacpi_u64 v = 0;
            ok = ok && uacpi_object_get_integer(package.objects[i], &v) == UACPI_STATUS_OK;
            value[i] = (UInt32)v;
        }
        if (ok) {
            set_data(data, key, value, sizeof(value));
        }
    }
    uacpi_object_unref(res);
    return ok;
}

static void
dwiic_acpi_power_on(uacpi_namespace_node *node)
{
    uacpi_namespace_node *ps0 = UACPI_NULL;

    if (uacpi_namespace_node_find(node, "_PS0", &ps0) != UACPI_STATUS_OK) {
        return;
    }
    if (uacpi_execute_simple(node, "_PS0") != UACPI_STATUS_OK) {
        IOLog("EdenDesignWareI2C: failed powering on with _PS0\n");
        return;
    }
    IOSleep(10);
}

/* the HID descriptor address, from _DSM 3CDFF6F7-4267-4555-AD05-B30A3D8938DE function 1 */
static bool
dwiic_acpi_hid_descriptor(uacpi_namespace_node *node, uacpi_u64 *address)
{
    static const uacpi_u8 i2c_hid_guid[16] = {
        0xF7, 0xF6, 0xDF, 0x3C, 0x67, 0x42, 0x55, 0x45,
        0xAD, 0x05, 0xB3, 0x0A, 0x3D, 0x89, 0x38, 0xDE,
    };
    uacpi_data_view guid;
    uacpi_object_array empty = { UACPI_NULL, 0 };
    uacpi_object *args[4];
    uacpi_status status = UACPI_STATUS_OUT_OF_MEMORY;

    guid.const_bytes = i2c_hid_guid;
    guid.length = sizeof(i2c_hid_guid);
    args[0] = uacpi_object_create_buffer(guid);
    args[1] = uacpi_object_create_integer(1); /* revision */
    args[2] = uacpi_object_create_integer(1); /* function: HID */
    args[3] = uacpi_object_create_package(empty);

    if (args[0] != UACPI_NULL && args[1] != UACPI_NULL && args[2] != UACPI_NULL &&
        args[3] != UACPI_NULL) {
        uacpi_object_array array = { args, 4 };
        status = uacpi_eval_integer(node, "_DSM", &array, address);
    }
    for (int i = 0; i < 4; i++) {
        if (args[i] != UACPI_NULL) {
            uacpi_object_unref(args[i]);
        }
    }
    return status == UACPI_STATUS_OK;
}

static void dwiic_acpi_set_interrupt(ACPIPlatformExpert *expert, IOService *nub,
                                     const dwiic_crs &crs);

struct dwiic_hid_walk {
    ACPIPlatformExpert *expert;
    OSArray *devices;
};

/* The device's Interrupt() resource as IOKit interrupt properties.  A device
 * that has only a GpioInt gets none and is polled. */
static void
dwiic_acpi_hid_interrupt(ACPIPlatformExpert *expert, const dwiic_crs &crs, OSDictionary *device)
{
    IOService *entry = OSTypeAlloc(IOService);

    if (entry != NULL && entry->init()) {
        dwiic_acpi_set_interrupt(expert, entry, crs);
        const OSSymbol *keys[2] = { gIOInterruptControllersKey, gIOInterruptSpecifiersKey };
        for (const OSSymbol *key : keys) {
            OSObject *value = entry->getProperty(key);
            if (value != NULL) {
                device->setObject(key, value);
            }
        }
    }
    OSSafeReleaseNULL(entry);
}

/* One HID over I2C device below a controller, as the i2c device tree binding names it */
static uacpi_iteration_decision
dwiic_acpi_found_hid(void *arg, uacpi_namespace_node *node, uacpi_u32)
{
    dwiic_hid_walk *walk = (dwiic_hid_walk *)arg;
    uacpi_namespace_node_info *info = UACPI_NULL;
    uacpi_u32 sta = 0;
    uacpi_u64 descriptor = 0;
    dwiic_crs crs = {};
    bool ihidev = false;

    if (uacpi_get_namespace_node_info(node, &info) != UACPI_STATUS_OK) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }
    if ((info->flags & UACPI_NS_NODE_INFO_HAS_HID) && (info->flags & UACPI_NS_NODE_INFO_HAS_CID) &&
        info->cid.num_ids > 0) {
        for (const char *hid : ihidev_hids) {
            ihidev = ihidev || strcmp(info->cid.ids[0].value, hid) == 0;
        }
    }
    uacpi_free_namespace_node_info(info);
    if (!ihidev) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }
    if (uacpi_eval_sta(node, &sta) == UACPI_STATUS_OK && !(sta & 1)) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }
    if (uacpi_for_each_device_resource(node, "_CRS", dwiic_acpi_parse_crs, &crs) != UACPI_STATUS_OK ||
        !crs.has_i2c) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }
    if (!dwiic_acpi_hid_descriptor(node, &descriptor)) {
        IOLog("EdenDesignWareI2C: eval of _DSM failed for device 0x%02x\n", crs.i2c_addr);
        return UACPI_ITERATION_DECISION_CONTINUE;
    }

    OSDictionary *device = OSDictionary::withCapacity(5);
    if (device != NULL) {
        static const char compatible[] = "hid-over-i2c";
        UInt32 reg = crs.i2c_addr, hidAddress = (UInt32)descriptor, speed = crs.i2c_speed;

        set_data(device, "compatible", compatible, sizeof(compatible));
        set_data(device, "reg", &reg, sizeof(reg));
        set_data(device, "hid-descr-addr", &hidAddress, sizeof(hidAddress));
        set_data(device, "clock-frequency", &speed, sizeof(speed));
        set_node_path(device, node);
        dwiic_acpi_hid_interrupt(walk->expert, crs, device);
        walk->devices->setObject(device);
        device->release();
    }
    return UACPI_ITERATION_DECISION_CONTINUE;
}

/* Everything the driver wants to know about one controller node */
static OSDictionary *
dwiic_acpi_describe(ACPIPlatformExpert *expert, uacpi_namespace_node *controller, bool *found)
{
    OSDictionary *data = OSDictionary::withCapacity(5);
    OSArray *devices = OSArray::withCapacity(1);

    *found = false;
    if (data == NULL || devices == NULL) {
        OSSafeReleaseNULL(data);
        OSSafeReleaseNULL(devices);
        return NULL;
    }
    bool ss = dwiic_acpi_get_params(controller, "SSCN", kEdenDWIICStandardKey, data);
    bool fs = dwiic_acpi_get_params(controller, "FMCN", kEdenDWIICFastKey, data);
    dwiic_hid_walk walk = { expert, devices };
    uacpi_namespace_for_each_child(controller, dwiic_acpi_found_hid, UACPI_NULL,
                                   UACPI_OBJECT_DEVICE_BIT, UACPI_MAX_DEPTH_ANY, &walk);
    *found = ss || fs || devices->getCount() != 0;
    data->setObject(kEdenDWIICDevicesKey, devices);
    devices->release();
    set_node_path(data, controller);
    return data;
}

static void
dwiic_acpi_set_interrupt(ACPIPlatformExpert *expert, IOService *nub, const dwiic_crs &crs)
{
    if (!crs.has_irq || !expert->setNubInterruptVector(nub, crs.irq)) {
        return;
    }
#if defined(__i386__) || defined(__x86_64__)
    /* the IOAPIC also wants the trigger mode and polarity */
    UInt32 specifier[2] = { crs.irq,
        (UInt32)((crs.irq_edge ? kInterruptTriggerModeEdge : kInterruptTriggerModeLevel) |
                 (crs.irq_low ? kInterruptPolarityLow : kInterruptPolarityHigh) |
                 (crs.irq_shared ? kInterruptIsShareable : kInterruptNotShareable)) };
    OSData *data = OSData::withBytes(specifier, sizeof(specifier));
    if (data != NULL) {
        OSArray *array = OSArray::withObjects((const OSObject **)&data, 1);
        if (array != NULL) {
            nub->setProperty(gIOInterruptSpecifiersKey, array);
            array->release();
        }
        data->release();
    }
#endif
}

/* An ACPI enumerated controller: a nub of the platform expert */
static uacpi_iteration_decision
dwiic_acpi_attach(void *arg, uacpi_namespace_node *node, uacpi_u32)
{
    ACPIPlatformExpert *expert = (ACPIPlatformExpert *)arg;
    uacpi_u32 sta = 0;
    dwiic_crs crs = {};
    uacpi_id_string *hid = UACPI_NULL;
    bool found;

    if (uacpi_eval_sta(node, &sta) == UACPI_STATUS_OK && !(sta & 1)) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }
    if (uacpi_for_each_device_resource(node, "_CRS", dwiic_acpi_parse_crs, &crs) != UACPI_STATUS_OK ||
        crs.mem_size == 0) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }
    dwiic_acpi_power_on(node);

    OSDictionary *data = dwiic_acpi_describe(expert, node, &found);
    IOService *nub = OSTypeAlloc(IOService);
    if (data != NULL && nub != NULL && nub->init()) {
        if (uacpi_eval_hid(node, &hid) == UACPI_STATUS_OK) {
            set_string(data, kEdenDWIICHIDKey, hid->value);
            uacpi_free_id_string(hid);
        }
        nub->setName(kEdenDWIICNubName);
        nub->setProperty(kEdenDWIICDataKey, data);
        IODeviceMemory *memory = IODeviceMemory::withRange((IOPhysicalAddress)crs.mem_base,
                                                           (IOPhysicalLength)crs.mem_size);
        if (memory != NULL) {
            OSArray *ranges = OSArray::withObjects((const OSObject **)&memory, 1);
            if (ranges != NULL) {
                nub->setDeviceMemory(ranges);
                ranges->release();
            }
            memory->release();
        }
        dwiic_acpi_set_interrupt(expert, nub, crs);
        if (nub->attach(expert)) {
            IOLog("EdenDesignWareI2C: ACPI controller at 0x%llx+0x%llx\n", crs.mem_base, crs.mem_size);
            nub->registerService();
        }
    }
    OSSafeReleaseNULL(nub);
    OSSafeReleaseNULL(data);
    return UACPI_ITERATION_DECISION_CONTINUE;
}

struct dwiic_pci_walk {
    ACPIPlatformExpert *expert;
    uacpi_u32 bus;
};

/* A device on the root bus: kept when it looks like a PCI I2C controller */
static uacpi_iteration_decision
dwiic_acpi_pci_device(void *arg, uacpi_namespace_node *node, uacpi_u32)
{
    const dwiic_pci_walk *walk = (const dwiic_pci_walk *)arg;
    uacpi_u64 adr = 0;
    bool found;
    char key[32];

    if (uacpi_eval_integer(node, "_ADR", UACPI_NULL, &adr) != UACPI_STATUS_OK) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }
    OSDictionary *data = dwiic_acpi_describe(walk->expert, node, &found);
    if (data != NULL && found) {
        snprintf(key, sizeof(key), kEdenDWIICPCIKeyFormat, walk->bus, (unsigned)((adr >> 16) & 0x1f),
                 (unsigned)(adr & 0x7));
        dwiic_acpi_power_on(node);
        IOService::publishResource(key, data);
    }
    OSSafeReleaseNULL(data);
    return UACPI_ITERATION_DECISION_CONTINUE;
}

static uacpi_iteration_decision
dwiic_acpi_pci_root(void *arg, uacpi_namespace_node *node, uacpi_u32)
{
    uacpi_u64 bbn = 0;

    if (uacpi_eval_integer(node, "_BBN", UACPI_NULL, &bbn) != UACPI_STATUS_OK) {
        bbn = 0;
    }
    dwiic_pci_walk walk = { (ACPIPlatformExpert *)arg, (uacpi_u32)(bbn & 0xff) };
    uacpi_namespace_for_each_child(node, dwiic_acpi_pci_device, UACPI_NULL, UACPI_OBJECT_DEVICE_BIT,
                                   1, &walk);
    return UACPI_ITERATION_DECISION_CONTINUE;
}

void
eden_dwiic_acpi_publish(ACPIPlatformExpert *expert)
{
    for (const char *hid : dwiic_hids) {
        uacpi_find_devices(hid, dwiic_acpi_attach, expert);
    }
    /* PCI Express root bridges list PNP0A03 as their compatible ID */
    uacpi_find_devices("PNP0A03", dwiic_acpi_pci_root, expert);
}

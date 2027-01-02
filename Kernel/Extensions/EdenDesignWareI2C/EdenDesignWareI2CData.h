/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * What the ACPI side (IOACPIFamily) hands to the controller driver.  An ACPI
 * enumerated controller is a nub of the platform expert with its registers,
 * interrupt and this dictionary.  A PCI controller finds the dictionary on
 * IOResources under its bus:device.function.
 */
#ifndef EDEN_DWIIC_DATA_H
#define EDEN_DWIIC_DATA_H

#define kEdenDWIICNubName       "eden-dwiic"
#define kEdenDWIICDataKey       "eden-dwiic-data"
#define kEdenDWIICPCIKeyFormat  "eden-dwiic-pci-%u:%u.%u"

/* OSData of 3 UInt32: SCL HCNT, SCL LCNT, SDA hold time */
#define kEdenDWIICStandardKey   "ss"
#define kEdenDWIICFastKey       "fs"
/* OSString: ACPI _HID of an ACPI enumerated controller */
#define kEdenDWIICHIDKey        "acpi-hid"
/* OSArray of OSDictionary, one per HID over I2C device */
#define kEdenDWIICDevicesKey    "devices"

#endif

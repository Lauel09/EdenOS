/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * Driver matching of USB nubs (USB Common Class Specification 1.0, tables
 * 3-1 and 3-2): the USB keys of a personality must form exactly one of the
 * listed sets, and each must equal the nub's property.
 */
#ifndef EDEN_USB_MATCH_H
#define EDEN_USB_MATCH_H

#include <IOKit/usb/IOUSBNub.h>
#include <IOKit/usb/USBSpec.h>

struct EdenUSBMatchSet
{
    uint32_t keys;          /* bits of the key table */
    SInt32 score;
    bool vendorSpecific;    /* only for class 0xFF */
};

static inline bool
edenUSBMatch(IOUSBNub *nub, OSDictionary *table, SInt32 *score,
    const char *const *keys, unsigned keyCount, const EdenUSBMatchSet *sets,
    unsigned setCount, UInt8 nubClass)
{
    uint32_t present = 0;

    for (unsigned i = 0; i < keyCount; i++)
        if (table->getObject(keys[i]) != NULL)
            present |= 1u << i;
    if (present == 0)
        return true;

    for (unsigned i = 0; i < setCount; i++) {
        if (sets[i].keys != present)
            continue;
        if (sets[i].vendorSpecific && nubClass != 0xff)
            return false;
        for (unsigned k = 0; k < keyCount; k++) {
            if ((present & (1u << k)) == 0)
                continue;
            if (strcmp(keys[k], kUSBProductID) == 0 &&
                table->getObject(kUSBProductIDMask) != NULL) {
                if (!nub->USBComparePropertyWithMask(table, kUSBProductID, kUSBProductIDMask))
                    return false;
                continue;
            }
            const OSSymbol *symbol = OSSymbol::withCString(keys[k]);
            bool equal = symbol != NULL && nub->USBCompareProperty(table, symbol);
            OSSafeReleaseNULL(symbol);
            if (!equal)
                return false;
        }
        if (score != NULL)
            *score += sets[i].score;
        return true;
    }
    return false;
}

#endif /* EDEN_USB_MATCH_H */

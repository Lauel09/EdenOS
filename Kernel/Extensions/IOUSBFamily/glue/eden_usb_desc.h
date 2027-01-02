/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * Bounds-checked walk of a configuration descriptor (USB 2.0 section 9.5).
 */
#ifndef EDEN_USB_DESC_H
#define EDEN_USB_DESC_H

#include <stddef.h>
#include <stdint.h>

/*
 * The first descriptor after "current" (or after the configuration header
 * when "current" is NULL) of "type", or of any type when "type" is 0. A
 * descriptor shorter than 2 bytes or running past "total" ends the walk.
 */
static inline const uint8_t *
eden_usb_next_desc(const uint8_t *config, size_t total, const uint8_t *current,
    uint8_t type)
{
    size_t offset = current != NULL ? (size_t)(current - config) : 0;

    if (config == NULL || (current != NULL && current < config))
        return NULL;
    while (offset < total && total - offset >= 2 && config[offset] >= 2 &&
        config[offset] <= total - offset) {
        offset += config[offset];
        if (offset >= total || total - offset < 2 || config[offset] < 2 ||
            config[offset] > total - offset)
            break;
        if (type == 0 || config[offset + 1] == type)
            return config + offset;
    }
    return NULL;
}

#endif /* EDEN_USB_DESC_H */

/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * HID input reports to key, pointer and scroll events, and the keyboard LED
 * output report (HID 1.11, HID Usage Tables 1.4). The descriptor is parsed
 * by FreeBSD's dev/hid/hid.c.
 */
#ifndef EDEN_HID_INPUT_H
#define EDEN_HID_INPUT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    EDEN_HID_KEYBOARD = 1,
    EDEN_HID_POINTER = 2,
    EDEN_HID_CONSUMER = 4,
};

/* Bits of the LED state. */
enum {
    EDEN_HID_LED_NUM = 1,
    EDEN_HID_LED_CAPS = 2,
    EDEN_HID_LED_SCROLL = 4,
};

struct eden_hid_sink {
    void *ctx;
    void (*key)(void *ctx, uint32_t page, uint32_t usage, int down);
    /* Relative motion, or a position in 0..xmax and 0..ymax. */
    void (*pointer)(void *ctx, int absolute, int32_t x, int32_t y,
        int32_t xmax, int32_t ymax, uint32_t buttons);
    /* Positive is up and left. */
    void (*scroll)(void *ctx, int32_t vertical, int32_t horizontal);
};

struct eden_hid_input;

struct eden_hid_input *eden_hid_input_create(const void *descriptor,
    uint16_t length);
void eden_hid_input_destroy(struct eden_hid_input *input);
/* EDEN_HID_ bits of what the descriptor reports. */
int eden_hid_input_kinds(const struct eden_hid_input *input);
void eden_hid_input_report(struct eden_hid_input *input, const uint8_t *data,
    size_t length, const struct eden_hid_sink *sink);
/* Releases every key and button still held. */
void eden_hid_input_release(struct eden_hid_input *input,
    const struct eden_hid_sink *sink);
/*
 * Fills the output report for an LED state, with its report ID byte when it
 * has one. Returns its length, or 0 when the device has no LEDs.
 */
size_t eden_hid_input_leds(const struct eden_hid_input *input, unsigned leds,
    uint8_t *report, size_t size, uint8_t *id);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_HID_INPUT_H */

/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * HID input decoding. The keyboard and mouse descriptors are the boot
 * descriptors of HID 1.11 appendix B.1 and B.2 (the mouse with a wheel), the
 * others follow HID Usage Tables 1.4.
 */
#include "eden_usb_global.h"
#include "eden_hid_input.h"

static const uint8_t keyboard[] = {
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x05, 0x75, 0x01,
    0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x95, 0x06,
    0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xc0,
};
/* Report 1: three buttons, X, Y, wheel, AC Pan. Report 2: two media keys. */
static const uint8_t mouse[] = {
    0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x01, 0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15,
    0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x01,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95,
    0x03, 0x81, 0x06, 0x05, 0x0c, 0x0a, 0x38, 0x02, 0x95, 0x01, 0x81, 0x06, 0xc0, 0x05, 0x0c,
    0x09, 0x01, 0xa1, 0x01, 0x85, 0x02, 0x15, 0x00, 0x25, 0x01, 0x09, 0xe9, 0x09, 0xea, 0x75,
    0x01, 0x95, 0x02, 0x81, 0x02, 0x95, 0x06, 0x81, 0x01, 0xc0,
};
/* Three buttons and an absolute position in 0..32767, as QEMU's tablet. */
static const uint8_t tablet[] = {
    0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01,
    0x95, 0x03, 0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x01, 0x05, 0x01, 0x09, 0x30,
    0x09, 0x31, 0x15, 0x00, 0x26, 0xff, 0x7f, 0x75, 0x10, 0x95, 0x02, 0x81, 0x02, 0xc0,
};

static char events[512];

static void add(const char *fmt, ...);
static void add(const char *fmt, ...) {
    size_t used = strlen(events);
    va_list ap;

    va_start(ap, fmt);
    eden_os_vsnprintf(events + used, sizeof(events) - used, fmt, ap);
    va_end(ap);
}

static void key(void *ctx, uint32_t page, uint32_t usage, int down) {
    (void)ctx;
    add("k%x.%x%c ", page, usage, down ? '+' : '-');
}

static void pointer(void *ctx, int absolute, int32_t x, int32_t y, int32_t xmax, int32_t ymax,
                    uint32_t buttons) {
    (void)ctx;
    if (absolute)
        add("a%d,%d/%d,%d:%x ", x, y, xmax, ymax, buttons);
    else
        add("m%d,%d:%x ", x, y, buttons);
}

static void scroll(void *ctx, int32_t vertical, int32_t horizontal) {
    (void)ctx;
    add("s%d,%d ", vertical, horizontal);
}

static const struct eden_hid_sink sink = {NULL, key, pointer, scroll};
static int failures;

static void expect(const char *name, const char *want) {
    int pass = strcmp(events, want) == 0;

    printf("CHECK %s: %s\n", name, pass ? "PASS" : "FAIL");
    if (!pass)
        printf("got \"%s\", want \"%s\"\n", events, want);
    failures += !pass;
    events[0] = '\0';
}

static void report(struct eden_hid_input *in, const void *data, size_t len) {
    /* An exact copy, so that reading past a short report is caught. */
    uint8_t *copy = eden_os_alloc(len != 0 ? len : 1);

    memcpy(copy, data, len);
    eden_hid_input_report(in, copy, len, &sink);
    eden_os_free(copy);
}

#define REPORT(in, ...)                                                                            \
    report(in, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

int hid_tests(void) {
    struct eden_hid_input *in;
    uint8_t out[8], id = 9;
    size_t len;
    uint32_t i;

    failures = 0;
    events[0] = '\0';
    in = eden_hid_input_create(keyboard, sizeof(keyboard));
    if (in == NULL || eden_hid_input_kinds(in) != EDEN_HID_KEYBOARD) {
        printf("CHECK hid_keyboard: FAIL\n");
        return (1);
    }
    REPORT(in, 0x02, 0, 0x04, 0, 0, 0, 0, 0);
    expect("hid_key_down", "k7.e1+ k7.4+ ");
    REPORT(in, 0x02, 0, 0x04, 0x05, 0, 0, 0, 0);
    expect("hid_second_key", "k7.5+ ");
    REPORT(in, 0x02, 0, 1, 1, 1, 1, 1, 1);
    expect("hid_rollover", "");
    REPORT(in, 0x00, 0, 0x05, 0, 0, 0, 0, 0);
    expect("hid_key_up", "k7.e1- k7.4- ");
    REPORT(in, 0x00, 0);
    expect("hid_short_report", "");
    eden_hid_input_release(in, &sink);
    expect("hid_release", "k7.5- ");
    len = eden_hid_input_leds(in, EDEN_HID_LED_CAPS, out, sizeof(out), &id);
    add("%zu %u %x", len, id, out[0]);
    expect("hid_leds", "1 0 2");
    add("%zu", eden_hid_input_leds(in, EDEN_HID_LED_CAPS, out, 0, &id));
    expect("hid_leds_no_room", "0");
    eden_hid_input_destroy(in);

    in = eden_hid_input_create(mouse, sizeof(mouse));
    add("%d", eden_hid_input_kinds(in));
    expect("hid_mouse_kinds", "6");
    REPORT(in, 1, 0x01, 5, 0xfd, 1, 0xff);
    expect("hid_mouse", "m5,-3:1 s1,1 ");
    REPORT(in, 1, 0x01, 0, 0, 0, 0);
    expect("hid_mouse_idle", "");
    REPORT(in, 2, 0x01);
    expect("hid_media_key", "kc.e9+ ");
    REPORT(in, 1, 0x00, 0, 0, 0, 0);
    expect("hid_button_up", "m0,0:0 ");
    report(in, "", 0);
    REPORT(in, 9, 1, 2);
    expect("hid_unknown_report", "");
    add("%zu", eden_hid_input_leds(in, 7, out, sizeof(out), &id));
    expect("hid_no_leds", "0");
    eden_hid_input_destroy(in);

    in = eden_hid_input_create(tablet, sizeof(tablet));
    REPORT(in, 0, 0x34, 0x12, 0xff, 0x7f);
    expect("hid_tablet", "a4660,32767/32767,32767:0 ");
    REPORT(in, 1, 0x34, 0x12, 0xff, 0xff);
    /* An out of range position is clamped. */
    expect("hid_tablet_click", "a4660,32767/32767,32767:1 ");
    eden_hid_input_release(in, &sink);
    expect("hid_tablet_release", "m0,0:0 ");
    eden_hid_input_destroy(in);

    /* Every truncation of a descriptor, and every bit of it flipped. */
    for (i = 1; i < sizeof(mouse) * 9; i++) {
        uint8_t bad[sizeof(mouse)];
        uint16_t size = i < sizeof(mouse) ? i : sizeof(mouse);
        static const uint8_t noise[9] = {1, 0xff, 0x80, 0x7f, 0xff, 0xff, 0x55, 0xaa, 0xff};
        uint8_t *copy = eden_os_alloc(size);

        memcpy(bad, mouse, sizeof(mouse));
        if (i >= sizeof(mouse))
            bad[(i - sizeof(mouse)) / 8] ^= 1 << ((i - sizeof(mouse)) % 8);
        memcpy(copy, bad, size);
        in = eden_hid_input_create(copy, size);
        if (in != NULL) {
            report(in, noise, sizeof(noise));
            report(in, noise, 2);
            (void)eden_hid_input_leds(in, 7, out, sizeof(out), &id);
            eden_hid_input_release(in, &sink);
            eden_hid_input_destroy(in);
        }
        eden_os_free(copy);
        events[0] = '\0';
    }
    printf("CHECK hid_malformed: PASS\n");
    add("%d", eden_hid_input_create(NULL, 0) == NULL);
    expect("hid_no_descriptor", "1");
    return (failures);
}

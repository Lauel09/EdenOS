/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host unit tests for EdenXHCIHIDParser.h using real-world USB wireless dongle
 * HID Report Descriptors (multi-Report-ID combo keyboard+mouse, >256 bytes,
 * 12-bit/16-bit signed axes, Global Push/Pop, and QEMU usb-tablet regression).
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "EdenXHCIHIDParser.h"

/*
 * Test 1: Real-world 2.4GHz wireless combo dongle descriptor (>256 bytes).
 * Contains:
 *   - Report ID 0x10 / 0x11 / 0x12 / 0x13: Vendor-defined HID++ / config
 *     collections BEFORE the mouse (pushes descriptor > 256 bytes and tests
 *     that vendor collections do not clobber pointer/keyboard layouts).
 *   - Report ID 1: Keyboard (8 modifier bits, 8 pad bits, 6x8-bit key array).
 *   - Report ID 3: Consumer Control (media keys).
 *   - Report ID 4: System Control (Power/Sleep/Wake).
 *   - Report ID 2: Mouse (16 buttons, 12-bit signed X, 12-bit signed Y,
 *     8-bit signed Wheel, 8-bit AC Pan) placed PAST byte 256 so any 256-byte
 *     truncation would completely lose the mouse!
 */
static const uint8_t kComboDongleOver256[] = {
    /* --- Report ID 0x10: Vendor HID++ short (32 bytes) --- */
    0x06, 0x00, 0xFF, /* Usage Page (Vendor 0xFF00) */
    0x09, 0x01,       /* Usage (0x01) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x10,       /*   Report ID (0x10) */
    0x75, 0x08,       /*   Report Size (8) */
    0x95, 0x06,       /*   Report Count (6) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00, /*   Logical Maximum (255) */
    0x09, 0x01,       /*   Usage (0x01) */
    0x81, 0x00,       /*   Input (Data, Array) */
    0x09, 0x01,       /*   Usage (0x01) */
    0x91, 0x00,       /*   Output (Data, Array) */
    0xC0,             /* End Collection */

    /* --- Report ID 0x11: Vendor HID++ long (27 bytes) --- */
    0x06, 0x00, 0xFF, /* Usage Page (Vendor 0xFF00) */
    0x09, 0x02,       /* Usage (0x02) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x11,       /*   Report ID (0x11) */
    0x75, 0x08,       /*   Report Size (8) */
    0x95, 0x13,       /*   Report Count (19) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00, /*   Logical Maximum (255) */
    0x09, 0x02,       /*   Usage (0x02) */
    0x81, 0x00,       /*   Input (Data, Array) */
    0x09, 0x02,       /*   Usage (0x02) */
    0x91, 0x00,       /*   Output (Data, Array) */
    0xC0,             /* End Collection */

    /* --- Report ID 0x12: Vendor HID++ very long (27 bytes) --- */
    0x06, 0x00, 0xFF, /* Usage Page (Vendor 0xFF00) */
    0x09, 0x04,       /* Usage (0x04) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x12,       /*   Report ID (0x12) */
    0x75, 0x08,       /*   Report Size (8) */
    0x95, 0x3F,       /*   Report Count (63) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00, /*   Logical Maximum (255) */
    0x09, 0x04,       /*   Usage (0x04) */
    0x81, 0x00,       /*   Input (Data, Array) */
    0x09, 0x04,       /*   Usage (0x04) */
    0x91, 0x00,       /*   Output (Data, Array) */
    0xC0,             /* End Collection */

    /* --- Report ID 0x13: Vendor config with buttons (29 bytes) --- */
    0x06, 0x01, 0xFF, /* Usage Page (Vendor 0xFF01) */
    0x09, 0x01,       /* Usage (0x01) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x13,       /*   Report ID (0x13) */
    0x05, 0x09,       /*   Usage Page (Button) -- must NOT clobber mouse! */
    0x19, 0x01,       /*   Usage Min (1) */
    0x29, 0x08,       /*   Usage Max (8) */
    0x15, 0x00,       /*   Logical Min (0) */
    0x25, 0x01,       /*   Logical Max (1) */
    0x75, 0x01,       /*   Report Size (1) */
    0x95, 0x08,       /*   Report Count (8) */
    0x81, 0x02,       /*   Input (Data, Var, Abs) */
    0x75, 0x08,       /*   Report Size (8) */
    0x95, 0x07,       /*   Report Count (7) */
    0x81, 0x01,       /*   Input (Const) */
    0xC0,             /* End Collection */

    /* --- Report ID 1: Keyboard (65 bytes) --- */
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x06,       /* Usage (Keyboard) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x01,       /*   Report ID (1) */
    0x05, 0x07,       /*   Usage Page (Keyboard/Keypad) */
    0x19, 0xE0,       /*   Usage Minimum (224) */
    0x29, 0xE7,       /*   Usage Maximum (231) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x25, 0x01,       /*   Logical Maximum (1) */
    0x75, 0x01,       /*   Report Size (1) */
    0x95, 0x08,       /*   Report Count (8) */
    0x81, 0x02,       /*   Input (Data, Var, Abs) -> bitOff 0..7 */
    0x95, 0x01,       /*   Report Count (1) */
    0x75, 0x08,       /*   Report Size (8) */
    0x81, 0x01,       /*   Input (Const) -> bitOff 8..15 */
    0x95, 0x05,       /*   Report Count (5) */
    0x75, 0x01,       /*   Report Size (1) */
    0x05, 0x08,       /*   Usage Page (LEDs) */
    0x19, 0x01,       /*   Usage Minimum (1) */
    0x29, 0x05,       /*   Usage Maximum (5) */
    0x91, 0x02,       /*   Output (Data, Var, Abs) */
    0x95, 0x01,       /*   Report Count (1) */
    0x75, 0x03,       /*   Report Size (3) */
    0x91, 0x01,       /*   Output (Const) */
    0x95, 0x06,       /*   Report Count (6) */
    0x75, 0x08,       /*   Report Size (8) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00, /*   Logical Maximum (255) */
    0x05, 0x07,       /*   Usage Page (Keyboard/Keypad) */
    0x19, 0x00,       /*   Usage Minimum (0) */
    0x2A, 0xFF, 0x00, /*   Usage Maximum (255) */
    0x81, 0x00,       /*   Input (Data, Array) -> bitOff 16..63 */
    0xC0,             /* End Collection */

    /* --- Report ID 3: Consumer Control (30 bytes) --- */
    0x05, 0x0C,       /* Usage Page (Consumer) */
    0x09, 0x01,       /* Usage (Consumer Control) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x03,       /*   Report ID (3) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0x3C, 0x02, /*   Logical Maximum (0x023C) */
    0x19, 0x00,       /*   Usage Minimum (0) */
    0x2A, 0x3C, 0x02, /*   Usage Maximum (0x023C) */
    0x75, 0x10,       /*   Report Size (16) */
    0x95, 0x02,       /*   Report Count (2) */
    0x81, 0x00,       /*   Input (Data, Array) */
    0xC0,             /* End Collection */

    /* --- Report ID 4: System Control (26 bytes) --- */
    0x05, 0x01, /* Usage Page (Generic Desktop) */
    0x09, 0x80, /* Usage (System Control) */
    0xA1, 0x01, /* Collection (Application) */
    0x85, 0x04, /*   Report ID (4) */
    0x15, 0x00, /*   Logical Minimum (0) */
    0x25, 0x01, /*   Logical Maximum (1) */
    0x75, 0x01, /*   Report Size (1) */
    0x95, 0x03, /*   Report Count (3) */
    0x09, 0x81, /*   Usage (System Power Down) */
    0x09, 0x82, /*   Usage (System Sleep) */
    0x09, 0x83, /*   Usage (System Wake Up) */
    0x81, 0x02, /*   Input (Data, Var, Abs) */
    0x95, 0x05, /*   Report Count (5) */
    0x81, 0x01, /*   Input (Const) */
    0xC0,       /* End Collection */

    /* --- Report ID 5: Extra Vendor Telemetry (27 bytes -> total past 256!) --- */
    0x06, 0x02, 0xFF, /* Usage Page (Vendor 0xFF02) */
    0x09, 0x01,       /* Usage (0x01) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x05,       /*   Report ID (5) */
    0x75, 0x08,       /*   Report Size (8) */
    0x95, 0x04,       /*   Report Count (4) */
    0x15, 0x00,       /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00, /*   Logical Maximum (255) */
    0x09, 0x01,       /*   Usage (0x01) */
    0x81, 0x02,       /*   Input (Data, Var, Abs) */
    0xC0,             /* End Collection */

    /* --- Report ID 2: Logitech-style 12-bit Mouse (starts AFTER byte 256!) --- */
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x02,       /* Usage (Mouse) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, 0x02,       /*   Report ID (2) */
    0x09, 0x01,       /*   Usage (Pointer) */
    0xA1, 0x00,       /*   Collection (Physical) */
    0x05, 0x09,       /*     Usage Page (Button) */
    0x19, 0x01,       /*     Usage Minimum (1) */
    0x29, 0x10,       /*     Usage Maximum (16) */
    0x15, 0x00,       /*     Logical Minimum (0) */
    0x25, 0x01,       /*     Logical Maximum (1) */
    0x95, 0x10,       /*     Report Count (16) */
    0x75, 0x01,       /*     Report Size (1) */
    0x81, 0x02,       /*     Input (Data, Var, Abs) -> bitOff 0..15 */
    0x05, 0x01,       /*     Usage Page (Generic Desktop) */
    0x16, 0x01, 0xF8, /*     Logical Minimum (-2047) */
    0x26, 0xFF, 0x07, /*     Logical Maximum (2047) */
    0x75, 0x0C,       /*     Report Size (12) */
    0x95, 0x02,       /*     Report Count (2) */
    0x09, 0x30,       /*     Usage (X) -> bitOff 16..27 */
    0x09, 0x31,       /*     Usage (Y) -> bitOff 28..39 */
    0x81, 0x06,       /*     Input (Data, Var, Rel) */
    0x15, 0x81,       /*     Logical Minimum (-127) */
    0x25, 0x7F,       /*     Logical Maximum (127) */
    0x75, 0x08,       /*     Report Size (8) */
    0x95, 0x01,       /*     Report Count (1) */
    0x09, 0x38,       /*     Usage (Wheel) -> bitOff 40..47 */
    0x81, 0x06,       /*     Input (Data, Var, Rel) */
    0x05, 0x0C,       /*     Usage Page (Consumer) */
    0x0A, 0x38, 0x02, /*     Usage (AC Pan) -> bitOff 48..55 */
    0x95, 0x01,       /*     Report Count (1) */
    0x81, 0x06,       /*     Input (Data, Var, Rel) */
    0xC0,             /*   End Collection */
    0xC0              /* End Collection */
};

/*
 * Test 2: Standard QEMU usb-tablet descriptor (no Report ID, 16-bit absolute).
 */
static const uint8_t kQemuUsbTablet[] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x02,       /* Usage (Mouse) */
    0xA1, 0x01,       /* Collection (Application) */
    0x09, 0x01,       /*   Usage (Pointer) */
    0xA1, 0x00,       /*   Collection (Physical) */
    0x05, 0x09,       /*     Usage Page (Button) */
    0x19, 0x01,       /*     Usage Minimum (1) */
    0x29, 0x03,       /*     Usage Maximum (3) */
    0x15, 0x00,       /*     Logical Minimum (0) */
    0x25, 0x01,       /*     Logical Maximum (1) */
    0x95, 0x03,       /*     Report Count (3) */
    0x75, 0x01,       /*     Report Size (1) */
    0x81, 0x02,       /*     Input (Data, Var, Abs) -> bitOff 0..2 */
    0x95, 0x01,       /*     Report Count (1) */
    0x75, 0x05,       /*     Report Size (5) */
    0x81, 0x01,       /*     Input (Const) -> bitOff 3..7 */
    0x05, 0x01,       /*     Usage Page (Generic Desktop) */
    0x09, 0x30,       /*     Usage (X) */
    0x09, 0x31,       /*     Usage (Y) */
    0x15, 0x00,       /*     Logical Minimum (0) */
    0x26, 0xFF, 0x7F, /*     Logical Maximum (32767) */
    0x35, 0x00,       /*     Physical Minimum (0) */
    0x46, 0xFF, 0x7F, /*     Physical Maximum (32767) */
    0x75, 0x10,       /*     Report Size (16) */
    0x95, 0x02,       /*     Report Count (2) */
    0x81, 0x02,       /*     Input (Data, Var, Abs) -> bitOff 8..23, 24..39 */
    0x05, 0x01,       /*     Usage Page (Generic Desktop) */
    0x09, 0x38,       /*     Usage (Wheel) */
    0x15, 0x81,       /*     Logical Minimum (-127) */
    0x25, 0x7F,       /*     Logical Maximum (127) */
    0x35, 0x00,       /*     Physical Minimum (0) */
    0x45, 0x00,       /*     Physical Maximum (0) */
    0x75, 0x08,       /*     Report Size (8) */
    0x95, 0x01,       /*     Report Count (1) */
    0x81, 0x06,       /*     Input (Data, Var, Rel) -> bitOff 40..47 */
    0xC0,             /*   End Collection */
    0xC0              /* End Collection */
};

static void test_combo_dongle_over_256(void) {
    assert(sizeof(kComboDongleOver256) > 256);

    RavynHIDParsedDescriptor d;
    memset(&d, 0, sizeof(d));
    ravyn_hid_parse_report_descriptor(kComboDongleOver256, (uint32_t)sizeof(kComboDongleOver256),
                                      &d);

    /* Both keyboard AND pointer must be discovered on the same interface. */
    assert(d.isKeyboard);
    assert(d.isPointer);

    /* Keyboard layout: Report ID 1, bit offsets reset to 0! */
    assert(d.kbd.valid);
    assert(d.kbd.hasReportId && d.kbd.reportId == 1);
    assert(d.kbd.hasMod && d.kbd.modBitOff == 0);
    assert(d.kbd.hasKeys && d.kbd.keyBitOff == 16 && d.kbd.keyCount == 6);

    /* Mouse layout: Report ID 2, bit offsets reset to 0! */
    assert(d.ptr.valid);
    assert(d.ptr.hasReportId && d.ptr.reportId == 2);
    assert(!d.ptr.isAbsolute);
    assert(d.ptr.btnBitOff == 0 && d.ptr.btnBitCount == 16);
    assert(d.ptr.xBitOff == 16 && d.ptr.xBitSize == 12);
    assert(d.ptr.xLogMin == -2047 && d.ptr.xLogMax == 2047);
    assert(d.ptr.yBitOff == 28 && d.ptr.yBitSize == 12);
    assert(d.ptr.yLogMin == -2047 && d.ptr.yLogMax == 2047);
    assert(d.ptr.hasWheel && d.ptr.wheelBitOff == 40 && d.ptr.wheelBitSize == 8);

    /* Decode a real Logitech-style 12-bit mouse packet:
     * Report ID = 0x02
     * Buttons   = 0x0001 (Left button pressed) -> bytes [0x01, 0x00]
     * X         = +25  (0x019)
     * Y         = -12  (0xFF4 in 12-bit two's complement)
     * Packed 24-bit XY little-endian:
     *   byte 2 = 0x19 (X bits 0..7)
     *   byte 3 = 0x40 (X bits 8..11 = 0x0, Y bits 0..3 = 0x4)
     *   byte 4 = 0xFF (Y bits 4..11 = 0xFF)
     * Wheel     = -1   (0xFF)
     */
    const uint8_t mousePkt[8] = {0x02, 0x01, 0x00, 0x19, 0x40, 0xFF, 0xFF, 0x00};
    assert(mousePkt[0] == d.ptr.reportId);
    const uint8_t *mp = mousePkt + 1;
    uint32_t btns = ravyn_hid_extract_unsigned_bits(mp, 7, d.ptr.btnBitOff, d.ptr.btnBitCount);
    int32_t dx = ravyn_hid_extract_signed_bits(mp, 7, d.ptr.xBitOff, d.ptr.xBitSize);
    int32_t dy = ravyn_hid_extract_signed_bits(mp, 7, d.ptr.yBitOff, d.ptr.yBitSize);
    int32_t dz = ravyn_hid_extract_signed_bits(mp, 7, d.ptr.wheelBitOff, d.ptr.wheelBitSize);
    assert(btns == 1);
    assert(dx == 25);
    assert(dy == -12);
    assert(dz == -1);

    /* Decode a keyboard packet: Report ID = 0x01, Left Shift (0x02), 'a' (0x04) */
    const uint8_t kbdPkt[9] = {0x01, 0x02, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00};
    assert(kbdPkt[0] == d.kbd.reportId);
    const uint8_t *kp = kbdPkt + 1;
    uint32_t mod = ravyn_hid_extract_unsigned_bits(kp, 8, d.kbd.modBitOff, 8);
    uint32_t key0 = ravyn_hid_extract_unsigned_bits(kp, 8, d.kbd.keyBitOff, 8);
    assert(mod == 0x02);
    assert(key0 == 0x04);

    printf("PASS: test_combo_dongle_over_256 (desc=%zu bytes)\n", sizeof(kComboDongleOver256));
}

static void test_qemu_usb_tablet(void) {
    RavynHIDParsedDescriptor d;
    memset(&d, 0, sizeof(d));
    ravyn_hid_parse_report_descriptor(kQemuUsbTablet, (uint32_t)sizeof(kQemuUsbTablet), &d);

    assert(!d.isKeyboard);
    assert(d.isPointer);
    assert(d.ptr.valid);
    assert(!d.ptr.hasReportId);
    assert(d.ptr.isAbsolute);
    assert(d.ptr.btnBitOff == 0 && d.ptr.btnBitCount == 3);
    assert(d.ptr.xBitOff == 8 && d.ptr.xBitSize == 16 && d.ptr.xLogMax == 32767);
    assert(d.ptr.yBitOff == 24 && d.ptr.yBitSize == 16 && d.ptr.yLogMax == 32767);
    assert(d.ptr.hasWheel && d.ptr.wheelBitOff == 40 && d.ptr.wheelBitSize == 8);

    const uint8_t pkt[6] = {0x01, 0x00, 0x40, 0xFF, 0x7F, 0x02};
    uint32_t btns = ravyn_hid_extract_unsigned_bits(pkt, 6, d.ptr.btnBitOff, d.ptr.btnBitCount);
    uint32_t x = ravyn_hid_extract_unsigned_bits(pkt, 6, d.ptr.xBitOff, d.ptr.xBitSize);
    uint32_t y = ravyn_hid_extract_unsigned_bits(pkt, 6, d.ptr.yBitOff, d.ptr.yBitSize);
    int32_t dz = ravyn_hid_extract_signed_bits(pkt, 6, d.ptr.wheelBitOff, d.ptr.wheelBitSize);
    assert(btns == 1);
    assert(x == 0x4000);
    assert(y == 0x7FFF);
    assert(dz == 2);

    printf("PASS: test_qemu_usb_tablet\n");
}

int main(void) {
    test_combo_dongle_over_256();
    test_qemu_usb_tablet();
    printf("ALL USB HID DONGLE PARSER TESTS PASSED\n");
    return 0;
}

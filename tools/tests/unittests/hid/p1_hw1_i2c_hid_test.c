/* SPDX-License-Identifier: MPL-2.0 */
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
/*
 * p1_hw1_i2c_hid_test.c -- Host ASan/UBSan unit test for the PureDarwin
 * HID-over-I2C touchpad stack (P1-HW-1, Ticket #3).
 *
 * Exercises real production headers and inline protocol/bounds helpers from:
 *   - Kernel/Extensions/PDI2CFamily/include/PDI2CController.h
 *   - Kernel/Extensions/PDDesignWareI2C/PDDesignWareI2C.h
 *   - Kernel/Extensions/PDI2CHID/PDI2CHIDDevice.h
 */

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../../../Kernel/Extensions/PDI2CFamily/include/PDI2CController.h"
#include "../../../../Kernel/Extensions/PDDesignWareI2C/PDDesignWareI2C.h"
#include "../../../../Kernel/Extensions/PDI2CHID/PDI2CHIDDevice.h"

static int g_failures = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
            g_failures++;                                                                          \
        }                                                                                          \
    } while (0)

static void put_le16(uint8_t *buf, size_t off, uint16_t val) {
    buf[off] = (uint8_t)(val & 0xffu);
    buf[off + 1] = (uint8_t)((val >> 8) & 0xffu);
}

static void test_i2c_controller_validation(void) {
    uint8_t tx[4] = {1, 2, 3, 4};
    uint8_t rx[4] = {0};

    CHECK(pd_i2c_addr_valid(0x00u), "7-bit addr 0x00 valid");
    CHECK(pd_i2c_addr_valid(0x15u), "7-bit addr 0x15 valid");
    CHECK(pd_i2c_addr_valid(0x7fu), "7-bit addr 0x7f valid");
    CHECK(!pd_i2c_addr_valid(0x80u), "addr 0x80 rejected");
    CHECK(!pd_i2c_addr_valid(0x3ffu), "10-bit addr rejected");
    CHECK(!pd_i2c_addr_valid(UINT32_MAX), "UINT32_MAX addr rejected");

    CHECK(pd_i2c_transfer_args_valid(0x15u, tx, 2, NULL, 0), "write-only valid");
    CHECK(pd_i2c_transfer_args_valid(0x15u, NULL, 0, rx, 2), "read-only valid");
    CHECK(pd_i2c_transfer_args_valid(0x15u, tx, 2, rx, 4), "write+read valid");

    CHECK(!pd_i2c_transfer_args_valid(0x15u, NULL, 0, NULL, 0), "empty transfer rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x80u, tx, 2, NULL, 0), "non-7bit transfer addr rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, NULL, 2, NULL, 0), "NULL tx with txLen>0 rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, NULL, 0, NULL, 2), "NULL rx with rxLen>0 rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, tx, UINT32_MAX, rx, 1),
          "txLen + rxLen uint32 overflow rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, tx, 0x80000000u, rx, 0x80000001u),
          "large txLen + rxLen overflow rejected");

    CHECK(pd_i2c_transfer_timeout_us(0, 0) == 10000u, "base timeout 10000us");
    CHECK(pd_i2c_transfer_timeout_us(2, 30) == 11500u, "timeout uses max(tx, rx)");
    CHECK(pd_i2c_transfer_timeout_us(100, 10) == 15000u, "timeout uses tx when larger");
    CHECK(pd_i2c_transfer_timeout_us(UINT32_MAX, 0) == UINT32_MAX,
          "timeout saturates at UINT32_MAX without UB");
    CHECK(pd_i2c_transfer_timeout_us(0, 0x10000000u) == UINT32_MAX,
          "large rx timeout saturates cleanly");
}

static void test_designware_fifo_helpers(void) {
    uint32_t tx_depth = 0;
    uint32_t rx_depth = 0;

    CHECK(PD_DW_I2C_COMP_TYPE_VALUE == 0x44570140u, "DW comp type magic matches");

    pd_dw_i2c_fifo_depth((31u << 16) | (15u << 8), &tx_depth, &rx_depth);
    CHECK(tx_depth == 32u && rx_depth == 16u, "COMP_PARAM_1 decodes 32/16 FIFO");

    pd_dw_i2c_fifo_depth(0u, &tx_depth, &rx_depth);
    CHECK(tx_depth == 16u && rx_depth == 16u, "zero COMP_PARAM_1 falls back to 16/16");

    pd_dw_i2c_fifo_depth((0u << 16) | (7u << 8), &tx_depth, &rx_depth);
    CHECK(tx_depth == 16u && rx_depth == 16u, "depth < 2 falls back to 16/16");

    /* TX phase: allowed while tx_flr < tx_depth */
    CHECK(pd_dw_i2c_can_queue_cmd(0, 2, 0, 0, 16, 16), "TX queue allowed when FIFO empty");
    CHECK(!pd_dw_i2c_can_queue_cmd(0, 2, 0, 16, 16, 16), "TX queue blocked when FIFO full");

    /* RX phase: in-flight reads (queued - tx_len - got) must stay < rx_depth */
    CHECK(pd_dw_i2c_can_queue_cmd(17, 2, 0, 0, 32, 16),
          "15 in-flight reads allowed for rx_depth=16");
    CHECK(!pd_dw_i2c_can_queue_cmd(18, 2, 0, 0, 32, 16),
          "16 in-flight reads blocked for rx_depth=16");
    CHECK(pd_dw_i2c_can_queue_cmd(18, 2, 1, 0, 32, 16), "draining 1 byte unblocks RX queue");
}

static void test_hid_descriptor_parsing(void) {
    uint8_t raw[PD_I2C_HID_DESC_LENGTH];
    pd_i2c_hid_desc_t desc;

    memset(raw, 0, sizeof(raw));
    put_le16(raw, 0, PD_I2C_HID_DESC_LENGTH);
    put_le16(raw, 2, 0x0100u);
    put_le16(raw, 4, 240u);     /* wReportDescLength */
    put_le16(raw, 6, 0x0002u);  /* wReportDescRegister */
    put_le16(raw, 8, 0x0003u);  /* wInputRegister */
    put_le16(raw, 10, 64u);     /* wMaxInputLength */
    put_le16(raw, 16, 0x0005u); /* wCommandRegister */
    put_le16(raw, 18, 0x0006u); /* wDataRegister */
    put_le16(raw, 20, 0x04f3u); /* wVendorID (ELAN) */
    put_le16(raw, 22, 0x311cu); /* wProductID */
    put_le16(raw, 24, 0x0102u); /* wVersionID */

    memset(&desc, 0, sizeof(desc));
    CHECK(pd_i2c_hid_parse_desc(raw, &desc), "valid 30-byte HID descriptor parses");
    CHECK(desc.rdesc_length == 240u, "rdesc_length parsed");
    CHECK(desc.rdesc_register == 0x0002u, "rdesc_register parsed");
    CHECK(desc.max_input == 64u, "max_input parsed");
    CHECK(desc.command_register == 0x0005u, "command_register parsed");
    CHECK(desc.data_register == 0x0006u, "data_register parsed");
    CHECK(desc.vendor_id == 0x04f3u, "vendor_id parsed");
    CHECK(desc.product_id == 0x311cu, "product_id parsed");
    CHECK(desc.version_id == 0x0102u, "version_id parsed");

    /* Exact upper bound accepted */
    put_le16(raw, 4, PD_I2C_HID_MAX_RDESC);
    CHECK(pd_i2c_hid_parse_desc(raw, &desc), "rdesc_length == 4096 accepted");

    /* Oversized report descriptor rejected */
    put_le16(raw, 4, PD_I2C_HID_MAX_RDESC + 1u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "rdesc_length == 4097 rejected");

    /* Zero report descriptor rejected */
    put_le16(raw, 4, 0u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "rdesc_length == 0 rejected");

    /* Bad descriptor length rejected */
    put_le16(raw, 4, 240u);
    put_le16(raw, 0, 29u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "wHIDDescLength == 29 rejected");
    put_le16(raw, 0, 31u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "wHIDDescLength == 31 rejected");
    put_le16(raw, 0, 0xffffu);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "wHIDDescLength == 0xffff rejected");
}

static void test_hid_input_and_report_bounds(void) {
    uint8_t pkt[64];
    uint8_t cmd[8];
    uint32_t n;

    CHECK(pd_i2c_hid_input_read_len(0u, PD_I2C_HID_MAX_REPORT) == PD_I2C_HID_MAX_REPORT,
          "max_input=0 falls back to buffer cap");
    CHECK(pd_i2c_hid_input_read_len(1u, PD_I2C_HID_MAX_REPORT) == PD_I2C_HID_MAX_REPORT,
          "max_input=1 falls back to buffer cap");
    CHECK(pd_i2c_hid_input_read_len(2u, PD_I2C_HID_MAX_REPORT) == 2u, "max_input=2 preserved");
    CHECK(pd_i2c_hid_input_read_len(64u, PD_I2C_HID_MAX_REPORT) == 64u, "max_input=64 preserved");
    CHECK(pd_i2c_hid_input_read_len(512u, PD_I2C_HID_MAX_REPORT) == PD_I2C_HID_MAX_REPORT,
          "max_input>cap clamped to buffer cap");

    memset(pkt, 0, sizeof(pkt));
    put_le16(pkt, 0, 0u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 0u, "idle length 0 yields 0 payload");
    put_le16(pkt, 0, 2u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 0u, "length 2 yields 0 payload");
    put_le16(pkt, 0, 10u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 8u, "length 10 yields 8-byte payload");
    put_le16(pkt, 0, 300u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 62u,
          "oversized packet length clamped to read window");

    /* Short report ID (< 15): 6-byte command */
    memset(cmd, 0, sizeof(cmd));
    n = pd_i2c_hid_encode_report_cmd(cmd, 0x0005u, 0x0006u, PD_I2C_HID_OP_GET_REPORT, 2u, 3u);
    CHECK(n == 6u, "id < 15 encodes 6-byte command");
    CHECK(cmd[0] == 0x05u && cmd[1] == 0x00u, "cmd_reg LE16");
    CHECK(cmd[2] == 0x33u && cmd[3] == PD_I2C_HID_OP_GET_REPORT,
          "feature type(3) | id(3) + opcode");
    CHECK(cmd[4] == 0x06u && cmd[5] == 0x00u, "data_reg LE16");

    /* Extended report ID (>= 15): 7-byte command */
    memset(cmd, 0, sizeof(cmd));
    n = pd_i2c_hid_encode_report_cmd(cmd, 0x0105u, 0x0206u, PD_I2C_HID_OP_SET_REPORT, 1u, 0x1cu);
    CHECK(n == 7u, "id >= 15 encodes 7-byte command");
    CHECK(cmd[0] == 0x05u && cmd[1] == 0x01u, "cmd_reg LE16 ext");
    CHECK(cmd[2] == 0x2fu && cmd[3] == PD_I2C_HID_OP_SET_REPORT, "output type(2) | 0x0f + opcode");
    CHECK(cmd[4] == 0x1cu, "extended report id byte");
    CHECK(cmd[5] == 0x06u && cmd[6] == 0x02u, "data_reg LE16 ext");

    /* Invalid report type rejected */
    CHECK(pd_i2c_hid_encode_report_cmd(cmd, 0x0005u, 0x0006u, PD_I2C_HID_OP_GET_REPORT, 3u, 1u) ==
              0u,
          "report_type > 2 rejected");

    /* SET_REPORT buffer fit + integer overflow regression (Defect #2) */
    CHECK(pd_i2c_hid_set_report_fits(6u, 24u, PD_I2C_HID_SET_REPORT_BUF), "6+2+24 == 32 fits");
    CHECK(!pd_i2c_hid_set_report_fits(6u, 25u, PD_I2C_HID_SET_REPORT_BUF), "6+2+25 > 32 rejected");
    CHECK(pd_i2c_hid_set_report_fits(7u, 23u, PD_I2C_HID_SET_REPORT_BUF), "7+2+23 == 32 fits");
    CHECK(!pd_i2c_hid_set_report_fits(7u, 24u, PD_I2C_HID_SET_REPORT_BUF), "7+2+24 > 32 rejected");
    CHECK(!pd_i2c_hid_set_report_fits(6u, 0u, PD_I2C_HID_SET_REPORT_BUF), "len=0 rejected");
    CHECK(!pd_i2c_hid_set_report_fits(6u, SIZE_MAX - 5u, PD_I2C_HID_SET_REPORT_BUF),
          "SIZE_MAX-5 wrap-around rejected");
    CHECK(!pd_i2c_hid_set_report_fits(7u, SIZE_MAX, PD_I2C_HID_SET_REPORT_BUF),
          "SIZE_MAX wrap-around rejected");
}

static void test_icl_lpss_pci_and_touchpad_reports(void) {
    /* Ice Lake LPSS I2C PCI IDs: 8086:34E8..34EB, 34C5, 34C6 */
    CHECK(pd_dw_i2c_is_icl_lpss_pci(0x8086u, 0x34E8u), "ICL I2C0 8086:34E8 matched");
    CHECK(pd_dw_i2c_is_icl_lpss_pci(0x8086u, 0x34E9u), "ICL I2C1 8086:34E9 matched");
    CHECK(pd_dw_i2c_is_icl_lpss_pci(0x8086u, 0x34EAu), "ICL I2C2 8086:34EA matched");
    CHECK(pd_dw_i2c_is_icl_lpss_pci(0x8086u, 0x34EBu), "ICL I2C3 8086:34EB matched");
    CHECK(pd_dw_i2c_is_icl_lpss_pci(0x8086u, 0x34C5u), "ICL I2C4 8086:34C5 matched");
    CHECK(pd_dw_i2c_is_icl_lpss_pci(0x8086u, 0x34C6u), "ICL I2C5 8086:34C6 matched");
    CHECK(!pd_dw_i2c_is_icl_lpss_pci(0x8086u, 0x1234u), "non-ICL Intel ID rejected");
    CHECK(!pd_dw_i2c_is_icl_lpss_pci(0x1022u, 0x34E8u), "non-Intel vendor rejected");

    /* Default mouse-mode I2C touchpad descriptor (Report ID 1: 3 buttons + rel X/Y + wheel) */
    static const uint8_t kMouseRdesc[] = {0x05, 0x01, /* Usage Page (Generic Desktop) */
                                          0x09, 0x02, /* Usage (Mouse) */
                                          0xA1, 0x01, /* Collection (Application) */
                                          0x85, 0x01, /*   Report ID (1) */
                                          0x09, 0x01, /*   Usage (Pointer) */
                                          0xA1, 0x00, /*   Collection (Physical) */
                                          0x05, 0x09, /*     Usage Page (Button) */
                                          0x19, 0x01, /*     Usage Min (1) */
                                          0x29, 0x03, /*     Usage Max (3) */
                                          0x15, 0x00, /*     Log Min (0) */
                                          0x25, 0x01, /*     Log Max (1) */
                                          0x95, 0x03, /*     Report Count (3) */
                                          0x75, 0x01, /*     Report Size (1) */
                                          0x81, 0x02, /*     Input (Data, Var, Abs) */
                                          0x95, 0x01, /*     Report Count (1) */
                                          0x75, 0x05, /*     Report Size (5) */
                                          0x81, 0x01, /*     Input (Const) */
                                          0x05, 0x01, /*     Usage Page (Generic Desktop) */
                                          0x09, 0x30, /*     Usage (X) */
                                          0x09, 0x31, /*     Usage (Y) */
                                          0x09, 0x38, /*     Usage (Wheel) */
                                          0x15, 0x81, /*     Log Min (-127) */
                                          0x25, 0x7F, /*     Log Max (127) */
                                          0x75, 0x08, /*     Report Size (8) */
                                          0x95, 0x03, /*     Report Count (3) */
                                          0x81, 0x06, /*     Input (Data, Var, Rel) */
                                          0xC0, 0xC0};
    pd_i2c_hid_ptr_layout_t lay;
    pd_i2c_hid_parse_rdesc(kMouseRdesc, sizeof(kMouseRdesc), &lay);
    CHECK(lay.has_mouse && lay.mouse_report_id == 1u, "mouse report ID 1 parsed");
    CHECK(lay.mouse_btn_off == 0u && lay.mouse_btn_cnt == 3u, "mouse buttons offset/count");
    CHECK(lay.mouse_x_off == 8u && lay.mouse_y_off == 16u && lay.mouse_w_off == 24u,
          "mouse X/Y/Wheel offsets");

    const uint8_t rpt[5] = {0x01u, 0x01u, 0x0Au, 0xFBu, 0xFFu}; /* btn1, dx=+10, dy=-5, dz=-1 */
    pd_i2c_hid_ptr_event_t ev = pd_i2c_hid_decode_ptr(&lay, rpt, sizeof(rpt));
    CHECK(ev.valid, "mouse report decoded");
    CHECK(ev.dx == 10 && ev.dy == -5 && ev.dz == -1 && ev.buttons == 1u,
          "mouse dx/dy/dz/buttons match");
}

int main(void) {
    test_i2c_controller_validation();
    test_designware_fifo_helpers();
    test_hid_descriptor_parsing();
    test_hid_input_and_report_bounds();
    test_icl_lpss_pci_and_touchpad_reports();

    if (g_failures != 0) {
        fprintf(stderr, "FAIL: p1_hw1_i2c_hid_test (%d failure(s))\n", g_failures);
        return 1;
    }
    printf("PASS: p1_hw1_i2c_hid_test (all assertions passed)\n");
    return 0;
}

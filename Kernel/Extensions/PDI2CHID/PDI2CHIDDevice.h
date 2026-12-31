// Copyright (c) 2026 TheNightmanCodeth, SPDX-License-Identifier: MIT
#ifndef PD_I2C_HID_DEVICE_H
#define PD_I2C_HID_DEVICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PD_I2C_HID_DESC_LENGTH     30u
#define PD_I2C_HID_MAX_REPORT      256u
#define PD_I2C_HID_MAX_RDESC       4096u
#define PD_I2C_HID_SET_REPORT_BUF  32u
#define PD_I2C_HID_OP_RESET        0x01u
#define PD_I2C_HID_OP_GET_REPORT   0x02u
#define PD_I2C_HID_OP_SET_REPORT   0x03u
#define PD_I2C_HID_OP_SET_POWER    0x08u

typedef struct pd_i2c_hid_desc {
    uint16_t rdesc_length;
    uint16_t rdesc_register;
    uint16_t max_input;
    uint16_t command_register;
    uint16_t data_register;
    uint16_t vendor_id;
    uint16_t product_id;
    uint16_t version_id;
} pd_i2c_hid_desc_t;

static inline uint16_t
pd_i2c_hid_le16(const uint8_t *buf, size_t off)
{
    return (uint16_t)((uint16_t)buf[off] | ((uint16_t)buf[off + 1u] << 8));
}

static inline bool
pd_i2c_hid_parse_desc(const uint8_t d[PD_I2C_HID_DESC_LENGTH], pd_i2c_hid_desc_t *out)
{
    uint16_t desc_len = pd_i2c_hid_le16(d, 0u);
    uint16_t rdesc_len = pd_i2c_hid_le16(d, 4u);

    if (desc_len != PD_I2C_HID_DESC_LENGTH || rdesc_len == 0u || rdesc_len > PD_I2C_HID_MAX_RDESC) {
        return false;
    }
    out->rdesc_length = rdesc_len;
    out->rdesc_register = pd_i2c_hid_le16(d, 6u);
    out->max_input = pd_i2c_hid_le16(d, 10u);
    out->command_register = pd_i2c_hid_le16(d, 16u);
    out->data_register = pd_i2c_hid_le16(d, 18u);
    out->vendor_id = pd_i2c_hid_le16(d, 20u);
    out->product_id = pd_i2c_hid_le16(d, 22u);
    out->version_id = pd_i2c_hid_le16(d, 24u);
    return true;
}

static inline uint32_t
pd_i2c_hid_input_read_len(uint16_t max_input, size_t buf_cap)
{
    if (max_input < 2u || (size_t)max_input > buf_cap) {
        return (uint32_t)buf_cap;
    }
    return (uint32_t)max_input;
}

static inline uint32_t
pd_i2c_hid_input_payload_len(const uint8_t *buf, size_t want)
{
    uint32_t n;

    if (want < 2u) {
        return 0u;
    }
    n = (uint32_t)pd_i2c_hid_le16(buf, 0u);
    if (n <= 2u) {
        return 0u;
    }
    if (n > (uint32_t)want) {
        n = (uint32_t)want;
    }
    return n - 2u;
}

static inline uint32_t
pd_i2c_hid_encode_report_cmd(uint8_t buf[8], uint16_t cmd_reg, uint16_t data_reg, uint8_t opcode,
                             uint8_t report_type, uint8_t id)
{
    uint32_t n = 0u;

    if (report_type > 2u) {
        return 0u;
    }
    buf[n++] = (uint8_t)cmd_reg;
    buf[n++] = (uint8_t)(cmd_reg >> 8);
    buf[n++] = (uint8_t)(((report_type + 1u) << 4) | (id < 15u ? id : 15u));
    buf[n++] = opcode;
    if (id >= 15u) {
        buf[n++] = id;
    }
    buf[n++] = (uint8_t)data_reg;
    buf[n++] = (uint8_t)(data_reg >> 8);
    return n;
}

static inline bool
pd_i2c_hid_set_report_fits(uint32_t cmd_len, size_t payload_len, size_t buf_cap)
{
    if (payload_len == 0u || cmd_len > buf_cap || buf_cap - cmd_len < 2u) {
        return false;
    }
    return payload_len <= buf_cap - cmd_len - 2u;
}

typedef struct pd_i2c_hid_ptr_layout {
    bool     has_mouse;
    uint8_t  mouse_report_id;
    uint32_t mouse_btn_off;
    uint32_t mouse_btn_cnt;
    uint32_t mouse_x_off;
    uint32_t mouse_x_bits;
    bool     mouse_x_signed;
    uint32_t mouse_y_off;
    uint32_t mouse_y_bits;
    bool     mouse_y_signed;
    uint32_t mouse_w_off;
    uint32_t mouse_w_bits;
    bool     mouse_w_signed;

    bool     has_touch;
    uint8_t  touch_report_id;
    uint32_t touch_tip_off;
    uint32_t touch_x_off;
    uint32_t touch_x_bits;
    uint32_t touch_y_off;
    uint32_t touch_y_bits;
    uint32_t touch_btn_off;
    uint32_t touch_btn_cnt;
    bool     touch_prev_down;
    int32_t  touch_prev_x;
    int32_t  touch_prev_y;
} pd_i2c_hid_ptr_layout_t;

typedef struct pd_i2c_hid_ptr_event {
    bool     valid;
    int32_t  dx;
    int32_t  dy;
    int32_t  dz;
    uint32_t buttons;
} pd_i2c_hid_ptr_event_t;

static inline uint32_t
pd_i2c_hid_extract_u(const uint8_t *buf, size_t len, uint32_t bit_off, uint32_t bits)
{
    uint32_t v = 0u;
    uint32_t i;
    if (bits == 0u || bits > 32u) {
        return 0u;
    }
    for (i = 0u; i < bits; i++) {
        uint32_t b = bit_off + i;
        if ((size_t)(b >> 3) >= len) {
            break;
        }
        if (buf[b >> 3] & (1u << (b & 7u))) {
            v |= (1u << i);
        }
    }
    return v;
}

static inline int32_t
pd_i2c_hid_extract_s(const uint8_t *buf, size_t len, uint32_t bit_off, uint32_t bits)
{
    uint32_t v = pd_i2c_hid_extract_u(buf, len, bit_off, bits);
    if (bits > 0u && bits < 32u && (v & (1u << (bits - 1u)))) {
        v |= ~((1u << bits) - 1u);
    }
    return (int32_t)v;
}

static inline void
pd_i2c_hid_parse_rdesc(const uint8_t *desc, size_t len, pd_i2c_hid_ptr_layout_t *out)
{
    uint32_t report_bit_off[256];
    uint32_t usage_page = 0u, report_size = 0u, report_count = 0u;
    uint32_t app_page = 0u, app_usage = 0u, coll_depth = 0u;
    int32_t  log_min = 0;
    uint8_t  report_id = 0u;
    uint32_t usages[32];
    uint32_t usage_cnt = 0u;
    uint32_t usage_min = 0u, usage_max = 0u;
    bool     has_umin = false, has_umax = false;
    size_t   pos = 0u;

    for (uint32_t k = 0u; k < 256u; k++) {
        report_bit_off[k] = 0u;
    }
    out->has_mouse = false;
    out->mouse_report_id = 0u;
    out->mouse_btn_off = 0u; out->mouse_btn_cnt = 0u;
    out->mouse_x_off = 0u; out->mouse_x_bits = 0u; out->mouse_x_signed = true;
    out->mouse_y_off = 0u; out->mouse_y_bits = 0u; out->mouse_y_signed = true;
    out->mouse_w_off = 0u; out->mouse_w_bits = 0u; out->mouse_w_signed = true;
    out->has_touch = false;
    out->touch_report_id = 0u;
    out->touch_tip_off = 0u;
    out->touch_x_off = 0u; out->touch_x_bits = 0u;
    out->touch_y_off = 0u; out->touch_y_bits = 0u;
    out->touch_btn_off = 0u; out->touch_btn_cnt = 0u;
    out->touch_prev_down = false;
    out->touch_prev_x = 0; out->touch_prev_y = 0;

    while (pos < len) {
        uint8_t b = desc[pos++];
        if (b == 0xFEu) {
            if (pos + 2u > len) break;
            pos += (size_t)desc[pos] + 2u;
            continue;
        }
        uint32_t sz = b & 0x03u;
        if (sz == 3u) sz = 4u;
        uint32_t type = (b >> 2) & 0x03u;
        uint32_t tag  = (b >> 4) & 0x0Fu;
        if (pos + sz > len) break;

        uint32_t uval = 0u;
        for (uint32_t i = 0u; i < sz; i++) {
            uval |= ((uint32_t)desc[pos + i]) << (i * 8u);
        }
        int32_t sval = (int32_t)uval;
        if (sz == 1u && (uval & 0x80u)) sval = (int32_t)(uval | 0xFFFFFF00u);
        else if (sz == 2u && (uval & 0x8000u)) sval = (int32_t)(uval | 0xFFFF0000u);
        pos += sz;

        if (type == 1u) {
            switch (tag) {
            case 0x0u: usage_page = uval; break;
            case 0x1u: log_min = sval; break;
            case 0x7u: report_size = uval; break;
            case 0x8u: report_id = (uint8_t)(uval & 0xFFu); break;
            case 0x9u: report_count = uval; break;
            default: break;
            }
        } else if (type == 2u) {
            switch (tag) {
            case 0x0u:
                if (usage_cnt < 32u) usages[usage_cnt++] = uval;
                break;
            case 0x1u: usage_min = uval; has_umin = true; break;
            case 0x2u: usage_max = uval; has_umax = true; break;
            default: break;
            }
        } else if (type == 0u) {
            if (tag == 0xAu) {
                if (coll_depth == 0u && uval == 0x01u) {
                    app_page = usage_page;
                    app_usage = (usage_cnt > 0u) ? usages[0] : 0u;
                }
                coll_depth++;
            } else if (tag == 0xCu) {
                if (coll_depth > 0u) coll_depth--;
                if (coll_depth == 0u) { app_page = 0u; app_usage = 0u; }
            } else if (tag == 0x8u) {
                bool is_const = (uval & 0x01u) != 0u;
                bool is_var   = (uval & 0x02u) != 0u;
                bool is_rel   = (uval & 0x04u) != 0u;
                uint32_t bit_off = report_bit_off[report_id];
                uint32_t total_bits = report_size * report_count;
                bool in_mouse = (app_page == 0x01u && (app_usage == 0x02u || app_usage == 0x01u));
                bool in_touch = (app_page == 0x0Du && (app_usage == 0x05u || app_usage == 0x04u));

                if (!is_const && is_var && report_size > 0u && report_count > 0u) {
                    if (in_mouse && usage_page == 0x09u && out->mouse_btn_cnt == 0u) {
                        out->mouse_btn_off = bit_off;
                        out->mouse_btn_cnt = report_count;
                        out->mouse_report_id = report_id;
                        out->has_mouse = true;
                    } else if (in_mouse && usage_page == 0x01u && is_rel) {
                        for (uint32_t i = 0u; i < report_count; i++) {
                            uint32_t u = (i < usage_cnt) ? usages[i] :
                                         (has_umin && has_umax && (usage_min + i) <= usage_max
                                          ? (usage_min + i) : 0u);
                            uint32_t foff = bit_off + i * report_size;
                            if (u == 0x30u && out->mouse_x_bits == 0u) {
                                out->mouse_x_off = foff; out->mouse_x_bits = report_size;
                                out->mouse_x_signed = (log_min < 0);
                                out->mouse_report_id = report_id; out->has_mouse = true;
                            } else if (u == 0x31u && out->mouse_y_bits == 0u) {
                                out->mouse_y_off = foff; out->mouse_y_bits = report_size;
                                out->mouse_y_signed = (log_min < 0);
                                out->mouse_report_id = report_id; out->has_mouse = true;
                            } else if (u == 0x38u && out->mouse_w_bits == 0u) {
                                out->mouse_w_off = foff; out->mouse_w_bits = report_size;
                                out->mouse_w_signed = (log_min < 0);
                            }
                        }
                    } else if (in_touch) {
                        if (usage_page == 0x09u && out->touch_btn_cnt == 0u) {
                            out->touch_btn_off = bit_off;
                            out->touch_btn_cnt = report_count;
                            out->touch_report_id = report_id;
                            out->has_touch = true;
                        } else if (usage_page == 0x0Du) {
                            for (uint32_t i = 0u; i < report_count; i++) {
                                uint32_t u = (i < usage_cnt) ? usages[i] : 0u;
                                if (u == 0x42u && out->touch_tip_off == 0u && !out->has_touch) {
                                    out->touch_tip_off = bit_off + i * report_size;
                                    out->touch_report_id = report_id;
                                    out->has_touch = true;
                                }
                            }
                        } else if (usage_page == 0x01u) {
                            for (uint32_t i = 0u; i < report_count; i++) {
                                uint32_t u = (i < usage_cnt) ? usages[i] : 0u;
                                uint32_t foff = bit_off + i * report_size;
                                if (u == 0x30u && out->touch_x_bits == 0u) {
                                    out->touch_x_off = foff; out->touch_x_bits = report_size;
                                    out->touch_report_id = report_id; out->has_touch = true;
                                } else if (u == 0x31u && out->touch_y_bits == 0u) {
                                    out->touch_y_off = foff; out->touch_y_bits = report_size;
                                    out->touch_report_id = report_id; out->has_touch = true;
                                }
                            }
                        }
                    }
                }
                report_bit_off[report_id] = bit_off + total_bits;
            }
            usage_cnt = 0u; has_umin = false; has_umax = false;
        }
    }
}

static inline pd_i2c_hid_ptr_event_t
pd_i2c_hid_decode_ptr(pd_i2c_hid_ptr_layout_t *l, const uint8_t *payload, size_t len)
{
    pd_i2c_hid_ptr_event_t ev;
    ev.valid = false; ev.dx = 0; ev.dy = 0; ev.dz = 0; ev.buttons = 0u;
    if (l == NULL || payload == NULL || len == 0u) {
        return ev;
    }

    if (l->has_mouse) {
        const uint8_t *p = payload;
        size_t plen = len;
        if (l->mouse_report_id != 0u) {
            if (p[0] == l->mouse_report_id) { p++; plen--; }
            else { goto try_touch; }
        }
        ev.buttons = (l->mouse_btn_cnt > 0u)
            ? pd_i2c_hid_extract_u(p, plen, l->mouse_btn_off, l->mouse_btn_cnt) : 0u;
        ev.dx = l->mouse_x_bits ? (l->mouse_x_signed
            ? pd_i2c_hid_extract_s(p, plen, l->mouse_x_off, l->mouse_x_bits)
            : (int32_t)pd_i2c_hid_extract_u(p, plen, l->mouse_x_off, l->mouse_x_bits)) : 0;
        ev.dy = l->mouse_y_bits ? (l->mouse_y_signed
            ? pd_i2c_hid_extract_s(p, plen, l->mouse_y_off, l->mouse_y_bits)
            : (int32_t)pd_i2c_hid_extract_u(p, plen, l->mouse_y_off, l->mouse_y_bits)) : 0;
        ev.dz = l->mouse_w_bits ? (l->mouse_w_signed
            ? pd_i2c_hid_extract_s(p, plen, l->mouse_w_off, l->mouse_w_bits)
            : (int32_t)pd_i2c_hid_extract_u(p, plen, l->mouse_w_off, l->mouse_w_bits)) : 0;
        ev.valid = true;
        return ev;
    }

try_touch:
    if (l->has_touch && l->touch_x_bits > 0u && l->touch_y_bits > 0u) {
        const uint8_t *p = payload;
        size_t plen = len;
        if (l->touch_report_id != 0u) {
            if (p[0] != l->touch_report_id) return ev;
            p++; plen--;
        }
        bool tip = pd_i2c_hid_extract_u(p, plen, l->touch_tip_off, 1u) != 0u;
        int32_t x = (int32_t)pd_i2c_hid_extract_u(p, plen, l->touch_x_off, l->touch_x_bits);
        int32_t y = (int32_t)pd_i2c_hid_extract_u(p, plen, l->touch_y_off, l->touch_y_bits);
        ev.buttons = (l->touch_btn_cnt > 0u)
            ? pd_i2c_hid_extract_u(p, plen, l->touch_btn_off, l->touch_btn_cnt) : 0u;
        if (tip && l->touch_prev_down) {
            ev.dx = (x - l->touch_prev_x) / 4;
            ev.dy = (y - l->touch_prev_y) / 4;
        }
        l->touch_prev_down = tip;
        l->touch_prev_x = x;
        l->touch_prev_y = y;
        ev.valid = true;
    }
    return ev;
}

#ifdef __cplusplus
#include "IOHIDDevice.h"
#include <IOKit/hid/IOHIDEventService.h>
#include <IOKit/hid/IOHIDKeys.h>
#include <IOKit/hid/IOHIDUsageTables.h>
#include "PDI2CController.h"

#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>

class PDI2CHIDPointerService : public IOHIDEventService {
    OSDeclareDefaultStructors(PDI2CHIDPointerService);

public:
    virtual bool init(OSDictionary *dict = NULL) APPLE_KEXT_OVERRIDE;
    void setIdentity(UInt16 vid, UInt16 pid);
    void postRelative(SInt32 dx, SInt32 dy, UInt32 buttons);
    void postWheel(SInt32 dz);
};

// A hid-over-i2c device (Microsoft HID over I2C Protocol Specification 1.0) on any
// PDI2CController bus. Matches a PDI2CDevice whose node is compatible with hid-over-i2c
// and reads hid-descr-addr from it. Input is interrupt-driven when the nub has an
// interrupt and polled otherwise (or if pdi2chid_poll boot-arg is set)
class PDI2CHIDDevice : public IOHIDDevice {
    OSDeclareDefaultStructors(PDI2CHIDDevice);

public:
    virtual bool handleStart(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn newReportDescriptor(IOMemoryDescriptor **descriptor) const APPLE_KEXT_OVERRIDE;
    virtual OSString *newTransportString(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newVendorIDNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newProductIDNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newVersionNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual OSNumber *newLocationIDNumber(void) const APPLE_KEXT_OVERRIDE;
    virtual IOReturn getReport(IOMemoryDescriptor *report, IOHIDReportType reportType,
                               IOOptionBits options) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setReport(IOMemoryDescriptor *report, IOHIDReportType reportType,
                               IOOptionBits options) APPLE_KEXT_OVERRIDE;

private:
    enum { kMaxReport = PD_I2C_HID_MAX_REPORT, kMaxReportDescriptor = PD_I2C_HID_MAX_RDESC };

    IOReturn command(UInt8 opcode, UInt8 arg);
    UInt32 reportCommand(UInt8 *buf, UInt8 opcode, IOHIDReportType type, UInt8 id) const;
    bool readInput(bool polled);
    static void interruptAction(OSObject *owner, IOInterruptEventSource *sender, int count);
    static void timerAction(OSObject *owner, IOTimerEventSource *sender);

    PDI2CDevice *fBus;
    OSData *fDescriptor;
    PDI2CHIDPointerService *fPointerService;
    pd_i2c_hid_ptr_layout_t fPtrLayout;
    IOInterruptEventSource *fInterrupt;
    IOTimerEventSource *fTimer;
    UInt16 fCommandRegister, fDataRegister, fMaxInput;
    UInt16 fVendorID, fProductID, fVersionID;
    UInt32 fReports, fLastLength;
    UInt32 fPollIntervalMs, fIdlePolls;
    UInt8 fBuffer[kMaxReport], fLast[kMaxReport];
};
#endif /* __cplusplus */

#endif

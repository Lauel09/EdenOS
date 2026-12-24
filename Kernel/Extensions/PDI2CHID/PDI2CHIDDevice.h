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

#ifdef __cplusplus
#include "IOHIDDevice.h"
#include "PDI2CController.h"

#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>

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
    IOInterruptEventSource *fInterrupt;
    IOTimerEventSource *fTimer;
    UInt16 fCommandRegister, fDataRegister, fMaxInput;
    UInt16 fVendorID, fProductID, fVersionID;
    UInt32 fReports, fLastLength;
    UInt8 fBuffer[kMaxReport], fLast[kMaxReport];
};
#endif /* __cplusplus */

#endif

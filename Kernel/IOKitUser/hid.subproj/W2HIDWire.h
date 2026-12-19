/*
 * eden W2: hidd <-> IOHIDEventSystemClient Mach wire format.
 *
 * The Apple MIG definitions for com.apple.iohideventsystem are absent from
 * this tree (IOHIDEventSystemClientMIG.defs is empty), so the transport
 * between our hidd and our client library is defined here. Both endpoints
 * ship together in OS images; the client-facing API and the kernel-facing
 * queue format are Apple's (see Docs/hid/W2.md). Replace with the real MIG
 * protocol when it is captured from the host.
 */
#ifndef W2HIDWire_h
#define W2HIDWire_h

#include <stdint.h>
#include <mach/mach.h>

#define W2_HID_SERVICE_NAME "com.apple.iohideventsystem"
#define W2_HID_MAX_EVENT_BYTES 1024
#define W2_HID_MAX_SERVICES 64
#define W2_HID_MAX_PROP_KEY 128
#define W2_HID_MAX_PROP_DATA 512

#define W2_HID_PREFS_PATH "/Library/Preferences/com.apple.iohideventsystem.plist"

enum {
    kW2MsgRegister = 1,
    kW2MsgEvent = 2,
    kW2MsgDispatch = 3,
    kW2MsgCopyServices = 4,
    kW2MsgServicesReply = 5,
    kW2MsgRegisterReply = 6,
    kW2MsgSetProperty = 7,
    kW2MsgSetPropertyReply = 8,
    kW2MsgCopyProperty = 9,
    kW2MsgCopyPropertyReply = 10
};

enum {
    kW2PropTypeNone   = 0,
    kW2PropTypeBool   = 1,
    kW2PropTypeInt64  = 2,
    kW2PropTypeDouble = 3,
    kW2PropTypeString = 4,
    kW2PropTypePlist  = 5
};

/* Layout mirrors kernel IOHIDSystemQueueElement (IOHIDEventData.h). */
typedef struct __attribute__((packed, aligned(4))) {
    uint64_t timeStamp;
    uint64_t senderID;
    uint32_t options;
    uint32_t attributeLength;
    uint32_t eventCount;
    uint8_t payload[];
} W2QueueElement;

typedef struct {
    uint64_t registryID;
    uint32_t usagePage;
    uint32_t usage;
    uint32_t vendorID;
    uint32_t productID;
    uint32_t reserved[2];
    char product[64];
} W2ServiceEntry;

typedef struct {
    uint32_t status;      /* 0 = OK, nonzero = error/not found */
    uint32_t valueType;   /* kW2PropType* */
    int64_t  intVal;      /* boolean (0/1) or SInt64 */
    double   doubleVal;   /* Float64 */
    uint32_t dataLen;     /* optional UTF-8 string or XML plist bytes */
    uint32_t reserved;
    char     key[W2_HID_MAX_PROP_KEY];
    uint8_t  data[W2_HID_MAX_PROP_DATA];
} W2PropPayload;

typedef struct {
    mach_msg_header_t header;
    uint32_t kind;
    uint32_t clientType;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t ports[1];
    uint32_t payload[1];
} W2Msg;

typedef struct {
    mach_msg_header_t header;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t ports[1];
} W2MsgPorts;

typedef struct {
    W2MsgPorts base;
    W2PropPayload prop;
} W2MsgPropReq;

typedef struct {
    mach_msg_header_t header;
    W2PropPayload prop;
} W2MsgPropReply;

#endif

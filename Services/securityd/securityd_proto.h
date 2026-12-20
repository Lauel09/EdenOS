// SPDX-License-Identifier: MPL-2.0
#ifndef EDEN_SECURITYD_PROTO_H
#define EDEN_SECURITYD_PROTO_H

#include <stdint.h>

#define SECURITYD_PROTO_MAGIC 0x45445344u /* "EDSD" */
#define SECURITYD_PROTO_VER   1u

enum {
    SECD_OP_PING        = 1,
    SECD_OP_CREATE      = 2,
    SECD_OP_VERIFY_PW   = 3,
    SECD_OP_UNLOCK      = 4,
    SECD_OP_LOCK        = 5,
    SECD_OP_LOAD_ALL    = 6,
    SECD_OP_ADD_ITEM    = 7,
    SECD_OP_UPDATE_ITEM = 8,
    SECD_OP_DELETE_ITEM = 9,
    SECD_OP_REPLACE_ALL = 10,
};

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t op;
    int32_t  status;
    uint32_t payload_len;
} SecuritydHeader;

#endif

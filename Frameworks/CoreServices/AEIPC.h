/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Small local socket protocol used to deliver Apple events between processes
 * on EdenOS until appleeventsd exists.
 */
#ifndef _EDEN_AEIPC_H_
#define _EDEN_AEIPC_H_

#include <stdint.h>

#define EDEN_AE_IPC_MAGIC 0x45414531u
#define EDEN_AE_IPC_VERSION 1u
#define EDEN_AE_IPC_PATH_FMT "/tmp/eden-ae.%d.sock"
#define EDEN_AE_IPC_MAX_ITEMS 1024u
#define EDEN_AE_IPC_MAX_URL 4096u
#define EDEN_AE_IPC_MAX_BYTES (1024u * 1024u)

typedef struct eden_ae_ipc_header {
    uint32_t magic;
    uint32_t version;
    uint32_t eventClass;
    uint32_t eventID;
    uint32_t itemCount;
    uint32_t totalBytes;
} eden_ae_ipc_header_t;

/*
 * Wire format: one eden_ae_ipc_header_t, then itemCount records of
 *   uint32_t urlLength; uint8_t urlUtf8[urlLength];
 */
#endif

/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Local Apple event wire format used between LaunchServices and a target
 * process on EdenOS until appleeventsd exists.
 */
#ifndef _EDEN_AEIPC_H_
#define _EDEN_AEIPC_H_

#include <stdint.h>

#define EDEN_AE_MSG_MAGIC 0x45414532u
#define EDEN_AE_MSG_VERSION 2u

/*
 * One per-process Mach service name.  Receivers register it with
 * bootstrap_register2(..., BOOTSTRAP_PER_PID_SERVICE), so launchd isolates
 * every process's port by PID; senders use bootstrap_look_up2 with the
 * target PID and the receiver authenticates them from the Mach audit token.
 */
#define EDEN_AE_SERVICE_NAME "org.edenos.appleevents.odoc"

/* Environment variable carrying an inherited, already-open cold-launch queue fd. */
#define EDEN_AE_QUEUE_ENV "EDEN_AE_QUEUE_FD"

#define EDEN_AE_MSG_OPEN_DOCS 1

/* Upper bound for one serialized event (well below CFMessagePort's 1.5 GiB limit). */
#define EDEN_AE_MAX_PAYLOAD (256u * 1024u * 1024u)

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
 * with no fixed item or URL length cap; totalBytes is the sum of urlLength.
 */
#endif

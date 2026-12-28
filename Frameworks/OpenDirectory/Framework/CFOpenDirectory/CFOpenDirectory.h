/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Minimal public CFOpenDirectory API surface for EdenOS. */
#ifndef _EDEN_CFOPENDIRECTORY_H
#define _EDEN_CFOPENDIRECTORY_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>

typedef const struct __ODContext *ODContextRef;
typedef struct __ODNode *ODNodeRef;
typedef struct __ODQuery *ODQueryRef;
typedef struct __ODRecord *ODRecordRef;
typedef struct __ODSession *ODSessionRef;

#include "CFOpenDirectoryConstants.h"
#include "CFODSession.h"
#include "CFODNode.h"
#include "CFODQuery.h"
#include "CFODRecord.h"

#endif

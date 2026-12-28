// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
//
// NetworkStatistics.framework API over XNU per-process socket information.

#ifndef _NETWORKSTATISTICS_H_
#define _NETWORKSTATISTICS_H_

#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <sys/cdefs.h>

__BEGIN_DECLS

typedef struct NStatManager *NStatManagerRef;
typedef struct NStatSource *NStatSourceRef;

typedef void (^NStatManagerClientCallback)(NStatSourceRef source);
typedef void (^NStatSourceDescriptionBlock)(CFDictionaryRef description);
typedef void (^NStatSourceRemovedBlock)(void);

NStatManagerRef NStatManagerCreate(CFAllocatorRef allocator,
    dispatch_queue_t queue, NStatManagerClientCallback callback);
void NStatManagerAddAllTCP(NStatManagerRef manager);
void NStatManagerAddAllUDP(NStatManagerRef manager);

void NStatSourceSetDescriptionBlock(NStatSourceRef source,
    NStatSourceDescriptionBlock block);
void NStatSourceSetRemovedBlock(NStatSourceRef source,
    NStatSourceRemovedBlock block);
void NStatSourceQueryDescription(NStatSourceRef source);

__END_DECLS

#endif /* _NETWORKSTATISTICS_H_ */

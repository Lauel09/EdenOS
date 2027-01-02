#ifndef __CORE_ENTITLEMENTS_V2_API_H__
#define __CORE_ENTITLEMENTS_V2_API_H__

/*
 * Eden bring-up shim: CoreEntitlements V2 is KDK-private and not part of
 * this XNU drop.  The declarations below are exactly the subset the OSS
 * kernel code references; the real header is authoritative once a KDK is
 * installed.
 */

#include <CoreEntitlements/CoreEntitlements.h>
#include <CoreEntitlements/Entitlements.h>
#include <CoreEntitlements/Errors.h>
#include <CoreEntitlements/Runtime.h>

typedef struct CEContext {
	void *queryContext;
	uint32_t type;
	uint32_t flags;
} CEContext_t;

typedef struct {
	const uint8_t *data;
	size_t length;
} CEElement_t;

typedef CEBuffer CEBuffer_t;

typedef int CEReturn_t;
enum {
	kCEReturnError = -1,
	kCEReturnSuccess = 0,
};

typedef uint32_t CEContextType_t;
enum {
	kCEContextTypeProvisioningProfile = 1,
	kCEContextTypeProvisioningProfileEntitlements = 2,
};

#endif

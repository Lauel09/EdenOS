#ifndef __CORE_ENTITLEMENTS_V2_KERNEL_H__
#define __CORE_ENTITLEMENTS_V2_KERNEL_H__
#include <CoreEntitlements/V2/API.h>
typedef struct CEKernelAPI {
	void (*contextGetLegacyContext)(const CEContext_t *ctx, const void **legacy);
	uint32_t (*contextAccelerate)(const CEContext_t *ctx);
	uint32_t (*contextCheckAcceleration)(const CEContext_t *ctx);
	uint32_t (*contextEvaluateAcceleration)(const CEContext_t *ctx);
	uint32_t (*contextInitWithTypeLegacy)(void *runtime, CEContextType_t type, CEContext_t *ctx, const void *data, size_t length);
	uint32_t (*contextValueForKey)(const CEContext_t *ctx, const char *key, CEElement_t *value);
	void (*elementGetCEBuffer)(const CEElement_t *element, CEBuffer_t *buffer);
	uint32_t (*elementMatchBool)(const CEElement_t *element, bool value);
} CEKernelAPI_t;
#endif

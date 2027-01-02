#ifndef __CODESIGNATURE_ENTITLEMENTS_H__
#define __CODESIGNATURE_ENTITLEMENTS_H__

/*
 * Eden bring-up shim: CodeSignature/Entitlements.h is KDK-private and not
 * part of this XNU drop.  Only the entitlement name constants referenced by
 * the OSS kernel code are defined; the private values follow the XNU
 * entitlement tests (tests/entitlements/enhanced-security-binary-
 * entitlements-*.plist).
 * INFO_NEEDED: exact KDK values, especially kCSWebBrowserNetworkEntitlement
 * (the tests list both ...engine.network and ...engine.networking).
 */

#include <CoreEntitlements/CoreEntitlements.h>
#include <CoreEntitlements/Entitlements.h>
#include <CoreEntitlements/Errors.h>

#define kCSWebBrowserHostEntitlement       "com.apple.private.web-browser-engine.host"
#define kCSWebBrowserGPUEntitlement        "com.apple.private.web-browser-engine.gpu"
#define kCSWebBrowserNetworkEntitlement    "com.apple.private.web-browser-engine.networking"
#define kCSWebBrowserWebContentEntitlement "com.apple.private.web-browser-engine.webcontent"

#endif

/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __CFPROXYSUPPORT__
#define __CFPROXYSUPPORT__

#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const CFStringRef kCFProxyTypeKey;
extern const CFStringRef kCFProxyHostNameKey;
extern const CFStringRef kCFProxyPortNumberKey;
extern const CFStringRef kCFProxyUsernameKey;
extern const CFStringRef kCFProxyPasswordKey;
extern const CFStringRef kCFProxyAutoConfigurationURLKey;
extern const CFStringRef kCFProxyAutoConfigurationJavaScriptKey;

extern const CFStringRef kCFProxyTypeNone;
extern const CFStringRef kCFProxyTypeHTTP;
extern const CFStringRef kCFProxyTypeHTTPS;
extern const CFStringRef kCFProxyTypeSOCKS;
extern const CFStringRef kCFProxyTypeFTP;
extern const CFStringRef kCFProxyTypeAutoConfigurationURL;
extern const CFStringRef kCFProxyTypeAutoConfigurationJavaScript;

extern const CFStringRef kCFNetworkProxiesHTTPEnable;
extern const CFStringRef kCFNetworkProxiesHTTPProxy;
extern const CFStringRef kCFNetworkProxiesHTTPPort;
extern const CFStringRef kCFNetworkProxiesHTTPSEnable;
extern const CFStringRef kCFNetworkProxiesHTTPSProxy;
extern const CFStringRef kCFNetworkProxiesHTTPSPort;
extern const CFStringRef kCFNetworkProxiesSOCKSEnable;
extern const CFStringRef kCFNetworkProxiesSOCKSProxy;
extern const CFStringRef kCFNetworkProxiesSOCKSPort;
extern const CFStringRef kCFNetworkProxiesProxyAutoConfigEnable;
extern const CFStringRef kCFNetworkProxiesProxyAutoConfigURLString;
extern const CFStringRef kCFNetworkProxiesProxyAutoConfigJavaScript;
extern const CFStringRef kCFNetworkProxiesExceptionsList;
extern const CFStringRef kCFNetworkProxiesExcludeSimpleHostnames;

extern CFDictionaryRef CFNetworkCopySystemProxySettings(void);
extern CFArrayRef CFNetworkCopyProxiesForURL(CFURLRef url, CFDictionaryRef proxySettings);
extern CFArrayRef CFNetworkCopyProxiesForAutoConfigurationScript(
    CFStringRef proxyAutoConfigurationScript,
    CFURLRef targetURL,
    CFErrorRef *error);

typedef void (*CFProxyAutoConfigurationResultCallback)(
    void *client,
    CFArrayRef proxyList,
    CFErrorRef error);

extern CFRunLoopSourceRef CFNetworkExecuteProxyAutoConfigurationURL(
    CFURLRef proxyAutoConfigURL,
    CFURLRef targetURL,
    CFProxyAutoConfigurationResultCallback cb,
    CFStreamClientContext *clientContext);

#ifdef __cplusplus
}
#endif

#endif /* __CFPROXYSUPPORT__ */

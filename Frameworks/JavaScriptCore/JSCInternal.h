/* SPDX-License-Identifier: MPL-2.0 */
#ifndef JSCInternal_h
#define JSCInternal_h

#include "JavaScript.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*JSCUserDataFinalizer)(void *userData);

JSObjectRef _JSCMakeCallbackFunctionWithUserData(
    JSContextRef ctx,
    const char *name,
    JSObjectCallAsFunctionCallback cb,
    void *userData,
    JSCUserDataFinalizer finalizer);

void *_JSCFunctionGetUserData(JSObjectRef funcObj);

bool _JSCDefineAccessorProperty(
    JSContextRef ctx,
    JSObjectRef obj,
    const char *name,
    JSObjectRef getter,
    JSObjectRef setter);

void _JSCDrainMicrotasks(JSContextRef ctx);

JSClassRef _JSCObjectGetClass(JSObjectRef obj);

#ifdef __cplusplus
}
#endif

#endif /* JSCInternal_h */

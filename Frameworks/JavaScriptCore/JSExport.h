/* SPDX-License-Identifier: MPL-2.0 */
#ifndef JSExport_h
#define JSExport_h

#include <JavaScriptCore/JavaScript.h>
#include <JavaScriptCore/WebKitAvailability.h>

#if defined(__OBJC__) && JSC_OBJC_API_ENABLED
#import <Foundation/Foundation.h>

@protocol JSExport
@end

#define JSExportAs(PropertyName, Selector) \
    @optional Selector __JS_EXPORT_AS__##PropertyName:(id)argument; @required Selector

#endif
#endif /* JSExport_h */

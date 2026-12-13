#ifndef IOSURFACE_API_H
#define IOSURFACE_API_H 1
#import <IOSurface/IOSurfaceBase.h>
#import <IOSurface/IOSurfaceRef.h>
#if __has_include(<xpc/xpc.h>)
#import <xpc/xpc.h>
#else
typedef struct _xpc_object *xpc_object_t;
#endif
xpc_object_t IOSurfaceCreateXPCObject(IOSurfaceRef aSurface);
IOSurfaceRef IOSurfaceLookupFromXPCObject(xpc_object_t xobj);
#endif

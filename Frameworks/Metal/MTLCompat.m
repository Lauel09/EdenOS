/*
 * MTLCompat.m - Metal Capture, Counters, Events, Function Constants,
 *               Stencil, Argument, Blit/Compute Pass & Pipeline, and
 *               Indirect Command Buffer implementations.
 *
 * Matches host macOS Metal.framework ABI, string constants, default values,
 * NSCopying, isEqual:, hash, and runtime semantics.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Metal/Metal.h>
#include <Block.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdint.h>
#include "eden_vkmetal.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------------- */
/* Exported String Constants (verified against host macOS Metal.framework)   */
/* ------------------------------------------------------------------------- */

MTLDeviceNotificationName const MTLDeviceWasAddedNotification = @"MTLDeviceWasAdded";
MTLDeviceNotificationName const MTLDeviceRemovalRequestedNotification = @"MTLDeviceRemovalRequested";
MTLDeviceNotificationName const MTLDeviceWasRemovedNotification = @"MTLDeviceWasRemoved";

MTLCommonCounter MTLCommonCounterTimestamp = @"GPUTimestamp";
MTLCommonCounterSet MTLCommonCounterSetTimestamp = @"timestamp";
NSString * const MTLCounterErrorDomain = @"MTLCounterErrorDomain";

NSString * const MTLCaptureErrorDomain = @"MTLCaptureError";

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static inline BOOL eden_obj_equal(id a, id b) {
    if (a == b) return YES;
    if (!a || !b) return NO;
    return [a isEqual:b];
}

static uint64_t eden_now_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
    }
    return 0;
}

static size_t eden_mtl_data_type_size(MTLDataType t) {
    switch (t) {
        case MTLDataTypeBool:
        case MTLDataTypeChar:
        case MTLDataTypeUChar:
        case MTLDataTypeR8Unorm:
        case MTLDataTypeR8Snorm:           return 1;
        case MTLDataTypeBool2:
        case MTLDataTypeChar2:
        case MTLDataTypeUChar2:
        case MTLDataTypeShort:
        case MTLDataTypeUShort:
        case MTLDataTypeHalf:
        case MTLDataTypeR16Unorm:
        case MTLDataTypeR16Snorm:
        case MTLDataTypeRG8Unorm:
        case MTLDataTypeRG8Snorm:          return 2;
        case MTLDataTypeBool3:
        case MTLDataTypeChar3:
        case MTLDataTypeUChar3:            return 3;
        case MTLDataTypeBool4:
        case MTLDataTypeChar4:
        case MTLDataTypeUChar4:
        case MTLDataTypeShort2:
        case MTLDataTypeUShort2:
        case MTLDataTypeHalf2:
        case MTLDataTypeInt:
        case MTLDataTypeUInt:
        case MTLDataTypeFloat:
        case MTLDataTypeRG16Unorm:
        case MTLDataTypeRG16Snorm:
        case MTLDataTypeRGBA8Unorm:
        case MTLDataTypeRGBA8Unorm_sRGB:
        case MTLDataTypeRGBA8Snorm:
        case MTLDataTypeRGB10A2Unorm:
        case MTLDataTypeRG11B10Float:
        case MTLDataTypeRGB9E5Float:       return 4;
        case MTLDataTypeShort3:
        case MTLDataTypeUShort3:
        case MTLDataTypeHalf3:             return 6;
        case MTLDataTypeShort4:
        case MTLDataTypeUShort4:
        case MTLDataTypeHalf4:
        case MTLDataTypeHalf2x2:
        case MTLDataTypeInt2:
        case MTLDataTypeUInt2:
        case MTLDataTypeFloat2:
        case MTLDataTypeLong:
        case MTLDataTypeULong:
        case MTLDataTypeRGBA16Unorm:
        case MTLDataTypeRGBA16Snorm:
        case MTLDataTypePointer:
        case MTLDataTypeTexture:
        case MTLDataTypeSampler:
        case MTLDataTypeRenderPipeline:
        case MTLDataTypeComputePipeline:
        case MTLDataTypeIndirectCommandBuffer: return 8;
        case MTLDataTypeInt3:
        case MTLDataTypeUInt3:
        case MTLDataTypeFloat3:
        case MTLDataTypeHalf2x3:
        case MTLDataTypeHalf3x2:           return 12;
        case MTLDataTypeInt4:
        case MTLDataTypeUInt4:
        case MTLDataTypeFloat4:
        case MTLDataTypeFloat2x2:
        case MTLDataTypeHalf2x4:
        case MTLDataTypeHalf4x2:
        case MTLDataTypeLong2:
        case MTLDataTypeULong2:            return 16;
        case MTLDataTypeHalf3x3:           return 18;
        case MTLDataTypeFloat2x3:
        case MTLDataTypeFloat3x2:
        case MTLDataTypeHalf3x4:
        case MTLDataTypeHalf4x3:
        case MTLDataTypeLong3:
        case MTLDataTypeULong3:            return 24;
        case MTLDataTypeFloat2x4:
        case MTLDataTypeFloat4x2:
        case MTLDataTypeHalf4x4:
        case MTLDataTypeLong4:
        case MTLDataTypeULong4:            return 32;
        case MTLDataTypeFloat3x3:          return 36;
        case MTLDataTypeFloat3x4:
        case MTLDataTypeFloat4x3:          return 48;
        case MTLDataTypeFloat4x4:          return 64;
        default:                           return 8;
    }
}

/* ------------------------------------------------------------------------- */
/* Device Observer API (MTLCopyAllDevicesWithObserver / MTLRemoveDeviceObserver) */
/* ------------------------------------------------------------------------- */

@interface EdenMTLDeviceObserver : NSObject {
@public
    MTLDeviceNotificationHandler _handler;
}
@end

@implementation EdenMTLDeviceObserver
- (void)dealloc {
    if (_handler) {
        Block_release(_handler);
        _handler = nil;
    }
    [super dealloc];
}
@end

static pthread_mutex_t g_observer_lock = PTHREAD_MUTEX_INITIALIZER;
static NSMutableArray *g_device_observers = nil;

NSArray<id<MTLDevice>> *MTLCopyAllDevicesWithObserver(
    id<NSObject> *observer,
    MTLDeviceNotificationHandler handler) {
    NSArray<id<MTLDevice>> *devices = MTLCopyAllDevices();
    if (observer) {
        EdenMTLDeviceObserver *obs = [[EdenMTLDeviceObserver alloc] init];
        if (handler) {
            obs->_handler = Block_copy(handler);
        }
        pthread_mutex_lock(&g_observer_lock);
        if (!g_device_observers) {
            g_device_observers = [[NSMutableArray alloc] init];
        }
        [g_device_observers addObject:obs];
        pthread_mutex_unlock(&g_observer_lock);
        /* Return with +1 retain count per Metal.framework API contract */
        *observer = obs;
    }
    return devices;
}

void MTLRemoveDeviceObserver(id<NSObject> observer) {
    if (!observer) return;
    pthread_mutex_lock(&g_observer_lock);
    if (g_device_observers) {
        [g_device_observers removeObjectIdenticalTo:observer];
    }
    pthread_mutex_unlock(&g_observer_lock);
}

/* ------------------------------------------------------------------------- */
/* MTLStencilDescriptor                                                      */
/* ------------------------------------------------------------------------- */

@implementation MTLStencilDescriptor
@synthesize stencilCompareFunction = _stencilCompareFunction;
@synthesize stencilFailureOperation = _stencilFailureOperation;
@synthesize depthFailureOperation = _depthFailureOperation;
@synthesize depthStencilPassOperation = _depthStencilPassOperation;
@synthesize readMask = _readMask;
@synthesize writeMask = _writeMask;

- (instancetype)init {
    self = [super init];
    if (self) {
        _stencilCompareFunction = MTLCompareFunctionAlways;
        _stencilFailureOperation = MTLStencilOperationKeep;
        _depthFailureOperation = MTLStencilOperationKeep;
        _depthStencilPassOperation = MTLStencilOperationKeep;
        _readMask = 0xFFFFFFFFu;
        _writeMask = 0xFFFFFFFFu;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLStencilDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.stencilCompareFunction = _stencilCompareFunction;
    c.stencilFailureOperation = _stencilFailureOperation;
    c.depthFailureOperation = _depthFailureOperation;
    c.depthStencilPassOperation = _depthStencilPassOperation;
    c.readMask = _readMask;
    c.writeMask = _writeMask;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLStencilDescriptor class]]) return NO;
    MTLStencilDescriptor *o = (MTLStencilDescriptor *)object;
    return _stencilCompareFunction == o->_stencilCompareFunction &&
           _stencilFailureOperation == o->_stencilFailureOperation &&
           _depthFailureOperation == o->_depthFailureOperation &&
           _depthStencilPassOperation == o->_depthStencilPassOperation &&
           _readMask == o->_readMask &&
           _writeMask == o->_writeMask;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_stencilCompareFunction;
    h = (h * 31u) ^ (NSUInteger)_stencilFailureOperation;
    h = (h * 31u) ^ (NSUInteger)_depthFailureOperation;
    h = (h * 31u) ^ (NSUInteger)_depthStencilPassOperation;
    h = (h * 31u) ^ (NSUInteger)_readMask;
    h = (h * 31u) ^ (NSUInteger)_writeMask;
    return h;
}
@end

/* ------------------------------------------------------------------------- */
/* MTLCaptureScope / MTLCaptureDescriptor / MTLCaptureManager                */
/* ------------------------------------------------------------------------- */

@interface EdenMTLCaptureScope : NSObject <MTLCaptureScope> {
@public
    id<MTLDevice> _device;
    id<MTLCommandQueue> _commandQueue;
    NSString *_label;
}
@end

@implementation EdenMTLCaptureScope
@synthesize device = _device;
@synthesize commandQueue = _commandQueue;
@synthesize label = _label;

- (void)beginScope {}
- (void)endScope {}

- (void)dealloc {
    [_label release];
    [_commandQueue release];
    [_device release];
    [super dealloc];
}
@end

@implementation MTLCaptureDescriptor
@synthesize captureObject = _captureObject;
@synthesize destination = _destination;
@synthesize outputURL = _outputURL;

- (instancetype)init {
    self = [super init];
    if (self) {
        _captureObject = nil;
        _destination = MTLCaptureDestinationDeveloperTools;
        _outputURL = nil;
    }
    return self;
}

- (void)dealloc {
    [_captureObject release];
    [_outputURL release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLCaptureDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.captureObject = _captureObject;
    c.destination = _destination;
    c.outputURL = _outputURL;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLCaptureDescriptor class]]) return NO;
    MTLCaptureDescriptor *o = (MTLCaptureDescriptor *)object;
    return _destination == o->_destination &&
           eden_obj_equal(_captureObject, o->_captureObject) &&
           eden_obj_equal(_outputURL, o->_outputURL);
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_destination;
    h = (h * 31u) ^ [_captureObject hash];
    h = (h * 31u) ^ [_outputURL hash];
    return h;
}
@end

@implementation MTLCaptureManager {
    id<MTLCaptureScope> _defaultCaptureScope;
    BOOL _isCapturing;
}
@synthesize defaultCaptureScope = _defaultCaptureScope;
@synthesize isCapturing = _isCapturing;

+ (MTLCaptureManager *)sharedCaptureManager {
    static MTLCaptureManager *s_shared = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        s_shared = [[MTLCaptureManager alloc] init];
    });
    return s_shared;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _isCapturing = NO;
    }
    return self;
}

- (void)dealloc {
    [_defaultCaptureScope release];
    [super dealloc];
}

- (id<MTLCaptureScope>)newCaptureScopeWithDevice:(id<MTLDevice>)device {
    EdenMTLCaptureScope *scope = [[EdenMTLCaptureScope alloc] init];
    scope->_device = [device retain];
    return scope;
}

- (id<MTLCaptureScope>)newCaptureScopeWithCommandQueue:(id<MTLCommandQueue>)commandQueue {
    EdenMTLCaptureScope *scope = [[EdenMTLCaptureScope alloc] init];
    scope->_commandQueue = [commandQueue retain];
    scope->_device = [[commandQueue device] retain];
    return scope;
}

- (BOOL)supportsDestination:(MTLCaptureDestination)destination {
    (void)destination;
    return NO;
}

- (BOOL)startCaptureWithDescriptor:(MTLCaptureDescriptor *)descriptor error:(NSError **)error {
    if (!descriptor) {
        if (error) {
            NSDictionary *info = [NSDictionary dictionaryWithObject:@"Invalid capture descriptor"
                                                             forKey:NSLocalizedDescriptionKey];
            *error = [NSError errorWithDomain:MTLCaptureErrorDomain
                                         code:MTLCaptureErrorInvalidDescriptor
                                     userInfo:info];
        }
        return NO;
    }
    if (error) {
        NSDictionary *info = [NSDictionary dictionaryWithObject:@"GPU capture is not supported in this environment"
                                                         forKey:NSLocalizedDescriptionKey];
        *error = [NSError errorWithDomain:MTLCaptureErrorDomain
                                     code:MTLCaptureErrorNotSupported
                                 userInfo:info];
    }
    return NO;
}

- (void)startCaptureWithDevice:(id<MTLDevice>)device { (void)device; }
- (void)startCaptureWithCommandQueue:(id<MTLCommandQueue>)commandQueue { (void)commandQueue; }
- (void)startCaptureWithScope:(id<MTLCaptureScope>)captureScope { (void)captureScope; }
- (void)stopCapture { _isCapturing = NO; }
@end

/* ------------------------------------------------------------------------- */
/* MTLFunctionConstantValues                                                 */
/* ------------------------------------------------------------------------- */

@interface EdenMTLConstantEntry : NSObject <NSCopying> {
@public
    MTLDataType _type;
    NSData *_data;
}
@end

@implementation EdenMTLConstantEntry
- (instancetype)initWithBytes:(const void *)bytes length:(size_t)len type:(MTLDataType)type {
    self = [super init];
    if (self) {
        _type = type;
        _data = [[NSData alloc] initWithBytes:bytes length:len];
    }
    return self;
}
- (void)dealloc {
    [_data release];
    [super dealloc];
}
- (id)copyWithZone:(NSZone *)zone {
    EdenMTLConstantEntry *c = [[[self class] allocWithZone:zone] init];
    c->_type = _type;
    c->_data = [_data copyWithZone:zone];
    return c;
}
- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[EdenMTLConstantEntry class]]) return NO;
    EdenMTLConstantEntry *o = (EdenMTLConstantEntry *)object;
    return _type == o->_type && eden_obj_equal(_data, o->_data);
}
- (NSUInteger)hash {
    return ((NSUInteger)_type * 31u) ^ [_data hash];
}
@end

@implementation MTLFunctionConstantValues {
    NSMutableDictionary *_byIndex;
    NSMutableDictionary *_byName;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _byIndex = [[NSMutableDictionary alloc] init];
        _byName = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_byIndex release];
    [_byName release];
    [super dealloc];
}

- (void)setConstantValue:(const void *)value type:(MTLDataType)type atIndex:(NSUInteger)index {
    if (!value) return;
    size_t sz = eden_mtl_data_type_size(type);
    EdenMTLConstantEntry *e = [[EdenMTLConstantEntry alloc] initWithBytes:value length:sz type:type];
    [_byIndex setObject:e forKey:[NSNumber numberWithUnsignedInteger:index]];
    [e release];
}

- (void)setConstantValues:(const void *)values type:(MTLDataType)type withRange:(NSRange)range {
    if (!values || range.length == 0) return;
    size_t sz = eden_mtl_data_type_size(type);
    const uint8_t *p = (const uint8_t *)values;
    for (NSUInteger i = 0; i < range.length; i++) {
        [self setConstantValue:(p + i * sz) type:type atIndex:(range.location + i)];
    }
}

- (void)setConstantValue:(const void *)value type:(MTLDataType)type withName:(NSString *)name {
    if (!value || !name) return;
    size_t sz = eden_mtl_data_type_size(type);
    EdenMTLConstantEntry *e = [[EdenMTLConstantEntry alloc] initWithBytes:value length:sz type:type];
    [_byName setObject:e forKey:name];
    [e release];
}

- (void)reset {
    [_byIndex removeAllObjects];
    [_byName removeAllObjects];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLFunctionConstantValues *c = [[[self class] allocWithZone:zone] init];
    for (NSNumber *k in _byIndex) {
        EdenMTLConstantEntry *v = [[_byIndex objectForKey:k] copyWithZone:zone];
        [c->_byIndex setObject:v forKey:k];
        [v release];
    }
    for (NSString *k in _byName) {
        EdenMTLConstantEntry *v = [[_byName objectForKey:k] copyWithZone:zone];
        [c->_byName setObject:v forKey:k];
        [v release];
    }
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLFunctionConstantValues class]]) return NO;
    MTLFunctionConstantValues *o = (MTLFunctionConstantValues *)object;
    return [_byIndex isEqualToDictionary:o->_byIndex] &&
           [_byName isEqualToDictionary:o->_byName];
}

- (NSUInteger)hash {
    return [_byIndex hash] ^ ([_byName hash] * 31u);
}

/* Every value, for eden_vkm_library_new_function_with_constants. The entries point into this object. */
- (NSData *)_edenConstants {
    NSMutableData *all = [NSMutableData data];
    for (NSNumber *k in _byIndex) {
        EdenMTLConstantEntry *e = [_byIndex objectForKey:k];
        eden_vkm_constant_t c = { NULL, [k unsignedIntegerValue], (uint32_t)e->_type, [e->_data bytes] };
        [all appendBytes:&c length:sizeof(c)];
    }
    for (NSString *k in _byName) {
        EdenMTLConstantEntry *e = [_byName objectForKey:k];
        eden_vkm_constant_t c = { [k UTF8String], 0, (uint32_t)e->_type, [e->_data bytes] };
        [all appendBytes:&c length:sizeof(c)];
    }
    return all;
}
@end

/* ------------------------------------------------------------------------- */
/* MTLSharedEventListener & Events                                           */
/* ------------------------------------------------------------------------- */

@implementation MTLSharedEventListener {
    dispatch_queue_t _dispatchQueue;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _dispatchQueue = NULL;
    }
    return self;
}

- (instancetype)initWithDispatchQueue:(dispatch_queue_t)dispatchQueue {
    self = [super init];
    if (self) {
        if (dispatchQueue) {
            dispatch_retain(dispatchQueue);
            _dispatchQueue = dispatchQueue;
        }
    }
    return self;
}

- (dispatch_queue_t)dispatchQueue {
    return _dispatchQueue;
}

+ (MTLSharedEventListener *)sharedListener {
    static MTLSharedEventListener *s_listener = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        s_listener = [[MTLSharedEventListener alloc] init];
    });
    return s_listener;
}

- (void)dealloc {
    if (_dispatchQueue) {
        dispatch_release(_dispatchQueue);
        _dispatchQueue = NULL;
    }
    [super dealloc];
}
@end

@interface NSObject (EdenVkmDeviceAccessor)
- (void *)_edenVkmDevice;
@end

@interface EdenMTLEvent : NSObject <MTLEvent> {
@public
    id<MTLDevice> _device;
    NSString *_label;
    eden_vkm_event_t *_vkm;
}
@end

@implementation EdenMTLEvent
@synthesize device = _device;
@synthesize label = _label;

- (void *)_edenVkmEvent {
    return _vkm;
}

- (void)dealloc {
    if (_vkm) eden_vkm_event_destroy(_vkm);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

@interface EdenMTLSharedEventWaiter : NSObject {
@public
    uint64_t _targetValue;
    dispatch_queue_t _queue;
    MTLSharedEventNotificationBlock _block;
}
@end

@implementation EdenMTLSharedEventWaiter
- (void)dealloc {
    if (_queue) dispatch_release(_queue);
    if (_block) Block_release(_block);
    [super dealloc];
}
@end

typedef struct {
    id event;
    dispatch_queue_t queue;
    MTLSharedEventNotificationBlock block;
} eden_mtl_shared_notify_ctx_t;

static void eden_mtl_shared_event_notify_trampoline(void *raw, uint64_t val) {
    eden_mtl_shared_notify_ctx_t *ctx = (eden_mtl_shared_notify_ctx_t *)raw;
    if (!ctx) return;
    dispatch_queue_t q = ctx->queue ? ctx->queue : dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    id ev = ctx->event;
    MTLSharedEventNotificationBlock blk = ctx->block;
    dispatch_queue_t retainedQ = ctx->queue;
    free(ctx);
    dispatch_async(q, ^{
        blk(ev, val);
        Block_release(blk);
        [ev release];
        if (retainedQ) dispatch_release(retainedQ);
    });
}

@implementation MTLSharedEventHandle {
    uint32_t _edenSyncID;
    NSString *_label;
}

@synthesize label = _label;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initWithSyncID:(uint32_t)syncID label:(NSString *)label {
    self = [super init];
    if (self) {
        _edenSyncID = syncID;
        _label = [label copy];
    }
    return self;
}

- (uint32_t)_edenSyncID {
    return _edenSyncID;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInt64:(int64_t)_edenSyncID forKey:@"edenSyncID"];
    if (_label) {
        [coder encodeObject:_label forKey:@"label"];
    }
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        int64_t raw = [coder decodeInt64ForKey:@"edenSyncID"];
        if (raw <= 0 || raw > 0xffffffffLL) {
            [self release];
            return nil;
        }
        _edenSyncID = (uint32_t)raw;
        id lbl = [coder decodeObjectOfClass:[NSString class] forKey:@"label"];
        _label = [lbl copy];
    }
    return self;
}

- (void)dealloc {
    [_label release];
    [super dealloc];
}
@end

@interface EdenMTLSharedEvent : NSObject <MTLSharedEvent> {
@public
    id<MTLDevice> _device;
    NSString *_label;
    eden_vkm_event_t *_vkm;
    uint64_t _signaledValue;
    pthread_mutex_t _lock;
    pthread_cond_t _cond;
    NSMutableArray *_waiters;
}
@end

@implementation EdenMTLSharedEvent
@synthesize device = _device;
@synthesize label = _label;

- (void *)_edenVkmEvent {
    return _vkm;
}

- (instancetype)initWithDevice:(id<MTLDevice>)device {
    self = [super init];
    if (self) {
        _device = [device retain];
        if ([device respondsToSelector:@selector(_edenVkmDevice)]) {
            eden_vkm_device_t *vdev = (eden_vkm_device_t *)[(id)device _edenVkmDevice];
            if (vdev) {
                _vkm = eden_vkm_shared_event_create(vdev);
                if (!_vkm) {
                    static int logged = 0;
                    if (!logged) {
                        logged = 1;
                        fprintf(stderr, "[Metal] eden_vkm_shared_event_create failed; falling back to CPU shared event\n");
                    }
                }
            }
        }
        _signaledValue = 0;
        pthread_mutex_init(&_lock, NULL);
        pthread_cond_init(&_cond, NULL);
        _waiters = [[NSMutableArray alloc] init];
    }
    return self;
}

- (instancetype)initWithDevice:(id<MTLDevice>)device vkmEvent:(eden_vkm_event_t *)vkm label:(NSString *)label {
    self = [super init];
    if (self) {
        _device = [device retain];
        _vkm = vkm;
        _label = [label copy];
        _signaledValue = vkm ? eden_vkm_shared_event_get_value(vkm) : 0;
        pthread_mutex_init(&_lock, NULL);
        pthread_cond_init(&_cond, NULL);
        _waiters = [[NSMutableArray alloc] init];
    }
    return self;
}

- (MTLSharedEventHandle *)newSharedEventHandle {
    if (!_vkm) return nil;
    uint32_t syncID = eden_vkm_shared_event_export_sync_id(_vkm);
    if (syncID == 0) return nil;
    return [[MTLSharedEventHandle alloc] _initWithSyncID:syncID label:_label];
}

- (uint64_t)signaledValue {
    if (_vkm) return eden_vkm_shared_event_get_value(_vkm);
    pthread_mutex_lock(&_lock);
    uint64_t v = _signaledValue;
    pthread_mutex_unlock(&_lock);
    return v;
}

- (void)_dispatchWaiter:(EdenMTLSharedEventWaiter *)w value:(uint64_t)val {
    dispatch_queue_t q = w->_queue ? w->_queue : dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    MTLSharedEventNotificationBlock blk = Block_copy(w->_block);
    EdenMTLSharedEvent *ev = [self retain];
    dispatch_async(q, ^{
        blk(ev, val);
        Block_release(blk);
        [ev release];
    });
}

- (void)setSignaledValue:(uint64_t)signaledValue {
    if (_vkm) {
        eden_vkm_shared_event_set_value(_vkm, signaledValue);
        return;
    }
    NSMutableArray *ready = nil;
    pthread_mutex_lock(&_lock);
    if (signaledValue > _signaledValue) {
        _signaledValue = signaledValue;
    }
    uint64_t cur = _signaledValue;
    for (NSInteger i = (NSInteger)[_waiters count] - 1; i >= 0; i--) {
        EdenMTLSharedEventWaiter *w = [_waiters objectAtIndex:(NSUInteger)i];
        if (cur >= w->_targetValue) {
            if (!ready) ready = [[NSMutableArray alloc] init];
            [ready addObject:w];
            [_waiters removeObjectAtIndex:(NSUInteger)i];
        }
    }
    pthread_cond_broadcast(&_cond);
    pthread_mutex_unlock(&_lock);

    if (ready) {
        for (EdenMTLSharedEventWaiter *w in ready) {
            [self _dispatchWaiter:w value:cur];
        }
        [ready release];
    }
}

- (void)notifyListener:(MTLSharedEventListener *)listener
               atValue:(uint64_t)value
                 block:(MTLSharedEventNotificationBlock)block {
    if (!block) return;
    if (_vkm) {
        eden_mtl_shared_notify_ctx_t *ctx = (eden_mtl_shared_notify_ctx_t *)calloc(1, sizeof(*ctx));
        if (!ctx) return;
        // Retain self until the notification fires so the block's event argument stays valid,
        // matching Apple's MTLSharedEvent notifyListener:atValue:block: semantics.
        ctx->event = [self retain];
        ctx->queue = listener ? listener.dispatchQueue : NULL;
        if (ctx->queue) dispatch_retain(ctx->queue);
        ctx->block = Block_copy(block);
        eden_vkm_shared_event_notify(_vkm, value, eden_mtl_shared_event_notify_trampoline, ctx);
        return;
    }
    EdenMTLSharedEventWaiter *w = [[EdenMTLSharedEventWaiter alloc] init];
    w->_targetValue = value;
    dispatch_queue_t q = listener ? listener.dispatchQueue : NULL;
    if (q) {
        dispatch_retain(q);
        w->_queue = q;
    }
    w->_block = Block_copy(block);

    BOOL fireNow = NO;
    uint64_t cur = 0;
    pthread_mutex_lock(&_lock);
    cur = _signaledValue;
    if (cur >= value) {
        fireNow = YES;
    } else {
        [_waiters addObject:w];
    }
    pthread_mutex_unlock(&_lock);

    if (fireNow) {
        [self _dispatchWaiter:w value:cur];
    }
    [w release];
}

- (BOOL)waitUntilSignaledValue:(uint64_t)value timeoutMS:(uint64_t)milliseconds {
    if (_vkm) return eden_vkm_shared_event_wait(_vkm, value, milliseconds) ? YES : NO;
    pthread_mutex_lock(&_lock);
    if (_signaledValue >= value) {
        pthread_mutex_unlock(&_lock);
        return YES;
    }
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    uint64_t add_ns = milliseconds * 1000000ULL;
    ts.tv_sec += (time_t)(add_ns / 1000000000ULL);
    ts.tv_nsec += (long)(add_ns % 1000000000ULL);
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }
    while (_signaledValue < value) {
        int rc = pthread_cond_timedwait(&_cond, &_lock, &ts);
        if (rc != 0) break;
    }
    BOOL ok = (_signaledValue >= value);
    pthread_mutex_unlock(&_lock);
    return ok;
}

- (void)dealloc {
    if (_vkm) eden_vkm_event_destroy(_vkm);
    pthread_cond_destroy(&_cond);
    pthread_mutex_destroy(&_lock);
    [_waiters release];
    [_label release];
    [_device release];
    [super dealloc];
}
@end

id<MTLEvent> _EdenMTLCreateEvent(id<MTLDevice> device) {
    EdenMTLEvent *ev = [[EdenMTLEvent alloc] init];
    ev->_device = [device retain];
    if ([device respondsToSelector:@selector(_edenVkmDevice)]) {
        eden_vkm_device_t *vdev = (eden_vkm_device_t *)[(id)device _edenVkmDevice];
        if (vdev) {
            ev->_vkm = eden_vkm_event_create(vdev);
            if (!ev->_vkm) {
                static int logged = 0;
                if (!logged) {
                    logged = 1;
                    fprintf(stderr, "[Metal] eden_vkm_event_create failed\n");
                }
            }
        }
    }
    return ev;
}

id<MTLSharedEvent> _EdenMTLCreateSharedEvent(id<MTLDevice> device) {
    return [[EdenMTLSharedEvent alloc] initWithDevice:device];
}

id<MTLSharedEvent> _EdenMTLCreateSharedEventWithHandle(id<MTLDevice> device,
                                                       MTLSharedEventHandle *handle) {
    if (!device || !handle) return nil;
    uint32_t syncID = [handle _edenSyncID];
    if (syncID == 0) return nil;
    if (![device respondsToSelector:@selector(_edenVkmDevice)]) return nil;
    eden_vkm_device_t *vdev = (eden_vkm_device_t *)[(id)device _edenVkmDevice];
    if (!vdev) return nil;
    eden_vkm_event_t *vkm = eden_vkm_shared_event_import(vdev, syncID);
    if (!vkm) return nil;
    return [[EdenMTLSharedEvent alloc] initWithDevice:device vkmEvent:vkm label:handle.label];
}

/* ------------------------------------------------------------------------- */
/* MTLArgumentDescriptor & Descriptor-backed MTLArgumentEncoder              */
/* ------------------------------------------------------------------------- */

@implementation MTLArgumentDescriptor
@synthesize dataType = _dataType;
@synthesize index = _index;
@synthesize arrayLength = _arrayLength;
@synthesize access = _access;
@synthesize textureType = _textureType;
@synthesize constantBlockAlignment = _constantBlockAlignment;

+ (MTLArgumentDescriptor *)argumentDescriptor {
    return [[[MTLArgumentDescriptor alloc] init] autorelease];
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _dataType = MTLDataTypeNone;
        _index = 0;
        _arrayLength = 0;
        _access = MTLBindingAccessReadOnly;
        _textureType = MTLTextureType2D;
        _constantBlockAlignment = 0;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLArgumentDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.dataType = _dataType;
    c.index = _index;
    c.arrayLength = _arrayLength;
    c.access = _access;
    c.textureType = _textureType;
    c.constantBlockAlignment = _constantBlockAlignment;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLArgumentDescriptor class]]) return NO;
    MTLArgumentDescriptor *o = (MTLArgumentDescriptor *)object;
    return _dataType == o->_dataType &&
           _index == o->_index &&
           _arrayLength == o->_arrayLength &&
           _access == o->_access &&
           _textureType == o->_textureType &&
           _constantBlockAlignment == o->_constantBlockAlignment;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_dataType;
    h = (h * 31u) ^ _index;
    h = (h * 31u) ^ _arrayLength;
    h = (h * 31u) ^ (NSUInteger)_access;
    h = (h * 31u) ^ (NSUInteger)_textureType;
    h = (h * 31u) ^ _constantBlockAlignment;
    return h;
}
@end

@interface EdenMTLDescriptorArgumentEncoder : NSObject <MTLArgumentEncoder> {
@public
    id<MTLDevice> _device;
    NSString *_label;
    NSUInteger _encodedLength;
    NSUInteger _alignment;
    NSMutableDictionary *_slotOffsets;
    id<MTLBuffer> _argBuffer;
    NSUInteger _argOffset;
}
@end

@implementation EdenMTLDescriptorArgumentEncoder
@synthesize label = _label;
@synthesize encodedLength = _encodedLength;
@synthesize alignment = _alignment;

- (id<MTLDevice>)device { return _device; }

- (instancetype)initWithDevice:(id<MTLDevice>)device arguments:(NSArray<MTLArgumentDescriptor *> *)arguments {
    self = [super init];
    if (self) {
        _device = [device retain];
        _alignment = 8;
        _slotOffsets = [[NSMutableDictionary alloc] init];
        NSUInteger cursor = 0;
        for (MTLArgumentDescriptor *arg in arguments) {
            size_t sz = eden_mtl_data_type_size(arg.dataType);
            NSUInteger align = arg.constantBlockAlignment ? arg.constantBlockAlignment : 8;
            if (align < 8) align = 8;
            if (align > _alignment) _alignment = align;
            cursor = (cursor + align - 1) & ~(align - 1);
            NSUInteger count = arg.arrayLength ? arg.arrayLength : 1;
            for (NSUInteger i = 0; i < count; i++) {
                [_slotOffsets setObject:[NSNumber numberWithUnsignedInteger:cursor]
                                 forKey:[NSNumber numberWithUnsignedInteger:(arg.index + i)]];
                cursor += sz;
            }
        }
        _encodedLength = (cursor + _alignment - 1) & ~(_alignment - 1);
        if (_encodedLength == 0) _encodedLength = 8;
    }
    return self;
}

- (void)setArgumentBuffer:(id<MTLBuffer>)argumentBuffer offset:(NSUInteger)offset {
    if (_argBuffer != argumentBuffer) {
        [_argBuffer release];
        _argBuffer = [argumentBuffer retain];
    }
    _argOffset = offset;
}

- (void *)_slotPtrAtIndex:(NSUInteger)index {
    if (!_argBuffer) return NULL;
    void *base = [_argBuffer contents];
    if (!base) return NULL;
    NSNumber *offNum = [_slotOffsets objectForKey:[NSNumber numberWithUnsignedInteger:index]];
    NSUInteger off = offNum ? [offNum unsignedIntegerValue] : (index * 8);
    if (_argOffset + off + 8 > [_argBuffer length]) return NULL;
    return (uint8_t *)base + _argOffset + off;
}

- (void)setBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)offset atIndex:(NSUInteger)index {
    void *slot = [self _slotPtrAtIndex:index];
    if (!slot) return;
    uintptr_t addr = buffer ? ((uintptr_t)[buffer contents] + (uintptr_t)offset) : 0;
    memcpy(slot, &addr, sizeof(addr));
}

- (void)setTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index {
    void *slot = [self _slotPtrAtIndex:index];
    if (!slot) return;
    uintptr_t val = (uintptr_t)texture;
    memcpy(slot, &val, sizeof(val));
}

- (void)setSamplerState:(id<MTLSamplerState>)sampler atIndex:(NSUInteger)index {
    void *slot = [self _slotPtrAtIndex:index];
    if (!slot) return;
    uintptr_t val = (uintptr_t)sampler;
    memcpy(slot, &val, sizeof(val));
}

- (void *)constantDataAtIndex:(NSUInteger)index {
    return [self _slotPtrAtIndex:index];
}

- (void)dealloc {
    [_argBuffer release];
    [_slotOffsets release];
    [_label release];
    [_device release];
    [super dealloc];
}
@end

id<MTLArgumentEncoder> _EdenMTLCreateArgumentEncoderWithArguments(
    id<MTLDevice> device,
    NSArray<MTLArgumentDescriptor *> *arguments) {
    if (!arguments || [arguments count] == 0) return nil;
    return [[EdenMTLDescriptorArgumentEncoder alloc] initWithDevice:device arguments:arguments];
}

/* ------------------------------------------------------------------------- */
/* Counters & MTLCounterSampleBufferDescriptor                               */
/* ------------------------------------------------------------------------- */

@interface EdenMTLCounter : NSObject <MTLCounter> {
@public
    NSString *_name;
}
@end

@implementation EdenMTLCounter
@synthesize name = _name;
- (void)dealloc {
    [_name release];
    [super dealloc];
}
@end

@interface EdenMTLCounterSet : NSObject <MTLCounterSet> {
@public
    NSString *_name;
    NSArray<id<MTLCounter>> *_counters;
}
@end

@implementation EdenMTLCounterSet
@synthesize name = _name;
@synthesize counters = _counters;
- (void)dealloc {
    [_name release];
    [_counters release];
    [super dealloc];
}
@end

id<MTLCounterSet> _EdenMTLCreateTimestampCounterSet(void) {
    EdenMTLCounter *c = [[EdenMTLCounter alloc] init];
    c->_name = [MTLCommonCounterTimestamp copy];
    EdenMTLCounterSet *cs = [[EdenMTLCounterSet alloc] init];
    cs->_name = [MTLCommonCounterSetTimestamp copy];
    cs->_counters = [[NSArray alloc] initWithObjects:c, nil];
    [c release];
    return cs;
}

@implementation MTLCounterSampleBufferDescriptor
@synthesize counterSet = _counterSet;
@synthesize label = _label;
@synthesize storageMode = _storageMode;
@synthesize sampleCount = _sampleCount;

- (instancetype)init {
    self = [super init];
    if (self) {
        _counterSet = nil;
        _label = nil;
        _storageMode = MTLStorageModeShared;
        _sampleCount = 0;
    }
    return self;
}

- (void)dealloc {
    [_counterSet release];
    [_label release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLCounterSampleBufferDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.counterSet = _counterSet;
    c.label = _label;
    c.storageMode = _storageMode;
    c.sampleCount = _sampleCount;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLCounterSampleBufferDescriptor class]]) return NO;
    MTLCounterSampleBufferDescriptor *o = (MTLCounterSampleBufferDescriptor *)object;
    return _storageMode == o->_storageMode &&
           _sampleCount == o->_sampleCount &&
           eden_obj_equal(_counterSet, o->_counterSet) &&
           eden_obj_equal(_label, o->_label);
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_storageMode;
    h = (h * 31u) ^ _sampleCount;
    h = (h * 31u) ^ [_counterSet hash];
    h = (h * 31u) ^ [_label hash];
    return h;
}
@end

@interface EdenMTLCounterSampleBuffer : NSObject <MTLCounterSampleBuffer> {
@public
    id<MTLDevice> _device;
    NSString *_label;
    NSUInteger _sampleCount;
    uint64_t *_samples;
}
@end

@implementation EdenMTLCounterSampleBuffer
@synthesize device = _device;
@synthesize label = _label;
@synthesize sampleCount = _sampleCount;

- (NSData *)resolveCounterRange:(NSRange)range {
    if (range.location + range.length > _sampleCount || !_samples) return nil;
    return [NSData dataWithBytes:(_samples + range.location)
                          length:(range.length * sizeof(uint64_t))];
}

- (void)dealloc {
    free(_samples);
    [_label release];
    [_device release];
    [super dealloc];
}
@end

id<MTLCounterSampleBuffer> _EdenMTLCreateCounterSampleBuffer(
    id<MTLDevice> device,
    MTLCounterSampleBufferDescriptor *descriptor,
    NSError **error) {
    if (!descriptor || descriptor.sampleCount == 0) {
        if (error) {
            NSDictionary *info = [NSDictionary dictionaryWithObject:@"Invalid counter sample buffer descriptor"
                                                             forKey:NSLocalizedDescriptionKey];
            *error = [NSError errorWithDomain:MTLCounterErrorDomain
                                         code:MTLCounterSampleBufferErrorInvalid
                                     userInfo:info];
        }
        return nil;
    }
    uint64_t *samples = (uint64_t *)calloc(descriptor.sampleCount, sizeof(uint64_t));
    if (!samples) {
        if (error) {
            NSDictionary *info = [NSDictionary dictionaryWithObject:@"Out of memory"
                                                             forKey:NSLocalizedDescriptionKey];
            *error = [NSError errorWithDomain:MTLCounterErrorDomain
                                         code:MTLCounterSampleBufferErrorOutOfMemory
                                     userInfo:info];
        }
        return nil;
    }
    uint64_t now = eden_now_ns();
    for (NSUInteger i = 0; i < descriptor.sampleCount; i++) {
        samples[i] = now;
    }
    EdenMTLCounterSampleBuffer *buf = [[EdenMTLCounterSampleBuffer alloc] init];
    buf->_device = [device retain];
    buf->_label = [descriptor.label copy];
    buf->_sampleCount = descriptor.sampleCount;
    buf->_samples = samples;
    return buf;
}

/* ------------------------------------------------------------------------- */
/* MTLBlitPassDescriptor                                                     */
/* ------------------------------------------------------------------------- */

#define EDEN_PASS_MAX_SAMPLE_BUFFERS 4

@implementation MTLBlitPassSampleBufferAttachmentDescriptor
@synthesize sampleBuffer = _sampleBuffer;
@synthesize startOfEncoderSampleIndex = _startOfEncoderSampleIndex;
@synthesize endOfEncoderSampleIndex = _endOfEncoderSampleIndex;

- (instancetype)init {
    self = [super init];
    if (self) {
        _sampleBuffer = nil;
        _startOfEncoderSampleIndex = MTLCounterDontSample;
        _endOfEncoderSampleIndex = MTLCounterDontSample;
    }
    return self;
}

- (void)dealloc {
    [_sampleBuffer release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLBlitPassSampleBufferAttachmentDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.sampleBuffer = _sampleBuffer;
    c.startOfEncoderSampleIndex = _startOfEncoderSampleIndex;
    c.endOfEncoderSampleIndex = _endOfEncoderSampleIndex;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLBlitPassSampleBufferAttachmentDescriptor class]]) return NO;
    MTLBlitPassSampleBufferAttachmentDescriptor *o = (MTLBlitPassSampleBufferAttachmentDescriptor *)object;
    return _startOfEncoderSampleIndex == o->_startOfEncoderSampleIndex &&
           _endOfEncoderSampleIndex == o->_endOfEncoderSampleIndex &&
           eden_obj_equal(_sampleBuffer, o->_sampleBuffer);
}

- (NSUInteger)hash {
    NSUInteger h = [_sampleBuffer hash];
    h = (h * 31u) ^ _startOfEncoderSampleIndex;
    h = (h * 31u) ^ _endOfEncoderSampleIndex;
    return h;
}
@end

@implementation MTLBlitPassSampleBufferAttachmentDescriptorArray {
    MTLBlitPassSampleBufferAttachmentDescriptor *_items[EDEN_PASS_MAX_SAMPLE_BUFFERS];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
            _items[i] = [[MTLBlitPassSampleBufferAttachmentDescriptor alloc] init];
        }
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) [_items[i] release];
    [super dealloc];
}
- (MTLBlitPassSampleBufferAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)index {
    return (index < EDEN_PASS_MAX_SAMPLE_BUFFERS) ? _items[index] : nil;
}
- (void)setObject:(MTLBlitPassSampleBufferAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)index {
    if (index >= EDEN_PASS_MAX_SAMPLE_BUFFERS) return;
    [_items[index] release];
    _items[index] = att ? [att copy] : [[MTLBlitPassSampleBufferAttachmentDescriptor alloc] init];
}
@end

@implementation MTLBlitPassDescriptor {
    MTLBlitPassSampleBufferAttachmentDescriptorArray *_sampleBufferAttachments;
}
@synthesize sampleBufferAttachments = _sampleBufferAttachments;

+ (MTLBlitPassDescriptor *)blitPassDescriptor {
    return [[[MTLBlitPassDescriptor alloc] init] autorelease];
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _sampleBufferAttachments = [[MTLBlitPassSampleBufferAttachmentDescriptorArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_sampleBufferAttachments release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLBlitPassDescriptor *c = [[[self class] allocWithZone:zone] init];
    for (NSUInteger i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
        c.sampleBufferAttachments[i] = _sampleBufferAttachments[i];
    }
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLBlitPassDescriptor class]]) return NO;
    MTLBlitPassDescriptor *o = (MTLBlitPassDescriptor *)object;
    for (NSUInteger i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
        if (![_sampleBufferAttachments[i] isEqual:o->_sampleBufferAttachments[i]]) return NO;
    }
    return YES;
}

- (NSUInteger)hash {
    NSUInteger h = 1;
    for (NSUInteger i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
        h = (h * 31u) ^ [_sampleBufferAttachments[i] hash];
    }
    return h;
}
@end

/* ------------------------------------------------------------------------- */
/* MTLComputePassDescriptor                                                  */
/* ------------------------------------------------------------------------- */

@implementation MTLComputePassSampleBufferAttachmentDescriptor
@synthesize sampleBuffer = _sampleBuffer;
@synthesize startOfEncoderSampleIndex = _startOfEncoderSampleIndex;
@synthesize endOfEncoderSampleIndex = _endOfEncoderSampleIndex;

- (instancetype)init {
    self = [super init];
    if (self) {
        _sampleBuffer = nil;
        _startOfEncoderSampleIndex = MTLCounterDontSample;
        _endOfEncoderSampleIndex = MTLCounterDontSample;
    }
    return self;
}

- (void)dealloc {
    [_sampleBuffer release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLComputePassSampleBufferAttachmentDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.sampleBuffer = _sampleBuffer;
    c.startOfEncoderSampleIndex = _startOfEncoderSampleIndex;
    c.endOfEncoderSampleIndex = _endOfEncoderSampleIndex;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLComputePassSampleBufferAttachmentDescriptor class]]) return NO;
    MTLComputePassSampleBufferAttachmentDescriptor *o = (MTLComputePassSampleBufferAttachmentDescriptor *)object;
    return _startOfEncoderSampleIndex == o->_startOfEncoderSampleIndex &&
           _endOfEncoderSampleIndex == o->_endOfEncoderSampleIndex &&
           eden_obj_equal(_sampleBuffer, o->_sampleBuffer);
}

- (NSUInteger)hash {
    NSUInteger h = [_sampleBuffer hash];
    h = (h * 31u) ^ _startOfEncoderSampleIndex;
    h = (h * 31u) ^ _endOfEncoderSampleIndex;
    return h;
}
@end

@implementation MTLComputePassSampleBufferAttachmentDescriptorArray {
    MTLComputePassSampleBufferAttachmentDescriptor *_items[EDEN_PASS_MAX_SAMPLE_BUFFERS];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
            _items[i] = [[MTLComputePassSampleBufferAttachmentDescriptor alloc] init];
        }
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) [_items[i] release];
    [super dealloc];
}
- (MTLComputePassSampleBufferAttachmentDescriptor *)objectAtIndexedSubscript:(NSUInteger)index {
    return (index < EDEN_PASS_MAX_SAMPLE_BUFFERS) ? _items[index] : nil;
}
- (void)setObject:(MTLComputePassSampleBufferAttachmentDescriptor *)att atIndexedSubscript:(NSUInteger)index {
    if (index >= EDEN_PASS_MAX_SAMPLE_BUFFERS) return;
    [_items[index] release];
    _items[index] = att ? [att copy] : [[MTLComputePassSampleBufferAttachmentDescriptor alloc] init];
}
@end

@implementation MTLComputePassDescriptor {
    MTLDispatchType _dispatchType;
    MTLComputePassSampleBufferAttachmentDescriptorArray *_sampleBufferAttachments;
}
@synthesize dispatchType = _dispatchType;
@synthesize sampleBufferAttachments = _sampleBufferAttachments;

+ (MTLComputePassDescriptor *)computePassDescriptor {
    return [[[MTLComputePassDescriptor alloc] init] autorelease];
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _dispatchType = MTLDispatchTypeSerial;
        _sampleBufferAttachments = [[MTLComputePassSampleBufferAttachmentDescriptorArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_sampleBufferAttachments release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    MTLComputePassDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.dispatchType = _dispatchType;
    for (NSUInteger i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
        c.sampleBufferAttachments[i] = _sampleBufferAttachments[i];
    }
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLComputePassDescriptor class]]) return NO;
    MTLComputePassDescriptor *o = (MTLComputePassDescriptor *)object;
    if (_dispatchType != o->_dispatchType) return NO;
    for (NSUInteger i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
        if (![_sampleBufferAttachments[i] isEqual:o->_sampleBufferAttachments[i]]) return NO;
    }
    return YES;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_dispatchType;
    for (NSUInteger i = 0; i < EDEN_PASS_MAX_SAMPLE_BUFFERS; i++) {
        h = (h * 31u) ^ [_sampleBufferAttachments[i] hash];
    }
    return h;
}
@end

/* ------------------------------------------------------------------------- */
/* MTLComputePipelineDescriptor                                              */
/* ------------------------------------------------------------------------- */

@implementation MTLPipelineBufferDescriptor
@synthesize mutability = _mutability;

- (instancetype)init {
    self = [super init];
    if (self) {
        _mutability = MTLMutabilityDefault;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLPipelineBufferDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.mutability = _mutability;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLPipelineBufferDescriptor class]]) return NO;
    return _mutability == ((MTLPipelineBufferDescriptor *)object)->_mutability;
}

- (NSUInteger)hash {
    return (NSUInteger)_mutability;
}
@end

@implementation MTLPipelineBufferDescriptorArray {
    MTLPipelineBufferDescriptor *_items[31];
}
- (instancetype)init {
    self = [super init];
    if (self) {
        for (int i = 0; i < 31; i++) _items[i] = [[MTLPipelineBufferDescriptor alloc] init];
    }
    return self;
}
- (void)dealloc {
    for (int i = 0; i < 31; i++) [_items[i] release];
    [super dealloc];
}
- (MTLPipelineBufferDescriptor *)objectAtIndexedSubscript:(NSUInteger)index {
    return (index < 31) ? _items[index] : nil;
}
- (void)setObject:(MTLPipelineBufferDescriptor *)buf atIndexedSubscript:(NSUInteger)index {
    if (index >= 31) return;
    [_items[index] release];
    _items[index] = buf ? [buf copy] : [[MTLPipelineBufferDescriptor alloc] init];
}
@end

@implementation MTLComputePipelineReflection
- (NSArray *)bindings { return [NSArray array]; }
- (NSArray *)arguments { return [NSArray array]; }
@end

@implementation MTLComputePipelineDescriptor {
    MTLPipelineBufferDescriptorArray *_buffers;
}
@synthesize label = _label;
@synthesize computeFunction = _computeFunction;
@synthesize threadGroupSizeIsMultipleOfThreadExecutionWidth = _threadGroupSizeIsMultipleOfThreadExecutionWidth;
@synthesize maxTotalThreadsPerThreadgroup = _maxTotalThreadsPerThreadgroup;
@synthesize buffers = _buffers;
@synthesize supportIndirectCommandBuffers = _supportIndirectCommandBuffers;
@synthesize insertLibraries = _insertLibraries;
@synthesize preloadedLibraries = _preloadedLibraries;
@synthesize binaryArchives = _binaryArchives;
@synthesize supportAddingBinaryFunctions = _supportAddingBinaryFunctions;
@synthesize maxCallStackDepth = _maxCallStackDepth;

- (instancetype)init {
    self = [super init];
    if (self) {
        _buffers = [[MTLPipelineBufferDescriptorArray alloc] init];
        _preloadedLibraries = [[NSArray alloc] init];
        _maxCallStackDepth = 1;
    }
    return self;
}

- (void)dealloc {
    [_label release];
    [_computeFunction release];
    [_buffers release];
    [_insertLibraries release];
    [_preloadedLibraries release];
    [_binaryArchives release];
    [super dealloc];
}

- (void)reset {
    self.label = nil;
    self.computeFunction = nil;
    _supportIndirectCommandBuffers = NO;
    self.insertLibraries = nil;
    self.preloadedLibraries = [NSArray array];
    self.binaryArchives = nil;
    _supportAddingBinaryFunctions = NO;
    _maxCallStackDepth = 1;
    for (NSUInteger i = 0; i < 31; i++) {
        _buffers[i].mutability = MTLMutabilityDefault;
    }
}

- (id)copyWithZone:(NSZone *)zone {
    MTLComputePipelineDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.label = _label;
    c.computeFunction = _computeFunction;
    c.threadGroupSizeIsMultipleOfThreadExecutionWidth = _threadGroupSizeIsMultipleOfThreadExecutionWidth;
    c.maxTotalThreadsPerThreadgroup = _maxTotalThreadsPerThreadgroup;
    c.supportIndirectCommandBuffers = _supportIndirectCommandBuffers;
    c.insertLibraries = _insertLibraries;
    c.preloadedLibraries = _preloadedLibraries;
    c.binaryArchives = _binaryArchives;
    c.supportAddingBinaryFunctions = _supportAddingBinaryFunctions;
    c.maxCallStackDepth = _maxCallStackDepth;
    for (NSUInteger i = 0; i < 31; i++) {
        c.buffers[i] = _buffers[i];
    }
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLComputePipelineDescriptor class]]) return NO;
    MTLComputePipelineDescriptor *o = (MTLComputePipelineDescriptor *)object;
    if (_threadGroupSizeIsMultipleOfThreadExecutionWidth != o->_threadGroupSizeIsMultipleOfThreadExecutionWidth ||
        _maxTotalThreadsPerThreadgroup != o->_maxTotalThreadsPerThreadgroup ||
        _supportIndirectCommandBuffers != o->_supportIndirectCommandBuffers ||
        _supportAddingBinaryFunctions != o->_supportAddingBinaryFunctions ||
        _maxCallStackDepth != o->_maxCallStackDepth ||
        !eden_obj_equal(_label, o->_label) ||
        !eden_obj_equal(_computeFunction, o->_computeFunction) ||
        !eden_obj_equal(_insertLibraries, o->_insertLibraries) ||
        !eden_obj_equal(_preloadedLibraries, o->_preloadedLibraries) ||
        !eden_obj_equal(_binaryArchives, o->_binaryArchives)) {
        return NO;
    }
    for (NSUInteger i = 0; i < 31; i++) {
        if (![_buffers[i] isEqual:o->_buffers[i]]) return NO;
    }
    return YES;
}

- (NSUInteger)hash {
    NSUInteger h = [_label hash];
    h = (h * 31u) ^ [_computeFunction hash];
    h = (h * 31u) ^ (NSUInteger)_threadGroupSizeIsMultipleOfThreadExecutionWidth;
    h = (h * 31u) ^ _maxTotalThreadsPerThreadgroup;
    h = (h * 31u) ^ (NSUInteger)_supportIndirectCommandBuffers;
    h = (h * 31u) ^ _maxCallStackDepth;
    return h;
}
@end

/* ------------------------------------------------------------------------- */
/* MTLIndirectCommandBufferDescriptor & Backing Object                       */
/* ------------------------------------------------------------------------- */

@implementation MTLIndirectCommandBufferDescriptor
@synthesize commandTypes = _commandTypes;
@synthesize inheritPipelineState = _inheritPipelineState;
@synthesize inheritBuffers = _inheritBuffers;
@synthesize maxVertexBufferBindCount = _maxVertexBufferBindCount;
@synthesize maxFragmentBufferBindCount = _maxFragmentBufferBindCount;
@synthesize maxKernelBufferBindCount = _maxKernelBufferBindCount;
@synthesize maxKernelThreadgroupMemoryBindCount = _maxKernelThreadgroupMemoryBindCount;
@synthesize maxObjectBufferBindCount = _maxObjectBufferBindCount;
@synthesize maxMeshBufferBindCount = _maxMeshBufferBindCount;
@synthesize maxObjectThreadgroupMemoryBindCount = _maxObjectThreadgroupMemoryBindCount;
@synthesize supportRayTracing = _supportRayTracing;
@synthesize supportDynamicAttributeStride = _supportDynamicAttributeStride;

- (instancetype)init {
    self = [super init];
    if (self) {
        _commandTypes = 0;
        _inheritPipelineState = NO;
        _inheritBuffers = NO;
        _maxVertexBufferBindCount = 0;
        _maxFragmentBufferBindCount = 0;
        _maxKernelBufferBindCount = 0;
        _maxKernelThreadgroupMemoryBindCount = 0;
        _maxObjectBufferBindCount = 0;
        _maxMeshBufferBindCount = 0;
        _maxObjectThreadgroupMemoryBindCount = 0;
        _supportRayTracing = NO;
        _supportDynamicAttributeStride = NO;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    MTLIndirectCommandBufferDescriptor *c = [[[self class] allocWithZone:zone] init];
    c.commandTypes = _commandTypes;
    c.inheritPipelineState = _inheritPipelineState;
    c.inheritBuffers = _inheritBuffers;
    c.maxVertexBufferBindCount = _maxVertexBufferBindCount;
    c.maxFragmentBufferBindCount = _maxFragmentBufferBindCount;
    c.maxKernelBufferBindCount = _maxKernelBufferBindCount;
    c.maxKernelThreadgroupMemoryBindCount = _maxKernelThreadgroupMemoryBindCount;
    c.maxObjectBufferBindCount = _maxObjectBufferBindCount;
    c.maxMeshBufferBindCount = _maxMeshBufferBindCount;
    c.maxObjectThreadgroupMemoryBindCount = _maxObjectThreadgroupMemoryBindCount;
    c.supportRayTracing = _supportRayTracing;
    c.supportDynamicAttributeStride = _supportDynamicAttributeStride;
    return c;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[MTLIndirectCommandBufferDescriptor class]]) return NO;
    MTLIndirectCommandBufferDescriptor *o = (MTLIndirectCommandBufferDescriptor *)object;
    return _commandTypes == o->_commandTypes &&
           _inheritPipelineState == o->_inheritPipelineState &&
           _inheritBuffers == o->_inheritBuffers &&
           _maxVertexBufferBindCount == o->_maxVertexBufferBindCount &&
           _maxFragmentBufferBindCount == o->_maxFragmentBufferBindCount &&
           _maxKernelBufferBindCount == o->_maxKernelBufferBindCount &&
           _maxKernelThreadgroupMemoryBindCount == o->_maxKernelThreadgroupMemoryBindCount &&
           _maxObjectBufferBindCount == o->_maxObjectBufferBindCount &&
           _maxMeshBufferBindCount == o->_maxMeshBufferBindCount &&
           _maxObjectThreadgroupMemoryBindCount == o->_maxObjectThreadgroupMemoryBindCount &&
           _supportRayTracing == o->_supportRayTracing &&
           _supportDynamicAttributeStride == o->_supportDynamicAttributeStride;
}

- (NSUInteger)hash {
    NSUInteger h = (NSUInteger)_commandTypes;
    h = (h * 31u) ^ (NSUInteger)_inheritPipelineState;
    h = (h * 31u) ^ (NSUInteger)_inheritBuffers;
    h = (h * 31u) ^ _maxVertexBufferBindCount;
    h = (h * 31u) ^ _maxFragmentBufferBindCount;
    h = (h * 31u) ^ _maxKernelBufferBindCount;
    return h;
}
@end

@interface EdenMTLIndirectCommand : NSObject <MTLIndirectRenderCommand, MTLIndirectComputeCommand>
@end

@implementation EdenMTLIndirectCommand
- (void)reset {}
@end

@interface EdenMTLIndirectCommandBuffer : NSObject <MTLIndirectCommandBuffer> {
@public
    id<MTLDevice> _device;
    NSString *_label;
    MTLStorageMode _storageMode;
    MTLCPUCacheMode _cpuCacheMode;
    NSUInteger _size;
}
@end

@implementation EdenMTLIndirectCommandBuffer
@synthesize device = _device;
@synthesize label = _label;
@synthesize storageMode = _storageMode;
@synthesize cpuCacheMode = _cpuCacheMode;
@synthesize size = _size;

- (NSUInteger)allocatedSize { return _size * 64; }
- (void)resetWithRange:(NSRange)range { (void)range; }

- (id<MTLIndirectRenderCommand>)indirectRenderCommandAtIndex:(NSUInteger)commandIndex {
    if (commandIndex >= _size) return nil;
    return [[[EdenMTLIndirectCommand alloc] init] autorelease];
}

- (id<MTLIndirectComputeCommand>)indirectComputeCommandAtIndex:(NSUInteger)commandIndex {
    if (commandIndex >= _size) return nil;
    return [[[EdenMTLIndirectCommand alloc] init] autorelease];
}

- (void)dealloc {
    [_label release];
    [_device release];
    [super dealloc];
}
@end

id<MTLIndirectCommandBuffer> _EdenMTLCreateIndirectCommandBuffer(
    id<MTLDevice> device,
    MTLIndirectCommandBufferDescriptor *descriptor,
    NSUInteger maxCount,
    MTLResourceOptions options) {
    if (!descriptor || maxCount == 0) return nil;
    EdenMTLIndirectCommandBuffer *icb = [[EdenMTLIndirectCommandBuffer alloc] init];
    icb->_device = [device retain];
    icb->_size = maxCount;
    icb->_storageMode = (MTLStorageMode)((options >> 4) & 0xF);
    icb->_cpuCacheMode = (MTLCPUCacheMode)(options & 0xF);
    return icb;
}

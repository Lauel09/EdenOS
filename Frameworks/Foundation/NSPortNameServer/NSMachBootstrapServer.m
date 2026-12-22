/* SPDX-License-Identifier: MPL-2.0
 * NSMachBootstrapServer.m -- Mach bootstrap port name server backed by
 * bootstrap_look_up / bootstrap_check_in / bootstrap_register + NSMachPort.
 */
#import <Foundation/NSPortNameServer.h>
#import <Foundation/NSPort.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>

@implementation NSMachBootstrapServer

static NSMachBootstrapServer *s_sharedBootstrapServer = nil;
static NSMutableDictionary *s_localBootstrapRegistry = nil;

+ (id)sharedInstance
{
    @synchronized(self) {
        if (s_sharedBootstrapServer == nil) {
            s_sharedBootstrapServer = [[self alloc] init];
        }
    }
    return s_sharedBootstrapServer;
}

+ (NSMutableDictionary *)_localRegistry
{
    @synchronized(self) {
        if (s_localBootstrapRegistry == nil) {
            s_localBootstrapRegistry = [[NSMutableDictionary alloc] init];
        }
    }
    return s_localBootstrapRegistry;
}

- (NSPort *)portForName:(NSString *)name
{
    return [self portForName:name host:nil];
}

- (NSPort *)portForName:(NSString *)name host:(NSString *)host
{
    if (name == nil || [name length] == 0) {
        return nil;
    }
    if (host != nil && [host length] > 0 && ![host isEqualToString:@"*"]) {
        /* Mach bootstrap server is local-host only. */
        return nil;
    }
    const char *cname = [name UTF8String];
    if (cname == NULL) {
        return nil;
    }

    if (bootstrap_port != MACH_PORT_NULL) {
        mach_port_t servicePort = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_look_up(bootstrap_port, cname, &servicePort);
        if (kr == KERN_SUCCESS && servicePort != MACH_PORT_NULL) {
            return [NSMachPort portWithMachPort:servicePort options:NSMachPortDeallocateSendRight];
        }
    }

    NSPort *local = nil;
    @synchronized([NSMachBootstrapServer class]) {
        local = [[[[NSMachBootstrapServer _localRegistry] objectForKey:name] retain] autorelease];
    }
    return local;
}

- (BOOL)registerPort:(NSPort *)port name:(NSString *)name
{
    if (port == nil || name == nil || [name length] == 0) {
        return NO;
    }
    if (![port isKindOfClass:[NSMachPort class]]) {
        return NO;
    }
    if (![port isValid]) {
        return NO;
    }
    const char *cname = [name UTF8String];
    if (cname == NULL) {
        return NO;
    }

    mach_port_t mp = [(NSMachPort *)port machPort];
    if (mp == MACH_PORT_NULL) {
        return NO;
    }

    if (bootstrap_port != MACH_PORT_NULL) {
        kern_return_t kr = bootstrap_register(bootstrap_port, (char *)cname, mp);
        if (kr != KERN_SUCCESS) {
            return NO;
        }
        @synchronized([NSMachBootstrapServer class]) {
            [[NSMachBootstrapServer _localRegistry] setObject:port forKey:name];
        }
        return YES;
    }

    @synchronized([NSMachBootstrapServer class]) {
        NSMutableDictionary *reg = [NSMachBootstrapServer _localRegistry];
        NSPort *existing = [reg objectForKey:name];
        if (existing != nil && [existing isValid] && existing != port) {
            return NO;
        }
        [reg setObject:port forKey:name];
    }
    return YES;
}

- (NSPort *)servicePortWithName:(NSString *)name
{
    if (name == nil || [name length] == 0) {
        return nil;
    }
    const char *cname = [name UTF8String];
    if (cname == NULL) {
        return nil;
    }

    if (bootstrap_port != MACH_PORT_NULL) {
        mach_port_t servicePort = MACH_PORT_NULL;
        kern_return_t kr = bootstrap_check_in(bootstrap_port, cname, &servicePort);
        if (kr == KERN_SUCCESS && servicePort != MACH_PORT_NULL) {
            return [NSMachPort portWithMachPort:servicePort options:NSMachPortDeallocateReceiveRight];
        }
    }
    return nil;
}

- (BOOL)removePortForName:(NSString *)name
{
    if (name == nil || [name length] == 0) {
        return NO;
    }
    @synchronized([NSMachBootstrapServer class]) {
        NSMutableDictionary *reg = [NSMachBootstrapServer _localRegistry];
        BOOL existed = ([reg objectForKey:name] != nil);
        [reg removeObjectForKey:name];
        return existed;
    }
}

@end

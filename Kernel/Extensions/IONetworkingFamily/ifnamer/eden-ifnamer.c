/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * eden-ifnamer: assign BSD names to Ethernet interfaces and attach them
 * to the BSD stack. ravynOS has no configd InterfaceNamer yet; this daemon
 * performs only the naming step, through the IONetworkStack user client
 * protocol declared in IOKit/network/IONetworkStack.h.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/network/IONetworkStack.h>
#include <mach/mach.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

static int has_unit(io_service_t svc)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(svc, CFSTR("IOInterfaceUnit"),
        kCFAllocatorDefault, 0);
    if (!v)
        return 0;
    CFRelease(v);
    return 1;
}

static int interfaces_waiting(void)
{
    io_iterator_t iter = 0;
    io_service_t svc;
    int waiting = 0;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
            IOServiceMatching("IONetworkInterface"), &iter) != KERN_SUCCESS)
        return 0;
    while ((svc = IOIteratorNext(iter)) != 0) {
        if (!has_unit(svc))
            waiting++;
        IOObjectRelease(svc);
    }
    IOObjectRelease(iter);
    return waiting;
}

static io_connect_t open_stack(void)
{
    io_connect_t conn = MACH_PORT_NULL;
    io_iterator_t iter = 0;
    io_service_t stack;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
            IOServiceMatching("IONetworkStack"), &iter) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    stack = IOIteratorNext(iter);
    IOObjectRelease(iter);
    if (!stack)
        return MACH_PORT_NULL;
    if (IOServiceOpen(stack, mach_task_self(), 0, &conn) != KERN_SUCCESS)
        conn = MACH_PORT_NULL;
    IOObjectRelease(stack);
    return conn;
}

static kern_return_t register_all(io_connect_t conn)
{
    CFMutableDictionaryRef dict;
    CFNumberRef cmd;
    int val = kIONetworkStackRegisterInterfaceAll;
    kern_return_t kr;

    dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict)
        return KERN_FAILURE;
    cmd = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &val);
    if (cmd) {
        CFDictionarySetValue(dict, CFSTR(kIONetworkStackUserCommandKey), cmd);
        CFRelease(cmd);
    }
    kr = IOConnectSetCFProperties(conn, dict);
    CFRelease(dict);
    return kr;
}

int main(void)
{
    io_connect_t conn = MACH_PORT_NULL;
    int last_waiting = -1;
    int open_fail = 0;
    int attempts = 0;

    signal(SIGPIPE, SIG_IGN);
    for (;;) {
        int waiting;

        if (conn == MACH_PORT_NULL) {
            conn = open_stack();
            if (conn == MACH_PORT_NULL) {
                if (open_fail++ % 15 == 0)
                    fprintf(stderr, "eden-ifnamer: no IONetworkStack user client (attempt %d)\n",
                            open_fail);
                sleep(2);
                continue;
            }
            open_fail = 0;
            fprintf(stderr, "eden-ifnamer: IONetworkStack opened\n");
        }
        waiting = interfaces_waiting();
        if (waiting != last_waiting) {
            fprintf(stderr, "eden-ifnamer: %d interface(s) waiting for a name\n",
                    waiting);
            last_waiting = waiting;
        }
        if (waiting > 0) {
            kern_return_t kr = register_all(conn);

            attempts++;
            if (kr != KERN_SUCCESS || attempts <= 3 || attempts % 30 == 0)
                fprintf(stderr, "eden-ifnamer: register all #%d -> 0x%x\n",
                        attempts, kr);
            if (kr != KERN_SUCCESS) {
                IOServiceClose(conn);
                conn = MACH_PORT_NULL;
            }
            sleep(2);
            continue;
        }
        attempts = 0;
        sleep(5);
    }
}

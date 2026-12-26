/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * objc_protoref_dataconst_test.m — OBJC-PROTOREF-DATACONST unit test
 * Found by ticket APP-COTEDITOR-2.
 *
 * Verifies that libobjc4's _read_images safely remaps __objc_protorefs entries
 * placed in read-only __DATA_CONST (SG_READ_ONLY) by modern toolchains
 * (ld-prime / macOS 12+), canonicalizes duplicate protocols across images, and
 * restores __DATA_CONST to PROT_READ immediately after fixup.
 *
 * Built twice from this single source:
 *   1. Helper dylib (-DHELPER_DYLIB -dynamiclib): registers canonical protocols
 *      EdenProtoDataConstA and EdenProtoDataConstB first.
 *   2. Main executable (linked against helper dylib): references the same
 *      protocols from __DATA_CONST,__objc_protorefs so remapProtocolRef MUST
 *      rewrite its slots in __DATA_CONST during _objc_init -> _read_images.
 */

#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <mach/mach.h>
#import <mach/mach_vm.h>
#import <mach-o/getsect.h>
#import <mach-o/ldsyms.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

@protocol EdenProtoDataConstA <NSObject>
- (int)edenProtoAValue;
@end

@protocol EdenProtoDataConstB <NSObject>
- (int)edenProtoBValue;
@end

#ifdef HELPER_DYLIB

__attribute__((visibility("default"))) Protocol *eden_helper_proto_a(void) {
    return @protocol(EdenProtoDataConstA);
}

__attribute__((visibility("default"))) Protocol *eden_helper_proto_b(void) {
    return @protocol(EdenProtoDataConstB);
}

#else /* Main executable */

@protocol EdenProtoDataConstLocal <NSObject>
- (void)edenProtoLocalPing;
@end

extern Protocol *eden_helper_proto_a(void);
extern Protocol *eden_helper_proto_b(void);

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static sigjmp_buf g_fault_jmp;
static volatile sig_atomic_t g_fault_sig = 0;

static void fault_handler(int sig) {
    g_fault_sig = sig;
    siglongjmp(g_fault_jmp, 1);
}

/*
 * Verify that an unguarded write to __DATA_CONST,__objc_protorefs (what the
 * old remapProtocolRef did without ScopedWritableObjcSection) faults with
 * SIGBUS or SIGSEGV, without crashing the process or triggering ReportCrash.
 */
static int verify_unguarded_write_faults(void *volatile *slot) {
    struct sigaction sa, old_bus, old_segv;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = fault_handler;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGBUS, &sa, &old_bus) != 0)
        return 0;
    if (sigaction(SIGSEGV, &sa, &old_segv) != 0) {
        sigaction(SIGBUS, &old_bus, NULL);
        return 0;
    }

    g_fault_sig = 0;
    if (sigsetjmp(g_fault_jmp, 1) == 0) {
        *slot = *slot;
    }

    sigaction(SIGBUS, &old_bus, NULL);
    sigaction(SIGSEGV, &old_segv, NULL);
    return (g_fault_sig == SIGBUS || g_fault_sig == SIGSEGV);
}

int main(void) {
    @autoreleasepool {
        /* 1. Confirm __objc_protorefs is actually in __DATA_CONST. */
        unsigned long protorefs_size = 0;
        uint8_t *protorefs = getsectiondata(&_mh_execute_header, "__DATA_CONST", "__objc_protorefs",
                                            &protorefs_size);
        check("protorefs_in_data_const", protorefs != NULL && protorefs_size >= 3 * sizeof(void *));

        /* 2. Confirm duplicate protocols from helper dylib were canonicalized. */
        Protocol *main_a = @protocol(EdenProtoDataConstA);
        Protocol *main_b = @protocol(EdenProtoDataConstB);
        Protocol *main_local = @protocol(EdenProtoDataConstLocal);
        Protocol *helper_a = eden_helper_proto_a();
        Protocol *helper_b = eden_helper_proto_b();

        Protocol *rt_a = objc_getProtocol("EdenProtoDataConstA");
        Protocol *rt_b = objc_getProtocol("EdenProtoDataConstB");
        Protocol *rt_local = objc_getProtocol("EdenProtoDataConstLocal");

        check("proto_a_remapped_to_helper", main_a != NULL && main_a == helper_a && main_a == rt_a);
        check("proto_b_remapped_to_helper", main_b != NULL && main_b == helper_b && main_b == rt_b);
        check("proto_local_resolved", main_local != NULL && main_local == rt_local);

        /* 3. Confirm protocol metadata and equality APIs work on remapped refs. */
        check("proto_a_equal_and_named",
              protocol_isEqual(main_a, helper_a) &&
                  strcmp(protocol_getName(main_a), "EdenProtoDataConstA") == 0);
        check("proto_b_equal_and_named",
              protocol_isEqual(main_b, helper_b) &&
                  strcmp(protocol_getName(main_b), "EdenProtoDataConstB") == 0);
        check("proto_a_not_equal_b", !protocol_isEqual(main_a, main_b));

        /* 4. Confirm __DATA_CONST was restored to VM_PROT_READ after _read_images. */
        int prot_ok = 0;
        int maxprot_ok = 0;
        if (protorefs != NULL) {
            mach_vm_address_t addr = (mach_vm_address_t)(uintptr_t)protorefs;
            mach_vm_size_t vmsize = 0;
            vm_region_basic_info_data_64_t info;
            mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
            mach_port_t obj = MACH_PORT_NULL;
            kern_return_t kr =
                mach_vm_region(mach_task_self(), &addr, &vmsize, VM_REGION_BASIC_INFO_64,
                               (vm_region_info_t)&info, &count, &obj);
            if (obj != MACH_PORT_NULL)
                mach_port_deallocate(mach_task_self(), obj);
            if (kr == KERN_SUCCESS) {
                prot_ok = (info.protection == VM_PROT_READ);
                maxprot_ok = ((info.max_protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
                              (VM_PROT_READ | VM_PROT_WRITE));
            }
        }
        check("data_const_restored_read_only", prot_ok);
        check("data_const_maxprot_rw", maxprot_ok);

        /* 5. Confirm unguarded write to __DATA_CONST,__objc_protorefs faults (old bug). */
        int faulted =
            (protorefs != NULL) ? verify_unguarded_write_faults((void *volatile *)protorefs) : 0;
        check("unguarded_write_faults_as_expected", faulted);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("OBJC-PROTOREF-DATACONST-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}

#endif /* HELPER_DYLIB */

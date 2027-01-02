/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan unit tests for DiskArbitration.c callback & session lifecycle:
 *   - #350: unregistering an approval callback from inside da_check_local_approvals
 *           must not trigger heap-use-after-free.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "DiskArbitration.c"

typedef struct {
    DASessionRef session;
    int calls;
    bool unregister_self;
    bool unregister_other;
    DADiskUnmountApprovalCallback other_fn;
    void *other_ctx;
} approval_ctx_t;

static DADissenterRef self_unregister_cb(DADiskRef disk, void *context) {
    (void)disk;
    approval_ctx_t *c = (approval_ctx_t *)context;
    c->calls++;
    if (c->unregister_self) {
        DAUnregisterApprovalCallback(c->session, (void *)self_unregister_cb, context);
    }
    if (c->unregister_other && c->other_fn) {
        DAUnregisterApprovalCallback(c->session, (void *)c->other_fn, c->other_ctx);
    }
    return NULL;
}

static DADissenterRef second_approval_cb(DADiskRef disk, void *context) {
    (void)disk;
    approval_ctx_t *c = (approval_ctx_t *)context;
    c->calls++;
    return NULL;
}

static void test_approval_unregister_during_dispatch(void) {
    DASessionRef session = DASessionCreate(kCFAllocatorDefault);
    assert(session != NULL);

    CFDictionaryRef desc =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    DADiskRef disk = da_disk_create_internal(kCFAllocatorDefault, session, "disk9s1", desc);
    CFRelease(desc);
    assert(disk != NULL);

    approval_ctx_t ctx1 = {
        .session = session,
        .calls = 0,
        .unregister_self = true,
        .unregister_other = true,
        .other_fn = second_approval_cb,
        .other_ctx = NULL,
    };
    approval_ctx_t ctx2 = {
        .session = session,
        .calls = 0,
        .unregister_self = false,
        .unregister_other = false,
        .other_fn = NULL,
        .other_ctx = NULL,
    };
    ctx1.other_ctx = &ctx2;

    /* Register two callbacks: the first unregisters both itself and the second. */
    DARegisterDiskUnmountApprovalCallback(session, NULL, second_approval_cb, &ctx2);
    DARegisterDiskUnmountApprovalCallback(session, NULL, self_unregister_cb, &ctx1);

    DADissenterRef d = da_check_local_approvals(session, DA_CB_UNMOUNT_APPROVAL, disk);
    assert(d == NULL);
    assert(ctx1.calls == 1);

    /* Calling again after unregistration should invoke neither callback. */
    d = da_check_local_approvals(session, DA_CB_UNMOUNT_APPROVAL, disk);
    assert(d == NULL);
    assert(ctx1.calls == 1);

    CFRelease(disk);
    CFRelease(session);
    printf("CHECK da_approval_unregister_uaf: PASS\n");
}

int main(void) {
    test_approval_unregister_during_dispatch();
    printf("DA_CALLBACK_LIFECYCLE_TEST: ALL PASS\n");
    return 0;
}

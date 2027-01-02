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
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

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

static void noop_appeared_cb(DADiskRef disk, void *context) {
    (void)disk;
    int *hits = (int *)context;
    if (hits)
        __sync_fetch_and_add(hits, 1);
}

static CFDataRef make_appeared_payload(void) {
    CFMutableDictionaryRef desc = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(desc, kDADiskDescriptionMediaBSDNameKey, CFSTR("disk9s1"));

    CFMutableDictionaryRef evt = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(evt, CFSTR("bsd"), CFSTR("disk9s1"));
    CFDictionarySetValue(evt, CFSTR("desc"), desc);
    CFRelease(desc);

    CFDataRef data = da_serialize_plist(evt);
    CFRelease(evt);
    return data;
}

static void test_session_teardown_during_event(void) {
    CFDataRef payload = make_appeared_payload();
    assert(payload != NULL);
    const uint8_t *bytes = CFDataGetBytePtr(payload);
    uint32_t len = (uint32_t)CFDataGetLength(payload);

    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.da.teardown.test", DISPATCH_QUEUE_SERIAL);
    assert(q != NULL);
    int hits = 0;

    for (int iter = 0; iter < 500; iter++) {
        int sv[2];
        assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);

        DASessionRef session = DASessionCreate(kCFAllocatorDefault);
        assert(session != NULL);
        DASessionSetDispatchQueue(session, q);
        DARegisterDiskDisappearedCallback(session, NULL, noop_appeared_cb, &hits);

        /* Attach a synthetic event socket and start the real event thread. */
        da_session_core_t *core = session->core;
        pthread_mutex_lock(&core->lock);
        core->evt_fd = sv[0];
        da_core_retain(core);
        assert(pthread_create(&session->evt_thread, NULL, da_session_event_thread, core) == 0);
        session->evt_thread_started = true;
        pthread_mutex_unlock(&core->lock);

        /* Send an event frame and sweep release timing across the event-thread
         * read/deserialize/deliver window. */
        (void)da_send_frame(sv[1], DA_EVT_DISK_DISAPPEARED, (uint32_t)iter, bytes, len);
        unsigned delay_us = (unsigned)(iter % 64);
        if (delay_us > 0)
            usleep(delay_us);
        CFRelease(session);
        close(sv[1]);

        /* Drain the queue so any in-flight blocks execute before next iteration. */
        dispatch_sync(q, ^{
                      });
    }

    /* Verify delivering an event onto an already-invalidated core does not
     * touch any freed session and does not leak desc. */
    {
        da_session_core_t *core = da_core_create();
        assert(core != NULL);
        pthread_mutex_lock(&core->lock);
        core->invalidated = true;
        pthread_mutex_unlock(&core->lock);

        CFDictionaryRef desc =
            CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
        CFIndex rc_before = CFGetRetainCount(desc);
        da_session_deliver_event(core, DA_EVT_DISK_APPEARED, "disk9s1", desc, NULL);
        assert(CFGetRetainCount(desc) == rc_before);
        CFRelease(desc);
        da_core_release(core);
    }

    dispatch_release(q);
    CFRelease(payload);
    printf("CHECK da_session_teardown_during_event: PASS (hits=%d)\n", hits);
}

int main(void) {
    test_approval_unregister_during_dispatch();
    test_session_teardown_during_event();
    printf("DA_CALLBACK_LIFECYCLE_TEST: ALL PASS\n");
    return 0;
}

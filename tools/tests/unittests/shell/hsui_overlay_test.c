/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include <HarmonyShellUI/HSUIOverlayCoordinator.h>

#include <assert.h>
#include <dispatch/dispatch.h>
#include <notify.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FAKE_SHIELD_TOPIC "org.edenos.test.shieldState"
#define MAX_TOPICS 16
#define MAX_SUBS 32

typedef struct FakeTopic {
    char name[128];
    uint64_t state;
    bool used;
} FakeTopic;

typedef struct FakeSub {
    int token;
    int topicIndex;
    dispatch_queue_t queue;
    HSUIOverlayNotifyHandler handler;
    void *handlerContext;
    bool active;
} FakeSub;

typedef struct FakeBroker {
    pthread_mutex_t mu;
    FakeTopic topics[MAX_TOPICS];
    FakeSub subs[MAX_SUBS];
    int nextToken;
} FakeBroker;

typedef struct FakeClientCtx {
    FakeBroker *broker;
    pid_t pid;
} FakeClientCtx;

static void broker_init(FakeBroker *b) {
    memset(b, 0, sizeof(*b));
    pthread_mutex_init(&b->mu, NULL);
    b->nextToken = 100;
}

static void broker_destroy(FakeBroker *b) {
    for (int i = 0; i < MAX_SUBS; ++i) {
        if (b->subs[i].active && b->subs[i].queue) {
            dispatch_release(b->subs[i].queue);
            b->subs[i].queue = NULL;
            b->subs[i].active = false;
        }
    }
    pthread_mutex_destroy(&b->mu);
}

static int broker_find_or_create_topic_locked(FakeBroker *b, const char *name) {
    for (int i = 0; i < MAX_TOPICS; ++i) {
        if (b->topics[i].used && strcmp(b->topics[i].name, name) == 0) {
            return i;
        }
    }
    for (int i = 0; i < MAX_TOPICS; ++i) {
        if (!b->topics[i].used) {
            b->topics[i].used = true;
            strncpy(b->topics[i].name, name, sizeof(b->topics[i].name) - 1u);
            b->topics[i].name[sizeof(b->topics[i].name) - 1u] = '\0';
            b->topics[i].state = 0;
            return i;
        }
    }
    return -1;
}

static void broker_set_topic_state_and_post(FakeBroker *b, const char *topic, uint64_t state) {
    typedef struct DispatchItem {
        dispatch_queue_t queue;
        HSUIOverlayNotifyHandler handler;
        void *ctx;
        int token;
    } DispatchItem;

    DispatchItem items[MAX_SUBS];
    int count = 0;

    pthread_mutex_lock(&b->mu);
    int tidx = broker_find_or_create_topic_locked(b, topic);
    assert(tidx >= 0);
    b->topics[tidx].state = state;

    for (int i = 0; i < MAX_SUBS; ++i) {
        if (b->subs[i].active && b->subs[i].topicIndex == tidx) {
            items[count].queue = b->subs[i].queue;
            dispatch_retain(items[count].queue);
            items[count].handler = b->subs[i].handler;
            items[count].ctx = b->subs[i].handlerContext;
            items[count].token = b->subs[i].token;
            count++;
        }
    }
    pthread_mutex_unlock(&b->mu);

    for (int i = 0; i < count; ++i) {
        DispatchItem item = items[i];
        dispatch_async(item.queue, ^{
            item.handler(item.token, item.ctx);
            dispatch_release(item.queue);
        });
    }
}

static void broker_set_topic_state_silent(FakeBroker *b, const char *topic, uint64_t state) {
    pthread_mutex_lock(&b->mu);
    int tidx = broker_find_or_create_topic_locked(b, topic);
    assert(tidx >= 0);
    b->topics[tidx].state = state;
    pthread_mutex_unlock(&b->mu);
}

static uint32_t fake_register_dispatch(void *context, const char *topic, int *outToken,
                                       dispatch_queue_t queue, HSUIOverlayNotifyHandler handler,
                                       void *handlerContext) {
    FakeClientCtx *cc = (FakeClientCtx *)context;
    FakeBroker *b = cc->broker;
    pthread_mutex_lock(&b->mu);
    int tidx = broker_find_or_create_topic_locked(b, topic);
    if (tidx < 0) {
        pthread_mutex_unlock(&b->mu);
        return NOTIFY_STATUS_FAILED;
    }
    for (int i = 0; i < MAX_SUBS; ++i) {
        if (!b->subs[i].active) {
            b->subs[i].active = true;
            b->subs[i].token = b->nextToken++;
            b->subs[i].topicIndex = tidx;
            b->subs[i].queue = queue;
            dispatch_retain(queue);
            b->subs[i].handler = handler;
            b->subs[i].handlerContext = handlerContext;
            *outToken = b->subs[i].token;
            pthread_mutex_unlock(&b->mu);
            return NOTIFY_STATUS_OK;
        }
    }
    pthread_mutex_unlock(&b->mu);
    return NOTIFY_STATUS_FAILED;
}

static uint32_t fake_cancel_token(void *context, int token) {
    FakeClientCtx *cc = (FakeClientCtx *)context;
    FakeBroker *b = cc->broker;
    pthread_mutex_lock(&b->mu);
    for (int i = 0; i < MAX_SUBS; ++i) {
        if (b->subs[i].active && b->subs[i].token == token) {
            b->subs[i].active = false;
            if (b->subs[i].queue) {
                dispatch_release(b->subs[i].queue);
                b->subs[i].queue = NULL;
            }
            pthread_mutex_unlock(&b->mu);
            return NOTIFY_STATUS_OK;
        }
    }
    pthread_mutex_unlock(&b->mu);
    return NOTIFY_STATUS_INVALID_TOKEN;
}

static uint32_t fake_set_state(void *context, int token, uint64_t state) {
    FakeClientCtx *cc = (FakeClientCtx *)context;
    FakeBroker *b = cc->broker;
    pthread_mutex_lock(&b->mu);
    for (int i = 0; i < MAX_SUBS; ++i) {
        if (b->subs[i].active && b->subs[i].token == token) {
            b->topics[b->subs[i].topicIndex].state = state;
            pthread_mutex_unlock(&b->mu);
            return NOTIFY_STATUS_OK;
        }
    }
    pthread_mutex_unlock(&b->mu);
    return NOTIFY_STATUS_INVALID_TOKEN;
}

static uint32_t fake_get_state(void *context, int token, uint64_t *outState) {
    FakeClientCtx *cc = (FakeClientCtx *)context;
    FakeBroker *b = cc->broker;
    pthread_mutex_lock(&b->mu);
    for (int i = 0; i < MAX_SUBS; ++i) {
        if (b->subs[i].active && b->subs[i].token == token) {
            *outState = b->topics[b->subs[i].topicIndex].state;
            pthread_mutex_unlock(&b->mu);
            return NOTIFY_STATUS_OK;
        }
    }
    pthread_mutex_unlock(&b->mu);
    return NOTIFY_STATUS_INVALID_TOKEN;
}

static uint32_t fake_post_topic(void *context, const char *topic) {
    FakeClientCtx *cc = (FakeClientCtx *)context;
    FakeBroker *b = cc->broker;
    pthread_mutex_lock(&b->mu);
    int tidx = broker_find_or_create_topic_locked(b, topic);
    assert(tidx >= 0);
    uint64_t state = b->topics[tidx].state;
    pthread_mutex_unlock(&b->mu);
    broker_set_topic_state_and_post(b, topic, state);
    return NOTIFY_STATUS_OK;
}

static pid_t fake_get_pid(void *context) {
    FakeClientCtx *cc = (FakeClientCtx *)context;
    return cc->pid;
}

static HSUIOverlayTransport make_fake_transport(FakeClientCtx *ctx) {
    HSUIOverlayTransport t;
    memset(&t, 0, sizeof(t));
    t.context = ctx;
    t.registerDispatch = fake_register_dispatch;
    t.cancelToken = fake_cancel_token;
    t.setState = fake_set_state;
    t.getState = fake_get_state;
    t.postTopic = fake_post_topic;
    t.getPid = fake_get_pid;
    return t;
}

static void drain_queue(dispatch_queue_t q) {
    dispatch_sync(q, ^{
                  });
}

/* ========================================================================= */
/* Callback recorders                                                        */
/* ========================================================================= */

typedef struct DismissLog {
    dispatch_queue_t expectedQueue;
    int count;
    uint64_t lastId;
    HSUIOverlayDismissReason lastReason;
    /* Optional re-entrant open attempt during dismiss (Correction B). */
    HSUIOverlayCoordinator *reopenCoord;
    bool attemptedReopen;
    bool reopenSucceeded;
} DismissLog;

static void record_dismiss(uint64_t overlayId, HSUIOverlayDismissReason reason, void *userContext) {
    DismissLog *log = (DismissLog *)userContext;
    if (log->expectedQueue) {
        dispatch_assert_queue(log->expectedQueue);
    }
    log->count++;
    log->lastId = overlayId;
    log->lastReason = reason;

    if (log->reopenCoord) {
        log->attemptedReopen = true;
        uint64_t dummy = 0;
        log->reopenSucceeded = HSUIOverlayCoordinatorBeginOverlay(
            log->reopenCoord, CGRectMake(0, 0, 100, 100), NULL, NULL, &dummy);
    }
}

typedef struct LockLog {
    dispatch_queue_t expectedQueue;
    int count;
    bool lastLocked;
} LockLog;

static void record_lock(bool locked, void *userContext) {
    LockLog *log = (LockLog *)userContext;
    if (log->expectedQueue) {
        dispatch_assert_queue(log->expectedQueue);
    }
    log->count++;
    log->lastLocked = locked;
}

/* ========================================================================= */
/* Tests                                                                     */
/* ========================================================================= */

static void test_config_validation(void) {
    /* NULL config or NULL callbackQueue rejected. */
    assert(HSUIOverlayCoordinatorCreate(NULL) == NULL);

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    assert(HSUIOverlayCoordinatorCreate(&cfg) == NULL);

    /* Stateless lockScreen topic must be refused as shieldStateTopic (Correction A). */
    dispatch_queue_t q = dispatch_queue_create("org.edenos.hsui.test.cfg", DISPATCH_QUEUE_SERIAL);
    FakeBroker broker;
    broker_init(&broker);
    FakeClientCtx cctx = {&broker, 1001};
    HSUIOverlayTransport tr = make_fake_transport(&cctx);
    cfg.callbackQueue = q;
    cfg.transport = &tr;
    cfg.shieldStateTopic = "org.edenos.loginwindow.lockScreen";
    assert(HSUIOverlayCoordinatorCreate(&cfg) == NULL);

    broker_destroy(&broker);
    dispatch_release(q);
}

static void test_local_escape_and_outside_click(void) {
    dispatch_queue_t q = dispatch_queue_create("org.edenos.hsui.test.local", DISPATCH_QUEUE_SERIAL);
    FakeBroker broker;
    broker_init(&broker);
    FakeClientCtx cctx = {&broker, 2001};
    HSUIOverlayTransport tr = make_fake_transport(&cctx);

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.callbackQueue = q;
    cfg.transport = &tr;
    cfg.shieldStateTopic = FAKE_SHIELD_TOPIC;

    HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
    assert(coord != NULL);
    assert(HSUIOverlayCoordinatorQueue(coord) == q);
    assert(!HSUIOverlayCoordinatorIsActive(coord));
    assert(!HSUIOverlayCoordinatorIsLocked(coord));

    DismissLog logA;
    memset(&logA, 0, sizeof(logA));
    logA.expectedQueue = q;
    DismissLog *logAPtr = &logA;

    DismissLog logB;
    memset(&logB, 0, sizeof(logB));
    logB.expectedQueue = q;
    DismissLog *logBPtr = &logB;

    __block uint64_t idA = 0;
    __block uint64_t idB = 0;

    dispatch_sync(q, ^{
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(100, 30, 260, 200),
                                                  record_dismiss, logAPtr, &idA));
        assert(idA != 0);
        assert(HSUIOverlayCoordinatorIsActive(coord));
        assert(HSUIOverlayCoordinatorActiveId(coord) == idA);

        /* Click inside rect does NOT dismiss. */
        assert(!HSUIOverlayCoordinatorHandleOutsideClick(coord, CGPointMake(150, 80)));
        assert(HSUIOverlayCoordinatorIsActive(coord));
        assert(logAPtr->count == 0);

        /* Opening second overlay locally dismisses first. */
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(400, 30, 220, 180),
                                                  record_dismiss, logBPtr, &idB));
        assert(idB != 0 && idB != idA);
        assert(logAPtr->count == 1);
        assert(logAPtr->lastId == idA);
        assert(logAPtr->lastReason == HSUI_OVERLAY_DISMISS_REPLACED_LOCAL);
        assert(HSUIOverlayCoordinatorActiveId(coord) == idB);

        /* Update rect after auto-resize, click inside new region -> stays open. */
        HSUIOverlayCoordinatorUpdateRect(coord, idB, CGRectMake(400, 30, 220, 300));
        assert(!HSUIOverlayCoordinatorHandleOutsideClick(coord, CGPointMake(450, 290)));
        assert(logBPtr->count == 0);

        /* Click outside dismisses B. */
        assert(HSUIOverlayCoordinatorHandleOutsideClick(coord, CGPointMake(10, 10)));
        assert(logBPtr->count == 1);
        assert(logBPtr->lastId == idB);
        assert(logBPtr->lastReason == HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK);
        assert(!HSUIOverlayCoordinatorIsActive(coord));

        /* Re-open and dismiss with Esc. */
        uint64_t idC = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(50, 50, 120, 120),
                                                  record_dismiss, logBPtr, &idC));
        assert(HSUIOverlayCoordinatorHandleEscape(coord));
        assert(logBPtr->count == 2);
        assert(logBPtr->lastId == idC);
        assert(logBPtr->lastReason == HSUI_OVERLAY_DISMISS_ESCAPE);
        assert(!HSUIOverlayCoordinatorHandleEscape(coord));
    });

    drain_queue(q);
    dispatch_sync(q, ^{
        HSUIOverlayCoordinatorDestroy(coord);
    });
    drain_queue(q);
    broker_destroy(&broker);
    dispatch_release(q);
}

static void test_cross_process_mutual_exclusion(void) {
    dispatch_queue_t qDock =
        dispatch_queue_create("org.edenos.hsui.test.dock", DISPATCH_QUEUE_SERIAL);
    dispatch_queue_t qSui =
        dispatch_queue_create("org.edenos.hsui.test.sui", DISPATCH_QUEUE_SERIAL);

    FakeBroker broker;
    broker_init(&broker);

    FakeClientCtx dockCtx = {&broker, 3001};
    FakeClientCtx suiCtx = {&broker, 3002};
    HSUIOverlayTransport trDock = make_fake_transport(&dockCtx);
    HSUIOverlayTransport trSui = make_fake_transport(&suiCtx);

    HSUIOverlayCoordinatorConfig cfgDock;
    memset(&cfgDock, 0, sizeof(cfgDock));
    cfgDock.callbackQueue = qDock;
    cfgDock.transport = &trDock;

    HSUIOverlayCoordinatorConfig cfgSui;
    memset(&cfgSui, 0, sizeof(cfgSui));
    cfgSui.callbackQueue = qSui;
    cfgSui.transport = &trSui;

    HSUIOverlayCoordinator *dock = HSUIOverlayCoordinatorCreate(&cfgDock);
    HSUIOverlayCoordinator *sui = HSUIOverlayCoordinatorCreate(&cfgSui);
    assert(dock != NULL && sui != NULL);

    DismissLog dockLog;
    memset(&dockLog, 0, sizeof(dockLog));
    dockLog.expectedQueue = qDock;
    DismissLog *dockLogPtr = &dockLog;

    DismissLog suiLog;
    memset(&suiLog, 0, sizeof(suiLog));
    suiLog.expectedQueue = qSui;
    DismissLog *suiLogPtr = &suiLog;

    __block uint64_t dockId = 0;
    __block uint64_t suiId = 0;

    /* 1. Dock opens its menu. */
    dispatch_sync(qDock, ^{
        assert(HSUIOverlayCoordinatorBeginOverlay(dock, CGRectMake(20, 700, 180, 220),
                                                  record_dismiss, dockLogPtr, &dockId));
    });
    drain_queue(qDock);
    drain_queue(qSui);
    assert(dockLog.count == 0);
    assert(HSUIOverlayCoordinatorIsActive(dock));

    /* 2. SystemUIServer opens Wi-Fi popover -> Dock's menu MUST dismiss on qDock. */
    dispatch_sync(qSui, ^{
        assert(HSUIOverlayCoordinatorBeginOverlay(sui, CGRectMake(900, 28, 300, 260),
                                                  record_dismiss, suiLogPtr, &suiId));
    });
    drain_queue(qDock);
    drain_queue(qSui);

    assert(dockLog.count == 1);
    assert(dockLog.lastId == dockId);
    assert(dockLog.lastReason == HSUI_OVERLAY_DISMISS_REPLACED_REMOTE);
    assert(!HSUIOverlayCoordinatorIsActive(dock));
    assert(suiLog.count == 0);
    assert(HSUIOverlayCoordinatorIsActive(sui));

    /* 3. Dock opens another menu -> SystemUIServer's popover MUST dismiss on qSui. */
    dispatch_sync(qDock, ^{
        assert(HSUIOverlayCoordinatorBeginOverlay(dock, CGRectMake(40, 700, 180, 220),
                                                  record_dismiss, dockLogPtr, &dockId));
    });
    drain_queue(qSui);
    drain_queue(qDock);

    assert(suiLog.count == 1);
    assert(suiLog.lastId == suiId);
    assert(suiLog.lastReason == HSUI_OVERLAY_DISMISS_REPLACED_REMOTE);
    assert(!HSUIOverlayCoordinatorIsActive(sui));
    assert(HSUIOverlayCoordinatorIsActive(dock));

    dispatch_sync(qDock, ^{
        HSUIOverlayCoordinatorDestroy(dock);
    });
    dispatch_sync(qSui, ^{
        HSUIOverlayCoordinatorDestroy(sui);
    });
    drain_queue(qDock);
    drain_queue(qSui);
    broker_destroy(&broker);
    dispatch_release(qDock);
    dispatch_release(qSui);
}

static void test_lock_ordering_and_reentrant_refusal(void) {
    /*
     * Correction B:
     * On lock, locked = true MUST be set BEFORE invoking the dismiss callback.
     * A dismiss callback that tries to open another overlay MUST be refused.
     */
    dispatch_queue_t q = dispatch_queue_create("org.edenos.hsui.test.lock", DISPATCH_QUEUE_SERIAL);
    FakeBroker broker;
    broker_init(&broker);
    FakeClientCtx cctx = {&broker, 4001};
    HSUIOverlayTransport tr = make_fake_transport(&cctx);

    LockLog lockLog;
    memset(&lockLog, 0, sizeof(lockLog));
    lockLog.expectedQueue = q;

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.callbackQueue = q;
    cfg.transport = &tr;
    cfg.shieldStateTopic = FAKE_SHIELD_TOPIC;
    cfg.lockStateCallback = record_lock;
    cfg.lockStateContext = &lockLog;

    HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
    assert(coord != NULL);
    assert(!HSUIOverlayCoordinatorIsLocked(coord));

    DismissLog dlog;
    memset(&dlog, 0, sizeof(dlog));
    dlog.expectedQueue = q;
    dlog.reopenCoord = coord;
    DismissLog *dlogPtr = &dlog;

    __block uint64_t id1 = 0;
    dispatch_sync(q, ^{
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(200, 28, 280, 220),
                                                  record_dismiss, dlogPtr, &id1));
    });

    /* Screen locks (shield state -> 1). */
    broker_set_topic_state_and_post(&broker, FAKE_SHIELD_TOPIC, 1);
    drain_queue(q);

    assert(HSUIOverlayCoordinatorIsLocked(coord));
    assert(!HSUIOverlayCoordinatorIsActive(coord));
    assert(dlog.count == 1);
    assert(dlog.lastId == id1);
    assert(dlog.lastReason == HSUI_OVERLAY_DISMISS_LOCKED);
    assert(dlog.attemptedReopen == true);
    assert(dlog.reopenSucceeded == false);
    assert(lockLog.count == 1);
    assert(lockLog.lastLocked == true);

    /* Any further open attempts while locked are refused. */
    dispatch_sync(q, ^{
        uint64_t id2 = 999;
        assert(!HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(200, 28, 280, 220), NULL, NULL,
                                                   &id2));
        assert(id2 == 0);
    });

    /* Screen unlocks (shield state -> 0) -> opening succeeds again. */
    broker_set_topic_state_and_post(&broker, FAKE_SHIELD_TOPIC, 0);
    drain_queue(q);

    assert(!HSUIOverlayCoordinatorIsLocked(coord));
    assert(lockLog.count == 2);
    assert(lockLog.lastLocked == false);

    dispatch_sync(q, ^{
        uint64_t id3 = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(200, 28, 280, 220), NULL, NULL,
                                                  &id3));
        assert(id3 != 0);
        assert(HSUIOverlayCoordinatorDismiss(coord, id3));
    });

    dispatch_sync(q, ^{
        HSUIOverlayCoordinatorDestroy(coord);
    });
    drain_queue(q);
    broker_destroy(&broker);
    dispatch_release(q);
}

static void test_startup_while_already_locked(void) {
    /*
     * Correction A:
     * Read current shield state at registration so a process starting while
     * the screen is already locked is immediately suppressed.
     */
    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.hsui.test.startlocked", DISPATCH_QUEUE_SERIAL);
    FakeBroker broker;
    broker_init(&broker);
    broker_set_topic_state_silent(&broker, FAKE_SHIELD_TOPIC, 1);

    FakeClientCtx cctx = {&broker, 5001};
    HSUIOverlayTransport tr = make_fake_transport(&cctx);

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.callbackQueue = q;
    cfg.transport = &tr;
    cfg.shieldStateTopic = FAKE_SHIELD_TOPIC;

    HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
    assert(coord != NULL);
    assert(HSUIOverlayCoordinatorIsLocked(coord));

    dispatch_sync(q, ^{
        uint64_t id = 0;
        assert(!HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(10, 10, 100, 100), NULL, NULL,
                                                   &id));
        assert(id == 0);
    });

    /* Unlock allows overlays. */
    broker_set_topic_state_and_post(&broker, FAKE_SHIELD_TOPIC, 0);
    drain_queue(q);
    assert(!HSUIOverlayCoordinatorIsLocked(coord));

    dispatch_sync(q, ^{
        uint64_t id = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(10, 10, 100, 100), NULL, NULL,
                                                  &id));
        assert(id != 0);
        HSUIOverlayCoordinatorDestroy(coord);
    });
    drain_queue(q);
    broker_destroy(&broker);
    dispatch_release(q);
}

int main(void) {
    test_config_validation();
    test_local_escape_and_outside_click();
    test_cross_process_mutual_exclusion();
    test_lock_ordering_and_reentrant_refusal();
    test_startup_while_already_locked();
    printf("PASS hsui_overlay_test: cross-process/esc/outside-click/lock-order/startup-locked "
           "ok\n");
    return 0;
}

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

typedef struct ReentrantOpenCtx {
    HSUIOverlayCoordinator *coord;
    DismissLog *ownLog;
    DismissLog *nestedLog;
    HSUIOverlayDismissCallback nestedCb;
    void *nestedCbCtx;
    uint64_t nestedId;
    bool openNested;
    bool openNestedSucceeded;
} ReentrantOpenCtx;

static void reentrant_open_dismiss_cb(uint64_t overlayId, HSUIOverlayDismissReason reason,
                                      void *userContext) {
    ReentrantOpenCtx *r = (ReentrantOpenCtx *)userContext;
    if (r->ownLog) {
        record_dismiss(overlayId, reason, r->ownLog);
    }
    if (r->openNested && r->coord) {
        r->openNested = false;
        r->openNestedSucceeded = HSUIOverlayCoordinatorBeginOverlay(
            r->coord, CGRectMake(50, 50, 140, 140), r->nestedCb ? r->nestedCb : record_dismiss,
            r->nestedCb ? r->nestedCbCtx : r->nestedLog, &r->nestedId);
    }
}

static void test_reentrant_open_inside_replaced_local(void) {
    /*
     * Opening C while A is active invokes A's REPLACED_LOCAL callback.
     * If A's callback opens B (and B's callback opens B2), every opened
     * overlay MUST still receive exactly one dismiss callback before C
     * takes ownership — none may be silently overwritten.
     */
    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.hsui.test.reopen", DISPATCH_QUEUE_SERIAL);
    FakeBroker broker;
    broker_init(&broker);
    FakeClientCtx cctx = {&broker, 6001};
    HSUIOverlayTransport tr = make_fake_transport(&cctx);

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.callbackQueue = q;
    cfg.transport = &tr;
    cfg.shieldStateTopic = FAKE_SHIELD_TOPIC;

    HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
    assert(coord != NULL);

    DismissLog logA, logB, logB2, logC;
    memset(&logA, 0, sizeof(logA));
    memset(&logB, 0, sizeof(logB));
    memset(&logB2, 0, sizeof(logB2));
    memset(&logC, 0, sizeof(logC));
    logA.expectedQueue = q;
    logB.expectedQueue = q;
    logB2.expectedQueue = q;
    logC.expectedQueue = q;

    ReentrantOpenCtx ctxB;
    memset(&ctxB, 0, sizeof(ctxB));
    ctxB.coord = coord;
    ctxB.ownLog = &logB;
    ctxB.nestedLog = &logB2;
    ctxB.openNested = true;

    ReentrantOpenCtx ctxA;
    memset(&ctxA, 0, sizeof(ctxA));
    ctxA.coord = coord;
    ctxA.ownLog = &logA;
    ctxA.nestedCb = reentrant_open_dismiss_cb;
    ctxA.nestedCbCtx = &ctxB;
    ctxA.openNested = true;

    ReentrantOpenCtx *ctxAPtr = &ctxA;
    DismissLog *logAPtr = &logA;
    DismissLog *logBPtr = &logB;
    DismissLog *logB2Ptr = &logB2;
    DismissLog *logCPtr = &logC;

    dispatch_sync(q, ^{
        uint64_t idA = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(10, 10, 100, 100),
                                                  reentrant_open_dismiss_cb, ctxAPtr, &idA));
        assert(idA != 0);

        uint64_t idC = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(200, 10, 120, 120),
                                                  record_dismiss, logCPtr, &idC));
        assert(idC != 0 && idC != idA);

        /* A was dismissed once; its re-entrant BeginOverlay inside REPLACED_LOCAL
         * MUST be refused (returns false, nestedId == 0), so the outer request C wins. */
        assert(!ctxAPtr->openNestedSucceeded);
        assert(ctxAPtr->nestedId == 0);
        assert(logAPtr->count == 1 && logAPtr->lastId == idA &&
               logAPtr->lastReason == HSUI_OVERLAY_DISMISS_REPLACED_LOCAL);
        assert(logBPtr->count == 0);
        assert(logB2Ptr->count == 0);

        /* C is now active and has not been dismissed yet. */
        assert(HSUIOverlayCoordinatorIsActive(coord));
        assert(HSUIOverlayCoordinatorActiveId(coord) == idC);
        assert(logCPtr->count == 0);

        /* Manual dismiss closes C exactly once. */
        assert(HSUIOverlayCoordinatorDismiss(coord, idC));
        assert(logCPtr->count == 1 && logCPtr->lastId == idC &&
               logCPtr->lastReason == HSUI_OVERLAY_DISMISS_MANUAL);
        assert(!HSUIOverlayCoordinatorIsActive(coord));
    });

    dispatch_sync(q, ^{
        HSUIOverlayCoordinatorDestroy(coord);
    });
    drain_queue(q);
    broker_destroy(&broker);
    dispatch_release(q);
}

typedef struct DestroyInCbCtx {
    HSUIOverlayCoordinator *coord;
    DismissLog *log;
} DestroyInCbCtx;

static void destroy_in_dismiss_cb(uint64_t overlayId, HSUIOverlayDismissReason reason,
                                  void *userContext) {
    DestroyInCbCtx *d = (DestroyInCbCtx *)userContext;
    if (d->log) {
        record_dismiss(overlayId, reason, d->log);
    }
    if (d->coord) {
        HSUIOverlayCoordinatorDestroy(d->coord);
    }
}

static void test_destroy_coordinator_inside_callbacks(void) {
    /* 1. Destroy inside REPLACED_LOCAL callback during BeginOverlay. */
    {
        dispatch_queue_t q =
            dispatch_queue_create("org.edenos.hsui.test.dest_local", DISPATCH_QUEUE_SERIAL);
        FakeBroker broker;
        broker_init(&broker);
        FakeClientCtx cctx = {&broker, 7001};
        HSUIOverlayTransport tr = make_fake_transport(&cctx);

        HSUIOverlayCoordinatorConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.callbackQueue = q;
        cfg.transport = &tr;
        cfg.shieldStateTopic = FAKE_SHIELD_TOPIC;

        HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
        assert(coord != NULL);

        DismissLog logA, logB;
        memset(&logA, 0, sizeof(logA));
        memset(&logB, 0, sizeof(logB));
        DestroyInCbCtx dctx = {coord, &logA};
        DestroyInCbCtx *dctxPtr = &dctx;
        DismissLog *logBPtr = &logB;

        dispatch_sync(q, ^{
            uint64_t idA = 0;
            assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(10, 10, 100, 100),
                                                      destroy_in_dismiss_cb, dctxPtr, &idA));
            uint64_t idB = 999;
            assert(!HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(20, 20, 100, 100),
                                                       record_dismiss, logBPtr, &idB));
            assert(idB == 0);
        });
        drain_queue(q);
        assert(logA.count == 1 && logA.lastReason == HSUI_OVERLAY_DISMISS_REPLACED_LOCAL);
        assert(logB.count == 0);
        broker_destroy(&broker);
        dispatch_release(q);
    }

    /* 2. Destroy inside LOCKED dismiss callback: lockStateCallback must not fire on dead coord. */
    {
        dispatch_queue_t q =
            dispatch_queue_create("org.edenos.hsui.test.dest_lock", DISPATCH_QUEUE_SERIAL);
        FakeBroker broker;
        broker_init(&broker);
        FakeClientCtx cctx = {&broker, 7002};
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

        DismissLog logA;
        memset(&logA, 0, sizeof(logA));
        DestroyInCbCtx dctx = {coord, &logA};
        DestroyInCbCtx *dctxPtr = &dctx;

        dispatch_sync(q, ^{
            uint64_t idA = 0;
            assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(10, 10, 100, 100),
                                                      destroy_in_dismiss_cb, dctxPtr, &idA));
        });

        broker_set_topic_state_and_post(&broker, FAKE_SHIELD_TOPIC, 1);
        drain_queue(q);
        drain_queue(q);

        assert(logA.count == 1 && logA.lastReason == HSUI_OVERLAY_DISMISS_LOCKED);
        assert(lockLog.count == 0);
        broker_destroy(&broker);
        dispatch_release(q);
    }

    /* 3. Destroy inside REPLACED_REMOTE and inside SHUTDOWN (re-entrant Destroy). */
    {
        dispatch_queue_t qA =
            dispatch_queue_create("org.edenos.hsui.test.dest_rem_a", DISPATCH_QUEUE_SERIAL);
        dispatch_queue_t qB =
            dispatch_queue_create("org.edenos.hsui.test.dest_rem_b", DISPATCH_QUEUE_SERIAL);
        FakeBroker broker;
        broker_init(&broker);
        FakeClientCtx cctxA = {&broker, 7003};
        FakeClientCtx cctxB = {&broker, 7004};
        HSUIOverlayTransport trA = make_fake_transport(&cctxA);
        HSUIOverlayTransport trB = make_fake_transport(&cctxB);

        HSUIOverlayCoordinatorConfig cfgA, cfgB;
        memset(&cfgA, 0, sizeof(cfgA));
        memset(&cfgB, 0, sizeof(cfgB));
        cfgA.callbackQueue = qA;
        cfgA.transport = &trA;
        cfgB.callbackQueue = qB;
        cfgB.transport = &trB;

        HSUIOverlayCoordinator *coordA = HSUIOverlayCoordinatorCreate(&cfgA);
        HSUIOverlayCoordinator *coordB = HSUIOverlayCoordinatorCreate(&cfgB);
        assert(coordA && coordB);

        DismissLog logA, logB;
        memset(&logA, 0, sizeof(logA));
        memset(&logB, 0, sizeof(logB));
        DestroyInCbCtx dctxA = {coordA, &logA};
        DestroyInCbCtx dctxB = {coordB, &logB};
        DestroyInCbCtx *dctxAPtr = &dctxA;
        DestroyInCbCtx *dctxBPtr = &dctxB;

        dispatch_sync(qA, ^{
            uint64_t idA = 0;
            assert(HSUIOverlayCoordinatorBeginOverlay(coordA, CGRectMake(10, 10, 100, 100),
                                                      destroy_in_dismiss_cb, dctxAPtr, &idA));
        });
        dispatch_sync(qB, ^{
            uint64_t idB = 0;
            assert(HSUIOverlayCoordinatorBeginOverlay(coordB, CGRectMake(20, 20, 100, 100),
                                                      destroy_in_dismiss_cb, dctxBPtr, &idB));
        });
        drain_queue(qA);
        drain_queue(qA);
        assert(logA.count == 1 && logA.lastReason == HSUI_OVERLAY_DISMISS_REPLACED_REMOTE);

        /* Re-entrant Destroy inside SHUTDOWN callback on coordB. */
        dispatch_sync(qB, ^{
            HSUIOverlayCoordinatorDestroy(coordB);
        });
        drain_queue(qB);
        drain_queue(qB);
        assert(logB.count == 1 && logB.lastReason == HSUI_OVERLAY_DISMISS_SHUTDOWN);

        broker_destroy(&broker);
        dispatch_release(qA);
        dispatch_release(qB);
    }

    /* 4. Destroy inside ESCAPE, OUTSIDE_CLICK, and MANUAL callbacks. */
    for (int mode = 0; mode < 3; ++mode) {
        dispatch_queue_t q =
            dispatch_queue_create("org.edenos.hsui.test.dest_ev", DISPATCH_QUEUE_SERIAL);
        FakeBroker broker;
        broker_init(&broker);
        FakeClientCtx cctx = {&broker, 7010 + mode};
        HSUIOverlayTransport tr = make_fake_transport(&cctx);

        HSUIOverlayCoordinatorConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.callbackQueue = q;
        cfg.transport = &tr;
        HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
        assert(coord != NULL);

        DismissLog log;
        memset(&log, 0, sizeof(log));
        DestroyInCbCtx dctx = {coord, &log};
        DestroyInCbCtx *dctxPtr = &dctx;

        dispatch_sync(q, ^{
            uint64_t id = 0;
            assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(100, 100, 100, 100),
                                                      destroy_in_dismiss_cb, dctxPtr, &id));
            if (mode == 0) {
                assert(HSUIOverlayCoordinatorHandleEscape(coord));
            } else if (mode == 1) {
                assert(HSUIOverlayCoordinatorHandleOutsideClick(coord, CGPointMake(1, 1)));
            } else {
                assert(HSUIOverlayCoordinatorDismiss(coord, id));
            }
        });
        drain_queue(q);
        drain_queue(q);
        assert(log.count == 1);
        broker_destroy(&broker);
        dispatch_release(q);
    }
}

typedef struct LoopReopenCtx {
    HSUIOverlayCoordinator *coord;
    int opened;
    int dismissed;
    int refused;
} LoopReopenCtx;

static void loop_reopen_dismiss_cb(uint64_t overlayId, HSUIOverlayDismissReason reason,
                                   void *userContext) {
    (void)overlayId;
    LoopReopenCtx *ctx = (LoopReopenCtx *)userContext;
    ctx->dismissed++;
    if (reason == HSUI_OVERLAY_DISMISS_REPLACED_LOCAL) {
        uint64_t nextId = 0xDEADBEEFull;
        if (HSUIOverlayCoordinatorBeginOverlay(ctx->coord, CGRectMake(10, 10, 80, 80),
                                               loop_reopen_dismiss_cb, ctx, &nextId)) {
            ctx->opened++;
        } else {
            assert(nextId == 0);
            ctx->refused++;
        }
    }
}

static void test_reentrant_reopen_loop_bounded(void) {
    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.hsui.test.reopen_loop", DISPATCH_QUEUE_SERIAL);
    FakeBroker broker;
    broker_init(&broker);
    FakeClientCtx cctx = {&broker, 7100};
    HSUIOverlayTransport tr = make_fake_transport(&cctx);

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.callbackQueue = q;
    cfg.transport = &tr;
    HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
    assert(coord != NULL);

    LoopReopenCtx lctx;
    memset(&lctx, 0, sizeof(lctx));
    lctx.coord = coord;
    LoopReopenCtx *lctxPtr = &lctx;

    DismissLog outerLog;
    memset(&outerLog, 0, sizeof(outerLog));
    DismissLog *outerLogPtr = &outerLog;

    dispatch_sync(q, ^{
        uint64_t id0 = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(10, 10, 80, 80),
                                                  loop_reopen_dismiss_cb, lctxPtr, &id0));
        lctxPtr->opened++;

        uint64_t idOuter = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(20, 20, 90, 90), record_dismiss,
                                                  outerLogPtr, &idOuter));
        assert(idOuter != 0);
        assert(HSUIOverlayCoordinatorActiveId(coord) == idOuter);
        assert(lctxPtr->refused == 1);
        assert(lctxPtr->opened == 1 && lctxPtr->dismissed == 1);

        assert(HSUIOverlayCoordinatorDismiss(coord, idOuter));
        assert(outerLogPtr->count == 1);
        HSUIOverlayCoordinatorDestroy(coord);
    });

    drain_queue(q);
    drain_queue(q);
    broker_destroy(&broker);
    dispatch_release(q);
}

typedef struct FakeGrabLog {
    int acquireCount;
    int releaseCount;
    uint32_t lastAcquiredWid;
    uint32_t lastAcquiredFlags;
    uint32_t lastReleasedWid;
} FakeGrabLog;

static bool fake_acquire_grab(void *context, uint32_t wid, uint32_t flags) {
    FakeGrabLog *gl = (FakeGrabLog *)context;
    gl->acquireCount++;
    gl->lastAcquiredWid = wid;
    gl->lastAcquiredFlags = flags;
    return true;
}

static void fake_release_grab(void *context, uint32_t wid) {
    FakeGrabLog *gl = (FakeGrabLog *)context;
    gl->releaseCount++;
    gl->lastReleasedWid = wid;
}

typedef struct GrabClientCtx {
    FakeClientCtx base;
    FakeGrabLog *grabLog;
} GrabClientCtx;

static bool grab_client_acquire(void *context, uint32_t wid, uint32_t flags) {
    GrabClientCtx *gc = (GrabClientCtx *)context;
    return fake_acquire_grab(gc->grabLog, wid, flags);
}

static void grab_client_release(void *context, uint32_t wid) {
    GrabClientCtx *gc = (GrabClientCtx *)context;
    fake_release_grab(gc->grabLog, wid);
}

static void test_input_grab_acquire_release_and_dismiss(void) {
    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.hsui.test.input_grab", DISPATCH_QUEUE_SERIAL);
    FakeBroker broker;
    broker_init(&broker);
    FakeGrabLog glog;
    memset(&glog, 0, sizeof(glog));
    GrabClientCtx gctx = {{&broker, 7200}, &glog};
    HSUIOverlayTransport tr = make_fake_transport(&gctx.base);
    tr.context = &gctx;
    tr.acquireInputGrab = grab_client_acquire;
    tr.releaseInputGrab = grab_client_release;

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.callbackQueue = q;
    cfg.transport = &tr;
    cfg.inputGrabDismissedTopic = HSUI_INPUT_GRAB_DISMISSED_TOPIC;
    HSUIOverlayCoordinator *coord = HSUIOverlayCoordinatorCreate(&cfg);
    assert(coord != NULL);

    DismissLog dlog;
    memset(&dlog, 0, sizeof(dlog));
    dlog.expectedQueue = q;
    DismissLog *dlogPtr = &dlog;
    FakeGrabLog *glogPtr = &glog;

    /* 1. Acquire on open, release on explicit dismiss. */
    __block uint64_t id1 = 0;
    dispatch_sync(q, ^{
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(50, 30, 260, 200),
                                                  record_dismiss, dlogPtr, &id1));
        assert(HSUIOverlayCoordinatorAcquireInputGrab(coord, id1, 42u, HSUI_INPUT_GRAB_DEFAULT));
        assert(glogPtr->acquireCount == 1 && glogPtr->lastAcquiredWid == 42u &&
               glogPtr->lastAcquiredFlags == HSUI_INPUT_GRAB_DEFAULT);
        assert(HSUIOverlayCoordinatorDismiss(coord, id1));
    });
    assert(glog.releaseCount == 1 && glog.lastReleasedWid == 42u);
    assert(dlog.count == 1 && dlog.lastReason == HSUI_OVERLAY_DISMISS_MANUAL);

    /* 2. Automatic outside-click dismissal from SkyLight topic dismisses without redundant release. */
    __block uint64_t id2 = 0;
    dispatch_sync(q, ^{
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(50, 30, 260, 200),
                                                  record_dismiss, dlogPtr, &id2));
        assert(
            HSUIOverlayCoordinatorAcquireInputGrab(coord, id2, 77u, HSUI_INPUT_GRAB_WINDOW_ONLY));
        assert(glogPtr->acquireCount == 2 && glogPtr->lastAcquiredWid == 77u &&
               glogPtr->lastAcquiredFlags == HSUI_INPUT_GRAB_WINDOW_ONLY);
    });
    /* Unrelated wid must be ignored */
    uint64_t wrongWidState = ((uint64_t)HSUI_GRAB_DISMISS_OUTSIDE_CLICK << 32) | 999u;
    broker_set_topic_state_and_post(&broker, HSUI_INPUT_GRAB_DISMISSED_TOPIC, wrongWidState);
    drain_queue(q);
    assert(HSUIOverlayCoordinatorActiveId(coord) == id2);
    assert(dlog.count == 1);

    /* Matching wid dismisses with OUTSIDE_CLICK and does NOT call releaseInputGrab */
    uint64_t matchState = ((uint64_t)HSUI_GRAB_DISMISS_OUTSIDE_CLICK << 32) | 77u;
    broker_set_topic_state_and_post(&broker, HSUI_INPUT_GRAB_DISMISSED_TOPIC, matchState);
    drain_queue(q);
    assert(HSUIOverlayCoordinatorActiveId(coord) == 0);
    assert(dlog.count == 2 && dlog.lastReason == HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK);
    assert(glog.releaseCount == 1);

    /* 3. Replacing local overlay releases previous overlay's grab. */
    dispatch_sync(q, ^{
        uint64_t id3 = 0, id4 = 0;
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(10, 10, 100, 100),
                                                  record_dismiss, dlogPtr, &id3));
        assert(HSUIOverlayCoordinatorAcquireInputGrab(coord, id3, 88u, HSUI_INPUT_GRAB_DEFAULT));
        assert(HSUIOverlayCoordinatorBeginOverlay(coord, CGRectMake(20, 20, 100, 100),
                                                  record_dismiss, dlogPtr, &id4));
        assert(glogPtr->releaseCount == 2 && glogPtr->lastReleasedWid == 88u);
        assert(HSUIOverlayCoordinatorAcquireInputGrab(coord, id4, 89u, HSUI_INPUT_GRAB_DEFAULT));
    });
    /* Destroy releases active grab cleanly (on coordinator queue). */
    dispatch_sync(q, ^{
        HSUIOverlayCoordinatorDestroy(coord);
    });
    assert(glog.releaseCount == 3 && glog.lastReleasedWid == 89u);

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
    test_reentrant_open_inside_replaced_local();
    test_reentrant_reopen_loop_bounded();
    test_destroy_coordinator_inside_callbacks();
    test_input_grab_acquire_release_and_dismiss();
    printf("PASS hsui_overlay_test: cross-process/esc/outside-click/lock-order/startup-locked/"
           "reentrant-open/reopen-loop/destroy-in-cb/input-grab ok\n");
    return 0;
}

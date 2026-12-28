/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific AppleEvent suspend/resume runtime (#183): a suspended
 * handler blocks AESendMessage until AEResumeTheCurrentEvent delivers the
 * final reply for kAENoDispatch, kAEUseStandardDispatch and a custom dispatcher.
 */
#include <CoreServices/CoreServices.h>
#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Carbon.framework public wrappers (AEInteraction.h ABI). */
extern OSErr AESuspendTheCurrentEvent(const AppleEvent *theAppleEvent);
extern OSErr AEResumeTheCurrentEvent(const AppleEvent *theAppleEvent,
                                     const AppleEvent *reply,
                                     AEEventHandlerUPP dispatcher,
                                     SRefCon handlerRefcon);

enum {
    kAENoDispatch_test = 0,
    kAEUseStandardDispatch_test = -1
};

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cond = PTHREAD_COND_INITIALIZER;
static int g_mode = 0;
static int g_handler_calls = 0;
static int g_suspended = 0;
static OSErr g_suspend_rc = 0;
static int g_custom_calls = 0;
static int g_custom_refcon_ok = 0;

static OSErr suspend_handler(const AppleEvent *ev, AppleEvent *reply, SRefCon refcon) {
    (void)refcon;
    pthread_mutex_lock(&g_lock);
    int call = ++g_handler_calls;
    pthread_mutex_unlock(&g_lock);

    if (g_mode == 1 && call == 2) {
        if (reply != NULL)
            (void)AEPutParamPtr(reply, keyDirectObject, typeUTF8Text, "standard", 8);
        return noErr;
    }

    OSErr rc = AESuspendTheCurrentEvent(ev);
    pthread_mutex_lock(&g_lock);
    g_suspend_rc = rc;
    g_suspended = 1;
    pthread_cond_broadcast(&g_cond);
    pthread_mutex_unlock(&g_lock);
    return noErr;
}

typedef struct {
    AppleEvent *ev;
    AppleEvent reply;
    OSStatus rc;
    int done;
} send_arg_t;

static void *sender_main(void *raw) {
    send_arg_t *a = (send_arg_t *)raw;
    a->rc = AESendMessage(a->ev, &a->reply, kAEWaitReply, kAEDefaultTimeout);
    pthread_mutex_lock(&g_lock);
    a->done = 1;
    pthread_cond_broadcast(&g_cond);
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

static OSErr custom_dispatch(const AppleEvent *ev, AppleEvent *reply, SRefCon refcon) {
    (void)ev;
    pthread_mutex_lock(&g_lock);
    g_custom_calls++;
    g_custom_refcon_ok = (refcon == (SRefCon)(intptr_t)0x55);
    pthread_mutex_unlock(&g_lock);
    if (reply != NULL)
        (void)AEPutParamPtr(reply, keyDirectObject, typeUTF8Text, "custom", 6);
    return noErr;
}

static void check_reply_param(const char *key, AppleEvent *reply, const char *want) {
    char buf[64];
    memset(buf, 0, sizeof(buf));
    DescType actualType = 0;
    Size actualSize = 0;
    OSErr rc = AEGetParamPtr(reply, keyDirectObject, typeUTF8Text, &actualType,
                             buf, (Size)(sizeof(buf) - 1), &actualSize);
    int ok = (rc == noErr && actualType == typeUTF8Text && strcmp(buf, want) == 0);
    ck(key, ok ? 1 : 0, 1);
}

static void run_case(int mode, const char *prefix, const char *want_reply) {
    ProcessSerialNumber psn = {0, 2}; /* kCurrentProcess */
    AEAddressDesc addr = {typeNull, NULL};
    ck("addr_st", AECreateDesc(typeProcessSerialNumber, &psn, sizeof(psn), &addr), 0);
    AppleEvent ev = {typeNull, NULL};
    ck("event_st", AECreateAppleEvent('aev1', 'susp', &addr, kAutoGenerateReturnID,
                                      kAnyTransactionID, &ev), 0);
    const char *go = "go";
    ck("param_st", AEPutParamPtr(&ev, keyDirectObject, typeUTF8Text, go, 2), 0);

    pthread_mutex_lock(&g_lock);
    g_mode = mode;
    g_handler_calls = 0;
    g_suspended = 0;
    g_suspend_rc = -1;
    g_custom_calls = 0;
    g_custom_refcon_ok = 0;
    pthread_mutex_unlock(&g_lock);

    send_arg_t arg;
    memset(&arg, 0, sizeof(arg));
    arg.ev = &ev;
    arg.reply.descriptorType = typeNull;
    arg.reply.dataHandle = NULL;

    pthread_t th;
    ck("thread_create", pthread_create(&th, NULL, sender_main, &arg) == 0 ? 1 : 0, 1);

    pthread_mutex_lock(&g_lock);
    while (!g_suspended) {
        pthread_cond_wait(&g_cond, &g_lock);
    }
    int calls_after_suspend = g_handler_calls;
    pthread_mutex_unlock(&g_lock);
    ck("handler_suspended", calls_after_suspend >= 1 ? 1 : 0, 1);
    ck("suspend_rc", g_suspend_rc, 0);

    /* Give the sender a chance to return before resume: it must stay blocked. */
    usleep(250000);
    pthread_mutex_lock(&g_lock);
    int early_done = arg.done;
    pthread_mutex_unlock(&g_lock);
    ck("sender_blocked_before_resume", early_done ? 0 : 1, 1);

    OSErr rrc = -1;
    AppleEvent resume_reply = {typeNull, NULL};
    if (mode == 0) {
        ck("resume_reply_st", AECreateAppleEvent(typeAppleEvent, kAEAnswer, NULL,
                                                  kAutoGenerateReturnID, kAnyTransactionID,
                                                  &resume_reply), 0);
        ck("resume_reply_param", AEPutParamPtr(&resume_reply, keyDirectObject, typeUTF8Text,
                                               "nodispatch", 10), 0);
        rrc = AEResumeTheCurrentEvent(&ev, &resume_reply, NULL, NULL);
    } else if (mode == 1) {
        rrc = AEResumeTheCurrentEvent(&ev, NULL,
                                      (AEEventHandlerUPP)(intptr_t)kAEUseStandardDispatch_test,
                                      NULL);
    } else {
        rrc = AEResumeTheCurrentEvent(&ev, NULL, custom_dispatch,
                                      (SRefCon)(intptr_t)0x55);
    }
    printf("CHECK %s_resume_rc: %d\n", prefix, (int)rrc);
    if (rrc != 0) g_fails++;

    pthread_join(th, NULL);
    ck("resume_reply_dispose", AEDisposeDesc(&resume_reply), 0);

    ck("sender_rc", arg.rc, 0);
    check_reply_param("sender_reply", &arg.reply, want_reply);
    if (mode == 1) {
        ck("standard_dispatched_twice", g_handler_calls, 2);
    } else {
        ck("handler_called_once", g_handler_calls, 1);
    }
    if (mode == 2) {
        ck("custom_dispatcher_called", g_custom_calls, 1);
        ck("custom_refcon", g_custom_refcon_ok ? 1 : 0, 1);
    }

    ck("resume_dispose", AEDisposeDesc(&arg.reply), 0);
    ck("event_dispose", AEDisposeDesc(&ev), 0);
    ck("addr_dispose", AEDisposeDesc(&addr), 0);
}

int main(void) {
    setbuf(stdout, NULL);
    ck("install_handler", AEInstallEventHandler('aev1', 'susp', suspend_handler,
                                                  NULL, false), 0);

    run_case(0, "nodispatch", "nodispatch");
    run_case(1, "standard", "standard");
    run_case(2, "custom", "custom");

    ck("remove_handler", AERemoveEventHandler('aev1', 'susp', suspend_handler, false), 0);

    /* Outside a handler there is no suspended event to resume. */
    AppleEvent ev = {typeNull, NULL};
    ck("outside_event_st", AECreateAppleEvent('aev1', 'susp', NULL, kAutoGenerateReturnID,
                                              kAnyTransactionID, &ev), 0);
    ck("outside_suspend", AESuspendTheCurrentEvent(&ev), -1708);
    AppleEvent reply = {typeNull, NULL};
    ck("outside_resume", AEResumeTheCurrentEvent(&ev, &reply, NULL, NULL), -1701);
    ck("outside_suspend_null", AESuspendTheCurrentEvent(NULL), -50);
    ck("outside_resume_null", AEResumeTheCurrentEvent(NULL, &reply, NULL, NULL), -50);
    (void)AEDisposeDesc(&ev);
    (void)AEDisposeDesc(&reply);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-AE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}

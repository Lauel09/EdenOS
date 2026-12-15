// SPDX-License-Identifier: MPL-2.0
// CF-only survey: CFRunLoop observers, timers, sources, perform-block, modes.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static char obsOrder[256];
static int timerFires, srcFires, blockFires;

static void obsCB(CFRunLoopObserverRef o, CFRunLoopActivity act, void *info) {
    char tag[16];
    snprintf(tag, sizeof(tag), "%s%c", (const char *)info, act == kCFRunLoopEntry ? 'E' :
        act == kCFRunLoopBeforeTimers ? 'T' : act == kCFRunLoopBeforeSources ? 'S' :
        act == kCFRunLoopBeforeWaiting ? 'W' : act == kCFRunLoopAfterWaiting ? 'A' :
        act == kCFRunLoopExit ? 'X' : '?');
    strncat(obsOrder, tag, sizeof(obsOrder) - strlen(obsOrder) - 1);
}
static void timerCB(CFRunLoopTimerRef t, void *info) { timerFires++; }
static void srcPerform(void *info) { srcFires++; }

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    CFRunLoopRef rl = CFRunLoopGetCurrent();
    printf("same=%d mainEq=%d\n", rl == CFRunLoopGetCurrent(), rl == CFRunLoopGetMain());

    SInt32 rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf("emptyRun rc=%d finished=%d\n", (int)rc, rc == kCFRunLoopRunFinished);

    CFRunLoopObserverContext octx = { 0, (void *)"A", NULL, NULL, NULL };
    CFRunLoopObserverRef o1 = CFRunLoopObserverCreate(NULL, kCFRunLoopAllActivities, false, 0, obsCB, &octx);
    CFRunLoopObserverContext octx2 = { 0, (void *)"B", NULL, NULL, NULL };
    CFRunLoopObserverRef o2 = CFRunLoopObserverCreate(NULL, kCFRunLoopAllActivities, false, 0, obsCB, &octx2);
    CFRunLoopAddObserver(rl, o1, kCFRunLoopDefaultMode);
    CFRunLoopAddObserver(rl, o2, kCFRunLoopDefaultMode);
    printf("obs contains=%d %d\n", CFRunLoopContainsObserver(rl, o1, kCFRunLoopDefaultMode), CFRunLoopContainsObserver(rl, o2, kCFRunLoopDefaultMode));
    CFRunLoopTimerContext tctx = { 0, NULL, NULL, NULL, NULL };
    CFRunLoopTimerRef t1 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 0.01, 0, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t1, kCFRunLoopDefaultMode);
    printf("timer contains=%d valid=%d interval=%g\n", CFRunLoopContainsTimer(rl, t1, kCFRunLoopDefaultMode),
           CFRunLoopTimerIsValid(t1), (double)CFRunLoopTimerGetInterval(t1));
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("run1 rc=%d timedout=%d order=[%s] fires=%d\n", (int)rc, rc == kCFRunLoopRunTimedOut, obsOrder, timerFires);
    CFRunLoopRemoveObserver(rl, o1, kCFRunLoopDefaultMode);
    CFRunLoopRemoveObserver(rl, o2, kCFRunLoopDefaultMode);
    CFRunLoopRemoveTimer(rl, t1, kCFRunLoopDefaultMode);
    printf("afterRemove obs=%d timer=%d\n", CFRunLoopContainsObserver(rl, o1, kCFRunLoopDefaultMode), CFRunLoopContainsTimer(rl, t1, kCFRunLoopDefaultMode));

    timerFires = 0;
    CFRunLoopTimerRef t2 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0.02, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t2, kCFRunLoopDefaultMode);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.11, false);
    printf("repeat rc=%d fires=%d\n", (int)rc, timerFires);
    CFRunLoopRemoveTimer(rl, t2, kCFRunLoopDefaultMode);

    CFRunLoopSourceContext ctx = { 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, srcPerform };
    CFRunLoopSourceRef src = CFRunLoopSourceCreate(NULL, 0, &ctx);
    CFRunLoopAddSource(rl, src, kCFRunLoopDefaultMode);
    printf("src contains=%d valid=%d\n", CFRunLoopContainsSource(rl, src, kCFRunLoopDefaultMode), CFRunLoopSourceIsValid(src));
    CFRunLoopSourceSignal(src);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("srcRun rc=%d handled=%d fires=%d\n", (int)rc, rc == kCFRunLoopRunHandledSource, srcFires);
    CFRunLoopSourceSignal(src);
    CFRunLoopSourceSignal(src);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("srcRun2 rc=%d fires=%d\n", (int)rc, srcFires);
    CFRunLoopRemoveSource(rl, src, kCFRunLoopDefaultMode);

    blockFires = 0; timerFires = 0; srcFires = 0;
    CFRunLoopTimerRef t3 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t3, kCFRunLoopDefaultMode);
    CFRunLoopPerformBlock(rl, kCFRunLoopDefaultMode, ^{ blockFires++; });
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("perform rc=%d blocks=%d fires=%d\n", (int)rc, blockFires, timerFires);
    CFRunLoopRemoveTimer(rl, t3, kCFRunLoopDefaultMode);

    CFRunLoopTimerRef t4 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t4, kCFRunLoopDefaultMode);
    CFRunLoopStop(rl);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("prestop rc=%d stopped=%d\n", (int)rc, rc == kCFRunLoopRunStopped);
    CFRunLoopRemoveTimer(rl, t4, kCFRunLoopDefaultMode);

    CFStringRef custom = CFSTR("F115Mode");
    CFRunLoopAddCommonMode(rl, custom);
    printf("common=%d\n", CFRunLoopCopyAllModes(rl) != NULL);
    CFRunLoopWakeUp(rl);
    CFRunLoopRunInMode(custom, 0.05, false);
    printf("custom run ok\n");
    return 0;
}

#import <Foundation/Foundation.h>
#include <stdio.h>

static void spin(void) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.3]]; }

static void show(const char *label, NSProgress *p) {
    printf("%s total=%lld completed=%lld fraction=%.17g indet=%d finished=%d cancellable=%d pausable=%d cancelled=%d paused=%d desc=[%s] addl=[%s]\n",
        label, (long long)p.totalUnitCount, (long long)p.completedUnitCount, p.fractionCompleted,
        p.isIndeterminate, p.isFinished, p.cancellable, p.pausable, p.isCancelled, p.isPaused,
        [p.localizedDescription UTF8String], [p.localizedAdditionalDescription UTF8String]);
}

int main(void) {
    @autoreleasepool {
        NSProgress *p = [NSProgress progressWithTotalUnitCount:10];
        show("p10", p);
        [p setCompletedUnitCount:3];
        show("p10c3", p);
        [p setCompletedUnitCount:15];
        show("p10c15", p);
        [p setCompletedUnitCount:-2];
        show("p10cm2", p);
        show("p0", [NSProgress progressWithTotalUnitCount:0]);
        show("pm1", [NSProgress progressWithTotalUnitCount:-1]);

        NSProgress *parent = [NSProgress progressWithTotalUnitCount:100];
        NSProgress *child = [NSProgress progressWithTotalUnitCount:10];
        [parent addChild:child withPendingUnitCount:40];
        [child setCompletedUnitCount:5];
        show("parent-halfchild", parent);
        [child setCompletedUnitCount:10];
        show("parent-fullchild", parent);

        NSProgress *par2 = [NSProgress progressWithTotalUnitCount:100];
        [par2 becomeCurrentWithPendingUnitCount:25];
        printf("current-is-par2=%d\n", [NSProgress currentProgress] == par2);
        NSProgress *imp = [NSProgress progressWithTotalUnitCount:10];
        [imp setCompletedUnitCount:10];
        show("par2-inside", par2);
        [par2 resignCurrent];
        show("par2-after", par2);
        printf("current-after=%d\n", [NSProgress currentProgress] == nil);

        NSProgress *par3 = [NSProgress progressWithTotalUnitCount:100];
        [par3 becomeCurrentWithPendingUnitCount:30];
        NSProgress *disc = [NSProgress discreteProgressWithTotalUnitCount:10];
        [disc setCompletedUnitCount:5];
        show("par3-disc-unfinished-inside", par3);
        [par3 resignCurrent];
        show("par3-disc-after-resign", par3);

        NSProgress *p9 = [NSProgress progressWithTotalUnitCount:100];
        NSProgress *ch = [NSProgress progressWithTotalUnitCount:10];
        [p9 addChild:ch withPendingUnitCount:25];
        NSProgress *gch = [NSProgress progressWithTotalUnitCount:4];
        [ch addChild:gch withPendingUnitCount:10];
        [gch setCompletedUnitCount:2];
        printf("grandchild-mid p9frac=%.17g chfrac=%.17g\n", p9.fractionCompleted, ch.fractionCompleted);
        [gch setCompletedUnitCount:4];
        printf("grandchild-done p9frac=%.17g chcompleted=%lld p9completed=%lld\n", p9.fractionCompleted, (long long)ch.completedUnitCount, (long long)p9.completedUnitCount);
        [ch setCompletedUnitCount:10];
        printf("child-done p9completed=%lld p9frac=%.17g\n", (long long)p9.completedUnitCount, p9.fractionCompleted);

        __block int cancelCount = 0, childCancelCount = 0, pauseCount = 0, resumeCount = 0;
        NSProgress *pc = [NSProgress progressWithTotalUnitCount:100];
        NSProgress *cch = [NSProgress progressWithTotalUnitCount:10];
        [pc addChild:cch withPendingUnitCount:10];
        cch.cancellationHandler = ^{ childCancelCount++; };
        pc.cancellationHandler = ^{ cancelCount++; };
        pc.cancellable = NO;
        [pc cancel];
        spin();
        printf("cancel-nocancelable handler=%d childHandler=%d pcCancelled=%d childCancelled=%d\n", cancelCount, childCancelCount, pc.isCancelled, cch.isCancelled);
        pc.cancellable = YES;
        [pc cancel];
        spin();
        printf("cancel2 handler=%d childHandler=%d\n", cancelCount, childCancelCount);

        NSProgress *pp = [NSProgress progressWithTotalUnitCount:5];
        pp.pausingHandler = ^{ pauseCount++; };
        pp.resumingHandler = ^{ resumeCount++; };
        [pp pause];
        spin();
        printf("pause handler=%d paused=%d pausable=%d\n", pauseCount, pp.isPaused, pp.pausable);
        [pp resume];
        spin();
        printf("resume handler=%d paused=%d\n", resumeCount, pp.isPaused);

        NSProgress *p5 = [NSProgress progressWithTotalUnitCount:100];
        [p5 performAsCurrentWithPendingUnitCount:20 usingBlock:^{
            NSProgress *inner = [NSProgress progressWithTotalUnitCount:4];
            [inner setCompletedUnitCount:4];
        }];
        show("perform-after", p5);
        printf("perform-current-nil=%d\n", [NSProgress currentProgress] == nil);

        NSProgress *p6 = [NSProgress progressWithTotalUnitCount:100];
        [p6 becomeCurrentWithPendingUnitCount:33];
        NSProgress *viainit = [[NSProgress alloc] initWithParent:[NSProgress currentProgress] userInfo:nil];
        viainit.totalUnitCount = 10;
        [viainit setCompletedUnitCount:10];
        [p6 resignCurrent];
        show("viainit-parent", p6);

        NSProgress *pd = [NSProgress progressWithTotalUnitCount:10];
        pd.localizedDescription = @"Custom";
        printf("custom desc=[%s] addl=[%s]\n", [pd.localizedDescription UTF8String], [pd.localizedAdditionalDescription UTF8String]);
        pd.localizedAdditionalDescription = @"Extra";
        printf("custom2 desc=[%s] addl=[%s]\n", [pd.localizedDescription UTF8String], [pd.localizedAdditionalDescription UTF8String]);
        pd.localizedDescription = nil;
        pd.localizedAdditionalDescription = nil;
        printf("reset desc=[%s] addl=[%s]\n", [pd.localizedDescription UTF8String], [pd.localizedAdditionalDescription UTF8String]);
        pd.localizedDescription = @"";
        printf("empty desc=[%s]\n", [pd.localizedDescription UTF8String]);

        @try {
            [pd addChild:nil withPendingUnitCount:5];
            printf("addnilchild ok\n");
        } @catch (NSException *e) {
            printf("addnilchild EXC %s\n", [e.name UTF8String]);
        }

        NSProgress *k1 = [NSProgress progressWithTotalUnitCount:10];
        k1.kind = NSProgressKindFile;
        show("kindfile-noparam", k1);

        NSProgress *k2 = [NSProgress progressWithTotalUnitCount:10];
        k2.kind = NSProgressKindFile;
        k2.fileOperationKind = NSProgressFileOperationKindDownloading;
        k2.fileURL = [NSURL fileURLWithPath:@"/tmp/x"];
        k2.fileTotalCount = @10;
        k2.fileCompletedCount = @3;
        k2.throughput = @123;
        k2.estimatedTimeRemaining = @42.5;
        show("kindfile-downloading", k2);
        printf("k2 ui est=%s tp=%s ftc=%s fcc=%s opk=%s url=%s kind=%s uicount=%lu\n",
            [[k2.estimatedTimeRemaining description] UTF8String],
            [[k2.throughput description] UTF8String],
            [[k2.fileTotalCount description] UTF8String],
            [[k2.fileCompletedCount description] UTF8String],
            [k2.fileOperationKind UTF8String],
            [[k2.fileURL absoluteString] UTF8String],
            [k2.kind UTF8String],
            (unsigned long)[k2.userInfo count]);

        NSProgress *k3 = [NSProgress progressWithTotalUnitCount:1000];
        k3.kind = NSProgressKindFile;
        k3.fileOperationKind = NSProgressFileOperationKindCopying;
        k3.fileURL = [NSURL fileURLWithPath:@"/tmp/MyDocument.txt"];
        [k3 setCompletedUnitCount:250];
        show("kindfile-copying", k3);

        NSProgress *k4 = [NSProgress progressWithTotalUnitCount:2048];
        k4.kind = NSProgressKindFile;
        k4.fileOperationKind = NSProgressFileOperationKindCopying;
        k4.fileURL = [NSURL fileURLWithPath:@"/tmp/Big.bin"];
        k4.estimatedTimeRemaining = @90;
        [k4 setCompletedUnitCount:1024];
        show("kindfile-copying-est", k4);

        NSProgress *u = [[NSProgress alloc] initWithParent:nil userInfo:@{@"k": @"v"}];
        printf("initparent ui-k=%s total=%lld\n", [[u.userInfo objectForKey:@"k"] UTF8String], (long long)u.totalUnitCount);
        [u setUserInfoObject:@"hello" forKey:@"mykey"];
        printf("ui-mykey=%s count=%lu\n", [[u.userInfo objectForKey:@"mykey"] UTF8String], (unsigned long)[u.userInfo count]);
        [u setUserInfoObject:nil forKey:@"mykey"];
        printf("ui-after-nil mykey=%s count=%lu\n", u.userInfo[@"mykey"] ? "set" : "(nil)", (unsigned long)[u.userInfo count]);
    }
    return 0;
}

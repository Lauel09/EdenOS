/* SPDX-License-Identifier: MPL-2.0
 * HB-P8-DSK-1-probe.m -- Cross-process Pasteboard Promises & Drag-and-Drop
 * verification probe for EdenOS Phase 8 (P8-DSK-1).
 */

#import <Foundation/Foundation.h>
#import <Foundation/NSOperationQueue.h>
#import <AppKit/AppKit.h>
#import <AppKit/NSDragging.h>
#import <AppKit/NSDraggingManager.h>
#import <SkyLight/SkyLight.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <pthread.h>

#include "CoreServices/pboard/pboard_proto.h"

static uint64_t now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)tv.tv_usec / 1000ULL;
}

static void write_text_file(const char *path, const char *text) {
    FILE *fp = fopen(path, "w");
    if (fp) {
        fputs(text, fp);
        fclose(fp);
    }
}

static int read_int_file(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp)
        return -1;
    int v = -1;
    (void)fscanf(fp, "%d", &v);
    fclose(fp);
    return v;
}

static int wait_for_file(const char *path, int timeout_ms) {
    uint64_t end = now_ms() + (uint64_t)timeout_ms;
    struct stat st;
    while (now_ms() < end) {
        if (stat(path, &st) == 0)
            return 1;
        usleep(20000);
    }
    return 0;
}

/* ========================================================================= */
/* Lazy Promise Provider                                                     */
/* ========================================================================= */

@interface TestPromiseProvider : NSObject <NSPasteboardItemDataProvider> {
    NSString *_countPath;
    NSString *_payload;
    int _calls;
}
- (id)initWithCountPath:(NSString *)path payload:(NSString *)payload;
@end

@implementation TestPromiseProvider
- (id)initWithCountPath:(NSString *)path payload:(NSString *)payload {
    if ((self = [super init])) {
        _countPath = [path copy];
        _payload = [payload copy];
        _calls = 0;
        write_text_file([_countPath UTF8String], "0\n");
    }
    return self;
}
- (void)dealloc {
    [_countPath release];
    [_payload release];
    [super dealloc];
}
- (void)pasteboard:(NSPasteboard *)pasteboard
              item:(NSPasteboardItem *)item
provideDataForType:(NSPasteboardType)type {
    (void)pasteboard;
    _calls++;
    char buf[32];
    snprintf(buf, sizeof(buf), "%d\n", _calls);
    write_text_file([_countPath UTF8String], buf);
    [item setData:[_payload dataUsingEncoding:NSUTF8StringEncoding] forType:type];
}
@end

static int run_promise_provider_mode(const char *boardName, const char *readyPath,
                                     const char *countPath, const char *payload) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSPasteboard *pb = [NSPasteboard pasteboardWithName:[NSString stringWithUTF8String:boardName]];
    [pb clearContents];

    NSPasteboardItem *item1 = [[[NSPasteboardItem alloc] init] autorelease];
    TestPromiseProvider *prov1 = [[[TestPromiseProvider alloc]
        initWithCountPath:[NSString stringWithUTF8String:countPath]
                  payload:[NSString stringWithUTF8String:payload]] autorelease];
    [item1 setString:@"item1-eager" forType:NSPasteboardTypeString];
    [item1 setDataProvider:prov1 forTypes:[NSArray arrayWithObject:@"org.edenos.test.lazy"]];

    NSPasteboardItem *item2 = [[[NSPasteboardItem alloc] init] autorelease];
    TestPromiseProvider *prov2 = [[[TestPromiseProvider alloc]
        initWithCountPath:@"/tmp/p8dsk1-item2.count"
                  payload:@"ITEM2-PROMISED-DATA"] autorelease];
    [item2 setString:@"item2-eager" forType:NSPasteboardTypeString];
    [item2 setDataProvider:prov2 forTypes:[NSArray arrayWithObject:@"org.edenos.test.lazy"]];

    BOOL ok = [pb writeObjects:[NSArray arrayWithObjects:item1, item2, nil]];
    if (!ok) {
        fprintf(stderr, "P8-DSK-1 FAIL promise_provider writeObjects failed\n");
        [pool drain];
        return 1;
    }
    write_text_file(readyPath, "READY\n");
    /* Stay alive to serve reverse Mach callbacks until killed by parent. */
    for (int i = 0; i < 300; i++) {
        usleep(100000);
    }
    [pool drain];
    return 0;
}

/* ========================================================================= */
/* Cross-Process Drag Destination                                            */
/* ========================================================================= */

@interface TestDropView : NSView <NSDraggingDestination> {
    int _enteredCount;
    int _updatedCount;
    int _performedCount;
    int _concludedCount;
    NSString *_receivedContent;
    NSString *_receivedFileName;
    NSString *_donePath;
}
- (id)initWithFrame:(NSRect)frame donePath:(NSString *)donePath;
@end

@implementation TestDropView

- (id)initWithFrame:(NSRect)frame donePath:(NSString *)donePath {
    if ((self = [super initWithFrame:frame])) {
        _donePath = [donePath copy];
        NSMutableArray *types = [NSMutableArray arrayWithArray:[NSFilePromiseReceiver readableDraggedTypes]];
        [types addObject:NSPasteboardTypeString];
        [self registerForDraggedTypes:types];
    }
    return self;
}

- (void)dealloc {
    [_receivedContent release];
    [_receivedFileName release];
    [_donePath release];
    [super dealloc];
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    (void)sender;
    _enteredCount++;
    return NSDragOperationCopy;
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    (void)sender;
    _updatedCount++;
    return NSDragOperationCopy;
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
}

- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    return YES;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    _performedCount++;
    NSPasteboard *pb = [sender draggingPasteboard];
    NSArray *receivers = [pb readObjectsForClasses:[NSArray arrayWithObject:[NSFilePromiseReceiver class]]
                                           options:nil];
    if ([receivers count] == 0) {
        fprintf(stderr, "P8-DSK-1-DEST: no NSFilePromiseReceiver on drag pasteboard\n");
        return NO;
    }
    mkdir("/tmp/p8dsk1-drop", 0755);
    NSURL *destDir = [NSURL fileURLWithPath:@"/tmp/p8dsk1-drop"];
    NSFilePromiseReceiver *recv = [receivers objectAtIndex:0];

    __block BOOL gotFile = NO;
    [recv receivePromisedFilesAtDestination:destDir
                                    options:nil
                             operationQueue:nil
                                     reader:^(NSURL *fileURL, NSError *err) {
        if (err == nil && fileURL != nil) {
            NSString *path = [fileURL path];
            NSData *d = [NSData dataWithContentsOfFile:path];
            if (d != nil) {
                [_receivedContent release];
                _receivedContent = [[NSString alloc] initWithData:d encoding:NSUTF8StringEncoding];
                [_receivedFileName release];
                _receivedFileName = [[fileURL lastPathComponent] copy];
                gotFile = YES;
            }
        }
    }];
    return gotFile;
}

- (void)concludeDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    _concludedCount++;
    char buf[512];
    snprintf(buf, sizeof(buf),
             "entered=%d updated=%d performed=%d concluded=%d file=%s content=%s\n",
             _enteredCount, _updatedCount, _performedCount, _concludedCount,
             _receivedFileName ? [_receivedFileName UTF8String] : "",
             _receivedContent ? [_receivedContent UTF8String] : "");
    write_text_file([_donePath UTF8String], buf);
}

@end

static int run_drag_dest_mode(const char *readyPath, const char *donePath) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    NSRect frame = NSMakeRect(200, 200, 400, 300);
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:frame
                  styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    TestDropView *dropView = [[TestDropView alloc]
        initWithFrame:NSMakeRect(0, 0, frame.size.width, frame.size.height)
             donePath:[NSString stringWithUTF8String:donePath]];
    [[win contentView] addSubview:dropView];
    [win makeKeyAndOrderFront:nil];

    char info[128];
    snprintf(info, sizeof(info), "%u %d %d\n",
             (unsigned)[win windowNumber],
             (int)(frame.origin.x + frame.size.width * 0.5),
             (int)(frame.origin.y + frame.size.height * 0.5));
    write_text_file(readyPath, info);

    /* Wait until drop completes or timeout (30s for QEMU TCG). */
    for (int i = 0; i < 300; i++) {
        struct stat st;
        if (stat(donePath, &st) == 0) {
            usleep(100000);
            break;
        }
        usleep(100000);
    }

    [dropView release];
    [win release];
    [pool drain];
    return 0;
}

/* ========================================================================= */
/* Cross-Process Drag Source                                                 */
/* ========================================================================= */

@interface TestDragSource : NSObject <NSDraggingSource, NSFilePromiseProviderDelegate> {
    int _willBeginCount;
    int _movedCount;
    int _endedCount;
    NSDragOperation _endedOp;
    int _writePromiseCount;
}
- (int)willBeginCount;
- (int)endedCount;
- (NSDragOperation)endedOp;
- (int)writePromiseCount;
@end

@implementation TestDragSource
- (int)willBeginCount { return _willBeginCount; }
- (int)endedCount { return _endedCount; }
- (NSDragOperation)endedOp { return _endedOp; }
- (int)writePromiseCount { return _writePromiseCount; }

- (NSDragOperation)draggingSession:(NSDraggingSession *)session
sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    (void)session; (void)context;
    return NSDragOperationCopy | NSDragOperationMove;
}

- (void)draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint {
    (void)session; (void)screenPoint;
    _willBeginCount++;
}

- (void)draggingSession:(NSDraggingSession *)session movedToPoint:(NSPoint)screenPoint {
    (void)session; (void)screenPoint;
    _movedCount++;
}

- (void)draggingSession:(NSDraggingSession *)session
           endedAtPoint:(NSPoint)screenPoint
              operation:(NSDragOperation)operation {
    (void)session; (void)screenPoint;
    _endedCount++;
    _endedOp = operation;
}

- (NSString *)filePromiseProvider:(NSFilePromiseProvider *)filePromiseProvider
                  fileNameForType:(NSString *)fileType {
    (void)filePromiseProvider; (void)fileType;
    return @"hello-promise.txt";
}

- (void)filePromiseProvider:(NSFilePromiseProvider *)filePromiseProvider
          writePromiseToURL:(NSURL *)url
          completionHandler:(void (^)(NSError *errorOrNil))completionHandler {
    (void)filePromiseProvider;
    _writePromiseCount++;
    NSString *body = @"EdenOS-P8-DSK-1-promised-file-contents";
    NSError *err = nil;
    BOOL ok = [[body dataUsingEncoding:NSUTF8StringEncoding]
               writeToFile:[url path]
                   options:0
                     error:&err];
    completionHandler(ok ? nil : err);
}
@end

/* ========================================================================= */
/* Orchestrator (runs all P8-DSK-1 tests)                                    */
/* ========================================================================= */

static int run_orchestrator(const char *selfPath) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    int fails = 0;

    /* ------------------------------------------------------------------ */
    /* Test 1 & 3: Lazy cross-process promise + multi-item canonical IDs  */
    /* ------------------------------------------------------------------ */
    unlink("/tmp/p8dsk1-prov.ready");
    unlink("/tmp/p8dsk1-prov.count");
    unlink("/tmp/p8dsk1-item2.count");

    pid_t provPid = fork();
    if (provPid == 0) {
        execl(selfPath, selfPath, "--mode", "promise-provider",
              "org.edenos.test.p8dsk1.promise",
              "/tmp/p8dsk1-prov.ready",
              "/tmp/p8dsk1-prov.count",
              "LAZY-PROMISE-PAYLOAD-42", (char *)NULL);
        _exit(127);
    }

    if (!wait_for_file("/tmp/p8dsk1-prov.ready", 15000)) {
        printf("P8-DSK-1 FAIL promise_provider_ready timeout\n");
        fails++;
    } else {
        int c0 = read_int_file("/tmp/p8dsk1-prov.count");
        if (c0 == 0) {
            printf("P8-DSK-1 OK promise_not_materialized_on_write (calls=%d)\n", c0);
        } else {
            printf("P8-DSK-1 FAIL promise_not_materialized_on_write (calls=%d)\n", c0);
            fails++;
        }

        NSPasteboard *pb = [NSPasteboard pasteboardWithName:@"org.edenos.test.p8dsk1.promise"];
        NSArray *items = [pb pasteboardItems];
        if ([items count] == 2) {
            printf("P8-DSK-1 OK multi_item_count (count=%lu)\n", (unsigned long)[items count]);
        } else {
            printf("P8-DSK-1 FAIL multi_item_count (count=%lu)\n", (unsigned long)[items count]);
            fails++;
        }

        NSPasteboardItem *it1 = ([items count] >= 1) ? [items objectAtIndex:0] : nil;
        NSPasteboardItem *it2 = ([items count] >= 2) ? [items objectAtIndex:1] : nil;

        NSString *s1 = [it1 stringForType:NSPasteboardTypeString];
        NSString *s2 = [it2 stringForType:NSPasteboardTypeString];
        if ([s1 isEqualToString:@"item1-eager"] && [s2 isEqualToString:@"item2-eager"]) {
            printf("P8-DSK-1 OK multi_item_canonical_ids (item1=%s item2=%s)\n",
                   [s1 UTF8String], [s2 UTF8String]);
        } else {
            printf("P8-DSK-1 FAIL multi_item_canonical_ids (item1=%s item2=%s)\n",
                   s1 ? [s1 UTF8String] : "nil", s2 ? [s2 UTF8String] : "nil");
            fails++;
        }

        NSString *lazy1 = [it1 stringForType:@"org.edenos.test.lazy"];
        int c1 = read_int_file("/tmp/p8dsk1-prov.count");
        if ([lazy1 isEqualToString:@"LAZY-PROMISE-PAYLOAD-42"] && c1 == 1) {
            printf("P8-DSK-1 OK cross_process_lazy_promise_fulfilled (calls=%d)\n", c1);
        } else {
            printf("P8-DSK-1 FAIL cross_process_lazy_promise_fulfilled (got=%s calls=%d)\n",
                   lazy1 ? [lazy1 UTF8String] : "nil", c1);
            fails++;
        }

        /* Second read must hit pboard cache without re-invoking provider. */
        NSString *lazy1Again = [it1 stringForType:@"org.edenos.test.lazy"];
        int c2 = read_int_file("/tmp/p8dsk1-prov.count");
        if ([lazy1Again isEqualToString:@"LAZY-PROMISE-PAYLOAD-42"] && c2 == 1) {
            printf("P8-DSK-1 OK fulfilled_promise_cached (calls=%d)\n", c2);
        } else {
            printf("P8-DSK-1 FAIL fulfilled_promise_cached (got=%s calls=%d)\n",
                   lazy1Again ? [lazy1Again UTF8String] : "nil", c2);
            fails++;
        }

        NSString *lazy2 = [it2 stringForType:@"org.edenos.test.lazy"];
        if ([lazy2 isEqualToString:@"ITEM2-PROMISED-DATA"]) {
            printf("P8-DSK-1 OK multi_item_promise_isolation (item2=%s)\n", [lazy2 UTF8String]);
        } else {
            printf("P8-DSK-1 FAIL multi_item_promise_isolation (got=%s)\n",
                   lazy2 ? [lazy2 UTF8String] : "nil");
            fails++;
        }
    }
    if (provPid > 0) {
        kill(provPid, SIGKILL);
        waitpid(provPid, NULL, 0);
    }

    /* ------------------------------------------------------------------ */
    /* Test 2: MACH_NOTIFY_DEAD_NAME reaping on provider crash/SIGKILL    */
    /* ------------------------------------------------------------------ */
    unlink("/tmp/p8dsk1-dead.ready");
    unlink("/tmp/p8dsk1-dead.count");
    pid_t deadPid = fork();
    if (deadPid == 0) {
        execl(selfPath, selfPath, "--mode", "promise-provider",
              "org.edenos.test.p8dsk1.dead",
              "/tmp/p8dsk1-dead.ready",
              "/tmp/p8dsk1-dead.count",
              "NEVER-READ", (char *)NULL);
        _exit(127);
    }

    if (!wait_for_file("/tmp/p8dsk1-dead.ready", 15000)) {
        printf("P8-DSK-1 FAIL dead_provider_ready timeout\n");
        fails++;
    } else {
        kill(deadPid, SIGKILL);
        waitpid(deadPid, NULL, 0);
        usleep(200000); /* allow kernel MACH_NOTIFY_DEAD_NAME delivery to pboard */

        NSPasteboard *deadPB = [NSPasteboard pasteboardWithName:@"org.edenos.test.p8dsk1.dead"];
        uint64_t t0 = now_ms();
        NSData *d = [deadPB dataForType:@"org.edenos.test.lazy"];
        uint64_t elapsed = now_ms() - t0;
        if (d == nil && elapsed < 500) {
            printf("P8-DSK-1 OK dead_name_reaping (data=nil elapsed_ms=%llu)\n",
                   (unsigned long long)elapsed);
        } else {
            printf("P8-DSK-1 FAIL dead_name_reaping (data=%p elapsed_ms=%llu)\n",
                   (void *)d, (unsigned long long)elapsed);
            fails++;
        }
    }

    /* ------------------------------------------------------------------ */
    /* Test 3b: Raw item_id=0 -> canonical item_id=1 compatibility        */
    /* ------------------------------------------------------------------ */
    mach_port_t pbPort = MACH_PORT_NULL;
    if (pboard_client_connect(&pbPort) == KERN_SUCCESS && pbPort != MACH_PORT_NULL) {
        uint64_t cc = 0;
        const char *bname = "org.edenos.test.p8dsk1.id0";
        (void)pboard_client_open(pbPort, bname, NULL, 0, &cc);
        (void)pboard_client_clear(pbPort, bname, &cc);
        const char *val = "ID0-TO-ID1-CANONICAL";
        pb_status_t st = pboard_client_put_flavor(pbPort, bname, 0ULL, "public.utf8-plain-text",
                                                  val, strlen(val), 0);
        uint8_t *out = NULL;
        size_t outLen = 0;
        pb_status_t st2 = pboard_client_get_flavor_data(pbPort, bname, 1ULL,
                                                        "public.utf8-plain-text",
                                                        &out, &outLen, NULL);
        if (st == PB_OK && st2 == PB_OK && out != NULL &&
            outLen == strlen(val) && memcmp(out, val, outLen) == 0) {
            printf("P8-DSK-1 OK canonical_item_id_0_to_1\n");
        } else {
            printf("P8-DSK-1 FAIL canonical_item_id_0_to_1 (st=%d st2=%d len=%zu)\n",
                   (int)st, (int)st2, outLen);
            fails++;
        }
        free(out);
        mach_port_deallocate(mach_task_self(), pbPort);
    } else {
        printf("P8-DSK-1 FAIL pboard_client_connect\n");
        fails++;
    }

    /* ------------------------------------------------------------------ */
    /* Test 4: Cross-process NSDraggingSession + NSFilePromiseProvider +  */
    /*         NSFilePromiseReceiver + SkyLightServer SLS_EVT_DRAG_*      */
    /* ------------------------------------------------------------------ */
    unlink("/tmp/p8dsk1-dest.ready");
    unlink("/tmp/p8dsk1-dest.done");
    unlink("/tmp/p8dsk1-drop/hello-promise.txt");

    pid_t destPid = fork();
    if (destPid == 0) {
        execl(selfPath, selfPath, "--mode", "drag-dest",
              "/tmp/p8dsk1-dest.ready", "/tmp/p8dsk1-dest.done", (char *)NULL);
        _exit(127);
    }

    if (!wait_for_file("/tmp/p8dsk1-dest.ready", 20000)) {
        printf("P8-DSK-1 FAIL drag_dest_ready timeout\n");
        fails++;
    } else {
        unsigned destWid = 0;
        int destCX = 400, destCY = 350;
        FILE *fp = fopen("/tmp/p8dsk1-dest.ready", "r");
        if (fp) {
            (void)fscanf(fp, "%u %d %d", &destWid, &destCX, &destCY);
            fclose(fp);
        }

        [NSApplication sharedApplication];
        NSWindow *srcWin = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(20, 20, 120, 120)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [srcWin makeKeyAndOrderFront:nil];

        TestDragSource *srcDelegate = [[TestDragSource alloc] init];
        NSFilePromiseProvider *fpProv = [[NSFilePromiseProvider alloc]
            initWithFileType:@"public.plain-text" delegate:srcDelegate];
        NSDraggingItem *dragItem = [[NSDraggingItem alloc] initWithPasteboardWriter:fpProv];
        [dragItem setDraggingFrame:NSMakeRect(0, 0, 100, 40) contents:nil];

        NSDraggingSession *sess = [[srcWin contentView]
            beginDraggingSessionWithItems:[NSArray arrayWithObject:dragItem]
                                    event:nil
                                   source:srcDelegate];

        CGSConnectionID cid = SLSMainConnectionID();
        SLSDragState st;
        memset(&st, 0, sizeof(st));
        int qrc = SLSDragQueryState(cid, &st);
        if (qrc == 0 && st.active == 1 && st.session_id != 0 &&
            st.overlay_w > 0 && st.overlay_h > 0 && [srcDelegate willBeginCount] == 1) {
            printf("P8-DSK-1 OK drag_begin_overlay (sid=%u overlay=%dx%d)\n",
                   st.session_id, st.overlay_w, st.overlay_h);
        } else {
            printf("P8-DSK-1 FAIL drag_begin_overlay (rc=%d active=%u sid=%u overlay=%dx%d willBegin=%d)\n",
                   qrc, st.active, st.session_id, st.overlay_w, st.overlay_h,
                   [srcDelegate willBeginCount]);
            fails++;
        }

        /* Move over destination window center (AppKit screen coords). */
        [[NSDraggingManager draggingManager] updateDraggingSession:sess
                                                     toScreenPoint:NSMakePoint(destCX, destCY)];
        usleep(200000);
        [[NSDraggingManager draggingManager] updateDraggingSession:sess
                                                     toScreenPoint:NSMakePoint(destCX + 10, destCY + 5)];
        for (int i = 0; i < 30; i++) {
            memset(&st, 0, sizeof(st));
            (void)SLSDragQueryState(cid, &st);
            if (st.target_wid == destWid && st.accepted_op != 0 && st.events_sent >= 2)
                break;
            usleep(100000);
        }
        if (st.target_wid == destWid && st.accepted_op != 0 && st.events_sent >= 2) {
            printf("P8-DSK-1 OK drag_cross_process_enter_move (target_wid=%u op=%u events=%u)\n",
                   st.target_wid, st.accepted_op, st.events_sent);
        } else {
            printf("P8-DSK-1 FAIL drag_cross_process_enter_move (target_wid=%u want=%u op=%u events=%u)\n",
                   st.target_wid, destWid, st.accepted_op, st.events_sent);
            fails++;
        }

        /* Drop at destination window center. */
        [[NSDraggingManager draggingManager] dropDraggingSession:sess
                                                   atScreenPoint:NSMakePoint(destCX + 10, destCY + 5)];

        if (!wait_for_file("/tmp/p8dsk1-dest.done", 15000)) {
            printf("P8-DSK-1 FAIL drag_dest_drop_done timeout\n");
            fails++;
        } else {
            char doneBuf[512] = {0};
            FILE *df = fopen("/tmp/p8dsk1-dest.done", "r");
            if (df) {
                (void)fread(doneBuf, 1, sizeof(doneBuf) - 1, df);
                fclose(df);
            }
            if (strstr(doneBuf, "entered=1") &&
                strstr(doneBuf, "performed=1") &&
                strstr(doneBuf, "concluded=1") &&
                strstr(doneBuf, "file=hello-promise.txt") &&
                strstr(doneBuf, "EdenOS-P8-DSK-1-promised-file-contents")) {
                printf("P8-DSK-1 OK drag_drop_file_promise_received (%s)\n", doneBuf);
            } else {
                printf("P8-DSK-1 FAIL drag_drop_file_promise_received (%s)\n", doneBuf);
                fails++;
            }
        }

        /* Wait briefly for SLSDragEventEnd delivery back to source. */
        for (int i = 0; i < 100 && [srcDelegate endedCount] == 0; i++)
            usleep(50000);

        if ([srcDelegate endedCount] == 1 && [srcDelegate endedOp] != NSDragOperationNone &&
            [srcDelegate writePromiseCount] == 1) {
            printf("P8-DSK-1 OK drag_source_ended (op=%u writePromise=%d)\n",
                   (unsigned)[srcDelegate endedOp], [srcDelegate writePromiseCount]);
        } else {
            printf("P8-DSK-1 FAIL drag_source_ended (ended=%d op=%u writePromise=%d)\n",
                   [srcDelegate endedCount], (unsigned)[srcDelegate endedOp],
                   [srcDelegate writePromiseCount]);
            fails++;
        }

        /* Verify P8-HARM-3 invariant: opt-in blur still OFF with 0 cache bytes. */
        SLHarmonyCompositorState hst;
        memset(&hst, 0, sizeof(hst));
        if (SLSGetHarmonyCompositorState(cid, &hst) == 0 &&
            hst.enable_backdrop_blur == 0 && hst.blur_cache_bytes == 0) {
            printf("P8-DSK-1 OK p8_harm3_blur_invariant (blur=%u cache=%llu)\n",
                   hst.enable_backdrop_blur, (unsigned long long)hst.blur_cache_bytes);
        } else {
            printf("P8-DSK-1 FAIL p8_harm3_blur_invariant (blur=%u cache=%llu)\n",
                   hst.enable_backdrop_blur, (unsigned long long)hst.blur_cache_bytes);
            fails++;
        }

        [dragItem release];
        [fpProv release];
        [srcDelegate release];
        [srcWin release];
    }

    if (destPid > 0) {
        int status = 0;
        if (waitpid(destPid, &status, WNOHANG) == 0) {
            kill(destPid, SIGTERM);
            waitpid(destPid, &status, 0);
        }
    }

    [pool drain];
    printf("P8-DSK-1-PROBE FAILS=%d\n", fails);
    return (fails == 0) ? 0 : 1;
}

static int run_read_general_mode(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    NSString *s = [pb stringForType:NSPasteboardTypeString];
    if (s != nil) {
        fputs([s UTF8String], stdout);
        [pool drain];
        return 0;
    }
    [pool drain];
    return 1;
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "--mode") == 0) {
        if (strcmp(argv[2], "promise-provider") == 0 && argc >= 7) {
            return run_promise_provider_mode(argv[3], argv[4], argv[5], argv[6]);
        }
        if (strcmp(argv[2], "drag-dest") == 0 && argc >= 5) {
            return run_drag_dest_mode(argv[3], argv[4]);
        }
        if (strcmp(argv[2], "read-general") == 0) {
            return run_read_general_mode();
        }
    }
    return run_orchestrator(argv[0]);
}

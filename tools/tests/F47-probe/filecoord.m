// SPDX-License-Identifier: MPL-2.0
// F47 differential probe: NSFileCoordinator / NSFileAccessIntent / NSFilePresenter.
// Runs on the macOS host and in the guest; output must match line for line.
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdarg.h>

static void out(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSString *s = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    printf("%s\n", [s UTF8String]);
    fflush(stdout);
}

static void tryOut(NSString *tag, void (^b)(void)) {
    @try {
        b();
    } @catch (NSException *e) {
        out(@"%@ EXC %@", tag, [e name]);
    }
}

static NSString *errStr(NSError *e) {
    if (e == nil) return @"nil";
    return [NSString stringWithFormat:@"%@/%ld", [e domain], (long)[e code]];
}

static NSString *tail(NSString *s, NSString *sep) {
    NSRange r = [s rangeOfString:sep options:NSBackwardsSearch];
    if (r.location == NSNotFound) return s;
    return [s substringFromIndex:r.location + r.length];
}

@interface MockPresenter : NSObject <NSFilePresenter> {
    NSURL *_url;
    NSOperationQueue *_queue;
    NSMutableArray *_log;
    BOOL _save, _reader, _writer, _accommodate, _didMove, _subitemMoved, _didChange;
}
- (instancetype)initWithURL:(NSURL *)url queue:(NSOperationQueue *)q;
- (NSArray *)log;
- (void)setSave:(BOOL)v reader:(BOOL)r writer:(BOOL)w accommodate:(BOOL)a;
@end

@implementation MockPresenter
- (instancetype)initWithURL:(NSURL *)url queue:(NSOperationQueue *)q {
    self = [super init];
    _url = [url copy];
    _queue = [q retain];
    _log = [[NSMutableArray alloc] init];
    return self;
}
- (void)dealloc {
    [_url release];
    [_queue release];
    [_log release];
    [super dealloc];
}
- (NSURL *)presentedItemURL { return _url; }
- (NSOperationQueue *)presentedItemOperationQueue { return _queue; }
- (NSArray *)log {
    @synchronized (_log) { return [[_log copy] autorelease]; }
}
- (void)setSave:(BOOL)v reader:(BOOL)r writer:(BOOL)w accommodate:(BOOL)a {
    _save = v; _reader = r; _writer = w; _accommodate = a;
}
- (void)_add:(NSString *)s {
    BOOL onq = ([NSOperationQueue currentQueue] == _queue);
    @synchronized (_log) { [_log addObject:[NSString stringWithFormat:@"%@%@", s, onq ? @"" : @"-offq"]]; }
}
- (void)savePresentedItemChangesWithCompletionHandler:(void (^)(NSError *))completionHandler {
    if (!_save) return;
    [self _add:@"save"];
    completionHandler(nil);
}
- (void)relinquishPresentedItemToReader:(void (^)(void (^)(void)))reader {
    if (!_reader) return;
    [self _add:@"relinquish-reader"];
    reader(^{ [self _add:@"reacquire-reader"]; });
}
- (void)relinquishPresentedItemToWriter:(void (^)(void (^)(void)))writer {
    if (!_writer) return;
    [self _add:@"relinquish-writer"];
    writer(^{ [self _add:@"reacquire-writer"]; });
}
- (void)accommodatePresentedItemDeletionWithCompletionHandler:(void (^)(NSError *))completionHandler {
    if (!_accommodate) return;
    [self _add:@"accommodate-deletion"];
    completionHandler(nil);
}
- (void)presentedItemDidMoveToURL:(NSURL *)newURL {
    if (!_didMove) return;
    [self _add:@"did-move"];
    _url = [newURL copy];
}
- (void)presentedSubitemAtURL:(NSURL *)oldURL didMoveToURL:(NSURL *)newURL {
    if (!_subitemMoved) return;
    [self _add:@"subitem-moved"];
}
- (void)presentedItemDidChange {
    if (!_didChange) return;
    [self _add:@"did-change"];
}
@end

static NSString *joinLog(NSArray *a) {
    return [a count] ? [a componentsJoinedByString:@","] : @"-";
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *base = [NSTemporaryDirectory() stringByAppendingPathComponent:@"f47fc"];
    NSFileManager *fm = [NSFileManager defaultManager];
    [fm removeItemAtPath:base error:NULL];
    [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *p1 = [base stringByAppendingPathComponent:@"a.txt"];
    NSString *p2 = [base stringByAppendingPathComponent:@"b.txt"];
    [@"hello" writeToFile:p1 atomically:NO encoding:NSUTF8StringEncoding error:NULL];
    [@"world" writeToFile:p2 atomically:NO encoding:NSUTF8StringEncoding error:NULL];
    NSURL *u1 = [NSURL fileURLWithPath:p1];
    NSURL *u2 = [NSURL fileURLWithPath:p2];

    out(@"== basics ==");
    NSFileCoordinator *c1 = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    NSFileCoordinator *c2 = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    NSString *purpose = [c1 purposeIdentifier];
    out(@"purpose nonEmpty=%d equal12=%d equal11=%d",
        [purpose length] > 0, [[c2 purposeIdentifier] isEqual:purpose],
        [[c1 purposeIdentifier] isEqual:purpose]);
    tryOut(@"purpose-set", ^{
        [c1 setPurposeIdentifier:@"com.example.p1"];
        out(@"purpose-set ok=%@", [c1 purposeIdentifier]);
    });
    tryOut(@"purpose-again", ^{ [c1 setPurposeIdentifier:@"com.example.p2"]; });

    __block BOOL called = NO;
    __block NSURL *seen = nil;
    NSError *err = nil;
    [c2 coordinateReadingItemAtURL:u1 options:0 error:&err byAccessor:^(NSURL *newURL) {
        called = YES; seen = [newURL retain];
    }];
    out(@"read called=%d err=%@ same=%d exists=%d", called, errStr(err),
        [seen.path isEqualToString:p1], [fm fileExistsAtPath:[seen path]]);
    [seen release];

    called = NO; err = nil;
    [c2 coordinateWritingItemAtURL:u2 options:0 error:&err byAccessor:^(NSURL *newURL) {
        called = YES; [@"x" writeToFile:[newURL path] atomically:NO encoding:NSUTF8StringEncoding error:NULL];
    }];
    out(@"write called=%d err=%@ content=%@", called, errStr(err),
        [NSString stringWithContentsOfFile:p2 encoding:NSUTF8StringEncoding error:NULL]);

    err = nil;
    [c2 coordinateReadingItemAtURL:nil options:0 error:&err byAccessor:^(NSURL *newURL) { called = YES; }];
    out(@"nil-url err=%@", errStr(err));
    err = nil;
    [c2 coordinateReadingItemAtURL:u2 options:0 error:&err byAccessor:^(NSURL *newURL) { }];

    NSString *missing = [base stringByAppendingPathComponent:@"missing.txt"];
    err = nil; called = NO;
    [c2 coordinateReadingItemAtURL:[NSURL fileURLWithPath:missing] options:0 error:&err byAccessor:^(NSURL *newURL) { called = YES; }];
    out(@"missing-url called=%d err=%@", called, errStr(err));

    NSString *link = [base stringByAppendingPathComponent:@"link.txt"];
    [fm createSymbolicLinkAtPath:link withDestinationPath:p1 error:NULL];
    err = nil; seen = nil;
    [c2 coordinateReadingItemAtURL:[NSURL fileURLWithPath:link] options:NSFileCoordinatorReadingResolvesSymbolicLink error:&err byAccessor:^(NSURL *newURL) { seen = [newURL retain]; }];
    out(@"symlink resolved=%@ err=%@", [tail(seen.path, @"/") retain] ? tail(seen.path, @"/") : @"nil", errStr(err));
    [seen release]; seen = nil;
    err = nil;
    [c2 coordinateReadingItemAtURL:[NSURL fileURLWithPath:link] options:0 error:&err byAccessor:^(NSURL *newURL) { seen = [newURL retain]; }];
    out(@"symlink plain=%@ err=%@", tail(seen.path, @"/"), errStr(err));
    [seen release];

    out(@"== intents ==");
    NSFileAccessIntent *ri = [NSFileAccessIntent readingIntentWithURL:u1 options:0];
    NSFileAccessIntent *wi = [NSFileAccessIntent writingIntentWithURL:u2 options:0];
    out(@"intent read url=%@ write url=%@", [tail([ri URL].path, @"/") isEqualToString:@"a.txt"] ? @"a.txt" : @"?",
        [tail([wi URL].path, @"/") isEqualToString:@"b.txt"] ? @"b.txt" : @"?");
    NSOperationQueue *aq = [[NSOperationQueue alloc] init];
    [aq setMaxConcurrentOperationCount:1];
    __block BOOL acalled = NO;
    __block NSError *aerr = nil;
    [c2 coordinateAccessWithIntents:[NSArray arrayWithObjects:ri, wi, nil] queue:aq byAccessor:^(NSError *e) {
        acalled = YES;
        aerr = [e retain];
        out(@"intent accessor onq=%d", [NSOperationQueue currentQueue] == aq);
    }];
    [aq waitUntilAllOperationsAreFinished];
    out(@"intent called=%d err=%@", acalled, errStr(aerr));
    [aerr release];

    out(@"== presenters ==");
    NSOperationQueue *pq = [[NSOperationQueue alloc] init];
    [pq setMaxConcurrentOperationCount:1];
    MockPresenter *pres = [[MockPresenter alloc] initWithURL:u1 queue:pq];
    [pres setSave:YES reader:YES writer:YES accommodate:YES];
    [NSFileCoordinator addFilePresenter:pres];
    NSArray *ps = [NSFileCoordinator filePresenters];
    out(@"presenters count=%d contains=%d", (int)[ps count], [ps containsObject:pres]);

    err = nil;
    [c2 coordinateReadingItemAtURL:u1 options:0 error:&err byAccessor:^(NSURL *newURL) {}];
    [pq waitUntilAllOperationsAreFinished];
    out(@"read-pres err=%@ log=%@", errStr(err), joinLog([pres log]));

    err = nil;
    [c2 coordinateReadingItemAtURL:u1 options:NSFileCoordinatorReadingWithoutChanges error:&err byAccessor:^(NSURL *newURL) {}];
    [pq waitUntilAllOperationsAreFinished];
    out(@"read-nowait-pres err=%@ log=%@", errStr(err), joinLog([pres log]));

    err = nil;
    [c2 coordinateWritingItemAtURL:u1 options:0 error:&err byAccessor:^(NSURL *newURL) {}];
    [pq waitUntilAllOperationsAreFinished];
    out(@"write-pres err=%@ log=%@", errStr(err), joinLog([pres log]));

    err = nil;
    [c2 coordinateWritingItemAtURL:u1 options:NSFileCoordinatorWritingForDeleting error:&err byAccessor:^(NSURL *newURL) {}];
    [pq waitUntilAllOperationsAreFinished];
    out(@"delete-pres err=%@ log=%@", errStr(err), joinLog([pres log]));

    MockPresenter *pres2 = [[MockPresenter alloc] initWithURL:u1 queue:pq];
    NSFileCoordinator *c3 = [[NSFileCoordinator alloc] initWithFilePresenter:pres2];
    err = nil;
    [c3 coordinateReadingItemAtURL:u1 options:0 error:&err byAccessor:^(NSURL *newURL) {}];
    [pq waitUntilAllOperationsAreFinished];
    out(@"self-pres err=%@ log=%@", errStr(err), joinLog([pres2 log]));

    out(@"== reentrancy ==");
    err = nil;
    __block NSString *inner = nil;
    [c2 coordinateReadingItemAtURL:u1 options:0 error:&err byAccessor:^(NSURL *newURL) {
        NSError *e2 = nil;
        [c2 coordinateWritingItemAtURL:u1 options:0 error:&e2 byAccessor:^(NSURL *w) {
            inner = [NSString stringWithFormat:@"write err=%@", errStr(e2)];
        }];
    }];
    out(@"nested same-coordinator err=%@ inner=%@", errStr(err), inner);

    out(@"== move ==");
    [pres setSave:NO reader:NO writer:NO accommodate:NO];
    [c2 coordinateWritingItemAtURL:u1 options:NSFileCoordinatorWritingForMoving error:&err byAccessor:^(NSURL *newURL) {
        [c2 itemAtURL:u1 willMoveToURL:u2];
        [c2 itemAtURL:u1 didMoveToURL:u2];
    }];
    [pq waitUntilAllOperationsAreFinished];
    out(@"move err=%@ log=%@", errStr(err), joinLog([pres log]));

    out(@"== batch ==");
    __block BOOL batchCalled = NO;
    __block BOOL inBatch = NO;
    err = nil;
    [c2 prepareForReadingItemsAtURLs:[NSArray arrayWithObject:u1] options:0 writingItemsAtURLs:[NSArray arrayWithObject:u2] options:0 error:&err byAccessor:^(void (^completionHandler)(void)) {
        batchCalled = YES;
        NSError *e3 = nil;
        [c2 coordinateReadingItemAtURL:u1 options:0 error:&e3 byAccessor:^(NSURL *u) { inBatch = YES; }];
        out(@"batch inner called=%d err=%@", inBatch, errStr(e3));
        completionHandler();
    }];
    out(@"batch outer called=%d err=%@", batchCalled, errStr(err));

    out(@"== cancel ==");
    NSFileCoordinator *c4 = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    [c4 cancel];
    called = NO; err = nil;
    [c4 coordinateReadingItemAtURL:u1 options:0 error:&err byAccessor:^(NSURL *u) { called = YES; }];
    out(@"cancel called=%d err=%@", called, errStr(err));

    [NSFileCoordinator removeFilePresenter:pres];
    [NSFileCoordinator removeFilePresenter:pres2];
    out(@"remove count=%d", (int)[[NSFileCoordinator filePresenters] count]);

    [pres release];
    [pres2 release];
    [c1 release]; [c2 release]; [c3 release]; [c4 release];
    [pq release]; [aq release];
    [fm removeItemAtPath:base error:NULL];
    [pool release];
    return 0;
}

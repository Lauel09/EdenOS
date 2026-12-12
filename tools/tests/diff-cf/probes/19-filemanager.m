#import <Foundation/Foundation.h>
#import "probeutil.h"
#include <unistd.h>

static NSString *basePath(void) {
    return [NSTemporaryDirectory() stringByAppendingPathComponent:
        [NSString stringWithFormat:@"diffcf-fm-%d", (int)getpid()]];
}

static void printErr(const char *tag, NSError *err) {
    printf("%s nil=%d domain=%s code=%ld\n", tag, err == nil,
        err ? [[err domain] UTF8String] : "-", err ? (long)[err code] : -1);
}

int main(void) {
    @autoreleasepool {
        NSFileManager *fm = [NSFileManager defaultManager];
        NSError *err = nil;
        printf("default same=%d\n", fm == [NSFileManager defaultManager]);
        BOOL isDir = 0;
        printf("root exists=%d isdir=%d\n", [fm fileExistsAtPath:@"/" isDirectory:&isDir], isDir);
        printf("missing exists=%d\n", [fm fileExistsAtPath:@"/nonexistent-diffcf-path"]);

        NSString *base = basePath();
        [fm removeItemAtPath:base error:NULL];
        err = nil;
        BOOL mk = [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:&err];
        printf("mkdir ok=%d errNil=%d\n", mk, err == nil);
        isDir = 0;
        printf("mkdir exists=%d isdir=%d\n", [fm fileExistsAtPath:base isDirectory:&isDir], isDir);
        err = nil;
        BOOL mk2 = [fm createDirectoryAtPath:base withIntermediateDirectories:YES attributes:nil error:&err];
        printf("mkdir2 ok=%d code=%ld\n", mk2, err ? (long)[err code] : -1);

        NSString *f1 = [base stringByAppendingPathComponent:@"one.txt"];
        NSString *f2 = [base stringByAppendingPathComponent:@"two.txt"];
        NSString *f3 = [base stringByAppendingPathComponent:@"three.txt"];
        err = nil;
        BOOL wr = [@"hello" writeToFile:f1 atomically:YES encoding:NSUTF8StringEncoding error:&err];
        printf("write ok=%d errNil=%d\n", wr, err == nil);
        printf("read eq=%d\n", [[NSString stringWithContentsOfFile:f1 encoding:NSUTF8StringEncoding error:NULL] isEqual:@"hello"]);
        printf("readable=%d writable=%d executable=%d\n", [fm isReadableFileAtPath:f1],
            [fm isWritableFileAtPath:f1], [fm isExecutableFileAtPath:f1]);
        NSDictionary *attrs = [fm attributesOfItemAtPath:f1 error:&err];
        printf("attrs type=%d size=%lu\n", [[attrs objectForKey:NSFileType] isEqual:NSFileTypeRegular],
            (unsigned long)[[attrs objectForKey:NSFileSize] unsignedLongValue]);
        NSDictionary *dattrs = [fm attributesOfItemAtPath:base error:NULL];
        printf("dattrs isdir=%d\n", [[dattrs objectForKey:NSFileType] isEqual:NSFileTypeDirectory]);

        BOOL cf = [fm createFileAtPath:f2 contents:[@"abc" dataUsingEncoding:NSUTF8StringEncoding] attributes:nil];
        printf("createFile ok=%d size=%lu\n", cf,
            (unsigned long)[[[fm attributesOfItemAtPath:f2 error:NULL] objectForKey:NSFileSize] unsignedLongValue]);

        err = nil;
        BOOL cp = [fm copyItemAtPath:f1 toPath:f3 error:&err];
        printf("copy ok=%d errNil=%d same=%d\n", cp, err == nil,
            [[NSData dataWithContentsOfFile:f1] isEqual:[NSData dataWithContentsOfFile:f3]]);
        NSString *f4 = [base stringByAppendingPathComponent:@"four.txt"];
        err = nil;
        BOOL mv = [fm moveItemAtPath:f3 toPath:f4 error:&err];
        printf("move ok=%d errNil=%d srcGone=%d dstEq=%d\n", mv, err == nil,
            ![fm fileExistsAtPath:f3],
            [[NSString stringWithContentsOfFile:f4 encoding:NSUTF8StringEncoding error:NULL] isEqual:@"hello"]);

        NSArray *names = [fm contentsOfDirectoryAtPath:base error:NULL];
        printf("contents count=%lu sorted=%s\n", (unsigned long)[names count],
            [[[names sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","] UTF8String]);
        NSMutableArray *walked = [NSMutableArray array];
        NSDirectoryEnumerator *e = [fm enumeratorAtPath:base];
        NSString *item = nil;
        while ((item = [e nextObject]) != nil)
            [walked addObject:item];
        printf("enum count=%lu sorted=%s\n", (unsigned long)[walked count],
            [[[walked sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","] UTF8String]);

        err = nil;
        BOOL rm = [fm removeItemAtPath:f2 error:&err];
        printf("remove ok=%d errNil=%d gone=%d\n", rm, err == nil, ![fm fileExistsAtPath:f2]);
        err = nil;
        BOOL rm2 = [fm removeItemAtPath:f2 error:&err];
        printf("remove2 ok=%d ", rm2);
        printErr("err", err);
        err = nil;
        [fm attributesOfItemAtPath:f2 error:&err];
        printErr("missingAttr", err);

        [fm removeItemAtPath:base error:NULL];
        printf("cleanup exists=%d\n", [fm fileExistsAtPath:base]);
    }
    return 0;
}

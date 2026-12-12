#import <Foundation/Foundation.h>
int main(void) {
    @autoreleasepool {
        NSURL *u = [NSURL URLWithString:@"https://user@example.com:8080/a/b/../c?q=1&r=hello%20world#frag"];
        printf("abs %s\n", [[u absoluteString] UTF8String]);
        printf("scheme %s host %s port %ld user %s\n", [[u scheme] UTF8String], [[u host] UTF8String], (long)[u port].integerValue, [[u user] UTF8String]);
        printf("path %s query %s frag %s\n", [[u path] UTF8String], [[u query] UTF8String], [[u fragment] UTF8String]);
        printf("std %s\n", [[[u standardizedURL] absoluteString] UTF8String]);
        NSURL *v6 = [NSURL URLWithString:@"http://[2001:db8::1]:81/x"];
        printf("v6 host %s port %ld path %s\n", [[v6 host] UTF8String], (long)[v6 port].integerValue, [[v6 path] UTF8String]);
        NSURL *f = [NSURL fileURLWithPath:@"/tmp/../tmp/a.txt"];
        printf("file %s isFile %d std %s name %s ext %s\n", [[f absoluteString] UTF8String], [f isFileURL], [[[f standardizedURL] absoluteString] UTF8String], [[f lastPathComponent] UTF8String], [[f pathExtension] UTF8String]);
        printf("comps %s\n", [[[f pathComponents] componentsJoinedByString:@"|"] UTF8String]);
        NSURL *rel = [NSURL URLWithString:@"../up" relativeToURL:[NSURL URLWithString:@"https://ex.com/a/b/c"]];
        printf("rel %s abs %s\n", [[rel relativeString] UTF8String], [[[rel absoluteURL] absoluteString] UTF8String]);
        NSURL *app = [NSURL URLWithString:@"d" relativeToURL:[NSURL URLWithString:@"https://ex.com/a/b/"]];
        printf("app %s\n", [[[app absoluteURL] absoluteString] UTF8String]);
        NSURL *np = [NSURL URLWithString:@"https://ex.com/"];
        NSURL *ep = [NSURL URLWithString:@"https://ex.com"];
        printf("noport %d empty %d badNil %d\n", [np port] == nil, [[ep path] length] == 0, [NSURL URLWithString:@"ht tp://bad url"] == nil);
        NSURL *qp = [NSURL URLWithString:@"https://ex.com/?a=1&b=2"];
        printf("query %s\n", [[qp query] UTF8String]);
    }
    return 0;
}

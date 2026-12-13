#import <Foundation/Foundation.h>

static void dump(NSURLComponents *c, const char *tag) {
    if (c == nil) {
        printf("%s nil\n", tag);
        return;
    }
    printf("%s scheme=%s user=%s pass=%s host=%s port=%s path=%s query=%s frag=%s\n",
        tag,
        c.scheme ? [c.scheme UTF8String] : "(nil)",
        c.user ? [c.user UTF8String] : "(nil)",
        c.password ? [c.password UTF8String] : "(nil)",
        c.host ? [c.host UTF8String] : "(nil)",
        c.port ? [[c.port stringValue] UTF8String] : "(nil)",
        c.path ? [c.path UTF8String] : "(nil)",
        c.query ? [c.query UTF8String] : "(nil)",
        c.fragment ? [c.fragment UTF8String] : "(nil)");
    printf("%s enc path=%s query=%s string=%s\n", tag,
        c.percentEncodedPath ? [c.percentEncodedPath UTF8String] : "(nil)",
        c.percentEncodedQuery ? [c.percentEncodedQuery UTF8String] : "(nil)",
        c.string ? [c.string UTF8String] : "(nil)");
}

int main(void) {
    @autoreleasepool {
        dump([[NSURLComponents alloc] initWithString:@"https://user:pass@example.com:8080/a/b%20c?x=1&y=two#frag"], "full");
        dump([[NSURLComponents alloc] initWithString:@"mailto:foo@example.com"], "mailto");
        dump([[NSURLComponents alloc] initWithString:@"HTTP://Example.COM/Path"], "case");
        dump([[NSURLComponents alloc] initWithString:@"http://[::1]:80/"], "ipv6");
        dump([[NSURLComponents alloc] initWithString:@"file:///tmp/a b"], "file-space");
        dump([[NSURLComponents alloc] initWithString:@""], "empty");
        dump([[NSURLComponents alloc] initWithString:@"http://exa mple.com/"], "bad-space");
        dump([[NSURLComponents alloc] initWithString:@"http://x/%zz"], "bad-pct");

        NSURLComponents *q = [NSURLComponents componentsWithString:@"http://h/p?x=1&y=two&flag&e=&a=b=c"];
        NSArray *items = [q queryItems];
        printf("items %lu:", (unsigned long)[items count]);
        for (NSURLQueryItem *it in items)
            printf(" [%s=%s]", [[it name] UTF8String], [it value] ? [[it value] UTF8String] : "(nil)");
        printf("\n");
        NSURLQueryItem *ni = [NSURLQueryItem queryItemWithName:@"k v" value:@"a&b"];
        printf("item %s %s\n", [[ni name] UTF8String], [[ni value] UTF8String]);
        [q setQueryItems:@[ni, [NSURLQueryItem queryItemWithName:@"z" value:nil]]];
        printf("setitems query=%s enc=%s\n",
            [q query] ? [[q query] UTF8String] : "(nil)",
            [q percentEncodedQuery] ? [[q percentEncodedQuery] UTF8String] : "(nil)");

        NSURLComponents *m = [[NSURLComponents alloc] init];
        m.scheme = @"http";
        m.host = @"example.com";
        m.path = @"/a b/c";
        m.query = @"q=1 2";
        m.fragment = @"frag ment";
        dump(m, "built");
        NSURLComponents *u = [NSURLComponents componentsWithURL:[NSURL URLWithString:@"https://h:42/p?q#f"] resolvingAgainstBaseURL:NO];
        dump(u, "fromurl");
        NSURLComponents *rel = [NSURLComponents componentsWithURL:[NSURL URLWithString:@"/x/y"] resolvingAgainstBaseURL:YES];
        dump(rel, "relresolve");
        m.port = @8080;
        printf("port %s\n", [[m.port stringValue] UTF8String]);
        m.port = nil;
        printf("portnil %d\n", m.port == nil);
        NSURLComponents *uc = [NSURLComponents componentsWithString:@"https://user:pass@example.com:8080/a/b%20c?x=1#frag"];
        printf("url %s\n", [[[uc URL] absoluteString] UTF8String] ?: "(nil)");
        @try {
            m.scheme = @"1bad";
            printf("badscheme ok %s\n", [[m scheme] UTF8String]);
        } @catch (NSException *e) {
            printf("badscheme throw %s\n", [[e name] UTF8String]);
        }
        @try {
            m.port = @(-1);
            printf("badport ok %s\n", [[m.port stringValue] UTF8String]);
        } @catch (NSException *e) {
            printf("badport throw %s\n", [[e name] UTF8String]);
        }
    }
    return 0;
}

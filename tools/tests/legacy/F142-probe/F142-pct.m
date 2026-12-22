/* SPDX-License-Identifier: MPL-2.0 */
/* F142 focused differential probe: percent-decoding parity in NSString/NSURL.
   Each case runs in a forked child; run on the host Mac and in the guest,
   outputs must match line by line. */
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>

typedef struct { const char *name; void (*fn)(void); } F142PctCase;

static void run_case(const char *name, void (*fn)(void)) {
    int fds[2];
    if (pipe(fds) != 0) { printf("== %s PIPE-FAIL\n", name); return; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 1);
        close(fds[1]);
        setvbuf(stdout, NULL, _IONBF, 0);
        alarm(10);
        @try { fn(); }
        @catch (NSException *e) { printf("EXC %s\n", [[e name] UTF8String]); }
        @catch (id e) { printf("EXC other\n"); }
        fflush(stdout);
        _exit(0);
    }
    close(fds[1]);
    static char buf[65536];
    size_t total = 0;
    int status = 0;
    ssize_t n;
    while (total + 1 < sizeof(buf) && (n = read(fds[0], buf + total, sizeof(buf) - 1 - total)) > 0)
        total += (size_t)n;
    close(fds[0]);
    waitpid(pid, &status, 0);
    buf[total] = 0;
    printf("== %s\n", name);
    fputs(buf, stdout);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        printf("!! %s status=%d\n", name,
               WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status));
    fflush(stdout);
}

static const char *str_or_nil(NSString *s) {
    return s == nil ? "(nil)" : [s UTF8String];
}

static void c_remove(void) {
    const char *in[] = {"a%20b%2Fc", "%41%42", "caf%C3%A9", "%2520", "a+b",
                        "%25", "", "plain", "%C3%A9%20x"};
    for (int i = 0; i < 9; i++) {
        NSString *s = [NSString stringWithUTF8String:in[i]];
        printf("[%s] -> [%s]\n", in[i], str_or_nil([s stringByRemovingPercentEncoding]));
    }
}

static void c_remove_bad(void) {
    const char *in[] = {"%zz", "%2", "abc%", "%FF", "%C3", "%80", "%E9", "100% off"};
    for (int i = 0; i < 8; i++) {
        NSString *s = [NSString stringWithUTF8String:in[i]];
        printf("[%s] -> [%s]\n", in[i], str_or_nil([s stringByRemovingPercentEncoding]));
    }
}

static void c_url_last(void) {
    NSString *urls[] = {
        @"https://x/a%20b/c%2Fd?q=1#f",
        @"https://x/a/b%20c.txt",
        @"https://x/a/b.c%20d",
        @"https://x/trail/",
        @"https://x",
    };
    for (int i = 0; i < 5; i++) {
        NSURL *u = [NSURL URLWithString:urls[i]];
        printf("[%s] last=[%s] ext=[%s]\n", [urls[i] UTF8String],
               str_or_nil([u lastPathComponent]), str_or_nil([u pathExtension]));
    }
}

static void c_url_invalid(void) {
    const char *in[] = {"http://x/%zz", "http://x/%", "http://x/%2", "http://x/100%",
                        "http://x/a%2Gb", "http://x/%41", "http://x/a%20b"};
    for (int i = 0; i < 7; i++) {
        NSString *s = [NSString stringWithUTF8String:in[i]];
        NSURL *u = [NSURL URLWithString:s];
        printf("[%s] abs=[%s] path=[%s]\n", in[i],
               u ? [[u absoluteString] UTF8String] : "(nil)",
               u ? str_or_nil([u path]) : "(nil)");
    }
}

static void c_file_last(void) {
    const char *paths[] = {"/tmp/a b/c d.txt", "/tmp/x%20y/z", "/tmp/plain"};
    for (int i = 0; i < 3; i++) {
        NSString *p = [NSString stringWithUTF8String:paths[i]];
        NSURL *u = [NSURL fileURLWithPath:p];
        printf("[%s] abs=[%s] path=[%s] last=[%s] ext=[%s] del=[%s]\n", paths[i],
               [[u absoluteString] UTF8String], str_or_nil([u path]),
               str_or_nil([u lastPathComponent]), str_or_nil([u pathExtension]),
               str_or_nil([[u URLByDeletingLastPathComponent] path]));
    }
}

static void c_path_decode(void) {
    NSString *urls[] = {
        @"https://x/a%20b/c?q=a%20b#f%20g",
        @"https://x/a%2Fb",
        @"https://x/a%3Fb",
    };
    for (int i = 0; i < 3; i++) {
        NSURL *u = [NSURL URLWithString:urls[i]];
        printf("[%s] path=[%s] q=[%s] f=[%s]\n", [urls[i] UTF8String],
               str_or_nil([u path]), str_or_nil([u query]), str_or_nil([u fragment]));
    }
}

static void c_roundtrip(void) {
    NSString *s = @"a b/c?d#e";
    NSString *esc = [s stringByAddingPercentEscapesUsingEncoding:NSUTF8StringEncoding];
    printf("esc=[%s] back=[%s] eq=%d\n", str_or_nil(esc),
           str_or_nil([esc stringByRemovingPercentEncoding]),
           (int)[[esc stringByRemovingPercentEncoding] isEqual:s]);
    NSURL *u = [NSURL URLWithString:@"https://x/a b"];
    printf("spaceAbs=[%s]\n", u ? [[u absoluteString] UTF8String] : "(nil)");
}

static void c_str_ext(void) {
    const char *in[] = {"b.c d", "b.c", "b. c", "b.c d.e", "a b.c", ".hidden", "a.",
                        "a/b.c d", "a/b c.d", "b.c d.e.f", "b.c\td", "b.c-d", "b..c",
                        "a/.hidden", "a/b.", "..", "a.b.", "x.tar.gz", "a b/c d.e f"};
    for (int i = 0; i < 19; i++) {
        NSString *s = [NSString stringWithUTF8String:in[i]];
        printf("[%s] ext=[%s] last=[%s]\n", in[i], str_or_nil([s pathExtension]),
               str_or_nil([s lastPathComponent]));
    }
}

static void c_url_ext(void) {
    const char *in[] = {"https://x/a/b.c%20d", "https://x/a/b%20c.d", "https://x/a/b.c",
                        "https://x/a/.hidden", "https://x/a/b.", "https://x/a/b.c%20d.e"};
    for (int i = 0; i < 6; i++) {
        NSURL *u = [NSURL URLWithString:[NSString stringWithUTF8String:in[i]]];
        printf("[%s] last=[%s] ext=[%s]\n", in[i], str_or_nil([u lastPathComponent]),
               str_or_nil([u pathExtension]));
    }
}

static F142PctCase cases[] = {
    {"remove", c_remove},
    {"remove-bad", c_remove_bad},
    {"url-last", c_url_last},
    {"url-invalid", c_url_invalid},
    {"file-last", c_file_last},
    {"path-decode", c_path_decode},
    {"roundtrip", c_roundtrip},
    {"str-ext", c_str_ext},
    {"url-ext", c_url_ext},
    {NULL, NULL}
};

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        for (int i = 0; cases[i].name; i++)
            run_case(cases[i].name, cases[i].fn);
    }
    return 0;
}

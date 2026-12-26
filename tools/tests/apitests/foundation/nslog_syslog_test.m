/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <util.h>

/* CoreFoundation private logging entry point present on macOS and EdenOS. */
extern void CFLog(int32_t level, CFStringRef format, ...);
extern void _NSSetLogCStringFunction(void (*)(const char *, unsigned, BOOL));

static int g_pass = 0;
static int g_fail = 0;

static bool is_edenos_guest(void) {
#if defined(EDENOS_GUEST)
    return true;
#else
    return access("/var/run/logd.stream.sock", F_OK) == 0;
#endif
}

static void check(bool cond, const char *key, const char *detail) {
    if (cond) {
        g_pass++;
        printf("CHECK %s: PASS (%s)\n", key, detail ? detail : "ok");
    } else {
        g_fail++;
        printf("CHECK %s: FAIL (%s)\n", key, detail ? detail : "failed");
    }
    fflush(stdout);
}

static void call_nslogv(NSString *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    NSLogv(fmt, ap);
    va_end(ap);
}

@interface CountingDescObj : NSObject
@property (nonatomic, assign) int count;
@property (nonatomic, copy) NSString *label;
@end

@implementation CountingDescObj
- (NSString *)description {
    self.count += 1;
    return self.label ? self.label : @"CountingDescObj";
}
@end

@interface CustomSubString : NSString {
    NSString *_backing;
}
- (instancetype)initWithBacking:(NSString *)s;
@end

@implementation CustomSubString
- (instancetype)initWithBacking:(NSString *)s {
    self = [super init];
    if (self)
        _backing = [s copy];
    return self;
}
- (NSUInteger)length {
    return [_backing length];
}
- (unichar)characterAtIndex:(NSUInteger)index {
    return [_backing characterAtIndex:index];
}
@end

@interface CustomNumSub : NSNumber {
    int _v;
}
- (instancetype)initWithCustomInt:(int)v;
@end

@implementation CustomNumSub
- (instancetype)initWithCustomInt:(int)v {
    self = [super init];
    if (self)
        _v = v;
    return self;
}
- (void)getValue:(void *)value {
    *(int *)value = _v;
}
- (const char *)objCType {
    return @encode(int);
}
- (int)intValue {
    return _v;
}
- (long long)longLongValue {
    return (long long)_v;
}
- (NSString *)description {
    return @"SECRET_NUM_DESC";
}
- (NSString *)descriptionWithLocale:(id)locale {
    (void)locale;
    return @"SECRET_NUM_DESC";
}
@end

@interface PlainErrSub : NSError
@end
@implementation PlainErrSub
@end

@interface CustomErrSub : NSError
@end
@implementation CustomErrSub
- (NSString *)description {
    return @"SECRET_ERR_SUB_DESC";
}
@end

@interface PlainExcSub : NSException
@end
@implementation PlainExcSub
@end

static char g_custom_log_buf[1024];
static int g_custom_log_calls = 0;

static void custom_log_fn(const char *msg, unsigned len, BOOL withBanner) {
    (void)withBanner;
    g_custom_log_calls++;
    size_t n = len < sizeof(g_custom_log_buf) - 1 ? len : sizeof(g_custom_log_buf) - 1;
    memcpy(g_custom_log_buf, msg, n);
    g_custom_log_buf[n] = '\0';
}

static bool is_valid_utf8(const unsigned char *s, size_t len) {
    size_t i = 0;
    while (i < len) {
        unsigned char c = s[i];
        if (c < 0x80) {
            i += 1;
        } else if ((c & 0xE0) == 0xC0) {
            if (i + 1 >= len || (s[i + 1] & 0xC0) != 0x80)
                return false;
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            if (i + 2 >= len || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80)
                return false;
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            if (i + 3 >= len || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80 ||
                (s[i + 3] & 0xC0) != 0x80)
                return false;
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

static int run_child_mode(const char *mode, int tag) {
    @autoreleasepool {
        if (strcmp(mode, "basic") == 0) {
            NSLog(@"nslog-basic-%d", tag);
            call_nslogv(@"nslogv-%d-%d", tag, 42);
            return 0;
        }
        if (strcmp(mode, "closed-stderr") == 0) {
            close(STDERR_FILENO);
            NSLog(@"nslog-closed-stderr-%d", tag);
            return 0;
        }
        if (strcmp(mode, "special") == 0) {
            NSLog(@"nslog-pct-%d 100%% %%s %%d %%n %%%%", tag);
            NSLog(
                @"nslog-utf8-%d caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xF0\x9F\x9A\x80",
                tag);
            NSLog(@"nslog-nl-%d line1\nline2", tag);
            NSLog(@"");
            return 0;
        }
        if (strcmp(mode, "long") == 0) {
            NSMutableString *s1200 = [NSMutableString stringWithCapacity:1220];
            [s1200 appendFormat:@"nslog-long1200-%d-", tag];
            for (int i = 0; i < 1200; i++)
                [s1200 appendString:@"A"];
            NSLog(@"%@", s1200);

            NSMutableString *s4096 = [NSMutableString stringWithCapacity:4120];
            [s4096 appendFormat:@"nslog-long4096-%d-", tag];
            for (int i = 0; i < 4096; i++)
                [s4096 appendString:@"B"];
            NSLog(@"%@", s4096);
            return 0;
        }
        if (strcmp(mode, "cflog") == 0) {
            CFLog(4 /* kCFLogLevelWarning */, CFSTR("cflog-warn-%d"), tag);
            return 0;
        }
        if (strcmp(mode, "emit-only") == 0) {
            NSLog(@"nslog-emit-%d", tag);
            call_nslogv(@"nslogv-emit-%d-%d", tag, 7);
            return 0;
        }
        if (strcmp(mode, "privacy") == 0) {
            NSString *rtStr = [NSString stringWithFormat:@"SECRET_RT_%d", tag];
            NSString *shortRt = [NSString stringWithFormat:@"s%d", tag % 10];
            char stackBuf[64];
            snprintf(stackBuf, sizeof(stackBuf), "SECRET_CSTR_%d", tag);

            NSLog(@"priv-const-%d %@", tag, @"CONST_VAL");
            NSLog(@"priv-rt-%d %@", tag, rtStr);
            NSLog(@"priv-short-%d %@", tag, shortRt);
            NSLog(@"priv-num-%d %@", tag, @(12345));
            NSLog(@"priv-date-%d %@", tag, [NSDate dateWithTimeIntervalSince1970:0]);
            NSLog(@"priv-cls-%d %@", tag, [NSObject class]);
            NSLog(@"priv-nil-%d %@", tag, (id)nil);

            NSException *excConst = [NSException exceptionWithName:@"ExcConst"
                                                            reason:@"EXC_CONST_REASON"
                                                          userInfo:nil];
            NSException *excRt =
                [NSException exceptionWithName:@"ExcRt"
                                        reason:[NSString stringWithFormat:@"EXC_RT_REASON_%d", tag]
                                      userInfo:nil];
            NSLog(@"priv-exc-const-%d %@", tag, excConst);
            NSLog(@"priv-exc-rt-%d %@", tag, excRt);

            NSError *innerErr = [NSError errorWithDomain:@"InnerDom"
                                                    code:7
                                                userInfo:@{
                                                    @"NSFilePath" : @"/Users/inner_const",
                                                    NSLocalizedDescriptionKey : [NSString
                                                        stringWithFormat:@"SECRET_INNER_%d", tag],
                                                }];
            NSError *outerErr = [NSError errorWithDomain:@"OuterDom"
                                                    code:5
                                                userInfo:@{
                                                    @"NSFilePath" : @"/Users/outer_const",
                                                    NSLocalizedDescriptionKey : [NSString
                                                        stringWithFormat:@"SECRET_OUTER_%d", tag],
                                                    NSUnderlyingErrorKey : innerErr,
                                                }];
            NSLog(@"priv-err-%d %@", tag, outerErr);

            NSLog(@"priv-url-%d %@", tag, [NSURL URLWithString:@"https://secret.example/u"]);
            NSLog(@"priv-dict-%d %@", tag, @{@"k" : @"SECRET_DICT"});
            NSLog(@"priv-arr-%d %@", tag, @[ @"SECRET_ARR" ]);
            NSLog(@"priv-data-%d %@", tag, [@"SECRET_DATA" dataUsingEncoding:NSUTF8StringEncoding]);

            CountingDescObj *customObj = [[CountingDescObj alloc] init];
            customObj.label = [NSString stringWithFormat:@"SECRET_OBJ_%d", tag];
            NSLog(@"priv-obj-%d %@", tag, customObj);
            fprintf(stderr, "DESC_COUNT=%d\n", customObj.count);

            CustomSubString *subStr = [[CustomSubString alloc]
                initWithBacking:[NSString stringWithFormat:@"SECRET_SUBSTR_%d", tag]];
            NSLog(@"priv-substr-%d %@", tag, subStr);

            NSLog(@"priv-cstr-lit-%d %s", tag, "LIT_CSTR");
            NSLog(@"priv-cstr-rt-%d %s", tag, stackBuf);
            NSLog(@"priv-cstr-null-%d %s", tag, (const char *)NULL);

            NSLog(@"priv-scalars-%d d=%d f=%.2f p=%p", tag, 99, 3.25, (void *)(uintptr_t)0x1234);

            NSLog(@"priv-pos-%1$d %2$@", tag, @"POS_VAL");

            NSString *rtFmt = [NSString stringWithFormat:@"priv-rtfmt-%d %%d", tag];
            NSLog(rtFmt, 77);
            return 0;
        }
        if (strcmp(mode, "custom-fn") == 0) {
            NSString *rtStr = [NSString stringWithFormat:@"CUSTOM_FN_SECRET_%d", tag];
            g_custom_log_calls = 0;
            g_custom_log_buf[0] = '\0';
            _NSSetLogCStringFunction(custom_log_fn);
            NSLog(@"custom-fn-%d %@", tag, rtStr);
            _NSSetLogCStringFunction(NULL);
            fprintf(stderr, "CUSTOM_CALLS=%d CUSTOM_MSG=%s\n", g_custom_log_calls,
                    g_custom_log_buf);
            return 0;
        }
        if (strcmp(mode, "utf8-cut") == 0) {
            /* Put a 4-byte emoji straddling byte 4095 inside an NSException reason
             * (which is allowed in syslog even with private_data:off). */
            NSMutableString *pad = [NSMutableString stringWithCapacity:4200];
            [pad appendFormat:@"utf8cut-%d-", tag];
            while ([pad lengthOfBytesUsingEncoding:NSUTF8StringEncoding] < 4093) {
                [pad appendString:@"X"];
            }
            [pad appendString:@"\xF0\x9F\x9A\x80TAIL"];
            NSException *exc = [NSException exceptionWithName:@"Utf8Cut" reason:pad userInfo:nil];
            NSLog(@"%@", exc);
            return 0;
        }
        if (strcmp(mode, "fmt-edge") == 0) {
            NSString *rtStr = [NSString stringWithFormat:@"RT_%d", tag];
            NSDate *epoch = [NSDate dateWithTimeIntervalSince1970:0];

            /* 1. %10@ and %-10@: width ignored on stderr, applied in syslog, never on <private> */
            NSLog(@"E1_w10_const-%d [%10@]", tag, @"hi");
            NSLog(@"E1_wm10_const-%d [%-10@]", tag, @"hi");
            NSLog(@"E1_w10_rt-%d [%10@]", tag, rtStr);
            NSLog(@"E1_wm10_rt-%d [%-10@]", tag, rtStr);

            /* 2. Numbers > 255 bytes (both with %@ to force dual formatter and standalone) */
            NSLog(@"%@ [%300d]", [NSString stringWithFormat:@"E2_w300d-%d", tag], 42);
            NSLog(@"E2_w300d_pub-%d %@ [%300d]", tag, @"OK", 42);
            NSLog(@"E2_p300f-%d %@ [%.300f]", tag, @"OK", 1.5);
            NSLog(@"E2_dblmax-%d %@ [%f]", tag, @"OK", DBL_MAX);

            /* 3. Negative '*' width must left-align numbers */
            NSLog(@"E3_negw_d-%d %@ [%*d]", tag, @"OK", -8, 42);
            NSLog(@"E3_negw_f-%d %@ [%*f]", tag, @"OK", -12, 1.5);

            /* 4. Negative '*' precision means omitted, not 0 */
            NSLog(@"E4_negp_s-%d [%.*s]", tag, -3, "abcdef");
            NSLog(@"E4_negp_f-%d %@ [%.*f]", tag, @"OK", -3, 1.25);
            NSLog(@"E4_negp_d-%d %@ [%.*d]", tag, @"OK", -3, 42);

            /* 5. %D and %U keep flags, width and precision */
            NSLog(@"E5_D_08-%d %@ [%08D]", tag, @"OK", 42);
            NSLog(@"E5_D_m8-%d %@ [%-8D]", tag, @"OK", 42);
            NSLog(@"E5_D_p5-%d %@ [%.5D]", tag, @"OK", 42);
            NSLog(@"E5_D_plus-%d %@ [%+D]", tag, @"OK", 42);
            NSLog(@"E5_U_08-%d %@ [%08U]", tag, @"OK", 42U);
            NSLog(@"E5_U_m8-%d %@ [%-8U]", tag, @"OK", 42U);
            NSLog(@"E5_U_p5-%d %@ [%.5U]", tag, @"OK", 42U);

            /* 6. NSDate inside NSError userInfo is <private> (top-level stays visible) */
            NSError *errDate = [NSError errorWithDomain:@"DateDom"
                                                   code:1
                                               userInfo:@{@"When" : epoch}];
            NSLog(@"E6_date_in_err-%d [%@]", tag, errDate);

            /* 7. NSNumber subclass logs numeric value in syslog, -description on stderr */
            CustomNumSub *cnum = [[[CustomNumSub alloc] initWithCustomInt:77] autorelease];
            NSLog(@"E7_num_sub-%d [%@]", tag, cnum);

            /* 8. NSError subclasses: domain, code and redacted userInfo in syslog */
            PlainErrSub *perr = [[[PlainErrSub alloc] initWithDomain:@"SubErrDom"
                                                                code:9
                                                            userInfo:@{@"K" : @"V"}] autorelease];
            CustomErrSub *cerr = [[[CustomErrSub alloc] initWithDomain:@"CustomErrDom"
                                                                  code:10
                                                              userInfo:@{@"K" : @"V"}] autorelease];
            NSLog(@"E8_err_plain_sub-%d [%@]", tag, perr);
            NSLog(@"E8_err_custom_sub-%d [%@]", tag, cerr);

            /* 9. NSException subclass logs reason (const and runtime) */
            PlainExcSub *pexcConst =
                (PlainExcSub *)[PlainExcSub exceptionWithName:@"PlainSubExc"
                                                       reason:@"PLAIN_SUB_REASON"
                                                     userInfo:nil];
            NSString *excRt = [NSString stringWithFormat:@"EXC_SUB_RT_%d", tag];
            PlainExcSub *pexcRt = (PlainExcSub *)[PlainExcSub exceptionWithName:@"PlainSubExc"
                                                                         reason:excRt
                                                                       userInfo:nil];
            NSLog(@"E9_exc_sub_const-%d [%@]", tag, pexcConst);
            NSLog(@"E9_exc_sub_rt-%d [%@]", tag, pexcRt);

            /* 10. Runtime userInfo keys stay visible; runtime values stay <private> */
            NSString *rtKey = [NSString stringWithFormat:@"RTKEY_%d", tag];
            NSString *rtVal = [NSString stringWithFormat:@"RTVAL_%d", tag];
            NSError *errRtKeyConst = [NSError errorWithDomain:@"RtKeyDom"
                                                         code:3
                                                     userInfo:@{rtKey : @"CONST_VAL"}];
            NSError *errRtKeyRt = [NSError errorWithDomain:@"RtKeyDom"
                                                      code:4
                                                  userInfo:@{rtKey : rtVal}];
            NSLog(@"E10_rtkey_const-%d [%@]", tag, errRtKeyConst);
            NSLog(@"E10_rtkey_rt-%d [%@]", tag, errRtKeyRt);

            /* 11. NSPOSIXErrorDomain code 2 includes "No such file or directory" */
            NSError *errPosixNil = [NSError errorWithDomain:NSPOSIXErrorDomain code:2 userInfo:nil];
            NSError *errPosixUi = [NSError errorWithDomain:NSPOSIXErrorDomain
                                                      code:2
                                                  userInfo:@{@"Path" : @"CONST_PATH"}];
            NSLog(@"E11_posix_nil-%d [%@]", tag, errPosixNil);
            NSLog(@"E11_posix_ui-%d [%@]", tag, errPosixUi);
            return 0;
        }
    }
    return 2;
}

static char *read_all_fd(int fd, size_t *out_len) {
    size_t cap = 8192;
    size_t len = 0;
    char *buf = malloc(cap);
    if (!buf)
        return NULL;
    for (;;) {
        if (len + 4096 > cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) {
                free(buf);
                return NULL;
            }
            buf = nb;
        }
        ssize_t n = read(fd, buf + len, 4095);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (n == 0)
            break;
        len += (size_t)n;
    }
    buf[len] = '\0';
    if (out_len)
        *out_len = len;
    return buf;
}

typedef enum { STDERR_PIPE = 0, STDERR_FILE = 1, STDERR_PTY = 2, STDERR_CLOSED = 3 } stderr_kind_t;

static char *spawn_and_capture(const char *self_path, const char *mode, const char *token,
                               stderr_kind_t kind, pid_t *out_pid, int *out_status,
                               size_t *out_len) {
    int pfd[2] = {-1, -1};
    int master_fd = -1, slave_fd = -1;
    char tmp_path[128] = {0};
    int file_fd = -1;

    if (kind == STDERR_PIPE) {
        if (pipe(pfd) != 0)
            return NULL;
    } else if (kind == STDERR_FILE) {
        snprintf(tmp_path, sizeof(tmp_path), "/tmp/nslog_test_%d_%s.err", (int)getpid(), mode);
        file_fd = open(tmp_path, O_RDWR | O_CREAT | O_TRUNC, 0600);
        if (file_fd < 0)
            return NULL;
    } else if (kind == STDERR_PTY) {
        if (openpty(&master_fd, &slave_fd, NULL, NULL, NULL) != 0)
            return NULL;
    }

    pid_t pid = fork();
    if (pid < 0)
        return NULL;
    if (pid == 0) {
        if (kind == STDERR_PIPE) {
            close(pfd[0]);
            dup2(pfd[1], STDERR_FILENO);
            close(pfd[1]);
        } else if (kind == STDERR_FILE) {
            dup2(file_fd, STDERR_FILENO);
            close(file_fd);
        } else if (kind == STDERR_PTY) {
            close(master_fd);
            dup2(slave_fd, STDERR_FILENO);
            close(slave_fd);
        } else if (kind == STDERR_CLOSED) {
            close(STDERR_FILENO);
        }
        execl(self_path, self_path, "--child", mode, token, (char *)NULL);
        _exit(127);
    }

    if (out_pid)
        *out_pid = pid;

    char *captured = NULL;
    if (kind == STDERR_PIPE) {
        close(pfd[1]);
        captured = read_all_fd(pfd[0], out_len);
        close(pfd[0]);
    } else if (kind == STDERR_PTY) {
        close(slave_fd);
        captured = read_all_fd(master_fd, out_len);
        close(master_fd);
    }

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
    if (out_status)
        *out_status = st;

    if (kind == STDERR_FILE) {
        lseek(file_fd, 0, SEEK_SET);
        captured = read_all_fd(file_fd, out_len);
        close(file_fd);
        unlink(tmp_path);
    } else if (kind == STDERR_CLOSED) {
        captured = strdup("");
        if (out_len)
            *out_len = 0;
    }
    return captured;
}

static bool has_banner_for_pid(const char *buf, pid_t pid) {
    if (!buf)
        return false;
    char needle[64];
    snprintf(needle, sizeof(needle), "[%d:", (int)pid);
    return strstr(buf, needle) != NULL;
}

static char *query_syslog_for_pid(pid_t pid) {
    int pfd[2];
    if (pipe(pfd) != 0)
        return NULL;

    pid_t child = fork();
    if (child < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return NULL;
    }
    if (child == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);

        char pid_str[32];
        snprintf(pid_str, sizeof(pid_str), "%d", (int)pid);

        if (is_edenos_guest()) {
            execl("/usr/bin/log", "log", "show", "--process", pid_str, "--json", (char *)NULL);
        } else {
            char pred[64];
            snprintf(pred, sizeof(pred), "processID == %d", (int)pid);
            execl("/usr/bin/log", "log", "show", "--last", "2m", "--style", "ndjson", "--predicate",
                  pred, (char *)NULL);
        }
        _exit(127);
    }
    close(pfd[1]);
    char *out = read_all_fd(pfd[0], NULL);
    close(pfd[0]);
    int st = 0;
    while (waitpid(child, &st, 0) < 0 && errno == EINTR) {
    }
    return out;
}

static bool syslog_has_default_level(const char *json_out) {
    if (!json_out)
        return false;
    return (strstr(json_out, "\"messageType\":\"Default\"") != NULL ||
            strstr(json_out, "\"messageType\" : \"Default\"") != NULL ||
            strstr(json_out, "\"level\":\"default\"") != NULL ||
            strstr(json_out, "\"level\": \"default\"") != NULL);
}

static bool syslog_has_empty_subsystem_category(const char *json_out) {
    if (!json_out)
        return false;
    bool sub = (strstr(json_out, "\"subsystem\":\"\"") != NULL ||
                strstr(json_out, "\"subsystem\": \"\"") != NULL);
    bool cat = (strstr(json_out, "\"category\":\"\"") != NULL ||
                strstr(json_out, "\"category\": \"\"") != NULL);
    return sub && cat;
}

/* Extract the JSON-escaped "message" or "eventMessage" value from the line
 * containing `marker`, and check it is valid UTF-8 and <= max_bytes. */
static bool check_json_message_utf8(const char *json_out, const char *marker, size_t max_bytes,
                                    size_t *out_len) {
    if (!json_out || !marker)
        return false;
    const char *hit = strstr(json_out, marker);
    if (!hit)
        return false;
    /* Find the start of the JSON line containing marker. */
    const char *line = hit;
    while (line > json_out && *(line - 1) != '\n')
        line--;
    const char *key = strstr(line, "\"message\":\"");
    size_t klen = 11;
    if (!key) {
        key = strstr(line, "\"eventMessage\":\"");
        klen = 16;
    }
    if (!key)
        return false;
    const char *p = key + klen;
    size_t cap = 8192;
    unsigned char *dec = malloc(cap);
    if (!dec)
        return false;
    size_t dlen = 0;
    while (*p && *p != '"' && *p != '\n') {
        if (dlen + 4 >= cap) {
            cap *= 2;
            unsigned char *nd = realloc(dec, cap);
            if (!nd) {
                free(dec);
                return false;
            }
            dec = nd;
        }
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n')
                dec[dlen++] = '\n';
            else if (*p == 'r')
                dec[dlen++] = '\r';
            else if (*p == 't')
                dec[dlen++] = '\t';
            else if (*p == '"' || *p == '\\' || *p == '/')
                dec[dlen++] = (unsigned char)*p;
            else
                dec[dlen++] = (unsigned char)*p;
            p++;
        } else {
            dec[dlen++] = (unsigned char)*p++;
        }
    }
    bool ok = is_valid_utf8(dec, dlen) && (max_bytes == 0 || dlen <= max_bytes);
    if (out_len)
        *out_len = dlen;
    free(dec);
    return ok;
}

/* Extract the exact message text after "] " on the stderr line containing prefix. */
static bool extract_stderr_msg(const char *err_buf, const char *prefix, char *out, size_t out_sz) {
    if (!err_buf || !prefix || !out || out_sz == 0)
        return false;
    const char *hit = strstr(err_buf, prefix);
    if (!hit)
        return false;
    const char *end = strchr(hit, '\n');
    size_t len = end ? (size_t)(end - hit) : strlen(hit);
    if (len >= out_sz)
        len = out_sz - 1;
    memcpy(out, hit, len);
    out[len] = '\0';
    return true;
}

/* Extract and JSON-unescape the exact "message"/"eventMessage" containing prefix. */
static bool extract_syslog_msg(const char *json_out, const char *prefix, char *out, size_t out_sz) {
    if (!json_out || !prefix || !out || out_sz == 0)
        return false;
    const char *hit = strstr(json_out, prefix);
    if (!hit)
        return false;
    const char *line = hit;
    while (line > json_out && *(line - 1) != '\n')
        line--;
    const char *key = strstr(line, "\"message\":\"");
    size_t klen = 11;
    if (!key) {
        key = strstr(line, "\"eventMessage\":\"");
        klen = 16;
    }
    if (!key)
        return false;
    const char *p = key + klen;
    size_t dlen = 0;
    while (*p && *p != '"' && *p != '\n' && dlen + 1 < out_sz) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n')
                out[dlen++] = '\n';
            else if (*p == 'r')
                out[dlen++] = '\r';
            else if (*p == 't')
                out[dlen++] = '\t';
            else
                out[dlen++] = *p;
            p++;
        } else {
            out[dlen++] = *p++;
        }
    }
    out[dlen] = '\0';
    return true;
}

static bool stderr_msg_equals(const char *err_buf, const char *prefix, const char *expected) {
    char actual[1024];
    return extract_stderr_msg(err_buf, prefix, actual, sizeof(actual)) &&
           strcmp(actual, expected) == 0;
}

static bool syslog_msg_equals(const char *json_out, const char *prefix, const char *expected) {
    char actual[1024];
    return extract_syslog_msg(json_out, prefix, actual, sizeof(actual)) &&
           strcmp(actual, expected) == 0;
}

int main(int argc, char **argv) {
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        return run_child_mode(argv[2], atoi(argv[3]));
    }
    if (argc >= 3 && strcmp(argv[1], "--emit-only") == 0) {
        return run_child_mode("emit-only", atoi(argv[2]));
    }

    bool check_syslog = true;
    bool private_on = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-syslog") == 0)
            check_syslog = false;
        if (strcmp(argv[i], "--private-on") == 0)
            private_on = true;
    }

    const char *self_path = argv[0];
    int tag = (int)getpid();
    char token[32];
    snprintf(token, sizeof(token), "%d", tag);

    /* 1. stderr = pipe: NSLog + NSLogv */
    pid_t pid_pipe = 0;
    int st = 0;
    size_t len = 0;
    char *err_pipe =
        spawn_and_capture(self_path, "basic", token, STDERR_PIPE, &pid_pipe, &st, &len);
    char expect_basic[128], expect_v[128];
    snprintf(expect_basic, sizeof(expect_basic), "nslog-basic-%d", tag);
    snprintf(expect_v, sizeof(expect_v), "nslogv-%d-42", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_pipe != NULL &&
              memchr(err_pipe, '\0', len) == NULL && has_banner_for_pid(err_pipe, pid_pipe) &&
              strstr(err_pipe, expect_basic) != NULL && strstr(err_pipe, expect_v) != NULL,
          "stderr_pipe_nslog_nslogv", "pipe stderr has banner, NSLog and NSLogv without NUL");
    free(err_pipe);

    /* 2. stderr = file */
    pid_t pid_file = 0;
    char *err_file =
        spawn_and_capture(self_path, "basic", token, STDERR_FILE, &pid_file, &st, &len);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_file != NULL &&
              has_banner_for_pid(err_file, pid_file) && strstr(err_file, expect_basic) != NULL &&
              strstr(err_file, expect_v) != NULL,
          "stderr_file_nslog_nslogv", "file stderr has banner, NSLog and NSLogv");
    free(err_file);

    /* 3. stderr = pty */
    pid_t pid_pty = 0;
    char *err_pty = spawn_and_capture(self_path, "basic", token, STDERR_PTY, &pid_pty, &st, &len);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_pty != NULL &&
              has_banner_for_pid(err_pty, pid_pty) && strstr(err_pty, expect_basic) != NULL &&
              strstr(err_pty, expect_v) != NULL,
          "stderr_pty_nslog_nslogv", "pty stderr has banner, NSLog and NSLogv");
    free(err_pty);

    /* 4. stderr = closed */
    pid_t pid_closed = 0;
    char *err_closed =
        spawn_and_capture(self_path, "closed-stderr", token, STDERR_CLOSED, &pid_closed, &st, &len);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0, "stderr_closed_no_crash",
          "closed stderr exits 0 without crashing");
    free(err_closed);

    /* 5. % signs, non-ASCII UTF-8, embedded newline, empty string */
    pid_t pid_special = 0;
    char *err_special =
        spawn_and_capture(self_path, "special", token, STDERR_PIPE, &pid_special, &st, &len);
    char expect_pct[128], expect_utf8[128], expect_nl[128];
    snprintf(expect_pct, sizeof(expect_pct), "nslog-pct-%d 100%% %%s %%d %%n %%%%", tag);
    snprintf(expect_utf8, sizeof(expect_utf8),
             "nslog-utf8-%d caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xF0\x9F\x9A\x80",
             tag);
    snprintf(expect_nl, sizeof(expect_nl), "nslog-nl-%d line1\nline2", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_special != NULL &&
              strstr(err_special, expect_pct) != NULL,
          "stderr_percent_literal", "percent signs preserved literally");
    check(err_special != NULL && strstr(err_special, expect_utf8) != NULL, "stderr_utf8_preserved",
          "UTF-8 accents, CJK, and emoji preserved");
    check(err_special != NULL && strstr(err_special, expect_nl) != NULL, "stderr_embedded_newline",
          "embedded newline preserved");
    free(err_special);

    /* 6. Long messages (1200B and 4096B) */
    pid_t pid_long = 0;
    char *err_long = spawn_and_capture(self_path, "long", token, STDERR_PIPE, &pid_long, &st, &len);
    char expect_1200[128], expect_4096[128];
    snprintf(expect_1200, sizeof(expect_1200), "nslog-long1200-%d-", tag);
    snprintf(expect_4096, sizeof(expect_4096), "nslog-long4096-%d-", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_long != NULL && len >= 5300 &&
              strstr(err_long, expect_1200) != NULL && strstr(err_long, expect_4096) != NULL,
          "stderr_long_messages", "1200B and 4096B messages written in full");
    free(err_long);

    /* 7. CFLog stderr */
    pid_t pid_cflog = 0;
    char *err_cflog =
        spawn_and_capture(self_path, "cflog", token, STDERR_PIPE, &pid_cflog, &st, &len);
    char expect_cflog[128];
    snprintf(expect_cflog, sizeof(expect_cflog), "cflog-warn-%d", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_cflog != NULL &&
              has_banner_for_pid(err_cflog, pid_cflog) && strstr(err_cflog, expect_cflog) != NULL,
          "stderr_cflog", "CFLog writes banner and message to stderr");
    free(err_cflog);

    /* 8. Privacy matrix (stderr keeps full text; -description called once) */
    pid_t pid_priv = 0;
    char *err_priv =
        spawn_and_capture(self_path, "privacy", token, STDERR_PIPE, &pid_priv, &st, &len);
    char secret_rt[64], secret_cstr[64], secret_obj[64], secret_sub[64], secret_outer[64],
        secret_inner[64];
    snprintf(secret_rt, sizeof(secret_rt), "SECRET_RT_%d", tag);
    snprintf(secret_cstr, sizeof(secret_cstr), "SECRET_CSTR_%d", tag);
    snprintf(secret_obj, sizeof(secret_obj), "SECRET_OBJ_%d", tag);
    snprintf(secret_sub, sizeof(secret_sub), "SECRET_SUBSTR_%d", tag);
    snprintf(secret_outer, sizeof(secret_outer), "SECRET_OUTER_%d", tag);
    snprintf(secret_inner, sizeof(secret_inner), "SECRET_INNER_%d", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_priv != NULL &&
              strstr(err_priv, secret_rt) != NULL && strstr(err_priv, secret_cstr) != NULL &&
              strstr(err_priv, secret_obj) != NULL && strstr(err_priv, secret_sub) != NULL &&
              strstr(err_priv, secret_outer) != NULL && strstr(err_priv, secret_inner) != NULL &&
              strstr(err_priv, "https://secret.example/u") != NULL,
          "stderr_privacy_full", "stderr keeps full unredacted text for all types");
    check(err_priv != NULL && strstr(err_priv, "DESC_COUNT=1") != NULL, "description_called_once",
          "-description called exactly once per %@ argument");
    free(err_priv);

    /* 9. _NSSetLogCStringFunction */
    pid_t pid_custom = 0;
    char *err_custom =
        spawn_and_capture(self_path, "custom-fn", token, STDERR_PIPE, &pid_custom, &st, &len);
    char secret_custom[64];
    snprintf(secret_custom, sizeof(secret_custom), "CUSTOM_FN_SECRET_%d", tag);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_custom != NULL &&
              strstr(err_custom, "CUSTOM_CALLS=1") != NULL &&
              strstr(err_custom, secret_custom) != NULL,
          "custom_log_fn_full_text",
          "_NSSetLogCStringFunction callback receives full unredacted text");
    free(err_custom);

    /* 10. UTF-8 4095-byte boundary */
    pid_t pid_utf8cut = 0;
    char *err_utf8cut =
        spawn_and_capture(self_path, "utf8-cut", token, STDERR_PIPE, &pid_utf8cut, &st, &len);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && err_utf8cut != NULL &&
              strstr(err_utf8cut, "\xF0\x9F\x9A\x80TAIL") != NULL,
          "stderr_utf8_cut_full", "stderr keeps full >4095B string with emoji and tail");
    free(err_utf8cut);

    /* 10b. Exact formatting & privacy edge cases (stderr checked here, syslog below) */
    pid_t pid_edge = 0;
    char *err_edge =
        spawn_and_capture(self_path, "fmt-edge", token, STDERR_PIPE, &pid_edge, &st, &len);
    char ex[1024], pfx[128];

    /* E1: %10@ and %-10@ ignore width on stderr */
    snprintf(pfx, sizeof(pfx), "E1_w10_const-%d ", tag);
    snprintf(ex, sizeof(ex), "E1_w10_const-%d [hi]", tag);
    bool e1_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E1_wm10_const-%d ", tag);
    snprintf(ex, sizeof(ex), "E1_wm10_const-%d [hi]", tag);
    e1_err = e1_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E1_w10_rt-%d ", tag);
    snprintf(ex, sizeof(ex), "E1_w10_rt-%d [RT_%d]", tag, tag);
    e1_err = e1_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E1_wm10_rt-%d ", tag);
    snprintf(ex, sizeof(ex), "E1_wm10_rt-%d [RT_%d]", tag, tag);
    e1_err = e1_err && stderr_msg_equals(err_edge, pfx, ex);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0 && e1_err, "stderr_at_width_ignored",
          "%10@ and %-10@ ignore width on stderr");

    /* E2: Numbers > 255 bytes (%300d, %.300f, DBL_MAX) */
    char num300d[384], num300f[384], numdbl[384];
    snprintf(num300d, sizeof(num300d), "%300d", 42);
    snprintf(num300f, sizeof(num300f), "%.300f", 1.5);
    snprintf(numdbl, sizeof(numdbl), "%f", DBL_MAX);
    snprintf(pfx, sizeof(pfx), "E2_w300d_pub-%d ", tag);
    snprintf(ex, sizeof(ex), "E2_w300d_pub-%d OK [%s]", tag, num300d);
    bool e2_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E2_p300f-%d ", tag);
    snprintf(ex, sizeof(ex), "E2_p300f-%d OK [%s]", tag, num300f);
    e2_err = e2_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E2_dblmax-%d ", tag);
    snprintf(ex, sizeof(ex), "E2_dblmax-%d OK [%s]", tag, numdbl);
    e2_err = e2_err && stderr_msg_equals(err_edge, pfx, ex);
    check(e2_err, "stderr_large_numbers_exact",
          "%300d, %.300f, and DBL_MAX not truncated on stderr");

    /* E3: Negative '*' width left-aligns numbers */
    snprintf(pfx, sizeof(pfx), "E3_negw_d-%d ", tag);
    snprintf(ex, sizeof(ex), "E3_negw_d-%d OK [42      ]", tag);
    bool e3_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E3_negw_f-%d ", tag);
    snprintf(ex, sizeof(ex), "E3_negw_f-%d OK [1.500000    ]", tag);
    e3_err = e3_err && stderr_msg_equals(err_edge, pfx, ex);
    check(e3_err, "stderr_neg_star_width_left_align",
          "negative '*' width left-aligns %*d and %*f on stderr");

    /* E4: Negative '*' precision omitted (not 0) */
    snprintf(pfx, sizeof(pfx), "E4_negp_s-%d ", tag);
    snprintf(ex, sizeof(ex), "E4_negp_s-%d [abcdef]", tag);
    bool e4_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E4_negp_f-%d ", tag);
    snprintf(ex, sizeof(ex), "E4_negp_f-%d OK [1.250000]", tag);
    e4_err = e4_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E4_negp_d-%d ", tag);
    snprintf(ex, sizeof(ex), "E4_negp_d-%d OK [42]", tag);
    e4_err = e4_err && stderr_msg_equals(err_edge, pfx, ex);
    check(e4_err, "stderr_neg_star_precision_omitted",
          "negative '*' precision treated as omitted for %.*s, %.*f, %.*d on stderr");

    /* E5: %D and %U keep flags, width, precision */
    snprintf(pfx, sizeof(pfx), "E5_D_08-%d ", tag);
    snprintf(ex, sizeof(ex), "E5_D_08-%d OK [00000042]", tag);
    bool e5_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E5_D_m8-%d ", tag);
    snprintf(ex, sizeof(ex), "E5_D_m8-%d OK [42      ]", tag);
    e5_err = e5_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E5_D_p5-%d ", tag);
    snprintf(ex, sizeof(ex), "E5_D_p5-%d OK [00042]", tag);
    e5_err = e5_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E5_D_plus-%d ", tag);
    snprintf(ex, sizeof(ex), "E5_D_plus-%d OK [+42]", tag);
    e5_err = e5_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E5_U_08-%d ", tag);
    snprintf(ex, sizeof(ex), "E5_U_08-%d OK [00000042]", tag);
    e5_err = e5_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E5_U_m8-%d ", tag);
    snprintf(ex, sizeof(ex), "E5_U_m8-%d OK [42      ]", tag);
    e5_err = e5_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E5_U_p5-%d ", tag);
    snprintf(ex, sizeof(ex), "E5_U_p5-%d OK [00042]", tag);
    e5_err = e5_err && stderr_msg_equals(err_edge, pfx, ex);
    check(e5_err, "stderr_D_U_flags_width_prec",
          "%D and %U preserve flags, width, and precision on stderr");

    /* E6-E11 stderr exact checks */
    snprintf(pfx, sizeof(pfx), "E6_date_in_err-%d ", tag);
    snprintf(ex, sizeof(ex),
             "E6_date_in_err-%d [Error Domain=DateDom Code=1 \"(null)\" "
             "UserInfo={When=1970-01-01 00:00:00 +0000}]",
             tag);
    bool e6_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E7_num_sub-%d ", tag);
    snprintf(ex, sizeof(ex), "E7_num_sub-%d [SECRET_NUM_DESC]", tag);
    bool e7_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E8_err_plain_sub-%d ", tag);
    snprintf(ex, sizeof(ex),
             "E8_err_plain_sub-%d [Error Domain=SubErrDom Code=9 \"(null)\" UserInfo={K=V}]", tag);
    bool e8_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E8_err_custom_sub-%d ", tag);
    snprintf(ex, sizeof(ex), "E8_err_custom_sub-%d [SECRET_ERR_SUB_DESC]", tag);
    e8_err = e8_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E9_exc_sub_const-%d ", tag);
    snprintf(ex, sizeof(ex), "E9_exc_sub_const-%d [PLAIN_SUB_REASON]", tag);
    bool e9_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E9_exc_sub_rt-%d ", tag);
    snprintf(ex, sizeof(ex), "E9_exc_sub_rt-%d [EXC_SUB_RT_%d]", tag, tag);
    e9_err = e9_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E10_rtkey_const-%d ", tag);
    snprintf(ex, sizeof(ex),
             "E10_rtkey_const-%d [Error Domain=RtKeyDom Code=3 \"(null)\" "
             "UserInfo={RTKEY_%d=CONST_VAL}]",
             tag, tag);
    bool e10_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E10_rtkey_rt-%d ", tag);
    snprintf(ex, sizeof(ex),
             "E10_rtkey_rt-%d [Error Domain=RtKeyDom Code=4 \"(null)\" "
             "UserInfo={RTKEY_%d=RTVAL_%d}]",
             tag, tag, tag);
    e10_err = e10_err && stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E11_posix_nil-%d ", tag);
    snprintf(ex, sizeof(ex),
             "E11_posix_nil-%d [Error Domain=NSPOSIXErrorDomain Code=2 "
             "\"No such file or directory\"]",
             tag);
    bool e11_err = stderr_msg_equals(err_edge, pfx, ex);
    snprintf(pfx, sizeof(pfx), "E11_posix_ui-%d ", tag);
    snprintf(ex, sizeof(ex),
             "E11_posix_ui-%d [Error Domain=NSPOSIXErrorDomain Code=2 "
             "\"No such file or directory\" UserInfo={Path=CONST_PATH}]",
             tag);
    e11_err = e11_err && stderr_msg_equals(err_edge, pfx, ex);
    check(e6_err && e7_err && e8_err && e9_err && e10_err && e11_err,
          "stderr_subclasses_date_posix_exact",
          "stderr exact match for NSDate-in-NSError, NSNumber/NSError/NSException subclasses, "
          "runtime keys, and NSPOSIXErrorDomain");
    free(err_edge);

    /* 11. System log verification via /usr/bin/log */
    if (check_syslog) {
        /* Give logd a brief moment to flush async datagrams to disk. */
        usleep(300000);

        char *log_pipe = query_syslog_for_pid(pid_pipe);
        check(log_pipe != NULL && syslog_has_default_level(log_pipe) &&
                  strstr(log_pipe, expect_basic) != NULL && strstr(log_pipe, expect_v) != NULL,
              "syslog_nslog_nslogv",
              "NSLog and NSLogv recorded at Default level with matching pid");
        check(syslog_has_empty_subsystem_category(log_pipe), "syslog_empty_subsystem_category",
              "NSLog records empty subsystem and empty category");
        free(log_pipe);

        char *log_closed = query_syslog_for_pid(pid_closed);
        char expect_closed[128];
        snprintf(expect_closed, sizeof(expect_closed), "nslog-closed-stderr-%d", tag);
        check(log_closed != NULL && syslog_has_default_level(log_closed) &&
                  strstr(log_closed, expect_closed) != NULL,
              "syslog_closed_stderr", "NSLog still reaches system log when stderr is closed");
        free(log_closed);

        char *log_special = query_syslog_for_pid(pid_special);
        check(log_special != NULL && strstr(log_special, expect_pct) != NULL,
              "syslog_percent_literal", "percent signs recorded literally in system log");
        if (private_on) {
            check(log_special != NULL && strstr(log_special, expect_utf8) != NULL,
                  "syslog_nonascii_fmt_private_on",
                  "non-ASCII format visible in system log when private_data:on");
        } else {
            check(log_special != NULL && strstr(log_special, expect_utf8) == NULL &&
                      (strstr(log_special, "\"eventMessage\":\"<private>\"") != NULL ||
                       strstr(log_special, "\"message\":\"<private>\"") != NULL),
                  "syslog_nonascii_fmt_redacted",
                  "non-ASCII format redacted whole to <private> in system log");
        }
        free(log_special);

        char *log_priv = query_syslog_for_pid(pid_priv);
        char p_const[64], p_rt[64], p_short[64], p_num[64], p_cls[64], p_nil[64];
        char p_excc[64], p_excr[64], p_err[64], p_url[64], p_dict[64], p_arr[64], p_data[64];
        char p_obj[64], p_sub[64], p_clit[64], p_crt[64], p_cnull[64], p_scal[64];
        snprintf(p_const, sizeof(p_const), "priv-const-%d CONST_VAL", tag);
        snprintf(p_rt, sizeof(p_rt), "priv-rt-%d <private>", tag);
        snprintf(p_short, sizeof(p_short), "priv-short-%d <private>", tag);
        snprintf(p_num, sizeof(p_num), "priv-num-%d 12345", tag);
        snprintf(p_cls, sizeof(p_cls), "priv-cls-%d NSObject", tag);
        snprintf(p_nil, sizeof(p_nil), "priv-nil-%d (null)", tag);
        snprintf(p_excc, sizeof(p_excc), "priv-exc-const-%d EXC_CONST_REASON", tag);
        snprintf(p_excr, sizeof(p_excr), "priv-exc-rt-%d EXC_RT_REASON_%d", tag, tag);
        snprintf(p_err, sizeof(p_err), "priv-err-%d Error Domain=OuterDom Code=5", tag);
        snprintf(p_url, sizeof(p_url), "priv-url-%d <private>", tag);
        snprintf(p_dict, sizeof(p_dict), "priv-dict-%d <private>", tag);
        snprintf(p_arr, sizeof(p_arr), "priv-arr-%d <private>", tag);
        snprintf(p_data, sizeof(p_data), "priv-data-%d <private>", tag);
        snprintf(p_obj, sizeof(p_obj), "priv-obj-%d <private>", tag);
        snprintf(p_sub, sizeof(p_sub), "priv-substr-%d <private>", tag);
        snprintf(p_clit, sizeof(p_clit), "priv-cstr-lit-%d LIT_CSTR", tag);
        snprintf(p_crt, sizeof(p_crt), "priv-cstr-rt-%d <private>", tag);
        snprintf(p_cnull, sizeof(p_cnull), "priv-cstr-null-%d (null)", tag);
        snprintf(p_scal, sizeof(p_scal), "priv-scalars-%d d=99 f=3.25 p=0x1234", tag);

        /* Always visible regardless of private_data */
        check(log_priv != NULL && strstr(log_priv, p_const) != NULL &&
                  strstr(log_priv, p_num) != NULL && strstr(log_priv, "1970") != NULL &&
                  strstr(log_priv, p_cls) != NULL && strstr(log_priv, p_nil) != NULL &&
                  strstr(log_priv, p_excc) != NULL && strstr(log_priv, p_excr) != NULL &&
                  strstr(log_priv, p_clit) != NULL && strstr(log_priv, p_cnull) != NULL &&
                  strstr(log_priv, p_scal) != NULL,
              "syslog_privacy_allowed_types",
              "const NSString, NSNumber, NSDate, Class, nil, NSException, literal/NULL %s, scalars "
              "visible");

        if (!private_on) {
            check(log_priv != NULL && strstr(log_priv, p_rt) != NULL &&
                      strstr(log_priv, secret_rt) == NULL && strstr(log_priv, p_short) != NULL &&
                      strstr(log_priv, p_crt) != NULL && strstr(log_priv, secret_cstr) == NULL,
                  "syslog_privacy_runtime_strings_hidden",
                  "runtime %@, short runtime %@, and stack %s redacted to <private>");

            check(log_priv != NULL && strstr(log_priv, p_url) != NULL &&
                      strstr(log_priv, p_dict) != NULL && strstr(log_priv, p_arr) != NULL &&
                      strstr(log_priv, p_data) != NULL && strstr(log_priv, p_obj) != NULL &&
                      strstr(log_priv, p_sub) != NULL &&
                      strstr(log_priv, "secret.example") == NULL &&
                      strstr(log_priv, "SECRET_DICT") == NULL &&
                      strstr(log_priv, "SECRET_ARR") == NULL &&
                      strstr(log_priv, "SECRET_DATA") == NULL &&
                      strstr(log_priv, secret_obj) == NULL && strstr(log_priv, secret_sub) == NULL,
                  "syslog_privacy_unlisted_objects_hidden",
                  "NSURL, NSDictionary, NSArray, NSData, custom NSObject and NSString subclass "
                  "hidden");

            check(log_priv != NULL && strstr(log_priv, p_err) != NULL &&
                      strstr(log_priv, "outer_const") != NULL &&
                      strstr(log_priv, "inner_const") != NULL &&
                      strstr(log_priv, secret_outer) == NULL &&
                      strstr(log_priv, secret_inner) == NULL,
                  "syslog_privacy_nserror_redacted",
                  "NSError keeps constant UserInfo and redacts runtime values including nested "
                  "errors");

            check(log_priv != NULL && strstr(log_priv, "POS_VAL") == NULL &&
                      strstr(log_priv, "priv-rtfmt-") == NULL,
                  "syslog_privacy_pos_and_rtfmt_hidden",
                  "positional format and runtime format redacted whole");
        } else {
            check(
                log_priv != NULL && strstr(log_priv, secret_rt) != NULL &&
                    strstr(log_priv, secret_cstr) != NULL && strstr(log_priv, secret_obj) != NULL &&
                    strstr(log_priv, secret_sub) != NULL &&
                    strstr(log_priv, secret_outer) != NULL &&
                    strstr(log_priv, secret_inner) != NULL && strstr(log_priv, "POS_VAL") != NULL &&
                    strstr(log_priv, "priv-rtfmt-") != NULL,
                "syslog_privacy_private_on_visible",
                "private_data:on shows runtime strings, objects, positional and runtime formats");
        }
        free(log_priv);

        char *log_custom = query_syslog_for_pid(pid_custom);
        char p_custom_priv[64];
        snprintf(p_custom_priv, sizeof(p_custom_priv), "custom-fn-%d <private>", tag);
        if (!private_on) {
            check(log_custom != NULL && strstr(log_custom, p_custom_priv) != NULL &&
                      strstr(log_custom, secret_custom) == NULL,
                  "syslog_custom_log_fn_still_logged",
                  "system log still receives redacted entry when _NSSetLogCStringFunction is set");
        } else {
            check(log_custom != NULL && strstr(log_custom, secret_custom) != NULL,
                  "syslog_custom_log_fn_private_on",
                  "system log receives full entry with _NSSetLogCStringFunction when "
                  "private_data:on");
        }
        free(log_custom);

        char *log_utf8cut = query_syslog_for_pid(pid_utf8cut);
        char utf8_marker[64];
        snprintf(utf8_marker, sizeof(utf8_marker), "utf8cut-%d-", tag);
        size_t cut_len = 0;
        if (is_edenos_guest()) {
            bool utf8_ok = check_json_message_utf8(log_utf8cut, utf8_marker, 4095, &cut_len);
            check(utf8_ok && cut_len <= 4095 && strstr(log_utf8cut, "TAIL") == NULL,
                  "syslog_utf8_boundary_truncation", "syslog UTF-8 message valid and bounded");
        } else {
            bool utf8_ok = check_json_message_utf8(log_utf8cut, utf8_marker, 0, &cut_len);
            check(utf8_ok && cut_len > 0, "syslog_utf8_boundary_truncation",
                  "syslog UTF-8 message valid and bounded");
        }
        free(log_utf8cut);

        /* Exact system log checks for fmt-edge */
        char *log_edge = query_syslog_for_pid(pid_edge);

        /* E2: large numbers > 255 bytes in syslog */
        snprintf(pfx, sizeof(pfx), "E2_w300d_pub-%d ", tag);
        snprintf(ex, sizeof(ex), "E2_w300d_pub-%d OK [%s]", tag, num300d);
        bool e2_sys = syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E2_p300f-%d ", tag);
        snprintf(ex, sizeof(ex), "E2_p300f-%d OK [%s]", tag, num300f);
        e2_sys = e2_sys && syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E2_dblmax-%d ", tag);
        snprintf(ex, sizeof(ex), "E2_dblmax-%d OK [%s]", tag, numdbl);
        e2_sys = e2_sys && syslog_msg_equals(log_edge, pfx, ex);
        check(e2_sys, "syslog_large_numbers_exact",
              "%300d, %.300f, and DBL_MAX exact in system log");

        /* E3: negative '*' width left-aligns numbers in syslog */
        snprintf(pfx, sizeof(pfx), "E3_negw_d-%d ", tag);
        snprintf(ex, sizeof(ex), "E3_negw_d-%d OK [42      ]", tag);
        bool e3_sys = syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E3_negw_f-%d ", tag);
        snprintf(ex, sizeof(ex), "E3_negw_f-%d OK [1.500000    ]", tag);
        e3_sys = e3_sys && syslog_msg_equals(log_edge, pfx, ex);
        check(e3_sys, "syslog_neg_star_width_left_align",
              "negative '*' width left-aligns %*d and %*f in system log");

        /* E4: negative '*' precision omitted in syslog */
        snprintf(pfx, sizeof(pfx), "E4_negp_s-%d ", tag);
        snprintf(ex, sizeof(ex), "E4_negp_s-%d [abcdef]", tag);
        bool e4_sys = syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E4_negp_f-%d ", tag);
        snprintf(ex, sizeof(ex), "E4_negp_f-%d OK [1.250000]", tag);
        e4_sys = e4_sys && syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E4_negp_d-%d ", tag);
        snprintf(ex, sizeof(ex), "E4_negp_d-%d OK [42]", tag);
        e4_sys = e4_sys && syslog_msg_equals(log_edge, pfx, ex);
        check(e4_sys, "syslog_neg_star_precision_omitted",
              "negative '*' precision treated as omitted in system log");

        /* E5: %D and %U flags/width/precision in syslog */
        snprintf(pfx, sizeof(pfx), "E5_D_08-%d ", tag);
        snprintf(ex, sizeof(ex), "E5_D_08-%d OK [00000042]", tag);
        bool e5_sys = syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E5_D_m8-%d ", tag);
        snprintf(ex, sizeof(ex), "E5_D_m8-%d OK [42      ]", tag);
        e5_sys = e5_sys && syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E5_D_p5-%d ", tag);
        snprintf(ex, sizeof(ex), "E5_D_p5-%d OK [00042]", tag);
        e5_sys = e5_sys && syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E5_D_plus-%d ", tag);
        snprintf(ex, sizeof(ex), "E5_D_plus-%d OK [+42]", tag);
        e5_sys = e5_sys && syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E5_U_08-%d ", tag);
        snprintf(ex, sizeof(ex), "E5_U_08-%d OK [00000042]", tag);
        e5_sys = e5_sys && syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E5_U_m8-%d ", tag);
        snprintf(ex, sizeof(ex), "E5_U_m8-%d OK [42      ]", tag);
        e5_sys = e5_sys && syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E5_U_p5-%d ", tag);
        snprintf(ex, sizeof(ex), "E5_U_p5-%d OK [00042]", tag);
        e5_sys = e5_sys && syslog_msg_equals(log_edge, pfx, ex);
        check(e5_sys, "syslog_D_U_flags_width_prec",
              "%D and %U preserve flags, width, and precision in system log");

        /* E9 & E11: always visible regardless of private_data */
        snprintf(pfx, sizeof(pfx), "E9_exc_sub_const-%d ", tag);
        snprintf(ex, sizeof(ex), "E9_exc_sub_const-%d [PLAIN_SUB_REASON]", tag);
        bool e9_sys = syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E9_exc_sub_rt-%d ", tag);
        snprintf(ex, sizeof(ex), "E9_exc_sub_rt-%d [EXC_SUB_RT_%d]", tag, tag);
        e9_sys = e9_sys && syslog_msg_equals(log_edge, pfx, ex);
        check(e9_sys, "syslog_nsexception_subclass_exact",
              "NSException subclass logs reason (const and runtime) in system log");

        snprintf(pfx, sizeof(pfx), "E11_posix_nil-%d ", tag);
        snprintf(ex, sizeof(ex),
                 "E11_posix_nil-%d [Error Domain=NSPOSIXErrorDomain Code=2 "
                 "\"No such file or directory\"]",
                 tag);
        bool e11_sys = syslog_msg_equals(log_edge, pfx, ex);
        snprintf(pfx, sizeof(pfx), "E11_posix_ui-%d ", tag);
        snprintf(ex, sizeof(ex),
                 "E11_posix_ui-%d [Error Domain=NSPOSIXErrorDomain Code=2 "
                 "\"No such file or directory\" UserInfo={Path=CONST_PATH}]",
                 tag);
        e11_sys = e11_sys && syslog_msg_equals(log_edge, pfx, ex);
        check(e11_sys, "syslog_posix_error_text_exact",
              "NSPOSIXErrorDomain code 2 includes \"No such file or directory\" in system log");

        if (!private_on) {
            /* E1: %10@ / %-10@ padded for public, never padded for <private> */
            snprintf(pfx, sizeof(pfx), "E1_w10_const-%d ", tag);
            snprintf(ex, sizeof(ex), "E1_w10_const-%d [        hi]", tag);
            bool e1_sys = syslog_msg_equals(log_edge, pfx, ex);
            snprintf(pfx, sizeof(pfx), "E1_wm10_const-%d ", tag);
            snprintf(ex, sizeof(ex), "E1_wm10_const-%d [hi        ]", tag);
            e1_sys = e1_sys && syslog_msg_equals(log_edge, pfx, ex);
            snprintf(pfx, sizeof(pfx), "E1_w10_rt-%d ", tag);
            snprintf(ex, sizeof(ex), "E1_w10_rt-%d [<private>]", tag);
            e1_sys = e1_sys && syslog_msg_equals(log_edge, pfx, ex);
            snprintf(pfx, sizeof(pfx), "E1_wm10_rt-%d ", tag);
            snprintf(ex, sizeof(ex), "E1_wm10_rt-%d [<private>]", tag);
            e1_sys = e1_sys && syslog_msg_equals(log_edge, pfx, ex);
            check(e1_sys, "syslog_at_width_and_private_unpadded",
                  "%10@ and %-10@ padded for public objects and unpadded for <private>");

            /* E6: NSDate inside NSError userInfo is <private> */
            snprintf(pfx, sizeof(pfx), "E6_date_in_err-%d ", tag);
            snprintf(ex, sizeof(ex),
                     "E6_date_in_err-%d [Error Domain=DateDom Code=1 UserInfo={When=<private>}]",
                     tag);
            check(syslog_msg_equals(log_edge, pfx, ex), "syslog_nsdate_in_nserror_private",
                  "NSDate inside NSError userInfo is <private> in system log");

            /* E7: NSNumber subclass logs numeric value, not -description */
            snprintf(pfx, sizeof(pfx), "E7_num_sub-%d ", tag);
            snprintf(ex, sizeof(ex), "E7_num_sub-%d [77]", tag);
            check(syslog_msg_equals(log_edge, pfx, ex) &&
                      strstr(log_edge, "SECRET_NUM_DESC") == NULL,
                  "syslog_nsnumber_subclass_numeric",
                  "NSNumber subclass logs numeric value instead of -description in system log");

            /* E8: NSError subclasses log domain, code, redacted userInfo */
            snprintf(pfx, sizeof(pfx), "E8_err_plain_sub-%d ", tag);
            snprintf(ex, sizeof(ex),
                     "E8_err_plain_sub-%d [Error Domain=SubErrDom Code=9 UserInfo={K=V}]", tag);
            bool e8_sys = syslog_msg_equals(log_edge, pfx, ex);
            snprintf(pfx, sizeof(pfx), "E8_err_custom_sub-%d ", tag);
            snprintf(ex, sizeof(ex),
                     "E8_err_custom_sub-%d [Error Domain=CustomErrDom Code=10 UserInfo={K=V}]",
                     tag);
            e8_sys = e8_sys && syslog_msg_equals(log_edge, pfx, ex) &&
                     strstr(log_edge, "SECRET_ERR_SUB_DESC") == NULL;
            check(e8_sys, "syslog_nserror_subclass_exact",
                  "NSError subclasses log domain/code/userInfo without custom -description");

            /* E10: runtime userInfo keys visible, runtime values <private> */
            snprintf(pfx, sizeof(pfx), "E10_rtkey_const-%d ", tag);
            snprintf(ex, sizeof(ex),
                     "E10_rtkey_const-%d [Error Domain=RtKeyDom Code=3 "
                     "UserInfo={RTKEY_%d=CONST_VAL}]",
                     tag, tag);
            bool e10_sys = syslog_msg_equals(log_edge, pfx, ex);
            snprintf(pfx, sizeof(pfx), "E10_rtkey_rt-%d ", tag);
            snprintf(ex, sizeof(ex),
                     "E10_rtkey_rt-%d [Error Domain=RtKeyDom Code=4 "
                     "UserInfo={RTKEY_%d=<private>}]",
                     tag, tag);
            e10_sys = e10_sys && syslog_msg_equals(log_edge, pfx, ex);
            check(e10_sys, "syslog_nserror_runtime_keys_exact",
                  "NSError runtime userInfo keys visible while runtime values are <private>");
        } else {
            snprintf(pfx, sizeof(pfx), "E1_w10_rt-%d ", tag);
            snprintf(ex, sizeof(ex), "E1_w10_rt-%d [RT_%d]", tag, tag);
            bool e_priv_on = syslog_msg_equals(log_edge, pfx, ex);
            snprintf(pfx, sizeof(pfx), "E7_num_sub-%d ", tag);
            snprintf(ex, sizeof(ex), "E7_num_sub-%d [SECRET_NUM_DESC]", tag);
            e_priv_on = e_priv_on && syslog_msg_equals(log_edge, pfx, ex);
            snprintf(pfx, sizeof(pfx), "E10_rtkey_rt-%d ", tag);
            snprintf(ex, sizeof(ex),
                     "E10_rtkey_rt-%d [Error Domain=RtKeyDom Code=4 \"(null)\" "
                     "UserInfo={RTKEY_%d=RTVAL_%d}]",
                     tag, tag, tag);
            e_priv_on = e_priv_on && syslog_msg_equals(log_edge, pfx, ex);
            check(e_priv_on, "syslog_edge_private_on_visible",
                  "private_data:on shows full text for runtime strings and subclasses");
        }
        free(log_edge);

        char *log_cflog = query_syslog_for_pid(pid_cflog);
        bool cflog_in_syslog = (log_cflog != NULL && syslog_has_default_level(log_cflog) &&
                                strstr(log_cflog, expect_cflog) != NULL);
        printf("INFO syslog_cflog: %s\n", cflog_in_syslog ? "PRESENT" : "ABSENT");
        free(log_cflog);
    }

    printf("SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    printf("CHECKS=%d\nFAILS=%d\nFND-NSLOG-SYSLOG-PROBE-DONE\n", g_pass + g_fail, g_fail);
    return g_fail == 0 ? 0 : 1;
}

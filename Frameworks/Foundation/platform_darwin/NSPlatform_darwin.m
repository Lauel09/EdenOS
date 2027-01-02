/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#ifdef __APPLE__
#import <objc/runtime.h>
#import <Foundation/Foundation.h>
#import <Foundation/NSPlatform_darwin.h>

#include <errno.h>
#include <time.h>
#import <sys/param.h>
#include <netdb.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <unistd.h>
#include <crt_externs.h>
#import <sys/sysctl.h>

// Handy functions for extracting various values from sysctl.
// These should work on FreeBSD as well, though the sysctl names might be different.

static int int32SysctlByName(const char *sysctlName) {
  int32_t sysctlInt32Value = 0; size_t len = sizeof(int32_t);
  sysctlbyname(sysctlName, &sysctlInt32Value, &len, NULL, 0);
  return(sysctlInt32Value);
}

static int64_t int64SysctlByName(const char *sysctlName) {
  int64_t sysctlInt64Value = 0; size_t len = sizeof(int64_t);
  sysctlbyname(sysctlName, &sysctlInt64Value, &len, NULL, 0);
  return(sysctlInt64Value);
}

static NSString *stringSysctlByName(const char *sysctlName) {
  char sysctlBuffer[1024]; size_t len = 1020; memset(sysctlBuffer, 0, 1024);
  sysctlbyname(sysctlName, &sysctlBuffer[0], &len, NULL, 0);
  return([NSString stringWithUTF8String:sysctlBuffer]);
}


NSString *NSPlatformClassName=@"NSPlatform_darwin";

@implementation NSPlatform_darwin

// nanosleep() is IEEE Std 1003.1b-1993, POSIX.1
// This can probably move down to NSPlatform_posix

void NSPlatformSleepThreadForTimeInterval(NSTimeInterval interval) {
  double intervalIntegralPart, intervalFractionalPart;
  struct timespec intervalTimeSpec;
  
  intervalFractionalPart   = modf((double)interval, &intervalIntegralPart);
  intervalTimeSpec.tv_sec  = (long)(intervalIntegralPart);
  intervalTimeSpec.tv_nsec = (long)(intervalFractionalPart * 1.0E9);

  nanosleep(&intervalTimeSpec, NULL);
}

/*
 SVr4,  4.4BSD   (this  function first appeared in 4.2BSD).
 POSIX.1 does  not  define  these  functions,  but  ISO/IEC
 9945-1:1990 mentions them in B.4.4.1.
 */
-(NSString *)hostName {
    char buf[MAXHOSTNAMELEN];
    gethostname(buf, MAXHOSTNAMELEN);
    return [NSString stringWithCString:buf];
}

-(NSString *)DNSHostName {
    // if we wanted to get crazy, we could open a dummy socket
    // and then get its local address, the do a gethostbyaddr on that...
    return [self hostName];
}

NSString * const NSPlatformExecutableDirectory=@"MacOS";
// Bundles built by the older app make rules keep their executable here.
NSString * const NSPlatformAlternateExecutableDirectory=@"ravynOS";
NSString * const NSPlatformResourceNameSuffix=@"";

NSString * const NSPlatformExecutableFileExtension=@"";
NSString * const NSPlatformLoadableObjectFileExtension=@"dylib";
NSString * const NSPlatformLoadableObjectFilePrefix=@"";

- (NSUInteger)processorCount
{
  return((NSUInteger)int32SysctlByName("hw.ncpu"));
}

- (NSUInteger)activeProcessorCount
{
  return((NSUInteger)int32SysctlByName("hw.activecpu"));
}

-(uint64_t)physicalMemory {
  return((uint64_t)int64SysctlByName("hw.memsize"));
}

-(NSUInteger)operatingSystem {
  return(NSMACHOperatingSystem);
}

-(NSString *)operatingSystemName {
  return(@"NSMACHOperatingSystem");
}

-(NSString *)operatingSystemVersionString {
  static NSString *operatingSystemVersionString = NULL;
  
  if(operatingSystemVersionString == NULL) {  
    NSDictionary *operatingSystemVersionDictionary = [NSDictionary dictionaryWithContentsOfFile:@"/System/Library/CoreServices/SystemVersion.plist"];
    if(operatingSystemVersionDictionary == NULL) { operatingSystemVersionDictionary = [NSDictionary dictionaryWithContentsOfFile:@"/System/Library/CoreServices/ServerVersion.plist"]; }
    if(operatingSystemVersionDictionary != NULL) {
      operatingSystemVersionString = [[NSString alloc] initWithFormat:@"Version %@ (Build %@)", [operatingSystemVersionDictionary objectForKey:@"ProductVersion"], [operatingSystemVersionDictionary objectForKey:@"ProductBuildVersion"]];
    } else {
      operatingSystemVersionString = [[NSString alloc] initWithFormat:@"%@ Version %@ (Build %@)", stringSysctlByName("kern.ostype"), stringSysctlByName("kern.osrelease"), stringSysctlByName("kern.osversion")];
    }
  }
  
  return(operatingSystemVersionString);
}

@end

char **NSPlatform_environ() {   
   return *_NSGetEnviron();
}

extern void _libtrace_log_nslog(const char *msg);

static pthread_mutex_t g_nslog_stderr_lock = PTHREAD_MUTEX_INITIALIZER;

/* Truncate a UTF-8 byte sequence to at most max_bytes without splitting a
 * multi-byte UTF-8 code point. */
static size_t nslog_utf8_truncate_len(const char *s, size_t len, size_t max_bytes) {
    if (len <= max_bytes)
        return len;
    size_t n = max_bytes;
    while (n > 0 && ((unsigned char)s[n] & 0xC0u) == 0x80u)
        n--;
    return n;
}

void NSPlatformLogSyslogCString(const char *utf8, unsigned length) {
    int saved_errno = errno;
    const char *msg = utf8 ? utf8 : "";
    if (utf8 == NULL)
        length = 0;
    while (length > 0 && msg[length - 1] == '\0')
        length--;

    /* Forward to logd at Default level with empty subsystem/category via
     * libsystem_trace's non-blocking lock-free MPSC ring, truncated at a
     * valid UTF-8 character boundary <= 4095 bytes. */
    size_t log_len = nslog_utf8_truncate_len(msg, (size_t)length, 4095u);
    char buf[4096];
    if (log_len > 0)
        memcpy(buf, msg, log_len);
    buf[log_len] = '\0';
    _libtrace_log_nslog(buf);

    errno = saved_errno;
}

static void nslog_writev_all(int fd, struct iovec *iov, int iovcnt) {
    while (iovcnt > 0) {
        ssize_t n = writev(fd, iov, iovcnt);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            /* Silently ignore EBADF (closed stderr), EPIPE, etc. */
            return;
        }
        if (n == 0)
            return;
        size_t rem = (size_t)n;
        while (iovcnt > 0 && rem >= iov->iov_len) {
            rem -= iov->iov_len;
            iov++;
            iovcnt--;
        }
        if (iovcnt > 0 && rem > 0) {
            iov->iov_base = (char *)iov->iov_base + rem;
            iov->iov_len -= rem;
        }
    }
}

void NSPlatformLogCString(const char *utf8, unsigned length, BOOL withSyslogBanner) {
    int saved_errno = errno;
    const char *msg = utf8 ? utf8 : "";
    if (utf8 == NULL)
        length = 0;
    while (length > 0 && msg[length - 1] == '\0')
        length--;

    /* Write banner + raw UTF-8 message + newline to stderr, matching macOS
     * across tty, file, pipe, and closed-stderr cases. */
    char banner[256];
    int banner_len = 0;
    if (withSyslogBanner) {
        struct timespec now;
        struct tm tm_now;
        if (clock_gettime(CLOCK_REALTIME, &now) != 0) {
            now.tv_sec = 0;
            now.tv_nsec = 0;
        }
        localtime_r(&now.tv_sec, &tm_now);
        uint64_t tid = 0;
        if (pthread_threadid_np(NULL, &tid) != 0 || tid == 0)
            tid = (uint64_t)(uintptr_t)pthread_self();
        const char *prog = getprogname();
        if (!prog || !*prog)
            prog = "unknown";
        banner_len = snprintf(banner, sizeof(banner),
            "%04d-%02d-%02d %02d:%02d:%02d.%03d %s[%d:%llu] ",
            tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
            tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec,
            (int)(now.tv_nsec / 1000000L),
            prog, (int)getpid(), (unsigned long long)tid);
        if (banner_len < 0)
            banner_len = 0;
        else if ((size_t)banner_len >= sizeof(banner))
            banner_len = (int)(sizeof(banner) - 1);
    }

    struct iovec iov[3];
    int niov = 0;
    if (banner_len > 0) {
        iov[niov].iov_base = banner;
        iov[niov].iov_len = (size_t)banner_len;
        niov++;
    }
    if (length > 0) {
        iov[niov].iov_base = (void *)msg;
        iov[niov].iov_len = (size_t)length;
        niov++;
    }
    if (length == 0 || msg[length - 1] != '\n') {
        static const char nl = '\n';
        iov[niov].iov_base = (void *)&nl;
        iov[niov].iov_len = 1;
        niov++;
    }

    pthread_mutex_lock(&g_nslog_stderr_lock);
    nslog_writev_all(STDERR_FILENO, iov, niov);
    pthread_mutex_unlock(&g_nslog_stderr_lock);

    errno = saved_errno;
}

void NSPlatformLogString(NSString *string) {
    if (string == nil)
        return;
    int saved_errno = errno;
    const char *utf8 = [string UTF8String];
    if (utf8 != NULL) {
        size_t len = strlen(utf8);
        struct iovec iov[2];
        int niov = 0;
        if (len > 0) {
            iov[niov].iov_base = (void *)utf8;
            iov[niov].iov_len = len;
            niov++;
        }
        static const char nl = '\n';
        iov[niov].iov_base = (void *)&nl;
        iov[niov].iov_len = 1;
        niov++;
        pthread_mutex_lock(&g_nslog_stderr_lock);
        nslog_writev_all(STDERR_FILENO, iov, niov);
        pthread_mutex_unlock(&g_nslog_stderr_lock);
    }
    errno = saved_errno;
}
#endif

